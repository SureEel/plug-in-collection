// Kashyyyk Fuzz - deterministic engine render (no level worker, fixed trim) for null tests between versions.
// Build against any version's src with -I; writes raw floats. Every family x stages, Sag 0 / 0.7 / 1, Feedback,
// carbon comp, each transistor and diode.
#include "KashyyykFuzz.cpp"
#include <cstdio>

static const double SR = 44100.0;
static float riff(long t)
{
    static const double notes[8] = {82.41, 110.0, 146.83, 110.0, 196.0, 146.83, 246.94, 164.81};
    const double tt = t / SR, len = 0.375; const int k = (int)(tt / len); const double age = tt - k * len, f = notes[k % 8];
    double s = 0.0; for (int h = 1; h <= 8; ++h) s += std::sin(2 * 3.14159265358979 * f * h * age) * (0.5 / (h * h)) * std::exp(-age * (2.0 + h * 0.6));
    return (float)(0.17 * s * std::min(1.0, age * 400.0));
}
int main(int argc, char** argv)
{
    if (argc < 2) return 1;
    FILE* fo = std::fopen(argv[1], "wb"); if (!fo) return 1;
    const int N = (int)(1.5 * SR);
    int cases = 0;
    for (int topo = 0; topo < 6; ++topo)
        for (int st = 1; st <= 3; ++st)
            for (int v = 0; v < 6; ++v)
            {
                kf::Core c; c.prepare(SR, &tables());
                kf::Settings s; s.topo = topo; s.stages = st; s.tr = (topo + st + v) % kf::kNumTransistors; s.di = (topo + v) % kf::kNumDiodes;
                if (v == 1) s.sag = 0.7f;
                if (v == 2) s.sag = 1.0f;
                if (v == 3) s.feedback = 0.95f;
                if (v == 4) { s.resistors = 1; s.sag = 0.4f; }
                if (v == 5) { s.tr2 = (s.tr + 2) % kf::kNumTransistors; s.fuzz = 1.0f; s.tone = kf::kToneTilt; }
                c.update(s); c.trim = c.trimTarget = 1.0f;
                std::vector<float> out((size_t)N);
                for (int b = 0; b < N; b += 128) { c.update(s); for (int i = b; i < std::min(N, b + 128); ++i) out[(size_t)i] = c.process(riff(i)); }
                std::fwrite(out.data(), sizeof(float), out.size(), fo); ++cases;
            }
    std::fclose(fo);
    std::printf("%d cases written\n", cases);
    return 0;
}
