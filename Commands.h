// Plain-English commands -> parameter changes. Works offline, no account needed.
#pragma once
#include <cctype>
#include <map>
#include <string>
#include <vector>

namespace vb {
using Values = std::map<std::string, float>;

struct Preset { const char* name; Values v; };

inline const std::vector<Preset>& presets() {
    static const std::vector<Preset> list = {
        {"Clean",     {{"tune",.3f},{"comp",.35f},{"deess",.3f},{"presence",2},{"air",2},{"reverb",.1f}}},
        {"Radio Pop", {{"tune",.8f},{"speed",.8f},{"comp",.6f},{"deess",.4f},{"presence",3},{"air",4},{"dbl",.25f},{"reverb",.18f},{"loud",3}}},
        {"Hard Tune", {{"tune",1},{"speed",1},{"comp",.55f},{"deess",.4f},{"air",3},{"delay",.15f},{"reverb",.15f},{"loud",2}}},
        {"Dark Rap",  {{"tune",.6f},{"comp",.65f},{"warmth",3},{"presence",2},{"octDown",.35f},{"drive",.15f},{"reverb",.08f},{"loud",3}}},
        {"Dreamy",    {{"tune",.6f},{"comp",.4f},{"air",5},{"dbl",.5f},{"octUp",.15f},{"delay",.25f},{"reverb",.6f}}},
        {"Rock Grit", {{"tune",.25f},{"comp",.6f},{"drive",.45f},{"distType",1},{"presence",3},{"dbl",.2f},{"loud",2}}},
        {"Telephone", {{"lowCut",500},{"presence",9},{"air",-12},{"comp",.6f},{"distType",3},{"drive",.35f},{"reverb",0}}},
        {"Emo Trap",    {{"tune",.85f},{"speed",.85f},{"comp",.65f},{"dbl",.4f},{"chorus",.25f},{"wobble",.2f},{"highCut",11000},{"warmth",1},{"presence",2},{"drive",.15f},{"delay",.3f},{"echoRepeat",.45f},{"reverb",.45f},{"roomSize",.7f},{"hiss",.1f},{"loud",3}}},
        {"Memphis Dark", {{"tune",.3f},{"deep",.5f},{"comp",.75f},{"drive",.35f},{"distType",2},{"clip",.35f},{"grain",.25f},{"crush",.2f},{"lowCut",150},{"highCut",7000},{"presence",4},{"octDown",.3f},{"hiss",.3f},{"crackle",.3f},{"reverb",.12f},{"loud",5}}},
        {"Grey Scream",  {{"tune",.2f},{"deep",.35f},{"comp",.8f},{"drive",.6f},{"distType",4},{"clip",.25f},{"lowCut",130},{"highCut",9000},{"presence",3},{"dbl",.3f},{"hiss",.2f},{"reverb",.2f},{"loud",4}}},
    };
    return list;
}

inline std::vector<std::string> words(const std::string& s) {
    std::vector<std::string> out; std::string w;
    for (char c : s + " ") {
        if (c == '$') c = 's';
        if (std::isalnum((unsigned char) c) || c == '#') w += (char) std::tolower((unsigned char) c);
        else if (!w.empty()) { out.push_back(w); w.clear(); }
    }
    return out;
}

// Returns a friendly reply; edits `current` (which holds every parameter).
inline std::string runCommand(const std::string& text, Values& current, const Values& defaults) {
    auto w = words(text);
    std::string s = " ";
    for (auto& x : w) s += x + " ";
    auto has = [&](const std::string& phrase) { return s.find(" " + phrase + " ") != std::string::npos; };
    auto any = [&](std::initializer_list<const char*> l) { for (auto* p : l) if (has(p)) return true; return false; };

    // artist names pick the closest style preset
    if (any({"peep", "lil peep", "lil peel", "emo"})) s = " emo trap ";
    else if (any({"suicideboys", "suicide boys", "suicideboy", "uicideboy", "memphis", "phonk"})) s = " memphis dark ";

    for (auto& pr : presets()) {
        std::string n = " ";
        for (auto& x : words(pr.name)) n += x + " ";
        if (s.find(n) != std::string::npos) {
            float key = current["key"], scale = current["scale"];
            auto old = current;
            current = defaults;
            // your layer and ad-lib settings survive a preset change
            for (const char* id : {"lead","third","fifth","spread","adlib","adLow","adHigh","adPhone","adGrit","adEcho","adRoom","adPan","adVol"})
                if (old.count(id)) current[id] = old[id];
            for (auto& kv : pr.v) current[kv.first] = kv.second;
            current["key"] = key; current["scale"] = scale;
            return std::string("Loaded the ") + pr.name + " sound.";
        }
    }
    if (any({"reset", "start over"})) { current = defaults; return "Back to the starting settings."; }

    // "key of f sharp minor"
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] != "key") continue;
        size_t j = i + 1;
        while (j < w.size() && (w[j] == "of" || w[j] == "to" || w[j] == "is")) ++j;
        if (j >= w.size()) break;
        std::string note = w[j];
        static const int base[7] = {9, 11, 0, 2, 4, 5, 7};
        if (note[0] < 'a' || note[0] > 'g') break;
        int k = base[note[0] - 'a'];
        std::string next = j + 1 < w.size() ? w[j + 1] : "";
        if (note.size() == 2 && note[1] == '#') k++;
        else if (note.size() == 2 && note[1] == 'b') k--;
        else if (note.size() != 1) break;
        if (next == "sharp") k++;
        if (next == "flat") k--;
        current["key"] = (float) ((k + 12) % 12);
        current["scale"] = has("minor") ? 1.0f : 0.0f;
        return "Key set. Tuning will stay in it.";
    }

    bool less = any({"less", "lower", "reduce", "remove", "off", "no", "without", "turn down", "not so", "too much", "too"});
    float amount = any({"little", "bit", "slightly"}) ? 0.5f : any({"lot", "way", "much more", "really"}) ? 2.0f : 1.0f;
    if (any({"off", "remove", "no", "without"})) amount = 100;
    std::vector<std::string> done;
    auto nudge = [&](const char* id, float step, float lo, float hi, const char* label) {
        float v = current[id] + (less ? -step : step) * amount;
        current[id] = v < lo ? lo : v > hi ? hi : v;
        done.push_back(std::string(less ? "less " : "more ") + label);
    };

    if (any({"octave down", "lower octave", "low octave", "octave lower", "demon"})) {
        current["octDown"] = any({"off", "remove", "no", "without", "less"}) ? 0.0f : 0.5f;
        done.push_back("low octave updated");
        less = false;
    }
    if (any({"deeper", "deep", "demon"})) { nudge("deep", .4f, 0, 1, "depth"); less = any({"less", "not so", "too"}); }
    if (any({"pitch down", "pitched down", "slowed"})) nudge("drop", 3, 0, 12, "pitch drop");
    if (any({"scream", "screaming", "screamo"})) { current["distType"] = 4; nudge("drive", .35f, 0, 1, "scream"); }
    if (any({"octave up", "higher octave", "high octave", "octave higher", "chipmunk"})) {
        current["octUp"] = any({"off", "remove", "no", "without", "less"}) ? 0.0f : 0.4f;
        done.push_back("high octave updated");
    }
    if (any({"double", "doubling", "doubled", "wider", "wide", "thicker", "thick"})) nudge("dbl", .3f, 0, 1, "doubling");
    if (any({"distortion", "distorted", "distort", "grit", "gritty", "crunch", "fuzz", "dirty", "aggressive"})) {
        if (has("fuzz")) current["distType"] = 2;
        else if (has("crunch")) current["distType"] = 1;
        nudge("drive", .25f, 0, 1, "grit");
    }
    if (any({"reverb", "space", "roomy", "hall"})) nudge("reverb", .2f, 0, 1, "reverb");
    if (any({"echo", "delay"})) nudge("delay", .2f, 0, 1, "echo");
    if (any({"autotune", "auto tune", "tune", "tuning", "pitch correction", "robotic"})) {
        nudge("tune", .3f, 0, 1, "tuning");
        if (has("robotic")) current["speed"] = 1;
    }
    if (any({"bright", "brighter", "air", "crisp", "clearer", "clear"})) nudge("air", 3, -12, 12, "brightness");
    if (any({"muddy", "boomy"})) { current["warmth"] -= 3; current["lowCut"] = 120; done.push_back("cleaned up the mud"); }
    else if (any({"warm", "warmer", "body", "fuller"})) nudge("warmth", 3, -12, 12, "warmth");
    if (any({"harsh", "sharp sounding", "piercing"})) { current["presence"] -= 3; done.push_back("softened the harshness"); }
    else if (any({"presence", "upfront", "up front", "forward"})) nudge("presence", 3, -12, 12, "presence");
    if (any({"sibilance", "s sounds", "esses", "hissy s"})) { less = false; nudge("deess", .25f, 0, 1, "de-essing"); }
    if (any({"noise", "background", "hiss"})) { less = false; nudge("gate", .3f, 0, 1, "noise removal"); }
    if (any({"compression", "compress", "even", "punchy", "consistent"})) nudge("comp", .2f, 0, 1, "compression");
    if (any({"loud", "louder", "quieter", "volume"})) { if (has("quieter")) less = true; nudge("loud", 3, -12, 12, "loudness"); }

    if (any({"lofi", "lo fi", "crushed", "bitcrush"})) { nudge("crush", .25f, 0, 1, "lo-fi crush"); nudge("grain", .2f, 0, 1, "grain"); }
    if (any({"tape", "wobble", "wobbly", "warped", "cassette"})) nudge("wobble", .25f, 0, 1, "tape wobble");
    if (any({"vinyl", "crackle"})) nudge("crackle", .3f, 0, 1, "crackle");
    if (any({"chorus"})) nudge("chorus", .3f, 0, 1, "chorus");
    if (any({"phaser"})) nudge("phaser", .35f, 0, 1, "phaser");
    if (any({"tremolo", "shaky"})) nudge("tremolo", .35f, 0, 1, "tremolo");
    if (any({"clip", "clipped", "blown out"})) nudge("clip", .3f, 0, 1, "clipping");
    if (any({"muffled", "underwater"})) { current["highCut"] = less ? 20000.0f : has("underwater") ? 900.0f : 3500.0f; done.push_back("muffle updated"); }
    if (any({"harmony", "harmonies", "harmonize"})) { nudge("third", .35f, 0, 1, "harmony"); }
    if (any({"adlib", "adlibs", "ad lib", "ad libs"})) { current["adlib"] = any({"off", "no", "stop"}) ? 0.0f : 1.0f; done.push_back("ad-lib mode switched"); }
    if (done.empty()) return "I didn't catch that. Try: more reverb, deeper, less harsh, radio pop, or key of A minor.";
    std::string r = "Done: ";
    for (size_t i = 0; i < done.size(); ++i) r += (i ? ", " : "") + done[i];
    return r + ".";
}
}
