#include <juce_audio_utils/juce_audio_utils.h>
#include "Dsp.h"
#include "Commands.h"
#include "PaintView.h"

using APVTS = juce::AudioProcessorValueTreeState;

struct Info { const char* id; const char* name; float lo, hi, def; };
// Order matters: toParams() reads these by index.
static const Info kInfo[] = {
    {"key","Key",0,11,0}, {"scale","Scale",0,2,0}, {"tune","Auto-Tune",0,1,.5f}, {"speed","Tune Speed",0,1,.7f},
    {"octDown","Deeper",0,1,0}, {"octUp","Higher",0,1,0}, {"dbl","Doubler",0,1,0}, {"distType","Grit Style",0,3,0},
    {"drive","Grit",0,1,0}, {"lowCut","Rumble Cut",20,600,90}, {"warmth","Warmth",-12,12,0}, {"presence","Presence",-12,12,0},
    {"air","Sparkle",-12,12,0}, {"gate","Noise Remover",0,1,0}, {"deess","Soften S",0,1,.3f}, {"comp","Smooth Volume",0,1,.4f},
    {"delay","Echo",0,1,0}, {"reverb","Room",0,1,.15f}, {"loud","Loudness",-12,12,0}, {"output","Output",-12,12,0},
    {"highCut","Muffle Filter",500,20000,20000}, {"crush","Bit Crush",0,1,0}, {"grain","Grainy",0,1,0},
    {"wobble","Tape Wobble",0,1,0}, {"hiss","Tape Hiss",0,1,0}, {"crackle","Vinyl Crackle",0,1,0},
    {"chorus","Chorus",0,1,0}, {"phaser","Phaser",0,1,0}, {"tremolo","Tremolo",0,1,0}, {"clip","Blown Out",0,1,0},
    {"echoTime","Echo Time",.05f,1,.33f}, {"echoRepeat","Echo Repeats",0,1,.35f}, {"roomSize","Room Size",0,1,.5f},
    {"lead","Lead Voice",0,1,1}, {"third","Harmony 3rd",0,1,0}, {"fifth","Harmony 5th",0,1,0}, {"spread","Width",0,1,.5f},
    {"adlib","Ad-lib Mode",0,1,0}, {"adLow","Low Voice",0,1,0}, {"adHigh","High Voice",0,1,0}, {"adPhone","Phone Effect",0,1,.4f},
    {"adGrit","Grit",0,1,.1f}, {"adEcho","Echo",0,1,.35f}, {"adRoom","Room",0,1,.3f}, {"adPan","Left / Right",-1,1,0},
    {"adVol","Volume",-12,6,-3},
    {"deep","Deep Voice",0,1,0}, {"drop","Pitch Drop",0,12,0}
};
static bool isChoice(const juce::String& id) { return id == "key" || id == "scale" || id == "distType"; }
static juce::StringArray choicesFor(const juce::String& id) {
    if (id == "key") return {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    if (id == "scale") return {"Major","Minor","Any note"};
    return {"Warm","Crunch","Fuzz","Lo-Fi","Scream","Tube","Tape Burn","Hard Clip","Octave Fuzz","Blown Speaker"};
}

static APVTS::ParameterLayout makeLayout() {
    APVTS::ParameterLayout layout;
    for (auto& i : kInfo) {
        if (isChoice(i.id))
            layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{i.id, 1}, i.name, choicesFor(i.id), (int) i.def));
        else if (juce::String(i.id) == "adlib")
            layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{i.id, 1}, i.name, false));
        else
            layout.add(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{i.id, 1}, i.name, juce::NormalisableRange<float>(i.lo, i.hi), i.def));
    }
    return layout;
}

class VocalBuddy : public juce::AudioProcessor {
public:
    VocalBuddy() : AudioProcessor(BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                                   .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
                   state(*this, nullptr, "VocalBuddy", makeLayout()) {
        for (auto& i : kInfo) raw.push_back(state.getRawParameterValue(i.id));
    }
    APVTS state;
    std::atomic<float> heardHz {0}, level {0}; // for the screen

    void prepareToPlay(double sr, int) override { rate = sr; engine.prepare(sr); current = toParams(); }
    vb::PaintMap paintMap;
    std::array<std::atomic<float>, vb::kCells> wave {};
    std::atomic<double> songPos {-1}; // quarter notes, -1 when stopped
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        auto in = l.getMainInputChannelSet();
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
            && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
    }
    void processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&) override {
        juce::ScopedNoDenormals noDenormals;
        double q = -1, bpm = 120;
        if (auto* head = getPlayHead())
            if (auto info = head->getPosition())
                if (info->getIsPlaying())
                    if (auto ppq = info->getPpqPosition()) {
                        q = *ppq;
                        if (auto tempo = info->getBpm()) bpm = *tempo;
                    }
        vb::Params base = toParams();
        base.keepGrains = paintMap.usesDeep();
        vb::Params probe = current; probe.keepGrains = base.keepGrains;
        engine.set(probe);
        const int latency = engine.latency();
        if (latency != getLatencySamples()) setLatencySamples(latency);

        const int inputs = getTotalNumInputChannels();
        auto* L = b.getWritePointer(0);
        auto* R = b.getWritePointer(1);
        const double perSample = bpm / (60.0 * rate);
        for (int i = 0; i < b.getNumSamples(); ++i) {
            const double now = q < 0 ? -1 : q + i * perSample;
            if (i % 32 == 0) {
                vb::Params target = base;
                if (q >= 0) vb::applyPaint(target, paintMap, paintMap.at(now - latency * perSample), paintMap.at(now));
                vb::glideParams(current, target, (float) (1.0 - std::exp(-32.0 / (rate * 0.004))));
                engine.set(current);
            }
            const float in = inputs > 1 ? 0.5f * (L[i] + R[i]) : L[i];
            if (now >= 0 && now * 4 < vb::kCells) { // remember the waveform for the Paint tab
                const int cell = (int) (now * 4);
                if (cell != waveCell) { waveCell = cell; wave[(size_t) cell] = 0.0f; }
                wave[(size_t) cell] = juce::jmax(wave[(size_t) cell].load(), std::fabs(in));
            }
            engine.process(in, L[i], R[i]);
        }
        songPos = q < 0 ? -1.0 : q + b.getNumSamples() * perSample;
        heardHz = engine.detectedHz();
        level = b.getMagnitude(0, b.getNumSamples());
    }
    vb::Values values() const {
        vb::Values v;
        for (size_t i = 0; i < raw.size(); ++i) v[kInfo[i].id] = raw[i]->load();
        return v;
    }
    static vb::Values defaults() {
        vb::Values v;
        for (auto& i : kInfo) v[i.id] = i.def;
        return v;
    }
    juce::String command(const juce::String& text) {
        auto v = values();
        auto reply = vb::runCommand(text.toStdString(), v, defaults());
        for (auto& kv : v)
            if (auto* p = state.getParameter(kv.first.c_str())) {
                p->beginChangeGesture();
                p->setValueNotifyingHost(p->convertTo0to1(kv.second));
                p->endChangeGesture();
            }
        return juce::String(reply);
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "VocalBuddy"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock& d) override {
        auto tree = state.copyState();
        tree.setProperty("paint", juce::String(paintMap.save()), nullptr);
        if (auto xml = tree.createXml()) copyXmlToBinary(*xml, d);
    }
    void setStateInformation(const void* data, int size) override {
        if (auto xml = getXmlFromBinary(data, size)) {
            state.replaceState(juce::ValueTree::fromXml(*xml));
            paintMap.load(state.state.getProperty("paint").toString().toStdString());
        }
    }
private:
    vb::Params toParams() const {
        auto f = [this](int i) { return raw[(size_t) i]->load(); };
        vb::Params p;
        p.key = (int) f(0); p.scale = (int) f(1); p.tune = f(2); p.speed = f(3);
        p.octDown = f(4); p.octUp = f(5); p.dbl = f(6); p.distType = (int) f(7);
        p.drive = f(8); p.lowCut = f(9); p.warmth = f(10); p.presence = f(11);
        p.air = f(12); p.gate = f(13); p.deess = f(14); p.comp = f(15);
        p.delay = f(16); p.reverb = f(17); p.loud = f(18); p.output = f(19);
        p.highCut = f(20); p.crush = f(21); p.grain = f(22); p.wobble = f(23); p.hiss = f(24); p.crackle = f(25);
        p.chorus = f(26); p.phaser = f(27); p.tremolo = f(28); p.clip = f(29);
        p.echoTime = f(30); p.echoRepeat = f(31); p.roomSize = f(32);
        p.lead = f(33); p.third = f(34); p.fifth = f(35); p.spread = f(36); p.adlib = f(37) > 0.5f;
        p.adLow = f(38); p.adHigh = f(39); p.adPhone = f(40); p.adGrit = f(41); p.adEcho = f(42);
        p.adRoom = f(43); p.adPan = f(44); p.adVol = f(45);
        p.deep = f(46); p.drop = f(47);
        return p;
    }
    std::vector<std::atomic<float>*> raw;
    vb::Engine engine;
    vb::Params current;
    double rate = 44100; int waveCell = -1;
};

namespace retro {
const juce::Colour ink {0xff0b0610}, panel {0xff1b1024}, pink {0xffff2e88}, cyan {0xff27f5e8}, cream {0xfff2e6c9};
inline juce::Font font(float size) {
    return juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), size, juce::Font::bold));
}
}

struct Look : juce::LookAndFeel_V4 {
    const juce::Colour accent = retro::pink;
    Look() {
        setColour(juce::Label::textColourId, retro::cream);
        setColour(juce::TextButton::textColourOffId, retro::cyan);
        setColour(juce::TextButton::textColourOnId, retro::ink);
        setColour(juce::ComboBox::backgroundColourId, retro::panel);
        setColour(juce::ComboBox::textColourId, retro::cyan);
        setColour(juce::ComboBox::outlineColourId, retro::cyan.withAlpha(0.5f));
        setColour(juce::PopupMenu::backgroundColourId, retro::panel);
        setColour(juce::TextEditor::backgroundColourId, retro::ink);
        setColour(juce::TextEditor::textColourId, retro::cyan);
    }
    juce::Font getLabelFont(juce::Label& l) override { return retro::font(l.getHeight() < 20 ? 11.0f : 14.0f); }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return retro::font(13.0f); }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return retro::font(14.0f); }
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override {
        auto r = b.getLocalBounds().toFloat().reduced(2);
        g.setColour(juce::Colours::black); g.fillRect(r.translated(2, 2)); // chunky drop shadow
        if (down) r = r.translated(1, 1);
        g.setColour(b.getToggleState() ? retro::pink : retro::panel.brighter(over ? 0.25f : 0.0f)); g.fillRect(r);
        g.setColour(b.getToggleState() ? retro::cream : retro::cyan.withAlpha(0.7f)); g.drawRect(r, 1.5f);
    }
    void drawRotarySlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override {
        auto area = juce::Rectangle<int>(x, y, w, h).toFloat().reduced(4);
        const float r = juce::jmin(area.getWidth(), area.getHeight()) / 2.0f, angle = a0 + pos * (a1 - a0);
        const auto c = area.getCentre();
        const int lights = 21; // LED ring
        for (int i = 0; i < lights; ++i) {
            const float t = i / float(lights - 1);
            const auto dot = c.getPointOnCircumference(r - 2, a0 + t * (a1 - a0));
            const auto colour = retro::cyan.interpolatedWith(retro::pink, t);
            if (t <= pos + 0.001f && pos > 0.001f) {
                g.setColour(colour.withAlpha(0.3f)); g.fillEllipse(dot.x - 5, dot.y - 5, 10, 10);
                g.setColour(colour);
            } else g.setColour(juce::Colour(0xff33223f));
            g.fillEllipse(dot.x - 2.5f, dot.y - 2.5f, 5, 5);
        }
        const float k = juce::jmax(4.0f, r - 10);
        g.setGradientFill({juce::Colour(0xff6b6470), c.x - k, c.y - k, juce::Colour(0xff17121c), c.x + k, c.y + k, false});
        g.fillEllipse(c.x - k, c.y - k, k * 2, k * 2);
        g.setColour(juce::Colours::black); g.drawEllipse(c.x - k, c.y - k, k * 2, k * 2, 2);
        g.setColour(retro::cream); g.drawLine({c.getPointOnCircumference(k * 0.3f, angle), c.getPointOnCircumference(k - 3, angle)}, 3.5f);
    }
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer {
    struct Knob {
        int page = 0;
        juce::Slider slider;
        juce::Label label, hint;
        std::unique_ptr<APVTS::SliderAttachment> link;
    };
    struct Control { int page; const char* id; const char* hint; };
public:
    explicit Editor(VocalBuddy& p) : AudioProcessorEditor(p), proc(p), painter(p.paintMap, p.wave, p.songPos) {
        setLookAndFeel(&look);
        for (auto* name : {"Main", "Layers", "Ad-libs", "Extras", "Paint"}) {
            const int index = tabs.size();
            auto* t = tabs.add(new juce::TextButton(name));
            t->onClick = [this, index] { show(index); };
            addAndMakeVisible(t);
        }
        for (auto& preset : vb::presets()) {
            auto* b = buttons.add(new juce::TextButton(preset.name));
            const juce::String name = preset.name;
            b->onClick = [this, name] { reply.setText(proc.command(name), juce::dontSendNotification); };
            addAndMakeVisible(b);
        }
        const Control controls[] = {
            {0,"deep","Deeper, same notes"}, {0,"tune","Fixes off-key notes"}, {0,"speed","Right = robotic"}, {0,"drive","Distortion"}, {0,"comp","Evens volume"},
            {0,"air","Brightness"}, {0,"warmth","Body"}, {0,"reverb","Space"}, {0,"delay","Echo"},
            {0,"drop","Changes your notes"},
            {1,"lead","Your main voice"}, {1,"dbl","Second take"}, {1,"octDown","Octave below"}, {1,"octUp","Octave above"},
            {1,"third","Sweet harmony"}, {1,"fifth","Big harmony"}, {1,"spread","Left to right"},
            {2,"adLow","Octave below"}, {2,"adHigh","Octave above"}, {2,"adPhone","Thin, far away"}, {2,"adGrit","Distortion"},
            {2,"adEcho","Repeats"}, {2,"adRoom","Space"}, {2,"adPan","Where it sits"}, {2,"adVol","How loud"},
            {3,"lowCut","Removes thumps"}, {3,"presence","Pushes forward"}, {3,"deess","Tames S sounds"}, {3,"gate","Cuts noise"},
            {3,"highCut","Left = muffled"}, {3,"crush","Low-bit crunch"}, {3,"grain","Old sampler"}, {3,"clip","Blown out"},
            {3,"wobble","Warped tape"}, {3,"hiss","Tape noise"}, {3,"crackle","Record pops"}, {3,"chorus","Shimmer"},
            {3,"phaser","Swirl"}, {3,"tremolo","Shaky"}, {3,"echoTime","Echo gap"}, {3,"echoRepeat","Echo length"},
            {3,"roomSize","Room to hall"}, {3,"loud","Final loudness"}, {3,"output","Volume"} };
        for (auto& c : controls) {
            auto* k = knobs.add(new Knob());
            k->page = c.page;
            k->slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            k->slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
            k->slider.setPopupDisplayEnabled(true, false, this);
            k->label.setText(proc.state.getParameter(c.id)->getName(30), juce::dontSendNotification);
            k->hint.setText(c.hint, juce::dontSendNotification);
            k->hint.setColour(juce::Label::textColourId, retro::cyan.withAlpha(0.6f));
            for (auto* l : {&k->label, &k->hint}) l->setJustificationType(juce::Justification::centred);
            k->link = std::make_unique<APVTS::SliderAttachment>(proc.state, c.id, k->slider);
            addChildComponent(k->slider);
            addChildComponent(k->label);
            addChildComponent(k->hint);
        }
        addChildComponent(painter);
        const char* ids[] = {"key", "scale", "distType"};
        juce::ComboBox* boxes[] = {&key, &scale, &dist};
        for (int i = 0; i < 3; ++i) {
            boxes[i]->addItemList(choicesFor(ids[i]), 1);
            links[i] = std::make_unique<APVTS::ComboBoxAttachment>(proc.state, ids[i], *boxes[i]);
            addAndMakeVisible(boxes[i]);
        }
        adlib.setClickingTogglesState(true);
        adlib.setColour(juce::TextButton::buttonOnColourId, look.accent);
        adlibLink = std::make_unique<APVTS::ButtonAttachment>(proc.state, "adlib", adlib);
        addChildComponent(adlib);

        voice.setClickingTogglesState(true);
        voice.onClick = [this] { input.setVisible(voice.getToggleState()); reply.setVisible(voice.getToggleState()); resized(); };
        addAndMakeVisible(voice);
        input.setTextToShowWhenEmpty("Type or dictate: \"make it deeper\", \"add harmony\", \"lil peep\"", juce::Colours::grey);
        input.onReturnKey = [this] {
            reply.setText(proc.command(input.getText()), juce::dontSendNotification);
            input.clear();
        };
        addChildComponent(input);
        const bool mac = (juce::SystemStats::getOperatingSystemType() & juce::SystemStats::MacOSX) != 0;
        reply.setText(juce::String("To talk: click the box, ") + (mac ? "start Mac Dictation" : "press Windows key + H")
                      + ", speak, then press Enter.", juce::dontSendNotification);
        addChildComponent(reply);
        setSize(960, 700);
        show(0);
        startTimerHz(20);
    }
    ~Editor() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override {
        g.fillAll(retro::ink);
        g.setGradientFill({juce::Colour(0xff3a0f45), 0, 0, retro::ink, 0, 260, false});
        g.fillRect(0, 0, getWidth(), 260);
        // neon horizon grid
        g.setColour(retro::pink.withAlpha(0.13f));
        for (int i = -12; i <= 12; ++i)
            g.drawLine(getWidth() * 0.5f + i * 24.0f, getHeight() * 0.55f, getWidth() * 0.5f + i * 130.0f, (float) getHeight(), 1.0f);
        for (float t = 0.05f; t < 1.0f; t *= 1.35f)
            g.fillRect(0.0f, getHeight() * (0.55f + 0.45f * t), (float) getWidth(), 1.0f);

        g.setFont(retro::font(30.0f)); // offset colours, like a worn VHS title
        g.setColour(retro::cyan);  g.drawText("VOCALBUDDY", 18, 9, 260, 36, juce::Justification::centredLeft);
        g.setColour(retro::pink);  g.drawText("VOCALBUDDY", 22, 11, 260, 36, juce::Justification::centredLeft);
        g.setColour(retro::cream); g.drawText("VOCALBUDDY", 20, 10, 260, 36, juce::Justification::centredLeft);

        drawReel(g, 300.0f); drawReel(g, 350.0f); // tape reels spin while you sing

        const float hz = proc.heardHz.load();
        juce::String note = "--";
        if (hz > 0) {
            const int n = vb::snapNote(69 + 12 * std::log2(hz / 440.0f), key.getSelectedItemIndex(), scale.getSelectedItemIndex());
            note = juce::MidiMessage::getMidiNoteName(n, true, true, 4);
        }
        g.setColour(juce::Colours::black); g.fillRect(600, 12, 110, 32);
        g.setColour(retro::cyan); g.drawRect(600, 12, 110, 32);
        g.setFont(retro::font(18.0f)); g.drawText("NOTE " + note, 600, 12, 110, 32, juce::Justification::centred);

        const int lit = juce::roundToInt(juce::jlimit(0.0f, 1.0f, meter) * 20);
        for (int i = 0; i < 20; ++i) { // VU meter
            const auto colour = i < 13 ? retro::cyan : i < 17 ? juce::Colour(0xffffd23f) : retro::pink;
            g.setColour(i < lit ? colour : colour.withAlpha(0.15f));
            g.fillRect(730 + i * 10, 18, 7, 20);
        }
    }
    void paintOverChildren(juce::Graphics& g) override { // CRT scanlines
        g.setColour(juce::Colours::black.withAlpha(0.14f));
        for (int y = 0; y < getHeight(); y += 3) g.fillRect(0, y, getWidth(), 1);
    }
    void drawReel(juce::Graphics& g, float x) {
        const juce::Point<float> c {x, 28.0f};
        g.setColour(retro::cream); g.drawEllipse(x - 18, 10, 36, 36, 2);
        for (int i = 0; i < 3; ++i)
            g.drawLine({c, c.getPointOnCircumference(15, spin + i * juce::MathConstants<float>::twoPi / 3)}, 3);
        g.setColour(retro::pink); g.fillEllipse(x - 5, 23, 10, 10);
    }
    void resized() override {
        auto area = getLocalBounds().reduced(16);
        area.removeFromTop(40);
        auto top = area.removeFromTop(34);
        key.setBounds(top.removeFromLeft(90).reduced(3));
        scale.setBounds(top.removeFromLeft(120).reduced(3));
        dist.setBounds(top.removeFromLeft(120).reduced(3));
        voice.setBounds(top.removeFromRight(200).reduced(3));
        auto rows = area.removeFromTop(page == 4 ? 0 : 72);
        const int perRow = (buttons.size() + 1) / 2, bw = rows.getWidth() / perRow;
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setBounds(juce::Rectangle<int>(rows.getX() + (i % perRow) * bw, rows.getY() + (i / perRow) * 36, bw, 36).reduced(3));
        auto tabRow = area.removeFromTop(44);
        for (auto* t : tabs) t->setBounds(tabRow.removeFromLeft(area.getWidth() / tabs.size()).reduced(3));
        if (voice.getToggleState()) {
            reply.setBounds(area.removeFromBottom(26));
            input.setBounds(area.removeFromBottom(36).reduced(3));
        }
        if (page == 4) { painter.setBounds(area); return; }
        if (page == 2) adlib.setBounds(area.removeFromTop(44).reduced(220, 4));
        const int cols = page == 3 ? 7 : page == 0 ? 5 : 4;
        int count = 0;
        for (auto* k : knobs) if (k->page == page) ++count;
        const int cw = area.getWidth() / cols, ch = area.getHeight() / ((count + cols - 1) / cols);
        int i = 0;
        for (auto* k : knobs) {
            if (k->page != page) continue;
            juce::Rectangle<int> cell(area.getX() + (i % cols) * cw, area.getY() + (i / cols) * ch, cw, ch);
            ++i;
            k->hint.setBounds(cell.removeFromBottom(18));
            k->label.setBounds(cell.removeFromBottom(20));
            k->slider.setBounds(cell.reduced(2));
        }
    }
private:
    void show(int index) {
        page = index;
        for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState(i == page, juce::dontSendNotification);
        for (auto* t : tabs) t->setColour(juce::TextButton::buttonOnColourId, look.accent);
        for (auto* k : knobs)
            for (auto* c : std::initializer_list<juce::Component*>{&k->slider, &k->label, &k->hint}) c->setVisible(k->page == page);
        adlib.setVisible(page == 2);
        painter.setVisible(page == 4);
        for (auto* b : buttons) b->setVisible(page != 4);
        resized();
    }
    void timerCallback() override {
        meter = juce::jmax(proc.level.load(), meter * 0.85f);
        spin += meter > 0.01f ? 0.22f : 0.0f;
        adlib.setButtonText(adlib.getToggleState() ? "Ad-lib mode is ON" : "Turn on ad-lib mode");
        repaint(0, 0, getWidth(), 50);
        if (page == 4) painter.tick();
    }
    VocalBuddy& proc;
    Look look;
    PaintView painter;
    juce::OwnedArray<juce::TextButton> tabs, buttons;
    juce::OwnedArray<Knob> knobs;
    juce::ComboBox key, scale, dist;
    std::unique_ptr<APVTS::ComboBoxAttachment> links[3];
    juce::TextButton adlib { "Turn on ad-lib mode" }, voice { "Voice commands (optional)" };
    std::unique_ptr<APVTS::ButtonAttachment> adlibLink;
    juce::TextEditor input;
    juce::Label reply;
    float meter = 0, spin = 0;
    int page = 0;
};

juce::AudioProcessorEditor* VocalBuddy::createEditor() { return new Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VocalBuddy(); }
