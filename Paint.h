// Painted effects on the song timeline. Framework-free; tested by tests/test.cpp.
#pragma once
#include "Dsp.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace vb {
constexpr int kLanes = 18, kCellsPerBar = 16, kCells = 200 * kCellsPerBar; // 200 bars of 1/16 notes (4/4)
inline const char* laneName(int i) {
    static const char* n[kLanes] = {"Warm", "Crunch", "Fuzz", "Lo-Fi", "Scream", "Tube", "Tape Burn", "Hard Clip",
        "Octave Fuzz", "Blown Speaker", "Phone", "Muffle", "Deeper", "Low Octave", "Echo Throw", "Big Room", "Tape Wobble", "Mute"};
    return n[i];
}
constexpr int kDistLanes = 10, kDeepLane = 12;

struct PaintMap {
    std::array<std::atomic<uint32_t>, kCells> cells {};
    std::array<std::atomic<float>, kLanes> amount {};
    PaintMap() { for (auto& a : amount) a = 0.7f; }

    uint32_t at(double quarterNotes) const {
        if (quarterNotes < 0 || quarterNotes * 4 >= kCells) return 0;
        return cells[(size_t) (quarterNotes * 4)].load();
    }
    void set(int cell, int lane, bool on) {
        if (cell < 0 || cell >= kCells || lane < 0 || lane >= kLanes) return;
        if (on) cells[(size_t) cell] |= (1u << lane); else cells[(size_t) cell] &= ~(1u << lane);
    }
    bool usesDeep() const { for (auto& c : cells) if (c.load() & (1u << kDeepLane)) return true; return false; }

    std::string save() const {
        std::string s;
        for (int i = 0; i < kLanes; ++i) s += std::to_string((int) (amount[(size_t) i].load() * 100 + 0.5f)) + ",";
        s += "|";
        for (int i = 0; i < kCells; ++i)
            if (auto m = cells[(size_t) i].load()) s += std::to_string(i) + ":" + std::to_string(m) + ",";
        return s;
    }
    void load(const std::string& s) {
        for (auto& c : cells) c = 0;
        const char* p = s.c_str(); char* end = nullptr;
        for (int i = 0; i < kLanes && *p && *p != '|'; ++i) {
            amount[(size_t) i] = std::strtol(p, &end, 10) / 100.0f;
            p = *end == ',' ? end + 1 : end;
        }
        if (*p == '|') ++p;
        while (*p) {
            long i = std::strtol(p, &end, 10); if (*end != ':') break;
            long m = std::strtol(end + 1, &end, 10);
            if (i >= 0 && i < kCells) cells[(size_t) i] = (uint32_t) m;
            p = *end == ',' ? end + 1 : end;
        }
    }
};

// `fx` is the paint under the audio being processed, `deepNow` the paint at the input of the deep-voice stage.
inline void applyPaint(Params& p, const PaintMap& map, uint32_t fx, uint32_t deepNow) {
    auto on = [&](int lane) { return (fx >> lane) & 1u; };
    auto amt = [&](int lane) { return map.amount[(size_t) lane].load(); };
    for (int i = 0; i < kDistLanes; ++i)
        if (on(i)) { p.distType = i; p.drive = amt(i); break; } // top row wins
    if (on(10)) { p.lowCut = std::max(p.lowCut, 90 + amt(10) * 600); p.highCut = std::min(p.highCut, 20000 * std::pow(0.15f, amt(10))); }
    if (on(11)) p.highCut = std::min(p.highCut, 20000 * std::pow(0.04f, amt(11)));
    if ((deepNow >> kDeepLane) & 1u) p.deep = std::max(p.deep, amt(kDeepLane));
    if (on(13)) p.octDown = std::max(p.octDown, amt(13));
    if (on(14)) p.delay = std::max(p.delay, amt(14));
    if (on(15)) { p.reverb = std::max(p.reverb, amt(15)); }
    if (on(16)) p.wobble = std::max(p.wobble, amt(16));
    if (on(17)) p.mute = 1;
}

// Glides continuous settings so painted edges do not click (about 4 ms).
inline void glideParams(Params& cur, const Params& target, float k) {
    Params next = target;
    auto g = [&](float Params::*m) { next.*m = cur.*m + (target.*m - cur.*m) * k; if (std::fabs(next.*m - target.*m) < 0.001f) next.*m = target.*m; };
    for (auto m : {&Params::drive, &Params::delay, &Params::reverb, &Params::octDown, &Params::deep, &Params::wobble, &Params::lowCut, &Params::highCut, &Params::mute}) g(m);
    cur = next;
}
}
