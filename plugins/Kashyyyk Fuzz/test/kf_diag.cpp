// Kashyyyk Fuzz - hiss diagnosis (silence / noise floor over time, after settings changes)
#include "../src/KashyyykFuzz.cpp"
#include <cstdio>
#include <thread>
#include <vector>

static const double SR = 44100.0;
static float riff(long t)
{
    static const double notes[8] = {82.41, 110.0, 146.83, 110.0, 196.0, 146.83, 246.94, 164.81};
    const double tt = t / SR, len = 0.375;
    const int k = (int)(tt / len); const double age = tt - k * len, f = notes[k % 8];
    double s = 0.0;
    for (int h = 1; h <= 8; ++h) s += std::sin(2 * 3.14159265358979 * f * h * age) * (0.5 / (h * h)) * std::exp(-age * (2.0 + h * 0.6));
    return (float)(0.17 * s * std::min(1.0, age * 400.0));
}
static uint32_t nz = 12345;
static float noise(float amp) { nz ^= nz << 13; nz ^= nz >> 17; nz ^= nz << 5; return amp * ((float)(int32_t)nz / 2147483648.0f); }

struct Rig
{
    KashyyykFuzz p; long t = 0;
    Rig() { p.prepare(SR, 512); }
    template <class Fn> double run(double sec, Fn sig)
    {
        const long total = (long)(sec * SR); double acc = 0.0; long n = 0;
        for (long done = 0; done < total; done += 128)
        {
            const int m = (int)std::min<long>(128, total - done);
            std::vector<float> l((size_t)m), r((size_t)m);
            for (int i = 0; i < m; ++i) { l[(size_t)i] = r[(size_t)i] = sig(t + i); }
            float* outs[2] = {l.data(), r.data()}; const float* ins[2] = {l.data(), r.data()};
            mpc::ProcessContext ctx; ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2; ctx.numFrames = m; ctx.sampleRate = SR;
            p.process(ctx);
            for (float v : l) { acc += (double)v * v; ++n; }
            t += m;
        }
        return 20.0 * std::log10(std::max(1e-12, std::sqrt(acc / std::max(1L, n))));
    }
    void settle() { for (int k = 0; k < 100; ++k) { run(0.01, [](long) { return 0.0f; }); std::this_thread::sleep_for(std::chrono::milliseconds(10)); } }
};

int main(int argc, char** argv)
{
    const float floorAmp = argc > 1 ? (float)std::atof(argv[1]) : 3e-5f;    // about -90 dBFS rms: an interface's input hiss
    const float dc = argc > 2 ? (float)std::atof(argv[2]) : 0.0f;
    if (argc > 3 && argv[3][0] == 'p')
    {   // how much each PARTS choice changes the sound: band levels (Goertzel on log-spaced bands) vs the preset as is
        auto bands = [](const std::vector<float>& v, std::vector<double>& out) {
            out.clear();
            for (double f = 100.0; f < 9000.0; f *= 1.26)
            {   // power near f: sum of a few Goertzel bins across the band
                double e = 0.0;
                for (double g = f / 1.12; g < f * 1.12; g *= 1.03)
                {
                    const double w = 2 * 3.14159265358979 * g / SR, c = 2 * std::cos(w); double s1 = 0, s2 = 0;
                    for (size_t i = v.size() / 4; i < v.size(); ++i) { const double s = v[i] + c * s1 - s2; s2 = s1; s1 = s; }
                    e += s1 * s1 + s2 * s2 - c * s1 * s2;
                }
                out.push_back(10.0 * std::log10(std::max(1e-30, e)));
            } };
        auto render = [&](int pr, int param, int val, std::vector<double>& b) {
            Rig r; r.p.setProgram(pr); if (param >= 0) r.p.set(param, (float)val); r.settle();
            std::vector<float> o; o.reserve((size_t)(2.5 * SR));
            const long total = (long)(2.5 * SR);
            for (long done = 0; done < total; done += 128)
            {
                std::vector<float> l(128), rr(128);
                for (int i = 0; i < 128; ++i) l[(size_t)i] = rr[(size_t)i] = riff(r.t + i);
                float* outs[2] = {l.data(), rr.data()}; const float* ins[2] = {l.data(), rr.data()};
                mpc::ProcessContext ctx; ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2; ctx.numFrames = 128; ctx.sampleRate = SR;
                r.p.process(ctx); r.t += 128; o.insert(o.end(), l.begin(), l.end());
            }
            bands(o, b); };
        struct S { int param; int count; const char* name; };
        const S slots[] = {{kTransistors, 5, "Transistors"}, {kDiodes, 5, "Diodes"}, {kDiodeArr, 4, "Diode Arr"}, {kInputCap, 4, "Input Cap"}, {kToneStack, 5, "Tone Stack"}, {kQ2, 6, "Q2"}, {kCoupling, 6, "Coupling"}, {kResistors, 2, "Resistors"}};
        const bool capOnly = argc > 5 && std::string(argv[5]) == "cap";
        static int buf = 0;
        if (capOnly)
        {   // Input Cap on every family, buffer off and on: band change of each cap against 100uF
            for (buf = 0; buf < 2; ++buf)
                for (int pr : {0, 4, 9, 12, 14, 23})
                {
                    auto r2 = [&](int cap, std::vector<double>& b) { Rig r; r.p.setProgram(pr); r.p.set(kInputCap, (float)cap); r.p.set(kBuffer, (float)buf); r.settle();
                        std::vector<float> o; const long total = (long)(2.5 * SR);
                        for (long done = 0; done < total; done += 128) { std::vector<float> l(128), rr(128); for (int i = 0; i < 128; ++i) l[(size_t)i] = rr[(size_t)i] = riff(r.t + i);
                            float* outs[2] = {l.data(), rr.data()}; const float* ins[2] = {l.data(), rr.data()}; mpc::ProcessContext ctx; ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2; ctx.numFrames = 128; ctx.sampleRate = SR;
                            r.p.process(ctx); r.t += 128; o.insert(o.end(), l.begin(), l.end()); }
                        bands(o, b); };
                    std::vector<double> base; r2(3, base);
                    Rig info; info.p.setProgram(pr);
                    std::printf("buffer %d  %-18s", buf, info.p.programName(pr));
                    for (int c = 0; c < 3; ++c) { std::vector<double> b; r2(c, b); double sum = 0, mx = 0; for (size_t i = 0; i < b.size(); ++i) { sum += std::fabs(b[i] - base[i]); mx = std::max(mx, std::fabs(b[i] - base[i])); } std::printf("  %s:%4.1f/%4.1f", kf::kInputCapNames[c], sum / b.size(), mx); }
                    std::printf("\n");
                }
            return 0;
        }
        for (int pr : {0, 1, 12})
        {
            std::vector<double> base; render(pr, -1, 0, base);
            Rig info; info.p.setProgram(pr);
            std::printf("%s (family %d, stages %d)\n", info.p.programName(pr), info.p.getInt(kTopology), info.p.getInt(kStages) + 1);
            for (const S& s : slots)
            {
                std::printf("  %-12s", s.name);
                for (int v = 0; v < s.count; ++v)
                {
                    std::vector<double> b; render(pr, s.param, v, b);
                    double mx = 0.0, sum = 0.0; for (size_t i = 0; i < b.size(); ++i) { mx = std::max(mx, std::fabs(b[i] - base[i])); sum += std::fabs(b[i] - base[i]); }
                    std::printf("  %d:%4.1f/%4.1f", v, sum / b.size(), mx);
                }
                std::printf("   (mean / max band change, dB)\n");
            }
        }
        return 0;
    }
    if (argc > 3 && argv[3][0] == 's')
    {   // Sag across the knob: level, how much of the playing is gated (10 ms windows 30 dB under the Sag-0 window),
        // and the battery read-out
        for (int pr : {0, 2, 4, 12, 14, 23})
        {
            std::vector<float> ref;
            for (int sg : {0, 25, 50, 65, 80, 90, 100})
            {
                Rig r; r.p.setProgram(pr); r.p.set(kSag, (float)sg); r.settle();
                std::vector<float> o; const long total = (long)(3.0 * SR);
                for (long done = 0; done < total; done += 128)
                {
                    std::vector<float> l(128), rr(128); for (int i = 0; i < 128; ++i) l[(size_t)i] = rr[(size_t)i] = riff(r.t + i);
                    float* outs[2] = {l.data(), rr.data()}; const float* ins[2] = {l.data(), rr.data()};
                    mpc::ProcessContext ctx; ctx.inputs = ins; ctx.outputs = outs; ctx.numInputs = 2; ctx.numOutputs = 2; ctx.numFrames = 128; ctx.sampleRate = SR;
                    r.p.process(ctx); r.t += 128; o.insert(o.end(), l.begin(), l.end());
                }
                if (sg == 0) { ref = o; std::printf("%-20s", r.p.programName(pr)); }
                const size_t w = 441; int gated = 0, n = 0; double acc = 0;
                for (size_t i = (size_t)SR / 2; i + w <= o.size(); i += w)
                {
                    double a = 0, b = 0; for (size_t k = i; k < i + w; ++k) { a += (double)o[k] * o[k]; b += (double)ref[k] * ref[k]; }
                    if (10 * std::log10(a + 1e-30) < 10 * std::log10(b + 1e-30) - 30) ++gated;
                    ++n; acc += a;
                }
                std::string c; r.p.formatValue(kCircuit, 0, c);
                std::printf("  %3d%%: %5.1f dB %3d%% gated (%s)", sg, 10 * std::log10(acc / (n * (double)w) + 1e-30), 100 * gated / std::max(1, n), c.c_str() + c.find("Batt"));
            }
            std::printf("\n");
        }
        return 0;
    }
    if (argc > 3 && argv[3][0] == 'z')
    {   // exact digital silence after playing; then a settings change in the silence
        for (int pr = 0; pr < 29; ++pr)
        {
            Rig r; r.p.setProgram(pr); r.settle();
            r.run(3.0, riff);
            std::printf("%-20s", r.p.programName(pr));
            for (int s = 0; s < 30; ++s) std::printf(" %4.0f", r.run(1.0, [](long) { return 0.0f; }));
            r.p.set(kTransistors, (float)((r.p.getInt(kTransistors) + 1) % 5));
            std::printf(" |Q");
            for (int s = 0; s < 5; ++s) std::printf(" %4.0f", r.run(1.0, [](long) { return 0.0f; }));
            r.p.set(kTopology, (float)((r.p.getInt(kTopology) + 1) % 6));
            std::printf(" |T");
            for (int s = 0; s < 5; ++s) std::printf(" %4.0f", r.run(1.0, [](long) { return 0.0f; }));
            std::printf("\n");
        }
        return 0;
    }
    if (argc > 3)
    {   // the time course after playing: 1 s steps for 40 s
        for (int pr : {0, 1, 2, 5, 9, 12, 14, 23})
        {
            Rig r; r.p.setProgram(pr); r.settle();
            r.run(3.0, [&](long t) { return riff(t) + noise(floorAmp) + dc; });
            std::printf("%-20s", r.p.programName(pr));
            for (int s = 0; s < 40; ++s) std::printf(" %5.0f", r.run(1.0, [&](long) { return noise(floorAmp) + dc; }));
            std::printf("\n");
        }
        return 0;
    }
    const int progs[] = {0, 1, 2, 5, 9, 12, 14, 19, 23};
    for (int pr : progs)
    {
        Rig r; r.p.setProgram(pr); r.settle();
        std::printf("%-20s  riff %6.1f |", r.p.programName(pr), r.run(2.0, riff));
        for (int s = 0; s < 12; ++s) std::printf(" %6.1f", r.run(5.0, [&](long) { return noise(floorAmp); }));
        std::printf("  | zeros:");
        for (int s = 0; s < 4; ++s) std::printf(" %6.1f", r.run(5.0, [](long) { return 0.0f; }));
        // a part change in silence
        r.p.set(kTransistors, (float)((r.p.getInt(kTransistors) + 1) % 5));
        std::printf("  | after Q change:");
        for (int s = 0; s < 4; ++s) std::printf(" %6.1f", r.run(1.0, [&](long) { return noise(floorAmp); }));
        std::printf("\n");
    }
    return 0;
}
