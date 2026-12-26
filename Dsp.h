// Framework-free vocal DSP. Tested by tests/test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace vb {
constexpr double kPi = 3.14159265358979323846;
inline float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }

struct Params {
    int key = 0, scale = 0;           // 0=C; scale 0 major, 1 minor, 2 chromatic
    float tune = 0.5f, speed = 0.7f;  // correction amount, correction speed
    float octDown = 0, octUp = 0, dbl = 0;
    int distType = 0;                 // 0 warm, 1 crunch, 2 fuzz, 3 lo-fi, 4 scream, 5 tube, 6 tape, 7 hard clip, 8 octave fuzz, 9 blown speaker
    float mute = 0; bool keepGrains = false; // keepGrains: hold latency steady while Deeper is painted
    float deep = 0, drop = 0;         // bigger voice 0..1 (keeps notes); pitch drop in semitones 0..12
    float drive = 0;
    float lowCut = 90, warmth = 0, presence = 0, air = 0; // Hz, dB, dB, dB
    float gate = 0, deess = 0.3f, comp = 0.4f;
    float delay = 0, reverb = 0.15f;
    float loud = 0, output = 0;       // dB
    float highCut = 20000, crush = 0, grain = 0, wobble = 0, hiss = 0, crackle = 0;
    float chorus = 0, phaser = 0, tremolo = 0, clip = 0;
    float echoTime = 0.33f, echoRepeat = 0.35f, roomSize = 0.5f; // seconds, 0..1, 0..1
    float lead = 1, third = 0, fifth = 0, spread = 0.5f; // layers
    bool adlib = false;               // when on, the ad-lib settings take over
    float adLow = 0, adHigh = 0, adPhone = 0.4f, adGrit = 0.1f, adEcho = 0.35f, adRoom = 0.3f, adPan = 0, adVol = -3;
};

// Nearest in-key MIDI note to a fractional MIDI note.
inline int snapNote(float midi, int key, int scale) {
    static const bool maj[12] = {1,0,1,0,1,1,0,1,0,1,0,1};
    static const bool min[12] = {1,0,1,1,0,1,0,1,1,0,1,0};
    int best = (int) std::lround(midi); float bestDist = 100;
    for (int n = (int) midi - 2; n <= (int) midi + 3; ++n) {
        int d = ((n - key) % 12 + 12) % 12;
        bool ok = scale == 2 || (scale == 0 ? maj[d] : min[d]);
        if (ok && std::fabs(n - midi) < bestDist) { bestDist = std::fabs(n - midi); best = n; }
    }
    return best;
}

// The note `steps` scale degrees above an in-key note (2 = third, 4 = fifth).
inline int harmonyNote(int note, int key, int scale, int steps) {
    if (scale == 2) return note + (steps == 2 ? 4 : 7);
    while (steps > 0) { ++note; if (snapNote((float) note, key, scale) == note) --steps; }
    return note;
}

// YIN pitch detector on a decimated copy of the input.
class PitchDetector {
public:
    void prepare(double sr) {
        dec = std::max(1, (int) (sr / 11025.0)); rate = sr / dec;
        buf.assign((size_t) (rate * 0.045), 0); diff.assign((size_t) (rate / 70) + 2, 0);
        fill = n = 0; acc = 0; hz = 0;
    }
    void push(float x) {
        acc += x;
        if (++n < dec) return;
        buf[(size_t) fill++] = acc / dec; acc = 0; n = 0;
        if (fill == (int) buf.size()) {
            analyse();
            int hop = (int) buf.size() / 4;
            std::copy(buf.begin() + hop, buf.end(), buf.begin());
            fill -= hop;
        }
    }
    float hz = 0; // 0 = unvoiced
private:
    void analyse() {
        int maxLag = (int) diff.size() - 1, minLag = std::max(2, (int) (rate / 1000));
        int W = (int) buf.size() - maxLag;
        float sum = 0; diff[0] = 1;
        for (int t = 1; t <= maxLag; ++t) {
            float d = 0;
            for (int i = 0; i < W; ++i) { float e = buf[(size_t) i] - buf[(size_t) (i + t)]; d += e * e; }
            sum += d; diff[(size_t) t] = sum > 0 ? d * t / sum : 1;
        }
        for (int t = minLag; t < maxLag; ++t) {
            if (diff[(size_t) t] < 0.15f) {
                while (t + 1 < maxLag && diff[(size_t) t + 1] < diff[(size_t) t]) ++t;
                float a = diff[(size_t) t - 1], b = diff[(size_t) t], c = diff[(size_t) t + 1];
                float den = a - 2 * b + c;
                float off = den != 0 ? 0.5f * (a - c) / den : 0;
                hz = (float) (rate / (t + off));
                return;
            }
        }
        hz = 0;
    }
    std::vector<float> buf, diff;
    double rate = 11025; float acc = 0; int dec = 4, fill = 0, n = 0;
};

// Delay-line pitch shifter: two crossfaded read heads, window locked to the pitch period.
class Shifter {
public:
    void prepare(double s) { sr = s; buf.assign((size_t) (sr * 0.2) + 4, 0); w = 0; phase = 0; win = target = (float) (sr * 0.03); }
    void setPeriod(float hz) {
        if (hz <= 0) return;
        float p = (float) sr / hz;
        target = p * std::max(1.0f, std::round((float) sr * 0.03f / p)) * 2.0f;
    }
    float read(float delaySamples) const {
        float pos = (float) w - delaySamples; int size = (int) buf.size();
        while (pos < 0) pos += size;
        int i = (int) pos; float f = pos - i;
        return buf[(size_t) (i % size)] * (1 - f) + buf[(size_t) ((i + 1) % size)] * f;
    }
    float process(float x, float ratio) {
        buf[(size_t) w] = x;
        win += (target - win) * 0.0005f;
        phase += (1.0f - ratio) / win;
        phase -= std::floor(phase);
        float p2 = phase + 0.5f; if (p2 >= 1) p2 -= 1;
        float g1 = (float) std::sin(kPi * phase), g2 = (float) std::sin(kPi * p2);
        float y = read(2 + phase * win) * g1 * g1 + read(2 + p2 * win) * g2 * g2;
        if (++w == (int) buf.size()) w = 0;
        return y;
    }
private:
    std::vector<float> buf; double sr = 44100; int w = 0; float phase = 0, win = 1300, target = 1300;
};

// Pitch-synchronous grains: `pitch` moves the note, `size` moves the voice character
// (below 1 = bigger, deeper throat) without changing the note.
class Grains {
public:
    void prepare(double s) {
        sr = s; half = (int) (sr / 70.0 / 0.7) + 2;
        in.assign((size_t) (sr * 0.2), 0); out.assign(in.size(), 0); norm = out;
        now = 0; next = 0; mark = 0; period = (float) sr / 150;
    }
    int latency() const { return half + (int) (sr / 150); }
    float process(float x, float hz, float pitch, float size) {
        const size_t N = in.size();
        in[now % N] = x;
        if (now >= next) {
            period = hz > 70 ? (float) sr / hz : (float) sr / 150;
            // step the analysis mark in whole periods so grains line up with the voice
            const double newest = (double) now - period;
            while (mark + period <= newest) mark += period;
            if (newest - mark > 2 * period || mark > newest) mark = newest;
            const int h = std::min(half, (int) (period / size));
            for (int i = -h; i <= h; ++i) {
                const double src = mark + i * (double) size;
                if (src < 0 || src >= (double) now) continue;
                const size_t a = (size_t) src; const float f = (float) (src - a);
                const float w = 0.5f + 0.5f * (float) std::cos(kPi * i / (h + 1));
                const size_t o = (now + (size_t) (half + i)) % N;
                out[o] += w * (in[a % N] * (1 - f) + in[(a + 1) % N] * f);
                norm[o] += w;
            }
            next = std::max(next + period / pitch, (double) now + 1);
        }
        const size_t o = now % N;
        const float y = out[o] / std::max(1.0f, norm[o]);
        out[o] = 0; norm[o] = 0; ++now;
        return y;
    }
private:
    std::vector<float> in, out, norm;
    double sr = 44100, next = 0, mark = 0; size_t now = 0; float period = 300; int half = 900;
};

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float process(float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void set(double B0, double B1, double B2, double A0, double A1, double A2) {
        b0 = float(B0 / A0); b1 = float(B1 / A0); b2 = float(B2 / A0); a1 = float(A1 / A0); a2 = float(A2 / A0);
    }
    void highPass(double sr, double f) {
        double w = 2 * kPi * f / sr, c = std::cos(w), al = std::sin(w) / 1.414;
        set((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void lowPass(double sr, double f) {
        f = std::min(f, sr * 0.45);
        double w = 2 * kPi * f / sr, c = std::cos(w), al = std::sin(w) / 1.414;
        set((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak(double sr, double f, double db, double q = 0.8) {
        double A = std::pow(10, db / 40), w = 2 * kPi * f / sr, c = std::cos(w), al = std::sin(w) / (2 * q);
        set(1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void highShelf(double sr, double f, double db) {
        double A = std::pow(10, db / 40), w = 2 * kPi * f / sr, c = std::cos(w);
        double k = 2 * std::sqrt(A) * std::sin(w) / 1.414;
        set(A * ((A + 1) + (A - 1) * c + k), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - k),
            (A + 1) - (A - 1) * c + k, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - k);
    }
};

struct Envelope {
    float env = 0, att = 0, rel = 0;
    void prepare(double sr, float attMs, float relMs) {
        att = (float) std::exp(-1.0 / (sr * attMs * 0.001)); rel = (float) std::exp(-1.0 / (sr * relMs * 0.001)); env = 0;
    }
    float process(float x) { float a = std::fabs(x), c = a > env ? att : rel; return env = a + c * (env - a); }
};

struct Comb {
    std::vector<float> b; size_t i = 0; float lp = 0, feedback = 0.82f;
    float process(float x) {
        float y = b[i]; lp = y * 0.7f + lp * 0.3f; b[i] = x + lp * feedback;
        i = (i + 1) % b.size(); return y;
    }
};
struct AllPass {
    std::vector<float> b; size_t i = 0;
    float process(float x) { float d = b[i], y = d - x; b[i] = x + d * 0.5f; i = (i + 1) % b.size(); return y; }
};

class Engine {
public:
    void prepare(double s) {
        sr = s;
        pitch.prepare(sr);
        grains.prepare(sr);
        for (auto* sh : { &tuner, &down, &up, &dblL, &dblR, &h3, &h5 }) sh->prepare(sr);
        r3 = std::pow(2.0f, 4 / 12.0f); r5 = std::pow(2.0f, 7 / 12.0f); t3 = r3; t5 = r5;
        gateEnv.prepare(sr, 1, 120); essEnv.prepare(sr, 1, 60); compEnv.prepare(sr, 8, 120); limEnv.prepare(sr, 0.01f, 80);
        static const int combs[4] = {1116, 1277, 1422, 1557};
        for (int c = 0; c < 2; ++c) {
            for (int k = 0; k < 4; ++k) { comb[c][k] = Comb(); comb[c][k].b.assign((size_t) ((combs[k] + c * 23) * sr / 44100), 0); }
            ap[c][0] = AllPass(); ap[c][0].b.assign((size_t) ((556 + c * 23) * sr / 44100), 0);
            ap[c][1] = AllPass(); ap[c][1].b.assign((size_t) ((225 + c * 23) * sr / 44100), 0);
        }
        echo.assign((size_t) (sr * 1.0) + 1, 0); echoPos = 0;
        wob.assign((size_t) (sr * 0.05) + 4, 0); cho = wob; wobPos = choPos = 0;
        wobPhase = choPhase = phPhase = trPhase = 0; held = 0; holdCount = 0; pop = 0; seed = 1;
        for (auto& z : apz) z = 0;
        phLast = 0; lp = Biquad();
        hp = Biquad(); warm = Biquad(); pres = Biquad(); air = Biquad(); essHp = Biquad();
        essHp.highPass(sr, 5500);
        ratio = 1; gateGain = 1; lofiHold = 0; lofiCount = 0;
        set(p);
    }
    void set(const Params& np) {
        p = np;
        if (p.adlib) {
            p.octDown = p.adLow; p.octUp = p.adHigh; p.drive = std::max(p.drive, p.adGrit);
            p.delay = p.adEcho; p.reverb = p.adRoom;
            p.lowCut = std::max(p.lowCut, 90 + p.adPhone * 600);
            p.highCut = std::min(p.highCut, 20000 * std::pow(0.17f, p.adPhone));
        }
        hp.highPass(sr, p.lowCut);
        warm.peak(sr, 250, p.warmth);
        pres.peak(sr, 3500, p.presence);
        air.highShelf(sr, 10000, p.air);
        lp.lowPass(sr, p.highCut);
        for (auto& side : comb) for (auto& cb : side) cb.feedback = 0.7f + 0.24f * p.roomSize;
    }
    float detectedHz() const { return pitch.hz; }
    int latency() const { return p.keepGrains || p.deep > 0.001f || p.drop > 0.01f ? grains.latency() : 0; }

    void process(float in, float& outL, float& outR) {
        float x = hp.process(in);

        // noise gate
        float level = gateEnv.process(x);
        float open = (p.gate <= 0 || level > dbToGain(-70 + p.gate * 40)) ? 1.0f : 0.05f;
        gateGain += (open - gateGain) * 0.002f;
        x *= gateGain;

        // key-locked tuning
        pitch.push(x);
        float target = 1;
        if (pitch.hz > 0) {
            float midi = 69 + 12 * std::log2(pitch.hz / 440.0f);
            float semis = (snapNote(midi, p.key, p.scale) - midi) * p.tune;
            target = std::pow(2.0f, semis / 12.0f);
            for (auto* sh : { &tuner, &down, &up, &h3, &h5 }) sh->setPeriod(pitch.hz);
            int note = snapNote(midi, p.key, p.scale);
            float sung = midi + semis; // the lead after tuning
            t3 = std::pow(2.0f, (harmonyNote(note, p.key, p.scale, 2) - sung) / 12.0f);
            t5 = std::pow(2.0f, (harmonyNote(note, p.key, p.scale, 4) - sung) / 12.0f);
        }
        float glide = 1.0f - (float) std::exp(-1.0 / (sr * (0.002 + (1.0 - p.speed) * 0.15)));
        ratio += (target - ratio) * glide;
        float tuned = tuner.process(x, ratio);
        if (p.tune > 0) x = tuned;

        // deeper voice
        if (p.keepGrains || p.deep > 0.001f || p.drop > 0.01f)
            x = grains.process(x, pitch.hz * ratio, std::pow(2.0f, -p.drop / 12.0f), 1.0f - 0.25f * p.deep);

        // de-esser
        float hi = essHp.process(x);
        float ess = essEnv.process(hi), thr = dbToGain(-30);
        if (ess > thr) x -= hi * p.deess * (1 - thr / ess);

        // compressor, ratio up to about 5:1 with makeup gain
        float e = compEnv.process(x), thresh = dbToGain(-12 - p.comp * 18);
        if (e > thresh) x *= std::pow(e / thresh, -0.8f * p.comp);
        x *= dbToGain(p.comp * 8);

        x = air.process(pres.process(warm.process(x)));
        x = distort(x);
        x = character(x);

        // octaves are the same note names, so they stay in key
        float d = down.process(x, 0.5f), u = up.process(x, 2.0f);
        r3 += (t3 - r3) * glide; r5 += (t5 - r5) * glide;
        float a = h3.process(x, r3) * p.third * 0.7f, b = h5.process(x, r5) * p.fifth * 0.7f;
        float dry = x * p.lead + d * p.octDown + u * p.octUp * 0.7f + (a + b) * (1 - p.spread * 0.5f);
        float side = (a - b) * p.spread * 0.5f; // third leans left, fifth leans right

        // doubler: two slightly detuned, delayed copies panned apart
        float l = dblL.process(x, 1.006f), r = dblR.process(x, 0.994f);
        dblL_hist(l, r);
        float wide = p.dbl * 0.7f, mid = (lateL + lateR) * 0.5f;
        outL = dry + side + wide * (mid + (lateL - mid) * p.spread * 2);
        outR = dry - side + wide * (mid + (lateR - mid) * p.spread * 2);

        // echo and reverb
        size_t len = echo.size(), gap = (size_t) (sr * std::clamp(p.echoTime, 0.05f, 1.0f));
        float ec = echo[(echoPos + len - gap) % len];
        echo[echoPos] = dry * p.delay + ec * p.echoRepeat * 0.9f;
        echoPos = (echoPos + 1) % echo.size();
        outL += ec; outR += ec;
        if (true) {
            float* out[2] = { &outL, &outR };
            for (int c = 0; c < 2; ++c) {
                float s = 0;
                for (auto& cb : comb[c]) s += cb.process(dry * 0.2f * p.reverb);
                s = ap[c][1].process(ap[c][0].process(s));
                *out[c] += s * 0.6f;
            }
        }

        // tape noise and record crackle, only while there is signal
        if (p.hiss > 0 || p.crackle > 0) {
            float live = std::min(1.0f, level * 30);
            float n = noise() * p.hiss * 0.02f;
            if (noise() > 1.0f - p.crackle * 0.0008f) pop = noise() * 0.25f;
            pop *= 0.9f;
            outL += (n + pop) * live; outR += (n + pop) * live;
        }

        // master: loudness into a peak limiter
        float g = dbToGain(p.loud + p.output + (p.adlib ? p.adVol : 0)) * (1 - p.mute);
        outL *= g; outR *= g;
        if (p.adlib) { outL *= std::min(1.0f, 1 - p.adPan); outR *= std::min(1.0f, 1 + p.adPan); }
        float pk = limEnv.process(std::max(std::fabs(outL), std::fabs(outR))), ceil = dbToGain(-1);
        if (pk > ceil) { outL *= ceil / pk; outR *= ceil / pk; }
        outL = std::clamp(outL, -ceil, ceil); outR = std::clamp(outR, -ceil, ceil);
    }
private:
    float noise() { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 8388608.0f - 1.0f; }
    static float tap(const std::vector<float>& b, size_t w, float d) {
        float pos = (float) w - d; while (pos < 0) pos += b.size();
        size_t i = (size_t) pos; float f = pos - i;
        return b[i % b.size()] * (1 - f) + b[(i + 1) % b.size()] * f;
    }
    float lfo(float& phase, float hz) {
        phase += hz / (float) sr; phase -= std::floor(phase);
        return (float) std::sin(2 * kPi * phase);
    }
    float character(float x) {
        if (p.clip > 0) { float k = 1 + p.clip * 6; x = std::clamp(x * k, -0.7f, 0.7f) / std::sqrt(k); }
        if (p.grain > 0) { // sample-rate reduction
            if (--holdCount <= 0) { holdCount = 1 + (int) (p.grain * 10 * sr / 48000); held = x; }
            x = held;
        }
        if (p.crush > 0) { float st = std::pow(2.0f, 11 - p.crush * 8); x = std::round(x * st) / st; }
        // tape wobble: a slowly moving delay bends the pitch
        wob[wobPos] = x;
        float m = lfo(wobPhase, 0.9f);
        if (p.wobble > 0) x += (tap(wob, wobPos, (float) sr * (0.008f + 0.004f * p.wobble * m)) - x) * std::min(1.0f, p.wobble * 4);
        wobPos = (wobPos + 1) % wob.size();
        cho[choPos] = x;
        float c = lfo(choPhase, 0.6f);
        if (p.chorus > 0) x = (x + p.chorus * tap(cho, choPos, (float) sr * (0.018f + 0.005f * c))) / (1 + p.chorus * 0.5f);
        choPos = (choPos + 1) % cho.size();
        float ph = lfo(phPhase, 0.35f);
        if (p.phaser > 0) {
            float f = 900 * std::pow(3.0f, ph), t = std::tan((float) kPi * f / (float) sr), a = (t - 1) / (t + 1);
            float y = x + phLast * 0.4f * p.phaser;
            for (auto& z : apz) { float o = a * y + z; z = y - a * o; y = o; }
            phLast = y; x = x + (y - x) * 0.5f * p.phaser;
        }
        float tr = lfo(trPhase, 5.5f);
        x *= 1 - p.tremolo * 0.4f * (1 + tr);
        if (p.highCut < 19999) x = lp.process(x);
        return x;
    }
    float distort(float x) {
        if (p.drive <= 0) return x;
        float k = 1 + p.drive * 20, y;
        if (p.distType == 1)      y = std::clamp(x * k, -0.6f, 0.6f);
        else if (p.distType == 2) y = (x >= 0 ? 1.0f : -0.7f) * (1 - std::exp(-std::fabs(x) * k * 2));
        else if (p.distType == 3) {
            if (--lofiCount <= 0) { lofiCount = 1 + (int) (p.drive * 8); float st = 64 - p.drive * 52; lofiHold = std::round(x * st) / st; }
            return x + (lofiHold - x) * std::min(1.0f, p.drive * 3);
        }
        else if (p.distType == 4) y = std::sin(std::clamp(std::tanh(x * k * 2) * 2.2f, -3.1f, 3.1f)); // folded, screaming edge
        else if (p.distType == 5) y = std::tanh(x * k + 0.3f) - std::tanh(0.3f);                  // tube: uneven, round
        else if (p.distType == 6) y = x * k / std::sqrt(1 + x * k * x * k);                      // tape saturation
        else if (p.distType == 7) y = std::clamp(x * k * 2, -0.5f, 0.5f);                         // hard clip
        else if (p.distType == 8) y = std::tanh((std::fabs(x) * 2 - 0.2f + x * 0.5f) * k);        // octave fuzz
        else if (p.distType == 9) { float v = x * k; y = std::fabs(v) < 0.08f ? 0 : std::clamp(v, -0.45f, 0.8f); } // torn speaker
        else                      y = std::tanh(x * k);
        y /= std::sqrt(k);
        return x + (y - x) * std::min(1.0f, p.drive * 3);
    }
    void dblL_hist(float l, float r) {
        if (histL.size() != (size_t) (sr * 0.03)) { histL.assign((size_t) (sr * 0.03), 0); histR = histL; hi_ = 0; }
        size_t n = histL.size();
        histL[hi_] = l; histR[hi_] = r;
        lateL = histL[(hi_ + n - (size_t) (sr * 0.012)) % n];
        lateR = histR[(hi_ + n - (size_t) (sr * 0.022)) % n];
        hi_ = (hi_ + 1) % n;
    }
    double sr = 44100; Params p;
    PitchDetector pitch;
    Grains grains;
    Shifter tuner, down, up, dblL, dblR, h3, h5;
    float r3 = 1, r5 = 1, t3 = 1, t5 = 1;
    Biquad hp, warm, pres, air, essHp;
    Biquad lp;
    std::vector<float> wob, cho; size_t wobPos = 0, choPos = 0;
    float wobPhase = 0, choPhase = 0, phPhase = 0, trPhase = 0, held = 0, pop = 0, phLast = 0, apz[4] = {};
    int holdCount = 0; unsigned seed = 1;
    Envelope gateEnv, essEnv, compEnv, limEnv;
    Comb comb[2][4]; AllPass ap[2][2];
    std::vector<float> echo, histL, histR; size_t echoPos = 0, hi_ = 0;
    float ratio = 1, gateGain = 1, lofiHold = 0, lateL = 0, lateR = 0; int lofiCount = 0;
};
}
