#pragma once

#include "AmpLookAndFeel.h"
#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>

/// The front panel of the amplifier above, and below it what belongs to the plugin: input level,
/// starting points, cabinet and output.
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
    struct Switch {
        juce::ToggleButton button;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
    };

    struct Choice {
        juce::ComboBox box;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attachment;
    };

    void add(Knob& knob, silverland::Parameter parameter, const char* help);
    void add(Switch& toggle, silverland::Parameter parameter, const char* help);
    void add(Choice& choice, silverland::Parameter parameter, const char* help);
    void choosePreset();
    void chooseCabinet();
    void timerCallback() override;

    PluginProcessor& m_processor;
    AmpLookAndFeel m_lookAndFeel;
    juce::TooltipWindow m_help{this, 500};

    std::array<Knob, 9> m_ampKnobs;
    std::array<Switch, 3> m_boosts;
    std::array<Switch, 2> m_dirt;

    Knob m_inputTrim;
    Knob m_output;
    Switch m_cabinet;
    Choice m_cabinetModel;
    Choice m_microphone;
    Knob m_microphonePosition;
    juce::ComboBox m_presets;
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
