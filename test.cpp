#include "../Source/Dsp.h"
#include "../Source/Commands.h"
#include "../Source/Paint.h"
#include <cassert>
#include <cstdio>
using namespace vb;

static float zeroCrossHz(const std::vector<float>& x, double sr) {
    int n = 0; for (size_t i = 1; i < x.size(); ++i) if (x[i - 1] < 0 && x[i] >= 0) ++n;
    return float(n * sr / x.size());
}

int main() {
    const double sr = 48000;
    for (float f : {90.f, 220.f, 440.f, 700.f}) {
        PitchDetector d; d.prepare(sr);
        for (int i = 0; i < 48000; ++i) d.push(0.5f * (float) std::sin(2 * kPi * f * i / sr));
        std::printf("detect %.0f -> %.2f\n", f, d.hz);
    }
    for (float r : {0.5f, 2.0f, 1.0595f}) {
        Shifter s; s.prepare(sr); s.setPeriod(220); std::vector<float> o;
        for (int i = 0; i < 96000; ++i) { float y = s.process((float) std::sin(2 * kPi * 220 * i / sr), r); if (i >= 48000) o.push_back(y); }
        std::printf("shift x%.4f -> %.1f (want %.1f)\n", r, zeroCrossHz(o, sr), 220 * r);
    }
    { // flat A (430 Hz) in C major should be pulled to 440
        Engine e; Params p; p.tune = 1; p.speed = 1; p.reverb = 0; p.comp = 0; p.deess = 0; e.prepare(sr); e.set(p);
        std::vector<float> o; float l, r;
        for (int i = 0; i < 144000; ++i) { e.process(0.3f * (float) std::sin(2 * kPi * 430 * i / sr), l, r); if (i >= 48000) o.push_back(l); }
        std::printf("tune 430 -> %.1f\n", zeroCrossHz(o, sr));
    }
    for (double rate : {44100.0, 96000.0}) { // every effect maxed stays finite and under the ceiling
        Engine e; Params p; p.tune = p.octDown = p.octUp = p.dbl = p.drive = p.gate = p.deess = p.comp = p.delay = p.reverb = 1;
        p.loud = p.warmth = p.presence = p.air = 12; p.crush = p.grain = p.wobble = p.hiss = p.crackle = p.chorus = p.phaser = p.tremolo = p.clip = p.echoRepeat = p.roomSize = 1; p.echoTime = 1; p.highCut = 500; p.third = p.fifth = p.spread = 1; p.adLow = p.adHigh = p.adPhone = p.adGrit = p.adEcho = p.adRoom = p.adPan = 1; p.adlib = rate > 50000; p.deep = 1; p.drop = 12; e.prepare(rate);
        float l, r, peak = 0;
        for (int t = 0; t < 10; ++t) { p.distType = t; e.set(p);
            for (int i = 0; i < 40000; ++i) { e.process((float) std::sin(2 * kPi * 180 * i / rate) + ((i * 7919) % 101 - 50) / 200.0f, l, r);
                assert(std::isfinite(l) && std::isfinite(r)); peak = std::max({peak, std::fabs(l), std::fabs(r)}); } }
        std::printf("stress %.0f peak %.3f\n", rate, peak);
    }
    std::printf("C major: third above E = %d (want 67), fifth above B = %d (want 77)\n", harmonyNote(64, 0, 0, 2), harmonyNote(71, 0, 0, 4));
    { // pulses through a 1000 Hz resonance: note and resonance measured separately
        for (auto setting : {std::pair<float, float>{1.0f, 0.75f}, {0.8409f, 1.0f}}) {
            Grains g; g.prepare(sr); Biquad res; res.peak(sr, 1000, 30, 8); std::vector<float> o;
            for (int i = 0; i < 96000; ++i) { float y = g.process(res.process(i % 400 == 0 ? 0.5f : 0.0f), 120, setting.first, setting.second); if (i >= 48000) o.push_back(y); }
            auto mag = [&](double f) { double re = 0, im = 0; for (size_t i = 0; i < 24000; ++i) { re += o[i] * std::cos(2 * kPi * f * i / sr); im += o[i] * std::sin(2 * kPi * f * i / sr); } return std::hypot(re, im); };
            double best = 0, bestF = 0, f0 = 0, f0m = 0;
            for (double f = 300; f < 2000; f += 5) if (mag(f) > best) { best = mag(f); bestF = f; }
            int lagBest = 0; double corr = 0;
            for (int lag = 250; lag < 700; ++lag) { double c = 0; for (int i = 0; i < 20000; ++i) c += o[i] * o[i + lag]; if (c > corr) { corr = c; lagBest = lag; } }
            std::printf("grains pitch x%.3f size %.2f -> note %.1f Hz, resonance %.0f Hz\n", setting.first, setting.second, sr / lagBest, bestF);
        }
    }
    {
        static PaintMap m, n; m.set(16, 4, true); m.set(16, 2, true); m.set(17, 17, true); m.set(40, 12, true); m.amount[4] = 0.9f;
        n.load(m.save()); assert(n.save() == m.save() && n.usesDeep());
        assert(n.at(3.99) == 0 && n.at(4.0) != 0 && n.at(4.25) == (1u << 17) && n.at(4.5) == 0);
        Params p; applyPaint(p, n, n.at(4.0), 0); assert(p.distType == 2 && p.drive == 0.7f);
        Params c, target; target.drive = 1; for (int i = 0; i < 100; ++i) glideParams(c, target, 0.17f); assert(c.drive == 1);
        std::printf("paint ok\n");
    }
    Values def = {{"key",0},{"scale",0},{"tune",.5f},{"speed",.7f},{"octDown",0},{"octUp",0},{"dbl",0},{"distType",0},{"drive",0},{"lowCut",90},
                  {"warmth",0},{"presence",0},{"air",0},{"gate",0},{"deess",.3f},{"comp",.4f},{"delay",0},{"reverb",.15f},{"loud",0},{"output",0},{"deep",0},{"drop",0}};
    Values v = def;
    for (const char* c : {"make my voice deeper", "add a lot more reverb", "no reverb", "it sounds too harsh", "key of F sharp minor", "radio pop", "sound like lil peep", "$uicideboy$", "make me a sandwich"})
        std::printf("%-26s -> %s [rev %.2f deep %.2f key %.0f]\n", c, runCommand(c, v, def).c_str(), v["reverb"], v["deep"], v["key"]);
}
