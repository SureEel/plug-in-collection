// Kashyyyk Fuzz - CPU of the default sound, best of 5 runs of 10 s (build against any version's src with -I)
#include "KashyyykFuzz.cpp"
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

static const double SR = 44100.0;
static float riff(long t)
{
    static const double notes[8] = {82.41, 110.0, 146.83, 110.0, 196.0, 146.83, 246.94, 164.81};
    const double tt = t / SR, len = 0.375; const int k = (int)(tt / len); const double age = tt - k * len, f = notes[k % 8];
    double s = 0.0; for (int h = 1; h <= 8; ++h) s += std::sin(2 * 3.14159265358979 * f * h * age) * (0.5 / (h * h)) * std::exp(-age * (2.0 + h * 0.6));
    return (float)(0.17 * s * std::min(1.0, age * 400.0));
}
int main()
{
    double best = 1e9;
    for (int run = 0; run < 5; ++run)
    {
        KashyyykFuzz p; p.prepare(SR, 128); p.set(kDiodeArr, 0.0f);
        std::vector<float> l(128), r(128); long t = 0;
        float* o[2] = {l.data(), r.data()}; const float* in[2] = {l.data(), r.data()};
        for (int k = 0; k < 150; ++k) { mpc::ProcessContext c; c.inputs = in; c.outputs = o; c.numInputs = 2; c.numOutputs = 2; c.numFrames = 128; c.sampleRate = SR; p.process(c); if (k % 10 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(60)); }
        double us = 0.0;
        for (int b = 0; b < (int)(10.0 * SR / 128); ++b)
        {
            for (int i = 0; i < 128; ++i) l[(size_t)i] = r[(size_t)i] = riff(t + i); t += 128;
            mpc::ProcessContext c; c.inputs = in; c.outputs = o; c.numInputs = 2; c.numOutputs = 2; c.numFrames = 128; c.sampleRate = SR;
            const auto t0 = std::chrono::steady_clock::now(); p.process(c);
            us += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        }
        best = std::min(best, us / 10e6 * 100.0);
    }
    std::printf("default sound: %.3f %% of real time (best of 5)\n", best);
    return 0;
}
