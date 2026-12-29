#pragma once

#include "CabinetSlot.h"
#include "PresetLibrary.h"
#include "silverland/dsp/Amplifier.h"
#include "silverland/dsp/FaultGuard.h"
#include "silverland/dsp/NoiseGate.h"
#include "silverland/dsp/Panel.h"
#include "silverland/dsp/SmoothedGain.h"
#include "silverland/dsp/SoundCard.h"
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

    /// The audio interface of this computer. It is kept beside the presets and not in the project,
    /// which only holds the Input.
    [[nodiscard]] silverland::SoundCard soundCard() const;
    /// Remembers it, and turns the Input to the right place.
    void chooseSoundCard(silverland::SoundCard card);

    /// Without a host, nobody chooses the input: the plugin takes the one of the audio interface.
    [[nodiscard]] static bool isStandalone() {
        return juce::PluginHostType::getPluginLoadedAs() == wrapperType_Standalone;
    }

    static constexpr float lowestFork = 425.0f;
    static constexpr float highestFork = 455.0f;

    /// Loudest levels since the last call. 1 is full scale.
    struct Levels {
        float input; // after the input knob
        float output;
        float echo;
        bool interfaceClipped; // the converter itself, before the input knob
        bool outputClipped;
        bool gateIsClosed; // at this moment
    };
    Levels takeLevels() noexcept;

    /// The tempo of the host, or 0 if it does not give any.
    double tempo() const noexcept { return m_tempo.load(std::memory_order_relaxed); }

    /// The tuner listens to the guitar before the pedals, and may silence the output meanwhile.
    void setTuner(bool isOpen, bool isSilent) noexcept;
    /// Copies the last `seconds` of the guitar. Returns the sample rate, or 0 if there is not
    /// enough yet.
    double copyGuitar(std::vector<float>& destination, double seconds);

    /// The last size of the window, and the A of the tuner in hertz, kept in the project.
    std::atomic<int> editorWidth{0};
    std::atomic<float> tuningFork{440.0f};

private:
    silverland::Panel panel() const noexcept;
    void timerCallback() override;
    juce::File soundCardFile() const;
    void turnInputFor(silverland::SoundCard card);
    void updateControls() noexcept;
    void raiseCurtain() noexcept;
    void remember(std::span<const float> guitar) noexcept;
    void processStereo(std::span<float> left, std::span<float> right) noexcept;

    juce::AudioProcessorValueTreeState m_parameters;
    std::array<std::atomic<float>*, silverland::parameterCount> m_values{};
    PresetLibrary m_presets;
    /// The guitar input of the UR12 is the second one.
    std::atomic<bool> m_takesSecondInput{false};

    silverland::SmoothedGain m_inputTrim;
    silverland::FaultGuard m_inputGuard;
    silverland::NoiseGate m_gate;
    silverland::PedalBoard m_pedals;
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
    bool m_hasPlayed = false; // since it was prepared
    silverland::SmoothedGain m_output;

    /// What the tuner hears: a ring written by the audio thread and read by the window. Longer than
    /// what is read at once, so that the writer never catches up with the reader.
    static constexpr std::size_t guitarLength = std::size_t{1} << 16;
    std::vector<std::atomic<float>> m_guitar = std::vector<std::atomic<float>>(guitarLength);
    std::atomic<std::size_t> m_guitarWritten{0};
    std::atomic<bool> m_tunerIsOpen{false};
    // For the window only.
    std::size_t m_guitarStart = 0;
    std::size_t m_guitarRead = 0;
    int m_readsWithoutSound = 0;
    std::atomic<bool> m_tunerIsSilent{false};
    silverland::SmoothedGain m_tunerGain;

    int m_maximumBlockSize = 0;
    std::vector<float> m_right; // when the output is mono
    bool m_wasBypassed = false;

    std::atomic<double> m_tempo{0.0};
    std::atomic<float> m_inputPeak{0.0f};
    std::atomic<float> m_outputPeak{0.0f};
    std::atomic<float> m_echoPeak{0.0f};
    std::atomic<bool> m_interfaceClipped{false};
    std::atomic<bool> m_outputClipped{false};
    std::atomic<bool> m_gateIsClosed{false};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};
