#pragma once

#include "CabinetSlot.h"
#include "PresetLibrary.h"
#include "silverland/dsp/Amplifier.h"
#include "silverland/dsp/FaultGuard.h"
#include "silverland/dsp/Panel.h"
#include "silverland/dsp/SmoothedGain.h"
#include "silverland/dsp/StudioReverb.h"
#include "silverland/dsp/TapeEcho.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <vector>

/// The VST3 shell. The guitar is mono: the left input goes through the amplifier and its cabinet,
/// then becomes stereo in the echo and the reverb.
class PluginProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    explicit PluginProcessor(const juce::File& presetFolder = PresetLibrary::defaultFolder());
    ~PluginProcessor() override;

    void prepareToPlay(double sampleRate, int maximumBlockSize) override;
    void releaseResources() override {}
    void reset() override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    void processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    bool isBusesLayoutSupported(const BusesLayout& layout) const override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    void getStateInformation(juce::MemoryBlock& destination) override;
    void setStateInformation(const void* data, int size) override;

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    // For the editor, on the message thread.

    juce::AudioProcessorValueTreeState& parameters() { return m_parameters; }
    PresetLibrary& presets() { return m_presets; }

    /// Loudest levels since the last call. 1 is full scale.
    struct Levels {
        float input; // after the input knob
        float output;
        float echo;
        bool interfaceClipped; // the converter itself, before the input knob
        bool outputClipped;
    };
    Levels takeLevels() noexcept;

    /// The tempo of the host, or 0 if it does not give any.
    double tempo() const noexcept { return m_tempo.load(std::memory_order_relaxed); }

    /// The last size of the window, kept in the project.
    std::atomic<int> editorWidth{0};

private:
    silverland::Panel panel() const noexcept;
    void timerCallback() override;
    void updateControls() noexcept;
    void raiseCurtain() noexcept;
    void processStereo(std::span<float> left, std::span<float> right) noexcept;

    juce::AudioProcessorValueTreeState m_parameters;
    std::array<std::atomic<float>*, silverland::parameterCount> m_values{};
    PresetLibrary m_presets;

    silverland::SmoothedGain m_inputTrim;
    silverland::FaultGuard m_inputGuard;
    silverland::Amplifier m_amplifier;
    silverland::FaultGuard m_guard;
    CabinetSlot m_cabinet;
    silverland::TapeEcho m_echo;
    silverland::StudioReverb m_reverb;
    std::array<silverland::FaultGuard, 2> m_effectGuards;
    /// Falls while another sound is being chosen. Behind it the whole chain starts afresh: the tail
    /// and the levels of the two sounds never mix.
    silverland::SmoothedGain m_curtain;
    float m_curtainGain = 1.0f;
    bool m_soundIsChanging = false;
    silverland::SmoothedGain m_output;

    int m_maximumBlockSize = 0;
    std::vector<float> m_right; // when the output is mono
    bool m_wasBypassed = false;

    std::atomic<double> m_tempo{0.0};
    std::atomic<float> m_inputPeak{0.0f};
    std::atomic<float> m_outputPeak{0.0f};
    std::atomic<float> m_echoPeak{0.0f};
    std::atomic<bool> m_interfaceClipped{false};
    std::atomic<bool> m_outputClipped{false};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};
