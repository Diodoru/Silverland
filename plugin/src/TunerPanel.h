#pragma once

#include "PluginProcessor.h"
#include "silverland/dsp/PitchDetector.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <vector>

/// The tuner: a dial with a needle, in the style of the meter of the rack, over the whole window.
/// The output is silent while it is open, unless the player wants to hear.
class TunerPanel final : public juce::Component {
public:
    explicit TunerPanel(PluginProcessor& processor);
    ~TunerPanel() override;

    /// Listens and moves the needle. Called many times per second while it is shown.
    void refresh();

    void paint(juce::Graphics& graphics) override;
    void mouseDown(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void visibilityChanged() override;

    /// What the needle shows, for the tests: the pitch in hertz, or 0.
    [[nodiscard]] double pitch() const { return m_hertz; }

private:
    void listen();
    void moveFork(int steps);
    void paintDial(juce::Graphics& graphics) const;
    void paintVerdict(juce::Graphics& graphics) const;

    PluginProcessor& m_processor;
    silverland::PitchDetector m_detector;
    std::vector<float> m_guitar;

    juce::Rectangle<int> m_box;
    juce::Rectangle<float> m_dial;
    juce::TextButton m_silence;
    juce::TextButton m_lower;
    juce::TextButton m_higher;
    juce::TextButton m_close;

    /// The last pitches: the one in the middle is shown, so that a single mistake is not.
    std::array<double, 3> m_heard{};
    std::size_t m_heardCount = 0;
    int m_ticksWithoutNote = 0;
    double m_hertz = 0.0;
    /// The note on the dial. Half way between two of them, it stays on the former one.
    silverland::Note m_note{};
    bool m_hasNote = false;
    float m_needle = 0.0f; // in cents
};
