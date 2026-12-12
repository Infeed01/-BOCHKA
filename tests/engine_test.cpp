// Test offline del motore BOCHKA: controlli automatici e WAV di prova.
// g++ -std=c++17 -O2 -o /tmp/bt tests/engine_test.cpp && /tmp/bt /tmp/bochka
#include "../Source/BochkaEngine.h"
#include <cstdio>
#include <string>
#include <random>

static int fails = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "OK  " : "FAIL", what.c_str()); if (! ok) ++fails; }
static void writeWav (const std::string& path, const std::vector<float>& L, const std::vector<float>& R, double sr)
{
    FILE* f = std::fopen (path.c_str(), "wb"); if (! f) return;
    const uint32_t n = (uint32_t) L.size(), data = n * 2 * 4;
    auto u32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); }; auto u16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + data); std::fwrite ("WAVEfmt ", 1, 8, f);
    u32 (16); u16 (3); u16 (2); u32 ((uint32_t) sr); u32 ((uint32_t) sr * 8); u16 (8); u16 (32);
    std::fwrite ("data", 1, 4, f); u32 (data);
    for (uint32_t i = 0; i < n; ++i) { std::fwrite (&L[i], 4, 1, f); std::fwrite (&R[i], 4, 1, f); }
    std::fclose (f);
}
// punch pulito sintetico, come i CleanPunch: corpo a ~147 Hz che dura ~200 ms e si interrompe di netto
static std::vector<float> punchLoop (double sr, double bpm, int beats)
{
    const int B = (int) std::llround (sr * 60.0 / bpm); std::vector<float> x ((size_t) (B * beats), 0.0f);
    std::mt19937 rng (5); std::normal_distribution<double> nd (0, 1);
    for (int b = 0; b < beats; ++b)
    {
        double ph = 0;
        for (int i = 0; i < (int) (0.21 * sr) && i < B; ++i)
        {
            const double t = i / sr, f = 147 + 900 * std::exp (-t / 0.004);
            ph += 2 * bochka::kPi * f / sr;
            double y = std::sin (ph) * (1 - std::exp (-t / 0.0005)) * (0.75 + 0.25 * std::exp (-t / 0.03)) + 0.4 * nd (rng) * std::exp (-t / 0.003);
            x[(size_t) (b * B + i)] = (float) (0.7 * std::tanh (1.5 * y));
        }
    }
    return x;
}
struct Out { std::vector<float> L, R; int64_t hits; int lat; };
static Out run (const std::vector<float>& x, double sr, const bochka::Params& p, int block)
{
    bochka::Engine e; e.prepare (sr, 2); e.setParams (p);
    Out o { x, x, 0, e.latencySamples() };
    for (size_t i = 0; i < x.size(); i += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, x.size() - i);
        float* io[2] = { o.L.data() + i, o.R.data() + i }; e.process (io, 2, n);
    }
    o.hits = e.hitCount; return o;
}
static double rmsDb (const std::vector<float>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return 10 * std::log10 (s / (double) (b - a) + 1e-30); }

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "/tmp/bochka";
    const double bpm = 156.9; const int beats = 24;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        const auto x = punchLoop (sr, bpm, beats); const int B = (int) std::llround (sr * 60.0 / bpm);
        bochka::Params p; p.bpm = (float) bpm;
        auto o = run (x, sr, p, 512);
        const std::string s = std::to_string ((int) sr);
        bool finite = true; double pk = 0;
        for (size_t i = 0; i < o.L.size(); ++i) { if (! std::isfinite (o.L[i]) || ! std::isfinite (o.R[i])) finite = false; pk = std::max (pk, (double) std::max (std::abs (o.L[i]), std::abs (o.R[i]))); }
        check (finite, s + ": nessun valore non valido");
        check (pk <= 0.981, s + ": picco mai sopra 0.98 (" + std::to_string (pk) + ")");
        check (o.lat == (int) std::ceil (0.020 * sr), s + ": latenza dichiarata = 20 ms (" + std::to_string (o.lat) + " campioni)");
        check (o.hits == beats, s + ": un colpo per battito (" + std::to_string (o.hits) + "/" + std::to_string (beats) + ")");
        // livello: il bochka resta in un intervallo ragionevole e stabile da una battuta all'altra
        const double r1 = rmsDb (o.L, (size_t) (6 * B), (size_t) (14 * B)), r2 = rmsDb (o.L, (size_t) (14 * B), (size_t) (22 * B));
        check (r1 > -16 && r1 < -5, s + ": volume medio tra -16 e -5 dB (" + std::to_string (r1) + ")");
        check (std::abs (r1 - r2) < 1.0, s + ": volume stabile tra le battute (" + std::to_string (r1 - r2) + " dB)");
        // niente click: il salto più grande da un campione all'altro resta nell'ordine di quello del punch in ingresso
        double jIn = 0, jOut = 0;
        for (size_t i = (size_t) (6 * B); i + 1 < (size_t) (22 * B); ++i) { jIn = std::max (jIn, (double) std::abs (x[i + 1] - x[i])); jOut = std::max (jOut, (double) std::abs (o.L[i + 1] - o.L[i])); }
        check (jOut < 2.5 * jIn * (sr / 44100.0 < 1.5 ? 1.0 : 1.0) + 0.02, s + ": nessun salto brusco (" + std::to_string (jOut) + " contro " + std::to_string (jIn) + " del punch)");
        // stesso risultato con blocchi di dimensione diversa
        auto o2 = run (x, sr, p, 1), o3 = run (x, sr, p, 97);
        double d2 = 0, d3 = 0; for (size_t i = 0; i < o.L.size(); ++i) { d2 = std::max (d2, (double) std::abs (o.L[i] - o2.L[i])); d3 = std::max (d3, (double) std::abs (o.L[i] - o3.L[i])); }
        check (d2 < 1e-5 && d3 < 1e-5, s + ": blocchi da 1, 97 e 512 campioni danno lo stesso suono");
        // Mix 0 = il kick originale, ritardato della latenza, identico
        bochka::Params p0 = p; p0.mix = 0; auto oz = run (x, sr, p0, 512);
        double dz = 0; for (size_t i = (size_t) o.lat; i < x.size(); ++i) dz = std::max (dz, (double) std::abs (oz.L[i] - x[i - (size_t) o.lat]));
        check (dz < 1e-7, s + ": Mix 0 = originale identico (ritardato)");
        if (sr == 44100.0)
        {
            writeWav (dir + "/bochka_default.wav", o.L, o.R, sr);
            for (int t = 0; t < bochka::kRoomTypes; ++t) { bochka::Params q = p; q.roomType = t; auto oq = run (x, sr, q, 512); writeWav (dir + "/room_" + std::to_string (t) + ".wav", oq.L, oq.R, sr);
                bool ok = true; for (auto v : oq.L) if (! std::isfinite (v) || std::abs (v) > 0.981f) ok = false; check (ok, "Room tipo " + std::to_string (t) + ": valori validi"); }
            bochka::Params q = p; q.body = 1; auto ob = run (x, sr, q, 512); writeWav (dir + "/pieno.wav", ob.L, ob.R, sr);
            {   // Body e Rumble Size girati mentre suona: nessun salto (i riverberi sono pronti e si incrociano)
                bochka::Engine e; e.prepare (sr, 2); bochka::Params m = p; e.setParams (m);
                std::vector<float> L2 (x), R2 (x);
                for (size_t i = 0; i < x.size(); i += 256)
                {
                    m.body = (float) (0.5 + 0.5 * std::sin ((double) i / sr * 3.0)); m.rumbleSize = (float) (0.5 + 0.45 * std::sin ((double) i / sr * 1.7)); e.setParams (m);
                    const int n = (int) std::min<size_t> (256, x.size() - i); float* io[2] = { L2.data() + i, R2.data() + i }; e.process (io, 2, n);
                }
                double jm = 0, jx = 0; for (size_t i = (size_t) (6 * B); i + 1 < (size_t) (22 * B); ++i) { jm = std::max (jm, (double) std::abs (L2[i + 1] - L2[i])); jx = std::max (jx, (double) std::abs (x[i + 1] - x[i])); }
                check (jm < 2.5 * jx + 0.02, "Body e Size girati mentre suona: nessun salto (" + std::to_string (jm) + ")");
                writeWav (dir + "/body_sweep.wav", L2, R2, sr);
            }
            q = p; q.shift = 0; auto os = run (x, sr, q, 512); writeWav (dir + "/shift_0.wav", os.L, os.R, sr);
            check (std::abs (rmsDb (os.L, (size_t) (6 * B), (size_t) (22 * B)) - r1) < 4, "Shift 0: volume vicino al default");
        }
    }
    std::printf (fails ? "\n%d controlli FALLITI\n" : "\nTutti i controlli superati\n", fails);
    return fails ? 1 : 0;
}
