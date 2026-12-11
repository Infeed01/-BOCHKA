// render: in.f32 (mono, 44.1 kHz) -> out.f32 (stereo interleaved) con i parametri di default (Classico v5 + Room Metal 0.5)
// uso: render in.f32 out.f32 [chiave=valore ...]
#include "../Source/BochkaEngine.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
int main (int argc, char** argv)
{
    FILE* f = std::fopen (argv[1], "rb"); std::vector<float> x; float v; while (std::fread (&v, 4, 1, f) == 1) x.push_back (v); std::fclose (f);
    bochka::Params p;
    for (int a = 3; a < argc; ++a)
    {
        std::string s = argv[a]; auto e = s.find ('='); std::string k = s.substr (0, e); double val = std::atof (s.c_str() + e + 1);
        if (k == "room") p.room = (float) val; else if (k == "punchDb") p.punchDb = (float) val; else if (k == "shift") p.shift = (float) val; else if (k == "rumble") p.rumble = (float) val; else if (k == "punchCut") p.punchCut = (float) val; else if (k == "roomType") p.roomType = (int) val; else if (k == "body") p.body = (float) val;
        else if (k == "mix") p.mix = (float) val; else if (k == "move") p.move = (float) val; else if (k == "sub") p.sub = (float) val;
        else if (k == "roomWidth") p.roomWidth = (float) val; else if (k == "roomDrive") p.roomDrive = (int) val; else if (k == "roomFilter") p.roomFilter = (int) val;
        else if (k == "roomFreq") p.roomFreqHz = (float) val; else if (k == "roomTune") p.roomTuneSt = (float) val; else if (k == "keyLock") p.roomKeyLock = val > 0.5;
        else if (k == "bpm") p.bpm = (float) val; else if (k == "key") p.keyHz = (float) val; else if (k == "outDb") p.outDb = (float) val;
    }
    bochka::Engine e; e.prepare (44100.0, 2); e.setParams (p);
    std::vector<float> L (x), R (x);
    const int B = 512;
    for (size_t i = 0; i < x.size(); i += B) { int n = (int) std::min<size_t> (B, x.size() - i); float* io[2] = { L.data() + i, R.data() + i }; e.process (io, 2, n); }
    f = std::fopen (argv[2], "wb"); for (size_t i = 0; i < x.size(); ++i) { std::fwrite (&L[i], 4, 1, f); std::fwrite (&R[i], 4, 1, f); } std::fclose (f);
    std::printf ("latenza %d campioni, colpi %lld\n", e.latencySamples(), (long long) e.hitCount);
}
