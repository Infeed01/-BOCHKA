#pragma once
// BOCHKA - motore (nome provvisorio). C++ puro, nessuna dipendenza da JUCE: si testa offline e si usa identico nel plugin.
//
// Dal punch pulito al bochka:
//   PUNCH   il kick in ingresso resta davanti e si chiude con una dissolvenza morbida (niente tagli secchi)
//   RUMBLE  Laser (FORGE KICK) -> riverbero scuro a convoluzione -> Fuzz -> passa basso: la coda vera, dal kick stesso
//   MOVE    il rumble si muove come un nastro: arco di pitch lungo il battito + ondeggiamento all'ottavo
//   SUB     sotto il crossover il rumble lascia il posto a un sub pulito accordato sulla Key, con lo stesso movimento
//   DUCK    il rumble scende in modo morbido PRIMA di ogni colpo (lookahead) e risale piano: niente click
//   ROOM    la Room di RUST 0.4 (Metal, Tank, Pipe, Container, Warehouse) in parallelo su punch + rumble,
//           con Tune, Key Lock, filtro (passa alto, banda, basso, picco), distorsione (modelli FORGE KICK) e Width
// Latenza: ~20 ms (il lookahead del ducking), dichiarata all'host. Punch, rumble e sub restano mono al centro.
#include "Dsp.h"
#include "FoldShaper.h"
#include "Oversampler.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <random>
#include <vector>

namespace bochka
{
constexpr double kPi = 3.14159265358979323846;

enum RoomType : int { Metal = 0, Tank, Pipe, Container, Warehouse, kRoomTypes };
enum RoomFilter : int { FiltOff = 0, FiltHP, FiltBP, FiltLP, FiltPeak };
enum DriveModel : int { DrvOff = 0, DrvLaser, DrvDiode, DrvFuzz, DrvMetalLock, DrvSine };

struct Params
{
    float  keyHz        = 58.27f;   // A#1
    float  bpm          = 156.9f;
    // PUNCH
    float  punchDb      = 4.1f;     // il punch davanti al rumble (+4 dB = 1.6x)
    float  punchFadeMs  = 15.0f;    // da quando il punch inizia a chiudersi
    float  punchLenMs   = 35.0f;    // durata della chiusura (coseno rialzato)
    float  punchCut     = 1.0f;     // 1 = si chiude del tutto, 0 = resta intero
    // RUMBLE
    float  rumble       = 1.0f;     // quantità
    float  body         = 0.0f;     // 0 Classico .. 1 Pieno (meno duck, coda più grande, filtro più aperto)
    float  rumbleSize   = 0.5f;     // grandezza del riverbero (Pieno porta a 0.65)
    float  rumbleDriveDb= 14.0f;    // Fuzz dopo il riverbero
    float  rumbleLpHz   = 320.0f;   // passa basso del rumble (Pieno porta a 380)
    float  duck         = 0.6f;     // quanto scende sotto il colpo (Pieno porta a 0.4)
    float  duckPreMs    = 15.0f;    // scende già prima del colpo (lookahead)
    float  duckRelMs    = 40.0f;    // risale con questa costante
    float  pulse        = 0.5f;     // pulsazione all'ottavo
    // MOVE
    float  move         = 1.0f;     // quanto si muove il rumble (0 = fermo)
    float  arcSt        = 1.2f;     // arco di pitch lungo il battito (semitoni)
    float  bounceSt     = 1.5f;     // ondeggiamento all'ottavo (semitoni)
    float  bounceAmp    = 0.5f;     // ondeggiamento di volume del sub all'ottavo
    // SUB
    float  sub          = 1.0f;     // sub accordato al posto dei bassi del rumble (0 = bassi del rumble)
    float  subXoverHz   = 90.0f;
    float  subDirect    = 1.0f;     // il sub accordato anche fuori dal rumble (non segue duck e pulsazione): il fondo del bochka
    // ROOM
    float  room         = 0.5f;
    int    roomType     = Metal;
    float  roomSize     = 0.6f;
    float  roomTuneSt   = 0.0f;
    bool   roomKeyLock  = false;
    int    roomFilter   = FiltOff;
    float  roomFreqHz   = 800.0f;
    float  roomQ        = 1.5f;
    float  roomPeakDb   = 10.0f;
    int    roomDrive    = DrvOff;
    float  roomDriveDb  = 14.0f;
    float  roomWidth    = 0.5f;
    // OUT
    float  shift        = 0.4935f;  // dove partono punch-gate, sub, movimento e duck rispetto al colpo (frazione di battito): 0 = sul colpo, 0.5 = sul levare
    float  outDb        = 0.0f;
    float  mix          = 1.0f;     // 0 = kick originale (ritardato della latenza), 1 = bochka
};

// ------------------------------------------------------------------ FFT e convoluzione a partizioni uniformi
class Fft
{
public:
    void prepare (int n)
    {
        N = n; rev.assign ((size_t) n, 0); tw.resize ((size_t) n / 2);
        int bits = 0; while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b); rev[(size_t) i] = r; }
        for (int k = 0; k < n / 2; ++k) tw[(size_t) k] = std::polar (1.0, -2.0 * kPi * k / n);
    }
    void run (std::vector<std::complex<double>>& a, bool inverse) const
    {
        for (int i = 0; i < N; ++i) if (i < rev[(size_t) i]) std::swap (a[(size_t) i], a[(size_t) rev[(size_t) i]]);
        for (int len = 2; len <= N; len <<= 1)
        {
            const int step = N / len;
            for (int i = 0; i < N; i += len)
                for (int j = 0; j < len / 2; ++j)
                {
                    auto w = tw[(size_t) (j * step)]; if (inverse) w = std::conj (w);
                    const auto u = a[(size_t) (i + j)], v = a[(size_t) (i + j + len / 2)] * w;
                    a[(size_t) (i + j)] = u + v; a[(size_t) (i + j + len / 2)] = u - v;
                }
        }
        if (inverse) for (auto& z : a) z /= (double) N;
    }
private:
    int N = 0; std::vector<int> rev; std::vector<std::complex<double>> tw;
};

// convoluzione: blocchi da B campioni, latenza B
class Convolver
{
public:
    static constexpr int B = 256;
    using Spectrum = std::vector<std::vector<std::complex<double>>>;
    static Spectrum makeSpectrum (const std::vector<double>& ir)
    {
        Fft f; f.prepare (2 * B);
        const int P = std::max (1, (int) ((ir.size() + B - 1) / B));
        Spectrum H ((size_t) P, std::vector<std::complex<double>> ((size_t) (2 * B)));
        for (int p = 0; p < P; ++p)
        {
            auto& h = H[(size_t) p];
            for (int i = 0; i < B; ++i) { const size_t k = (size_t) (p * B + i); h[(size_t) i] = k < ir.size() ? ir[k] : 0.0; }
            f.run (h, false);
        }
        return H;
    }
    // la memoria di ingresso è dimensionata per l'IR più lunga; si cambia IR senza perdere la storia
    void prepare (int maxPartitions) { fft.prepare (2 * B); X.assign ((size_t) maxPartitions, std::vector<std::complex<double>> ((size_t) (2 * B))); P = maxPartitions; reset(); }
    void setSpectrum (const Spectrum* h) noexcept { Hs = h; }
    void reset()
    {
        for (auto& x : X) std::fill (x.begin(), x.end(), std::complex<double> {});
        inBuf.assign ((size_t) (2 * B), 0.0); outBuf.assign ((size_t) B, 0.0); acc.assign ((size_t) (2 * B), {}); idx = 0; head = 0;
    }
    inline double process (double x) noexcept
    {
        inBuf[(size_t) (B + idx)] = x;
        const double y = outBuf[(size_t) idx];
        if (++idx == B) { block(); idx = 0; }
        return y;
    }
private:
    void block()
    {
        auto& xf = X[(size_t) head];
        for (int i = 0; i < 2 * B; ++i) xf[(size_t) i] = inBuf[(size_t) i];
        fft.run (xf, false);
        std::fill (acc.begin(), acc.end(), std::complex<double> {});
        const int np = Hs ? std::min (P, (int) Hs->size()) : 0;
        for (int p = 0; p < np; ++p)
        {
            const auto& xp = X[(size_t) ((head - p + P) % P)]; const auto& hp = (*Hs)[(size_t) p];
            for (int k = 0; k < 2 * B; ++k) acc[(size_t) k] += xp[(size_t) k] * hp[(size_t) k];
        }
        fft.run (acc, true);
        for (int i = 0; i < B; ++i) outBuf[(size_t) i] = acc[(size_t) (B + i)].real();   // overlap-save: seconda metà
        for (int i = 0; i < B; ++i) inBuf[(size_t) i] = inBuf[(size_t) (B + i)];
        head = (head + 1) % P;
    }
    Fft fft; int P = 1, idx = 0, head = 0; const Spectrum* Hs = nullptr;
    std::vector<std::vector<std::complex<double>>> X;
    std::vector<double> inBuf, outBuf; std::vector<std::complex<double>> acc;
};

// ------------------------------------------------------------------ filtri RBJ
struct Bq
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline double run (double x) noexcept { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
    void set (int type, double sr, double fc, double q, double gainDb = 0)
    {
        fc = std::clamp (fc, 10.0, 0.45 * sr);
        const double w = 2 * kPi * fc / sr, c = std::cos (w), s = std::sin (w), al = s / (2 * q), A = std::pow (10.0, gainDb / 40);
        double B0, B1, B2, A0, A1, A2;
        switch (type)
        {
            case 0: B0 = (1 - c) / 2; B1 = 1 - c; B2 = B0; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;        // LP
            case 1: B0 = (1 + c) / 2; B1 = -(1 + c); B2 = B0; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;     // HP
            case 2: B0 = al; B1 = 0; B2 = -al; A0 = 1 + al; A1 = -2 * c; A2 = 1 - al; break;                    // BP (0 dB al centro)
            default: B0 = 1 + al * A; B1 = -2 * c; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * c; A2 = 1 - al / A; // peak
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
};
// Butterworth 4° ordine (due biquad)
struct Bw4
{
    Bq s[2];
    void set (bool hp, double sr, double fc) { s[0].set (hp ? 1 : 0, sr, fc, 0.5411961); s[1].set (hp ? 1 : 0, sr, fc, 1.3065630); }
    inline double run (double x) noexcept { return s[1].run (s[0].run (x)); }
    void reset() { s[0].reset(); s[1].reset(); }
};

// ------------------------------------------------------------------ Room di RUST 0.4 (stessi 5 tipi), stereo
class Room
{
public:
    struct Type { double ms[4]; double size0, sizeR, t0, tR, lpHz, gain; };
    static constexpr Type kTypes[kRoomTypes] = {
        { {  7.3, 11.1, 13.7, 17.9 }, 0.7, 0.6, 0.25, 0.65, 6100.0, 1.0 },    // Metal: corta, brillante, un po' sbattuta
        { { 23.1, 29.7, 37.3, 43.9 }, 1.0, 0.3, 1.00, 1.60, 2400.0, 1.06 },   // Tank: cisterna d'acciaio, cupa e lunga
        { {  3.1,  3.3,  6.2,  9.4 }, 0.9, 0.3, 0.40, 0.80, 8000.0, 0.72 },   // Pipe: tubo stretto, eco che fischia
        { {  2.3,  3.7,  4.9,  6.1 }, 0.8, 0.4, 0.15, 0.35, 9000.0, 0.75 },   // Container: piccolo, sbattuto
        { { 31.7, 41.3, 53.9, 67.1 }, 0.9, 0.4, 1.20, 1.80, 4500.0, 1.0 } };  // Warehouse: capannone, ampio
    void prepare (double sampleRate)
    {
        sr = sampleRate; size = 1; while (size < (int) (0.0671 * 1.35 * 2.0 * 1.5 * sr) + 64) size <<= 1;   // fino a Tune -12 st
        mask = size - 1; for (auto& b : L) b.assign ((size_t) size, 0.0f);
        cHp = 1 - std::exp (-2 * kPi * 200 / sr); reset();
    }
    void reset() { for (auto& b : L) std::fill (b.begin(), b.end(), 0.0f); for (auto& v : lp) v = 0; hp[0] = hp[1] = 0; w = 0; }
    void set (int type, double r, double tuneSt, double keyHz)
    {
        const auto& t = kTypes[std::clamp (type, 0, kRoomTypes - 1)];
        const double sz = t.size0 + t.sizeR * r; t60 = t.t0 + t.tR * r; gain = t.gain;
        cLp = 1 - std::exp (-2 * kPi * t.lpHz / sr);
        const double scale = std::pow (2.0, -tuneSt / 12.0);
        for (int l = 0; l < 4; ++l)
        {
            double dd = t.ms[l] * 0.001 * sr * sz * scale;
            if (keyHz > 0)   // Key Lock: ogni linea dura un numero intero di periodi della nota
            {
                const double per = sr / keyHz; dd = std::max (1.0, std::round (dd / per)) * per;
                for (int k = 0; k < l; ++k) if (std::abs (d[k] - dd) < 1) dd += per;
            }
            d[l] = std::clamp (dd, 4.0, (double) (size - 8));
            g[l] = std::exp (-6.9078 * d[l] / (sr * t60));
        }
    }
    inline void run (double in, double& oL, double& oR) noexcept
    {
        for (int i = 0; i < 2; ++i) { hp[i] += cHp * (in - hp[i]); in -= hp[i]; }   // sotto i 200 Hz niente: il sub resta asciutto
        in *= 0.35;
        double rd[4];
        for (int l = 0; l < 4; ++l)
        {
            const double pos = (double) w - d[l]; const int64_t i0 = (int64_t) std::floor (pos); const double f = pos - (double) i0;
            const float a0 = L[(size_t) l][(size_t) (i0 & mask)], a1 = L[(size_t) l][(size_t) ((i0 + 1) & mask)];
            const double v = a0 + f * (a1 - a0);
            lp[l] += cLp * (v - lp[l]);
            rd[l] = (0.7 * lp[l] + 0.3 * v) * g[l];
        }
        const double h0 = 0.5 * (rd[0] + rd[1] + rd[2] + rd[3]), h1 = 0.5 * (rd[0] - rd[1] + rd[2] - rd[3]);
        const double h2 = 0.5 * (rd[0] + rd[1] - rd[2] - rd[3]), h3 = 0.5 * (rd[0] - rd[1] - rd[2] + rd[3]);
        const double fb[4] = { h0 + in, h1 + in, h2 + in, h3 - in };
        for (int l = 0; l < 4; ++l) L[(size_t) l][(size_t) (w & (uint32_t) mask)] = (float) std::clamp (fb[l], -4.0, 4.0);
        ++w;
        oL = 1.6 * gain * (rd[0] + rd[2] * 0.7 - rd[1] * 0.3);
        oR = 1.6 * gain * (rd[1] + rd[3] * 0.7 - rd[2] * 0.3);
    }
private:
    double sr = 48000, cHp = 0.03, cLp = 0.5, t60 = 0.5, gain = 1, hp[2] {}, lp[4] {}, d[4] { 400, 500, 600, 700 }, g[4] {};
    std::array<std::vector<float>, 4> L; int size = 4096, mask = 4095; uint32_t w = 0;
};

// ------------------------------------------------------------------ motore
class Engine
{
public:
    static constexpr double kLookMs = 20.0;

    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate; nch = std::clamp (numChannels, 1, 2);
        look = (int) std::ceil (kLookMs * 0.001 * sr);
        ringN = 1; while (ringN < look * 4 + 4096) ringN <<= 1; rmask = ringN - 1;
        for (auto& r : dryRing) r.assign ((size_t) ringN, 0.0);
        rumRing.assign ((size_t) ringN, 0.0);
        det.prepare (sr); det.setSensitivity (0.5f);
        room.prepare (sr);
        cPk = std::exp (-1.0 / (sr * 1.5));      // inseguitori di picco lenti (1.5 s): stanno al posto della normalizzazione del prototipo
        cRms = std::exp (-1.0 / (sr * 0.4));
        // riverberi del rumble pronti in anticipo (21 grandezze): girare Size o Body non ricalcola niente sul thread audio
        irBank.clear(); int maxP = 1;
        for (int k = 0; k < kIrSteps; ++k) { irBank.push_back (Convolver::makeSpectrum (makeIR (k / (double) (kIrSteps - 1)))); maxP = std::max (maxP, (int) irBank.back().size()); }
        conv[0].prepare (maxP); conv[1].prepare (maxP);
        irCur = -1; irAct = 0; irFade = 0;
        lastRoomKey = -1;
        setParams (p);
        reset();
    }
    void reset()
    {
        for (auto& r : dryRing) std::fill (r.begin(), r.end(), 0.0);
        std::fill (rumRing.begin(), rumRing.end(), 0.0);
        wpos = 0; det.reset(); conv[0].reset(); conv[1].reset(); osIn.reset(); osFuzz.reset(); osRoom[0].reset(); osRoom[1].reset();
        rumLp.reset(); rumHpX.reset(); subLp2.reset(); dcIn.reset(); dcFz.reset(); subLp.reset(); dcL.reset(); dcR.reset();
        rumHp.reset(); for (auto* f : { &roomF[0], &roomF[1], &roomF2[0], &roomF2[1] }) { f->a.reset(); f->b.reset(); }
        room.reset(); stIn = {}; stFuzz = {}; stRoom[0] = stRoom[1] = {};
        pkIn = pkWet = pkMix = 0.05; rmsMix = rmsRoom = rmsRumLo = rmsSub = 1e-6;
        tSince = 1 << 30; pendingHit.clear(); subPh = 0; moveOff = 0;
    }
    void setParams (const Params& np)
    {
        p = np;
        // Body: Classico (0) .. Pieno (1)
        const double b = std::clamp ((double) p.body, 0.0, 1.0);
        effDuck = p.duck * (1 - b) + 0.4 * b;
        effSize = p.rumbleSize * (1 - b) + 0.65 * b;
        effLp = p.rumbleLpHz * (1 - b) + 380.0 * b;
        if (! irBank.empty())
        {
            const int k = (int) std::lround (std::clamp (effSize, 0.0, 1.0) * (kIrSteps - 1));
            if (irCur < 0) { irCur = k; conv[irAct].setSpectrum (&irBank[(size_t) k]); conv[1 - irAct].setSpectrum (&irBank[(size_t) k]); }
            else if (k != irCur && irFade == 0) { irCur = k; irAct = 1 - irAct; conv[irAct].setSpectrum (&irBank[(size_t) k]); irFade = (int) (0.06 * sr); irFadeLen = irFade; }
            else if (k != irCur) irPending = k;
        }
        rumLp.set (false, sr, effLp); rumHp.set (1, sr, 35, 0.7071);
        dcIn.set (sr, 25.0); dcFz.set (sr, 25.0);
        rumHpX.set (true, sr, p.subXoverHz); subLp.set (false, sr, p.subXoverHz); subLp2.set (false, sr, p.subXoverHz);
        dcL.set (true, sr, 18); dcR.set (true, sr, 18);
        stIn.lockWant = stFuzz.lockWant = (float) (p.keyHz * 4);
        stRoom[0].lockWant = stRoom[1].lockWant = (float) (p.keyHz * 4);
        const double rk = p.roomKeyLock ? p.keyHz * 2 : 0;
        room.set (p.roomType, p.roomSize, p.roomTuneSt, rk);
        for (auto& f : roomF) setRoomFilter (f);
        for (auto& f : roomF2) setRoomFilter (f);
        beatLen = 60.0 / std::max (40.0f, p.bpm) * sr;
        det.refractory = std::max ((int) (0.07 * sr), (int) (0.55 * beatLen));   // un colpo per battito al massimo: il corpo del punch non fa ripartire niente
        buildMoveTable();
    }
    int latencySamples() const noexcept { return look; }

    // io: canali in place. Mono o stereo; se mono, l'uscita della Room va in mono.
    void process (float* const* io, int numCh, int n) noexcept
    {
        const int ch = std::min (numCh, nch);
        const double punchG = std::pow (10.0, p.punchDb / 20.0), outG = std::pow (10.0, p.outDb / 20.0) * kOutTrim;
        for (int i = 0; i < n; ++i)
        {
            const double xL = io[0][i], xR = ch > 1 ? io[1][i] : xL;
            const double m = 0.5 * (xL + xR);
            // ---- ingresso (tempo "futuro"): rilevamento colpi e catena del rumble
            dryRing[0][(size_t) (wpos & rmask)] = xL; dryRing[1][(size_t) (wpos & rmask)] = xR;
            pkIn = std::max (std::abs (m), pkIn * cPk);
            if (det.process (m, std::abs (m))) { pendingHit.push_back (wpos + (int64_t) std::llround (p.shift * beatLen)); ++hitCount; }
            const double xn = m / std::max (pkIn, 0.02);
            // Laser 12 dB (come il prototipo: drv = forge(x, Laser, 12 dB, bias 0.1, c 0.5)), oversampling 4x
            const double drv = osIn.process (xn, [this] (double v) { return (double) fold::process (fold::Laser, (float) (v * 3.981 + 0.1), 0.5f, stIn, (float) (sr * 4)); });
            const double dIn = dcIn.run (drv);   // come nel prototipo: via la continua del bias prima del riverbero
            const double vA = conv[irAct].process (dIn), vB = conv[1 - irAct].process (dIn);
            double verb = vA;
            if (irFade > 0)
            {
                const double a = 1.0 - (double) irFade / irFadeLen;   // dissolvenza dal riverbero vecchio al nuovo (60 ms)
                verb = vA * a + vB * (1.0 - a);
                if (--irFade == 0) { conv[1 - irAct].setSpectrum (&irBank[(size_t) irCur]); if (irPending >= 0 && irPending != irCur) { const int k = irPending; irPending = -1; irCur = k; irAct = 1 - irAct; conv[irAct].setSpectrum (&irBank[(size_t) k]); irFade = irFadeLen; } else irPending = -1; }
            }
            pkWet = std::max (std::abs (verb), pkWet * cPk);
            const double fz = osFuzz.process (verb / std::max (pkWet, 1e-6), [this] (double v) { return (double) fold::process (fold::Fuzz, (float) (v * dbg (p.rumbleDriveDb) + 0.2), 0.5f, stFuzz, (float) (sr * 4)); });
            double rum = rumHp.run (rumLp.run (dcFz.run (fz)));
            rumRing[(size_t) (wpos & rmask)] = rum;

            // ---- uscita (tempo presente = ingresso - look)
            const int64_t now = wpos - look;
            while (! pendingHit.empty() && pendingHit.front() - kDetBack <= now) { tSince = (int64_t) (now - (pendingHit.front() - kDetBack)); pendingHit.erase (pendingHit.begin()); subPh = 0; publishSnap(); }
            const double ts = tSince < (1 << 29) ? (double) tSince / sr : 10.0;
            double tn = 10.0; if (! pendingHit.empty()) tn = (double) (pendingHit.front() - kDetBack - now) / sr;
            const double phase = tSince < (1 << 29) ? (double) tSince / beatLen : 2.0;
            // movimento (semitoni) e forma dell'ottavo
            const double bshape = 0.5 - 0.5 * std::cos (2 * kPi * std::fmod (phase * 2.0, 1.0));
            const double st = stAt (phase, ts);
            // PUNCH
            const double fadeX = std::clamp ((ts - p.punchFadeMs * 0.001) / (p.punchLenMs * 0.001), 0.0, 1.0);
            const double dryGate = 1.0 - p.punchCut * (0.5 - 0.5 * std::cos (kPi * fadeX));
            const double dL = dryRing[0][(size_t) (now & rmask)], dR = dryRing[1][(size_t) (now & rmask)];
            // RUMBLE letto come un nastro: offset (campioni) dalla tabella del movimento, con limite di velocità (niente salti)
            const double target = p.move > 0 ? p.move * moveAt (phase) : 0.0;
            moveOff += std::clamp (target - moveOff, -0.25, 0.25);
            const double rp = (double) now - kRumLat + moveOff;
            const int64_t r0 = (int64_t) std::floor (rp); const double rf = rp - (double) r0;
            double rv = rumRing[(size_t) (r0 & rmask)] * (1 - rf) + rumRing[(size_t) ((r0 + 1) & rmask)] * rf;
            double preD = std::clamp (1.0 - tn / (p.duckPreMs * 0.001), 0.0, 1.0); preD = 0.5 - 0.5 * std::cos (kPi * preD);
            // SUB accordato (stesso movimento) al posto dei bassi del rumble
            double subS = 0, subDir = 0;
            if (p.sub > 0)
            {
                const double rlo = rv - rumHpX.run (rv);   // la parte bassa che il sub sostituisce (per il livello)
                rv = rumHpX.run2 (rv);
                subPh += 2 * kPi * p.keyHz * std::pow (2.0, st / 12.0) / sr;
                if (subPh > 2 * kPi) subPh -= 2 * kPi;
                const double subIn = std::clamp ((ts - 0.006) / 0.012, 0.0, 1.0) * 0.8;
                const double xf = std::clamp ((ts - 0.012) / 0.016, 0.0, 1.0);
                const double ampB = 1 - p.bounceAmp * (1 - bshape) * (ts > 0.04 ? 1 : 0);
                const double xx = std::clamp (phase, 0.0, 1.0);
                const double env = std::max (xf, subIn) * ampB * (1 - 0.25 * xx) * (ts < 9 ? 1.0 : 0.0);
                const double s = subLp.run (std::sin (subPh) * env);
                subDir = subLp2.run (std::sin (subPh) * env) * 2.2 * pkIn * (1.0 - preD);
                rmsRumLo = cRms * rmsRumLo + (1 - cRms) * rlo * rlo;
                rmsSub = cRms * rmsSub + (1 - cRms) * s * s;
                subG += 0.0005 * (std::sqrt (rmsRumLo / std::max (rmsSub, 1e-9)) - subG);
                subS = p.sub * s * std::clamp (subG, 0.0, 8.0);
            }
            // DUCK morbido (lookahead) + pulsazione all'ottavo
            double pre = std::clamp (1.0 - tn / (p.duckPreMs * 0.001), 0.0, 1.0); pre = 0.5 - 0.5 * std::cos (kPi * pre);
            const double post = ts < 9 ? std::exp (-ts / (p.duckRelMs * 0.001)) : 0.0;
            const double duckG = 1.0 - effDuck * std::max (pre, post);
            const double pulseG = 1.0 - p.pulse * (1 - bshape);
            // il sub si chiude anche lui prima del colpo (niente sub tagliato)
            const double rumble = p.rumble * (rv * kRumTrim + subS * kRumTrim * (1.0 - pre)) * duckG * pulseG;
            const double monoOut = rumble + p.subDirect * subDir * kSubTrim;
            const double outL0 = dL * dryGate * punchG + monoOut, outR0 = dR * dryGate * punchG + monoOut;
            // ROOM in parallelo
            double rmM = 0, rmS = 0;
            if (p.room > 0)
            {
                const double mixM = 0.5 * (outL0 + outR0);
                pkMix = std::max (std::abs (mixM), pkMix * cPk);
                double oL, oR; room.run (mixM / std::max (pkMix, 0.02) * 0.8, oL, oR);
                double rc[2] = { oL, oR };
                for (int c = 0; c < 2; ++c)
                {
                    double v = runRoomFilter (roomF[c], rc[c]);
                    if (p.roomDrive != DrvOff)
                    {
                        const int mdl = driveModel (p.roomDrive);
                        v = osRoom[c].process (v, [this, mdl, c] (double u) { return (double) fold::process (mdl, (float) (u * dbg (p.roomDriveDb) + 0.1), 0.5f, stRoom[c], (float) (sr * 4)); });
                        v = runRoomFilter (roomF2[c], v);
                    }
                    rc[c] = v;
                }
                const double m2 = 0.5 * (rc[0] + rc[1]), s2 = 0.5 * (rc[0] - rc[1]);
                rmsMix = cRms * rmsMix + (1 - cRms) * mixM * mixM;
                rmsRoom = cRms * rmsRoom + (1 - cRms) * m2 * m2;
                roomG += 0.0005 * (std::sqrt (rmsMix / std::max (rmsRoom, 1e-9)) - roomG);
                const double gR = p.room * std::clamp (roomG, 0.0, 20.0) * kRoomTrim;
                rmM = m2 * gR; rmS = s2 * gR * p.roomWidth;
            }
            double oL = dcL.run (outL0 + rmM + rmS), oR = dcR.run (outR0 + rmM - rmS);
            oL = softClip (oL * outG); oR = softClip (oR * outG);
            // Mix con l'originale (ritardato, allineato)
            oL = p.mix * oL + (1 - p.mix) * dL; oR = p.mix * oR + (1 - p.mix) * dR;
            io[0][i] = (float) oL; if (ch > 1) io[1][i] = (float) oR;
            if (tSince < (1 << 29) && beatLen > 0)
            {
                const int b = (int) ((double) tSince / beatLen * kSnapBins);
                if (b >= 0 && b < kSnapBins) { binIn[(size_t) b] = std::max (binIn[(size_t) b], (float) std::abs (0.5 * (dL + dR))); binOut[(size_t) b] = std::max (binOut[(size_t) b], (float) std::max (std::abs (oL), std::abs (oR))); }
            }
            if (tSince < (1 << 29)) ++tSince;
            ++wpos;
        }
    }

    // per i test
    int64_t hitCount = 0;
    // schermo: inviluppo dell'ultimo battito (dal colpo al successivo), ingresso e uscita
    static constexpr int kSnapBins = 300;
    std::array<std::atomic<float>, kSnapBins> snapIn {}, snapOut {};
    std::atomic<int> snapSeq { 0 };
    std::atomic<int64_t> hitsOut { 0 };
    void publishSnap() noexcept
    {
        if (snapPending) { for (int k = 0; k < kSnapBins; ++k) { snapIn[(size_t) k].store (binIn[(size_t) k], std::memory_order_relaxed); snapOut[(size_t) k].store (binOut[(size_t) k], std::memory_order_relaxed); } snapSeq.fetch_add (1, std::memory_order_release); }
        binIn.fill (0); binOut.fill (0); snapPending = true; hitsOut.fetch_add (1, std::memory_order_relaxed);
    }
    double moveTableMaxOffset() const { double m = 0; for (auto v : moveTab) m = std::max (m, std::abs (v)); return m; }
    static constexpr double kOutTrim = 0.208;   // calibrato sul prototipo (punch 84, Classico v5, Room Metal 0.5)
    static constexpr double kRumTrim = 0.55;
    static constexpr double kSubTrim = 1.0;
    static constexpr double kRoomTrim = 1.74;

private:
    static double dbg (double db) { return std::pow (10.0, db / 20.0); }
    static double softClip (double x) { return std::clamp (std::tanh (x * 1.1) / std::tanh (1.1), -0.98, 0.98); }   // come il prototipo: mai sopra -0.18 dBFS
    static int driveModel (int d) { switch (d) { case DrvDiode: return fold::Diode; case DrvFuzz: return fold::Fuzz; case DrvMetalLock: return fold::MetalLock; case DrvSine: return fold::SineFold; default: return fold::Laser; } }

    // movimento: semitoni lungo il battito (arco + ottavo), lo stesso del prototipo
    double stAt (double phase, double ts) const
    {
        if (phase >= 1.0 || ts > 9) return 0.0;
        const double bshape = 0.5 - 0.5 * std::cos (2 * kPi * std::fmod (phase * 2.0, 1.0));
        return p.arcSt * (std::pow (std::sin (kPi * phase), 1.3) - 0.45) + p.bounceSt * (bshape - 0.5) * (ts > 0.03 ? 1 : 0);
    }
    // tabella dell'offset del nastro lungo il battito: integrale di (velocità - 1) a media zero, così il battito finisce dove è partito
    void buildMoveTable()
    {
        const int N = 512; moveTab.assign ((size_t) N + 1, 0.0);
        std::vector<double> r ((size_t) N);
        double mean = 0;
        for (int k = 0; k < N; ++k) { const double ph = (k + 0.5) / N; r[(size_t) k] = std::pow (2.0, stAt (ph, ph * beatLen / sr) / 12.0) - 1.0; mean += r[(size_t) k]; }
        mean /= N; double acc = 0; const double dt = beatLen / N;
        for (int k = 0; k < N; ++k) { acc += (r[(size_t) k] - mean) * dt; moveTab[(size_t) k + 1] = acc; }
    }
    double moveAt (double phase) const
    {
        if (phase >= 1.0 || phase < 0) return 0.0;
        const double x = phase * (moveTab.size() - 1); const int k = (int) x; const double f = x - k;
        return moveTab[(size_t) k] * (1 - f) + moveTab[(size_t) std::min ((int) moveTab.size() - 1, k + 1)] * f;
    }
    // riverbero scuro del rumble (come FORGE KICK Hall/Room: rumore filtrato con decadimento)
    std::vector<double> makeIR (double size) const
    {
        std::mt19937 rng (3); std::normal_distribution<double> nd (0, 1);
        const double t60 = 0.25 + 1.1 * size; const int n = (int) (std::min (3.0, t60 * 1.15) * sr);
        std::vector<double> ir ((size_t) n);
        Bq lp1; lp1.set (0, sr, 900, 0.70710678);
        for (int i = 0; i < n; ++i) { const double t = i / sr; ir[(size_t) i] = nd (rng) * std::pow (10.0, -3 * t / t60); }
        for (auto& v : ir) v = lp1.run (v);
        const int fi = (int) (0.004 * sr); for (int i = 0; i < fi && i < n; ++i) ir[(size_t) i] *= (double) i / fi;
        double e = 0; for (auto v : ir) e += v * v; e = std::sqrt (e) + 1e-12; for (auto& v : ir) v /= e;
        return ir;
    }
    struct RoomFilt { Bq a, b; };
    void setRoomFilter (RoomFilt& f)
    {
        const double fc = p.roomFreqHz;
        switch (p.roomFilter)
        {
            case FiltHP: f.a.set (1, sr, fc, 0.5411961); f.b.set (1, sr, fc, 1.3065630); break;
            case FiltLP: f.a.set (0, sr, fc, 0.5411961); f.b.set (0, sr, fc, 1.3065630); break;
            case FiltBP: f.a.set (2, sr, fc, std::max (0.3, (double) p.roomQ)); f.b.set (3, sr, fc, 1, 0); break;
            case FiltPeak: f.a.set (1, sr, 150, 0.7071); f.b.set (3, sr, fc, p.roomQ, p.roomPeakDb); break;
            default: f.a.set (3, sr, 1000, 1, 0); f.b.set (3, sr, 1000, 1, 0);
        }
    }
    static double runRoomFilter (RoomFilt& f, double x) { return f.b.run (f.a.run (x)); }

    struct HpX : Bw4   // crossover del sub: run2 = passa alto (il rumble che resta), run = stato separato per misurare il basso
    {
        Bw4 hp2;
        void set (bool, double sr, double fc) { Bw4::set (true, sr, fc); hp2.set (true, sr, fc); }
        inline double run2 (double x) noexcept { return hp2.run (x); }
        void reset() { Bw4::reset(); hp2.reset(); }
    };

    Params p;
    double sr = 48000; int nch = 2, look = 960, ringN = 4096, rmask = 4095; int64_t wpos = 0;
    std::array<std::vector<double>, 2> dryRing; std::vector<double> rumRing;
    dsp::HitDetector det; std::vector<int64_t> pendingHit; int64_t tSince = 1 << 30;
    static constexpr int kDetBack = 90;             // ~2 ms: il rilevatore scatta poco dopo l'inizio vero del colpo
    static constexpr double kRumLat = 46.5 * 2 + Convolver::B;   // latenza interna della catena del rumble (2 oversampler + convoluzione)
    static constexpr int kIrSteps = 21;
    std::vector<Convolver::Spectrum> irBank; Convolver conv[2]; int irCur = -1, irAct = 0, irFade = 0, irFadeLen = 1, irPending = -1;
    bounce::Oversampler4x osIn, osFuzz; std::array<bounce::Oversampler4x, 2> osRoom;
    fold::State stIn, stFuzz; std::array<fold::State, 2> stRoom;
    struct Hp1 { double a = 0, x1 = 0, y1 = 0; void set (double sr, double fc) { a = std::exp (-2 * kPi * fc / sr); } void reset() { x1 = y1 = 0; }
                 inline double run (double x) noexcept { const double y = a * (y1 + x - x1); x1 = x; y1 = y; return y; } };
    Hp1 dcIn, dcFz;
    Bw4 rumLp, subLp, subLp2, dcL, dcR; Bq rumHp; HpX rumHpX;
    std::array<RoomFilt, 2> roomF, roomF2;
    Room room;
    double pkIn = 0.05, pkWet = 0.05, pkMix = 0.05, cPk = 0.9999, cRms = 0.999, rmsMix = 1e-6, rmsRoom = 1e-6, rmsRumLo = 1e-6, rmsSub = 1e-6;
    double subG = 1.0, roomG = 1.0, subPh = 0, moveOff = 0, beatLen = 16000;
    double effDuck = 0.6, effSize = 0.5, effLp = 320, lastRoomKey = -1;
    std::vector<double> moveTab;
    std::array<float, kSnapBins> binIn {}, binOut {}; bool snapPending = false;
};

} // namespace bochka
