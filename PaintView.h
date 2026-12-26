// The Paint tab. Included by Plugin.cpp.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Paint.h"

class PaintView : public juce::Component {
public:
    PaintView(vb::PaintMap& m, const std::array<std::atomic<float>, vb::kCells>& w, const std::atomic<double>& pos)
        : map(m), wave(w), position(pos) {
        for (auto* b : {&back, &forward, &zoom, &follow, &undo, &clear}) addAndMakeVisible(b);
        follow.setClickingTogglesState(true);
        follow.setToggleState(true, juce::dontSendNotification);
        back.onClick = [this] { follow.setToggleState(false, juce::dontSendNotification); first = juce::jmax(0, first - bars); repaint(); };
        forward.onClick = [this] { follow.setToggleState(false, juce::dontSendNotification); first = juce::jmin(200 - bars, first + bars); repaint(); };
        zoom.onClick = [this] {
            bars = bars == 8 ? 1 : bars * 2;
            first = juce::jmin(200 - bars, (first / bars) * bars);
            zoom.setButtonText("Zoom: " + juce::String(bars) + " bar");
            repaint();
        };
        undo.onClick = [this] { if (!history.isEmpty()) { map.load(history[history.size() - 1].toStdString()); history.remove(history.size() - 1); repaint(); } };
        clear.onClick = [this] { remember(); for (auto& c : map.cells) c = 0; repaint(); };
    }

    void tick() {
        const double q = position.load();
        if (follow.getToggleState() && q >= 0)
            first = juce::jlimit(0, 200 - bars, ((int) (q / 4) / bars) * bars);
        repaint();
    }

    void resized() override {
        auto top = getLocalBounds().removeFromTop(28);
        for (auto* b : {&back, &forward, &zoom, &follow, &undo, &clear}) b->setBounds(top.removeFromLeft(b == &zoom ? 150 : 90).reduced(2));
    }

    void paint(juce::Graphics& g) override {
        const auto grid = gridArea(), waveBox = waveArea();
        const int cols = bars * vb::kCellsPerBar, start = first * vb::kCellsPerBar;
        const float cw = grid.getWidth() / (float) cols, rh = grid.getHeight() / (float) vb::kLanes;

        g.setColour(juce::Colours::black);
        g.fillRect(waveBox); g.fillRect(grid);

        g.setColour(juce::Colour(0xff27f5e8)); // waveform fills in as the song plays
        for (int c = 0; c < cols; ++c) {
            const float h = juce::jlimit(0.0f, 1.0f, wave[(size_t) (start + c)].load()) * waveBox.getHeight();
            g.fillRect(waveBox.getX() + c * cw, waveBox.getCentreY() - h / 2, juce::jmax(1.0f, cw - 1), h);
        }

        g.setFont(juce::Font(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 11.0f, juce::Font::bold)));
        for (int lane = 0; lane < vb::kLanes; ++lane) {
            const float y = grid.getY() + lane * rh;
            const auto colour = juce::Colour::fromHSV(std::fmod(0.92f + lane * 0.055f, 1.0f), 0.75f, 1.0f, 1.0f);
            g.setColour(colour);
            g.drawText(vb::laneName(lane), 0, (int) y, 104, (int) rh, juce::Justification::centredLeft);
            const float a = map.amount[(size_t) lane].load();
            g.setColour(colour.withAlpha(0.25f)); g.fillRect(108.0f, y + 3, 50.0f, rh - 6);
            g.setColour(colour); g.fillRect(108.0f, y + 3, 50.0f * a, rh - 6);
            for (int c = 0; c < cols; ++c)
                if ((map.cells[(size_t) (start + c)].load() >> lane) & 1u)
                    g.fillRect(grid.getX() + c * cw, y + 1, cw - 0.5f, rh - 2);
            g.setColour(juce::Colours::white.withAlpha(0.08f));
            g.fillRect((float) grid.getX(), y, (float) grid.getWidth(), 1.0f);
        }
        for (int c = 0; c <= cols; ++c) {
            const bool bar = c % 16 == 0, beat = c % 4 == 0;
            g.setColour(juce::Colours::white.withAlpha(bar ? 0.6f : beat ? 0.25f : 0.07f));
            g.fillRect(grid.getX() + c * cw, (float) waveBox.getY(), 1.0f, (float) (grid.getBottom() - waveBox.getY()));
            if (bar && c < cols) {
                g.setColour(juce::Colours::white);
                g.drawText(juce::String(first + c / 16 + 1), (int) (grid.getX() + c * cw) + 3, waveBox.getY(), 40, 12, juce::Justification::left);
            }
        }
        const double cell = position.load() * 4 - start;
        if (cell >= 0 && cell < cols) {
            g.setColour(juce::Colours::yellow);
            g.fillRect((float) (grid.getX() + cell * cw), (float) waveBox.getY(), 2.0f, (float) (grid.getBottom() - waveBox.getY()));
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        const int lane = laneAt(e.y);
        setting = lane >= 0 && e.x >= 108 && e.x < 158;
        dragLane = lane;
        if (setting) { setAmount(e.x); return; }
        painting = lane >= 0 && e.x >= gridArea().getX();
        if (!painting) return;
        remember();
        erase = e.mods.isRightButtonDown();
        lastCell = cellAt(e.x);
        map.set(lastCell, dragLane, !erase);
        repaint();
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (setting) { setAmount(e.x); return; }
        if (!painting) return;
        const int cell = cellAt(e.x); // the stroke stays on the row where it began
        for (int c = juce::jmin(cell, lastCell); c <= juce::jmax(cell, lastCell); ++c) map.set(c, dragLane, !erase);
        lastCell = cell;
        repaint();
    }

private:
    juce::Rectangle<int> waveArea() const { return {162, 32, getWidth() - 162, 48}; }
    juce::Rectangle<int> gridArea() const { return {162, 82, getWidth() - 162, getHeight() - 82}; }
    int laneAt(int y) const {
        const auto g = gridArea();
        return y >= g.getY() && y < g.getBottom() ? juce::jmin(vb::kLanes - 1, (y - g.getY()) * vb::kLanes / g.getHeight()) : -1;
    }
    int cellAt(int x) const {
        const auto g = gridArea();
        const int cols = bars * vb::kCellsPerBar;
        return first * vb::kCellsPerBar + juce::jlimit(0, cols - 1, (int) ((x - g.getX()) * (double) cols / g.getWidth()));
    }
    void setAmount(int x) { map.amount[(size_t) dragLane] = juce::jlimit(0.05f, 1.0f, (x - 108) / 50.0f); repaint(); }
    void remember() { history.add(juce::String(map.save())); if (history.size() > 50) history.remove(0); }

    vb::PaintMap& map;
    const std::array<std::atomic<float>, vb::kCells>& wave;
    const std::atomic<double>& position;
    juce::TextButton back {"< Back"}, forward {"Next >"}, zoom {"Zoom: 4 bar"}, follow {"Follow"}, undo {"Undo"}, clear {"Clear all"};
    juce::StringArray history;
    int first = 0, bars = 4, lastCell = 0, dragLane = 0;
    bool painting = false, erase = false, setting = false;
};
