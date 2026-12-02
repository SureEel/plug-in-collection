// Kashyyyk Fuzz - engine CPU per circuit family x stages (Sag off / on), best of 3 runs of 3 s.
// Build against any version's src with -I; prints % of real time at 44.1 kHz for the engine alone.
#include "KashyyykFuzz.cpp"
#include <chrono>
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
    const int N = (int)(3.0 * SR);
    std::vector<float> in((size_t)N); for (int i = 0; i < N; ++i) in[(size_t)i] = riff(i);
    static const char* names[6] = {"Face", "Bender", "Muff", "OpAmp", "Octave", "Dual"};
    double total = 0.0; float sink = 0.0f;
    for (int sag = 0; sag < 2; ++sag)
        for (int topo = 0; topo < 6; ++topo)
        {
            std::printf("%-7s sag %d:", names[topo], sag);
            for (int st = 1; st <= 3; ++st)
            {
                double best = 1e9;
                for (int run = 0; run < 3; ++run)
                {
                    kf::Core c; c.prepare(SR, &tables());
                    kf::Settings s; s.topo = topo; s.stages = st; s.sag = sag ? 0.7f : 0.0f; s.tr = 0; s.di = 1;
                    c.update(s); c.trim = c.trimTarget = 1.0f;
                    const auto t0 = std::chrono::steady_clock::now();
                    for (int b = 0; b < N; b += 128) { c.update(s); for (int i = b; i < std::min(N, b + 128); ++i) sink += c.process(in[(size_t)i]); }
                    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
                    best = std::min(best, us / 3e6 * 100.0);
                }
                std::printf("  %d st %.3f %%", st, best); total += best;
            }
            std::printf("\n");
        }
    std::printf("sum %.3f %%  (sink %g)\n", total, (double)sink);
    (void)argc; (void)argv;
    return 0;
}
