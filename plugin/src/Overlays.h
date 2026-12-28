#pragma once

#include "Controls.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

/// A question over the whole window: a title, a text, sometimes a name to type, and two buttons.
/// Drawn in the window itself, because a separate one can open behind the host.
class Question final : public juce::Component {
public:
    Question();

    void askName(const juce::String& title, const juce::String& proposal,
                 std::function<void(const juce::String&)> onAnswer);
    void confirm(const juce::String& title, const juce::String& text, const juce::String& action,
                 std::function<void()> onYes);
    void tell(const juce::String& title, const juce::String& text);

    void paint(juce::Graphics& graphics) override;
    void mouseDown(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;

private:
    void open(const juce::String& title, const juce::String& text, const juce::String& action,
              bool hasName, bool canCancel);
    void accept();

    juce::Rectangle<int> m_box;
    juce::String m_title;
    juce::String m_text;
    juce::TextEditor m_name;
    juce::TextButton m_yes;
    juce::TextButton m_no;
    std::function<void()> m_onYes;
};

/// How to set the audio interface, with a live meter. The steps depend on the interface.
class InputGuide final : public juce::Component {
public:
    explicit InputGuide(PluginProcessor& processor);

    std::function<void()> onSoundCard; // another one was chosen

    void refresh(const PluginProcessor::Levels& levels);
    void paint(juce::Graphics& graphics) override;
    void mouseDown(const juce::MouseEvent& event) override;
    bool keyPressed(const juce::KeyPress& key) override;
    void visibilityChanged() override;

    struct Verdict {
        const char* text;
        juce::Colour colour;
    };
    /// What the last seconds say, and what to do about it.
    [[nodiscard]] Verdict verdict() const;

private:
    void show(silverland::SoundCard card);
    /// The Input belongs to the track: the card may have been chosen on another one.
    [[nodiscard]] bool isInputRight() const;

    PluginProcessor& m_processor;
    silverland::SoundCard m_card = silverland::SoundCard::focusrite;
    juce::Rectangle<int> m_box;
    juce::TextButton m_focusrite;
    juce::TextButton m_steinberg;
    Knob m_input;
    juce::TextButton m_close;
    float m_peak = -100.0f; // the loudest of the last seconds, in dBFS
    int m_ticksSincePeak = 0;
    bool m_hasClipped = false;
};
