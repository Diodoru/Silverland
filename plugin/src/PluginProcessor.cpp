#include "PluginProcessor.h"

#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

using silverland::Parameter;

namespace {

const juce::Identifier stateType{"Silverland"};
const juce::Identifier stateVersionProperty{"stateVersion"};
const juce::Identifier cabinetFileProperty{"cabinetFile"};

/// Raise it when the meaning of a saved value changes, and convert older states on load.
constexpr int stateVersion = 1;

constexpr int cabinetChecksPerSecond = 15;

/// The version of the plugin that introduced the parameters. JUCE wants it, only AU uses it.
constexpr int versionHint = 1;

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (const auto& spec : silverland::parameterSpecs) {
        const juce::ParameterID id{spec.id, versionHint};
        if (spec.kind == silverland::ParameterSpec::Kind::toggle) {
            layout.add(std::make_unique<juce::AudioParameterBool>(id, spec.name,
                                                                  spec.defaultValue >= 0.5f));
        } else if (spec.kind == silverland::ParameterSpec::Kind::choice) {
            juce::StringArray names;
            for (const char* name : spec.choices)
                names.add(juce::String::fromUTF8(name));
            layout.add(std::make_unique<juce::AudioParameterChoice>(
                id, spec.name, names, static_cast<int>(spec.defaultValue),
                juce::AudioParameterChoiceAttributes().withAutomatable(spec.isAutomatable)));
        } else {
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                id, spec.name, juce::NormalisableRange<float>(spec.minimum, spec.maximum),
                spec.defaultValue,
                juce::AudioParameterFloatAttributes()
                    .withLabel(spec.unit)
                    .withAutomatable(spec.isAutomatable)
                    .withStringFromValueFunction(
                        [](float value, int) { return juce::String(value, 1); })));
        }
    }

    return layout;
}

/// Brings the saved values back into range. A NaN would not reach the sound, but it would be shown
/// to the host and written again at every save. A parameter without a value is one that did not
/// exist when the project was saved: it takes its default.
void sanitise(juce::ValueTree& state) {
    for (const auto& spec : silverland::parameterSpecs) {
        auto child = state.getChildWithProperty("id", spec.id);
        if (!child.isValid())
            continue;
        const float value =
            child.hasProperty("value") ? static_cast<float>(child["value"]) : spec.defaultValue;
        child.setProperty("value", static_cast<double>(spec.sanitise(value)), nullptr);
    }
}

/// Fills the channels from `first` on with the left one.
void spreadLeft(juce::AudioBuffer<float>& buffer, int first) {
    for (int channel = first; channel < buffer.getNumChannels(); ++channel)
        buffer.copyFrom(channel, 0, buffer, 0, 0, buffer.getNumSamples());
}

} // namespace

PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Guitar", juce::AudioChannelSet::mono())
                         .withOutput("Output", juce::AudioChannelSet::stereo())),
      m_parameters(*this, nullptr, stateType, makeLayout()) {
    for (std::size_t i = 0; i < m_values.size(); ++i)
        m_values[i] = m_parameters.getRawParameterValue(silverland::parameterSpecs[i].id);
    startTimerHz(cabinetChecksPerSecond);
}

PluginProcessor::~PluginProcessor() {
    stopTimer();
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    const auto isMonoOrStereo = [](const juce::AudioChannelSet& set) {
        return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    };
    return isMonoOrStereo(layout.getMainInputChannelSet()) &&
           isMonoOrStereo(layout.getMainOutputChannelSet());
}

void PluginProcessor::prepareToPlay(double sampleRate, int maximumBlockSize) {
    m_maximumBlockSize = std::max(maximumBlockSize, 1);
    updateControls();
    m_inputTrim.prepare(sampleRate);
    m_inputGuard.prepare(sampleRate);
    m_amplifier.prepare(sampleRate);
    m_guard.prepare(sampleRate);
    m_cabinet.follow(cabinetSettings());
    m_cabinet.prepare(sampleRate, m_maximumBlockSize, isOn(Parameter::cabinet));
    m_output.prepare(sampleRate);
    m_wasBypassed = false;
}

void PluginProcessor::reset() {
    updateControls();
    m_inputTrim.reset();
    m_inputGuard.reset();
    m_amplifier.reset();
    m_guard.reset();
    m_cabinet.reset(isOn(Parameter::cabinet));
    m_output.reset();
}

float PluginProcessor::value(Parameter parameter) const noexcept {
    return spec(parameter).sanitise(
        m_values[static_cast<std::size_t>(parameter)]->load(std::memory_order_relaxed));
}

bool PluginProcessor::isOn(Parameter parameter) const noexcept {
    return value(parameter) >= 0.5f;
}

silverland::CabinetSettings PluginProcessor::cabinetSettings() const noexcept {
    const auto choice = [this](Parameter parameter) {
        return static_cast<int>(value(parameter) + 0.5f);
    };
    return {static_cast<silverland::CabinetModel>(choice(Parameter::cabinetModel)),
            static_cast<silverland::Microphone>(choice(Parameter::microphone)),
            value(Parameter::microphonePosition)};
}

/// The knobs of the cabinet can move from any thread, the audio thread included. The cabinet is
/// computed here, on the message thread.
void PluginProcessor::timerCallback() {
    m_cabinet.follow(cabinetSettings());
}

void PluginProcessor::updateControls() noexcept {
    m_inputTrim.setTarget(silverland::decibelsToGain(value(Parameter::inputTrim)));
    m_output.setTarget(silverland::decibelsToGain(value(Parameter::output)));
    m_amplifier.setControls({.volume = value(Parameter::volume),
                             .treble = value(Parameter::treble),
                             .middle = value(Parameter::middle),
                             .bass = value(Parameter::bass),
                             .presence = value(Parameter::presence),
                             .master = value(Parameter::master),
                             .bright = isOn(Parameter::bright),
                             .midBoost = isOn(Parameter::midBoost),
                             .deep = isOn(Parameter::deep),
                             .dirtyPreamp = isOn(Parameter::dirtyPreamp),
                             .dirtyPower = isOn(Parameter::dirtyPower),
                             .reverb = value(Parameter::reverb),
                             .dwell = value(Parameter::dwell),
                             .sag = value(Parameter::sag)});
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const juce::ScopedNoDenormals noDenormals;

    const int length = buffer.getNumSamples();
    if (length == 0 || buffer.getNumChannels() == 0 || m_maximumBlockSize == 0)
        return;

    // Nothing ran during the bypass: without this, the last notes played before it would come out.
    if (std::exchange(m_wasBypassed, false))
        reset();

    updateControls();

    // A host should never exceed the block size it announced. If one does, cut the block instead
    // of writing past the end of the convolution buffers.
    float* left = buffer.getWritePointer(0);
    for (int start = 0; start < length; start += m_maximumBlockSize) {
        const int count = std::min(m_maximumBlockSize, length - start);
        processMono({left + start, static_cast<std::size_t>(count)});
    }

    spreadLeft(buffer, 1);
}

void PluginProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    m_wasBypassed = true;
    // The default version would leave the right side silent, since the guitar comes in mono. A
    // stereo input goes through as it is.
    if (const int inputs = getMainBusNumInputChannels(); inputs > 0)
        spreadLeft(buffer, inputs);
}

void PluginProcessor::processMono(std::span<float> samples) noexcept {
    float peak = 0.0f;
    for (const float sample : samples)
        peak = std::max(peak, std::abs(sample)); // a NaN never wins this comparison
    if (peak > m_inputPeak.load(std::memory_order_relaxed))
        m_inputPeak.store(peak, std::memory_order_relaxed);

    m_inputTrim.process(samples);

    // The first guard keeps a broken input away from the capacitors of the amplifier, which would
    // take a long time to recover. The second one is for the amplifier itself.
    [[maybe_unused]] const bool brokenInput = m_inputGuard.process(samples);
    m_amplifier.process(samples);
    if (m_guard.process(samples))
        m_amplifier.reset();

    m_cabinet.process(samples, isOn(Parameter::cabinet), isNonRealtime());
    m_output.process(samples);
    if (silverland::applyCeiling(samples))
        m_outputClipped.store(true, std::memory_order_relaxed);
}

double PluginProcessor::getTailLengthSeconds() const {
    // The springs ring for some 3 seconds. The host must not cut them at the end of a render.
    return silverland::maximumImpulseResponseSeconds + 4.0;
}

juce::Result PluginProcessor::loadCabinet(const juce::File& file) {
    const auto result = m_cabinet.load(file);
    if (result.wasOk())
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return result;
}

void PluginProcessor::useBuiltInCabinet() {
    m_cabinet.useBuiltIn(cabinetSettings());
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
}

void PluginProcessor::apply(const silverland::Preset& preset) {
    const auto set = [this](std::size_t index, float value) {
        auto* parameter = m_parameters.getParameter(silverland::parameterSpecs[index].id);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
        parameter->endChangeGesture();
    };
    set(static_cast<std::size_t>(Parameter::output), preset.output);
    for (std::size_t i = 0; i < preset.values.size(); ++i)
        set(silverland::Preset::firstParameter + i, preset.values[i]);
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destination) {
    auto state = m_parameters.copyState();
    state.setProperty(stateVersionProperty, stateVersion, nullptr);
    state.setProperty(cabinetFileProperty, m_cabinet.file().getFullPathName(), nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destination);
}

void PluginProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || !xml->hasTagName(stateType))
        return;

    auto state = juce::ValueTree::fromXml(*xml);
    sanitise(state);
    m_parameters.replaceState(state);

    const auto path = state[cabinetFileProperty].toString();
    m_cabinet.restore(juce::File::isAbsolutePath(path) ? juce::File(path) : juce::File(),
                      cabinetSettings());
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() {
    return new PluginEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new PluginProcessor();
}
