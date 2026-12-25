#pragma once

#include "CabinetSlot.h"
#include "silverland/dsp/Amplifier.h"
#include "silverland/dsp/FaultGuard.h"
#include "silverland/dsp/Parameters.h"
#include "silverland/dsp/Presets.h"
#include "silverland/dsp/SmoothedGain.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

/// The VST3 shell. The guitar is mono: the left input goes through the chain, and the result is
/// copied to both outputs.
class PluginProcessor final : public juce::AudioProcessor, private juce::Timer {
public:
    PluginProcessor();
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
    const CabinetSlot& cabinet() const { return m_cabinet; }
    juce::Result loadCabinet(const juce::File& file);
    void useBuiltInCabinet();
    void apply(const silverland::Preset& preset);

    /// The highest input level since the last call, before any gain. 1 is the clipping point of
    /// the audio interface.
    float takeInputPeak() noexcept { return m_inputPeak.exchange(0.0f); }

    /// True if the output has hit the ceiling since the last call.
    bool takeOutputClipped() noexcept { return m_outputClipped.exchange(false); }

private:
    float value(silverland::Parameter parameter) const noexcept;
    bool isOn(silverland::Parameter parameter) const noexcept;
    silverland::CabinetSettings cabinetSettings() const noexcept;
    void timerCallback() override;
    void updateControls() noexcept;
    void processMono(std::span<float> samples) noexcept;

    juce::AudioProcessorValueTreeState m_parameters;
    std::array<std::atomic<float>*, silverland::parameterSpecs.size()> m_values{};

    silverland::SmoothedGain m_inputTrim;
    silverland::FaultGuard m_inputGuard;
    silverland::Amplifier m_amplifier;
    silverland::FaultGuard m_guard;
    CabinetSlot m_cabinet;
    silverland::SmoothedGain m_output;

    int m_maximumBlockSize = 0;
    bool m_wasBypassed = false;
    std::atomic<float> m_inputPeak{0.0f};
    std::atomic<bool> m_outputClipped{false};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};
