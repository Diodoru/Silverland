#include "PluginProcessor.h"

#include "PluginEditor.h"

#include <algorithm>
#include <cmath>
#include <memory>

using silverland::Parameter;

namespace {

const juce::Identifier stateType{"Silverland"};
const juce::Identifier stateVersionProperty{"stateVersion"};
const juce::Identifier cabinetFileProperty{"cabinetFile"};

/// Raise it when the meaning of a saved value changes, and convert older states on load.
constexpr int stateVersion = 1;

/// The version of the plugin that introduced the parameters. JUCE wants it, only AU uses it.
constexpr int versionHint = 1;

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (const auto& spec : silverland::parameterSpecs) {
        const juce::ParameterID id{spec.id, versionHint};
        if (spec.isSwitch) {
            layout.add(std::make_unique<juce::AudioParameterBool>(id, spec.name,
                                                                  spec.defaultValue >= 0.5f));
        } else {
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                id, spec.name, juce::NormalisableRange<float>(spec.minimum, spec.maximum),
                spec.defaultValue,
                juce::AudioParameterFloatAttributes()
                    .withLabel(spec.unit)
                    .withStringFromValueFunction(
                        [](float value, int) { return juce::String(value, 1); })));
        }
    }

    return layout;
}

} // namespace

PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Guitar", juce::AudioChannelSet::mono())
                         .withOutput("Output", juce::AudioChannelSet::stereo())),
      m_parameters(*this, nullptr, stateType, makeLayout()) {
    for (std::size_t i = 0; i < m_values.size(); ++i)
        m_values[i] = m_parameters.getRawParameterValue(silverland::parameterSpecs[i].id);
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
    updateGains();
    m_inputTrim.prepare(sampleRate);
    m_guard.prepare(sampleRate);
    m_cabinet.prepare(sampleRate, m_maximumBlockSize);
    m_output.prepare(sampleRate);
}

void PluginProcessor::reset() {
    updateGains();
    m_inputTrim.reset();
    m_guard.reset();
    m_cabinet.reset();
    m_output.reset();
}

float PluginProcessor::value(Parameter parameter) const noexcept {
    return spec(parameter).sanitise(
        m_values[static_cast<std::size_t>(parameter)]->load(std::memory_order_relaxed));
}

void PluginProcessor::updateGains() noexcept {
    m_inputTrim.setTarget(silverland::decibelsToGain(value(Parameter::inputTrim)));
    m_output.setTarget(silverland::decibelsToGain(value(Parameter::output)));
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const juce::ScopedNoDenormals noDenormals;

    const int length = buffer.getNumSamples();
    if (length == 0 || buffer.getNumChannels() == 0 || m_maximumBlockSize == 0)
        return;

    updateGains();

    // A host should never exceed the block size it announced. If one does, cut the block instead
    // of writing past the end of the convolution buffers.
    float* left = buffer.getWritePointer(0);
    for (int start = 0; start < length; start += m_maximumBlockSize) {
        const int count = std::min(m_maximumBlockSize, length - start);
        processMono({left + start, static_cast<std::size_t>(count)});
    }

    for (int channel = 1; channel < buffer.getNumChannels(); ++channel)
        buffer.copyFrom(channel, 0, buffer, 0, 0, length);
}

void PluginProcessor::processMono(std::span<float> samples) noexcept {
    float peak = 0.0f;
    for (const float sample : samples)
        peak = std::max(peak, std::abs(sample)); // a NaN never wins this comparison
    if (peak > m_inputPeak.load(std::memory_order_relaxed))
        m_inputPeak.store(peak, std::memory_order_relaxed);

    m_inputTrim.process(samples);

    // The amplifier goes here in phase P1b, and is reset when the guard finds a fault.
    [[maybe_unused]] const bool faulty = m_guard.process(samples);

    m_cabinet.process(samples, value(Parameter::cabinet) >= 0.5f, isNonRealtime());
    m_output.process(samples);
    silverland::applyCeiling(samples);
}

double PluginProcessor::getTailLengthSeconds() const {
    return silverland::maximumImpulseResponseSeconds;
}

juce::Result PluginProcessor::loadCabinet(const juce::File& file) {
    const auto result = m_cabinet.load(file);
    if (result.wasOk())
        updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
    return result;
}

void PluginProcessor::useBuiltInCabinet() {
    m_cabinet.useFallback();
    updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true));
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

    const auto state = juce::ValueTree::fromXml(*xml);
    m_parameters.replaceState(state);

    const auto path = state[cabinetFileProperty].toString();
    m_cabinet.restore(juce::File::isAbsolutePath(path) ? juce::File(path) : juce::File());
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() {
    return new PluginEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new PluginProcessor();
}
