#pragma once

#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

/// A plain panel: knobs, an impulse response button, an input level bar and two clipping lights.
/// The real front panel waits for the sound to be approved.
class PluginEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PluginEditor(PluginProcessor& processor);
    ~PluginEditor() override;

    void paint(juce::Graphics& graphics) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& event) override;

private:
    struct Knob {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void addKnob(Knob& knob, silverland::Parameter parameter);
    void chooseCabinet();
    void timerCallback() override;

    PluginProcessor& m_processor;
    juce::LookAndFeel_V4 m_lookAndFeel;

    Knob m_inputTrim;
    Knob m_output;
    juce::ToggleButton m_cabinetSwitch;
    juce::AudioProcessorValueTreeState::ButtonAttachment m_cabinetAttachment;
    juce::TextButton m_loadButton;
    juce::TextButton m_builtInButton;
    juce::Label m_cabinetName;
    std::unique_ptr<juce::FileChooser> m_fileChooser;

    juce::Rectangle<int> m_meterArea;
    float m_inputLevel = 0.0f;
    bool m_inputClipped = false;
    bool m_outputClipped = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};
