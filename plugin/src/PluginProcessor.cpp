#include "PluginProcessor.h"

#include "PluginEditor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <utility>

using silverland::Panel;
using silverland::Parameter;
using silverland::ParameterSpec;
using silverland::SoundCard;

namespace {

const juce::Identifier stateType{"Silverland"};
const juce::Identifier stateVersionProperty{"stateVersion"};
const juce::Identifier presetProperty{"preset"};
const juce::Identifier editorWidthProperty{"editorWidth"};
const juce::Identifier tuningForkProperty{"tuningFork"};

/// Raise it when the meaning of a saved value changes, and convert older states on load.
/// 2: one Dirty switch instead of two; no more presence, sag, choice of cabinet or file.
/// 3: the springs of the amplifier are a mode of the reverb in the rack.
constexpr int stateVersion = 3;

constexpr int microphoneChecksPerSecond = 15;

/// What the file of the audio interface says. Anything else is a Focusrite.
constexpr const char* steinbergUr12Name = "steinberg-ur12";
constexpr const char* focusriteName = "focusrite";

/// The version of the plugin that introduced the parameters. JUCE wants it, only AU uses it.
constexpr int versionHint = 1;

/// Just under full scale: a converter that clips stays at its highest code, a hair below 1.
constexpr float clippingLevel = 0.999f;

/// The curtain is down: 40 dB lower, after 50 ms.
constexpr float curtainDown = 0.01f;

juce::AudioProcessorValueTreeState::ParameterLayout makeLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    for (const auto& spec : silverland::parameterSpecs) {
        const juce::ParameterID id{spec.id, versionHint};
        switch (spec.kind) {
        case ParameterSpec::Kind::toggle:
            layout.add(std::make_unique<juce::AudioParameterBool>(id, spec.name,
                                                                  spec.defaultValue >= 0.5f));
            break;
        case ParameterSpec::Kind::choice: {
            juce::StringArray names;
            for (const char* name : spec.choices)
                names.add(juce::String::fromUTF8(name));
            layout.add(std::make_unique<juce::AudioParameterChoice>(
                id, spec.name, names, static_cast<int>(spec.defaultValue)));
            break;
        }
        case ParameterSpec::Kind::knob: {
            const bool isGate = &spec == &silverland::spec(Parameter::gate);
            juce::NormalisableRange<float> range(spec.minimum, spec.maximum);
            if (spec.centre > 0.0f)
                range.setSkewForCentre(spec.centre);
            const int decimals = spec.maximum >= 100.0f ? 0 : 1;
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                id, spec.name, range, spec.defaultValue,
                juce::AudioParameterFloatAttributes()
                    .withLabel(spec.unit)
                    // The cabinet is computed on the message thread, now and then: an automation
                    // would not land at the same place in a render.
                    .withAutomatable(&spec != &silverland::spec(Parameter::microphonePosition))
                    .withStringFromValueFunction([decimals, isGate, &spec](float value, int) {
                        if (isGate)
                            return value > spec.minimum ? juce::String(value, 1) + " dB"
                                                        : juce::String::fromUTF8("éteint");
                        return decimals == 0 ? juce::String(juce::roundToInt(value))
                                             : juce::String(value, decimals);
                    })
                    .withValueFromStringFunction([isGate, &spec](const juce::String& text) {
                        return isGate && !text.containsAnyOf("0123456789") ? spec.minimum
                                                                           : text.getFloatValue();
                    })));
            break;
        }
        }
    }

    return layout;
}

/// Brings a saved state to what this version expects. A NaN would not reach the sound, but it would
/// be shown to the host and written again at every save. A parameter without a value is one that
/// did not exist when the project was saved: it takes its default.
void convert(juce::ValueTree& state) {
    const int version = state.getProperty(stateVersionProperty, 1);
    const auto read = [&](const char* id, float fallback) {
        const auto child = state.getChildWithProperty("id", id);
        return child.hasProperty("value") ? static_cast<float>(child["value"]) : fallback;
    };
    const auto write = [&](Parameter parameter, float value) {
        const char* id = silverland::spec(parameter).id;
        auto child = state.getChildWithProperty("id", id);
        if (!child.isValid()) {
            child = juce::ValueTree("PARAM");
            child.setProperty("id", id, nullptr);
            state.appendChild(child, nullptr);
        }
        child.setProperty("value", static_cast<double>(value), nullptr);
    };
    const auto remove = [&](std::initializer_list<const char*> ids) {
        for (const char* id : ids)
            state.removeChild(state.getChildWithProperty("id", id), nullptr);
    };
    if (version < 2) {
        const bool wasDirty =
            read("dirty_preamp", 0.0f) >= 0.5f || read("dirty_power", 0.0f) >= 0.5f;
        write(Parameter::dirty, wasDirty ? 1.0f : 0.0f);
        remove({"cabinet", "presence", "dirty_preamp", "dirty_power", "sag", "cabinet_model",
                "microphone"});
    }
    if (version < 3) {
        constexpr std::array rack{Parameter::spaceOn,       Parameter::spaceMode,
                                  Parameter::spacePreDelay, Parameter::spaceDecay,
                                  Parameter::spaceLowCut,   Parameter::spaceHighCut,
                                  Parameter::spaceMix};
        Panel panel;
        for (const Parameter parameter : rack)
            panel[parameter] = read(silverland::spec(parameter).id, panel[parameter]);
        panel.moveSpringsToTheRack(read("dwell", 5.0f), read("reverb", 0.0f));
        for (const Parameter parameter : rack)
            write(parameter, panel[parameter]);
        remove({"dwell", "reverb"});
    }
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

float peakOf(std::span<const float> samples) noexcept {
    float peak = 0.0f;
    for (const float sample : samples)
        peak = std::max(peak, std::abs(sample)); // a NaN never wins this comparison
    return peak;
}

void keepHighest(std::atomic<float>& peak, float value) noexcept {
    if (value > peak.load(std::memory_order_relaxed))
        peak.store(value, std::memory_order_relaxed);
}

} // namespace

PluginProcessor::PluginProcessor(const juce::File& presetFolder)
    : AudioProcessor(BusesProperties()
                         .withInput("Guitar", isStandalone() ? juce::AudioChannelSet::stereo()
                                                             : juce::AudioChannelSet::mono())
                         .withOutput("Output", juce::AudioChannelSet::stereo())),
      m_parameters(*this, nullptr, stateType, makeLayout()), m_presets(m_parameters, presetFolder) {
    for (std::size_t i = 0; i < m_values.size(); ++i)
        m_values[i] = m_parameters.getRawParameterValue(silverland::parameterSpecs[i].id);
    m_presets.load(0);
    // A new instance starts right for this computer. A project then brings its own Input.
    if (const auto card = soundCard(); card != SoundCard::focusrite) {
        turnInputFor(card);
        m_takesSecondInput = isStandalone();
    }
    startTimerHz(microphoneChecksPerSecond);
}

PluginProcessor::~PluginProcessor() {
    stopTimer();
}

juce::File PluginProcessor::soundCardFile() const {
    return m_presets.folder().getSiblingFile("sound-card.txt");
}

SoundCard PluginProcessor::soundCard() const {
    return soundCardFile().loadFileAsString().trim() == steinbergUr12Name ? SoundCard::steinbergUr12
                                                                          : SoundCard::focusrite;
}

void PluginProcessor::chooseSoundCard(SoundCard card) {
    // If it cannot be written, the Input is right all the same, but nothing remembers the choice.
    if (const auto file = soundCardFile(); file.getParentDirectory().createDirectory().wasOk())
        file.replaceWithText(card == SoundCard::steinbergUr12 ? steinbergUr12Name : focusriteName);
    m_takesSecondInput = isStandalone() && card == SoundCard::steinbergUr12;
    turnInputFor(card);
}

void PluginProcessor::turnInputFor(SoundCard card) {
    auto* input = m_parameters.getParameter(silverland::spec(Parameter::inputTrim).id);
    input->beginChangeGesture();
    input->setValueNotifyingHost(input->convertTo0to1(silverland::inputTrimFor(card)));
    input->endChangeGesture();
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    const auto isMonoOrStereo = [](const juce::AudioChannelSet& set) {
        return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    };
    return isMonoOrStereo(layout.getMainInputChannelSet()) &&
           isMonoOrStereo(layout.getMainOutputChannelSet());
}

Panel PluginProcessor::panel() const noexcept {
    Panel panel;
    for (std::size_t i = 0; i < m_values.size(); ++i)
        panel.values[i] =
            silverland::parameterSpecs[i].sanitise(m_values[i]->load(std::memory_order_relaxed));
    return panel;
}

void PluginProcessor::updateControls() noexcept {
    const Panel now = panel();
    m_inputTrim.setTarget(silverland::decibelsToGain(now[Parameter::inputTrim]));
    m_gate.setThreshold(now.gateThreshold());
    m_pedals.setControls(now.pedals());
    m_amplifier.setControls(now.amplifier());
    m_echo.setControls(now.echo(tempo()));
    m_reverb.setControls(now.reverb());
    m_output.setTarget(silverland::decibelsToGain(now[Parameter::output]));
}

void PluginProcessor::prepareToPlay(double sampleRate, int maximumBlockSize) {
    m_maximumBlockSize = std::max(maximumBlockSize, 1);
    m_right.assign(static_cast<std::size_t>(m_maximumBlockSize), 0.0f);
    m_cabinet.placeMicrophone(panel()[Parameter::microphonePosition]);
    updateControls();
    m_inputTrim.prepare(sampleRate);
    m_inputGuard.prepare(sampleRate);
    m_gate.prepare(sampleRate);
    m_pedals.prepare(sampleRate);
    m_amplifier.prepare(sampleRate);
    m_guard.prepare(sampleRate);
    m_cabinet.prepare(sampleRate, m_maximumBlockSize);
    m_echo.prepare(sampleRate);
    m_reverb.prepare(sampleRate);
    for (auto& guard : m_effectGuards)
        guard.prepare(sampleRate);
    m_output.prepare(sampleRate);
    m_curtain.prepare(sampleRate);
    m_tunerGain.prepare(sampleRate);
    m_tunerGain.setTarget(1.0f);
    m_tunerGain.reset();
    // Nothing plays yet: a sound chosen before needs no curtain.
    [[maybe_unused]] const bool hadChanged = m_presets.takeSoundChange();
    raiseCurtain();
    m_curtain.reset();
    m_curtainGain = 1.0f;
    m_wasBypassed = false;
    m_hasPlayed = false;
}

void PluginProcessor::raiseCurtain() noexcept {
    m_soundIsChanging = false;
    m_curtain.setTarget(1.0f);
}

void PluginProcessor::reset() {
    updateControls();
    m_inputTrim.reset();
    m_inputGuard.reset();
    m_gate.reset();
    m_pedals.reset();
    m_amplifier.reset();
    m_guard.reset();
    m_cabinet.reset();
    m_echo.reset();
    m_reverb.reset();
    for (auto& guard : m_effectGuards)
        guard.reset();
    m_output.reset();
}

/// The microphone can move from any thread, the audio thread included. The cabinet is computed
/// here, on the message thread.
void PluginProcessor::timerCallback() {
    m_cabinet.placeMicrophone(panel()[Parameter::microphonePosition]);
}

void PluginProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const juce::ScopedNoDenormals noDenormals;

    const int length = buffer.getNumSamples();
    if (length == 0 || buffer.getNumChannels() == 0 || m_maximumBlockSize == 0)
        return;

    double beatsPerMinute = 0.0;
    if (const auto* transport = getPlayHead())
        if (const auto position = transport->getPosition())
            beatsPerMinute = position->getBpm().orFallback(0.0);
    m_tempo.store(beatsPerMinute, std::memory_order_relaxed);

    // Nothing ran during the bypass: without this, the last notes played before it would come out.
    if (std::exchange(m_wasBypassed, false))
        reset();

    const bool hadPlayed = std::exchange(m_hasPlayed, true);
    if (m_presets.takeSoundChange()) {
        if (hadPlayed) {
            m_soundIsChanging = true;
            m_curtain.setTarget(0.0f);
        } else {
            reset(); // nothing rings yet: a render must not begin with the former sound
        }
    }
    // Until the curtain is down, the former sound plays on with its own settings.
    if (m_soundIsChanging && m_curtainGain < curtainDown) {
        reset();
        raiseCurtain();
    }
    if (!m_soundIsChanging)
        updateControls();

    if (m_takesSecondInput.load(std::memory_order_relaxed) && getMainBusNumInputChannels() > 1 &&
        buffer.getNumChannels() > 1)
        buffer.copyFrom(0, 0, buffer, 1, 0, length);

    // A host should never exceed the block size it announced. If one does, cut the block instead
    // of writing past the end of the buffers.
    const bool isStereo = getMainBusNumOutputChannels() > 1 && buffer.getNumChannels() > 1;
    for (int start = 0; start < length; start += m_maximumBlockSize) {
        const auto count = static_cast<std::size_t>(std::min(m_maximumBlockSize, length - start));
        const std::span left{buffer.getWritePointer(0) + start, count};
        const std::span right = isStereo ? std::span{buffer.getWritePointer(1) + start, count}
                                         : std::span{m_right}.first(count);
        processStereo(left, right);
        if (!isStereo)
            for (std::size_t i = 0; i < count; ++i)
                left[i] = (left[i] + right[i]) / 2;
    }
    for (int channel = isStereo ? 2 : 1; channel < buffer.getNumChannels(); ++channel)
        buffer.clear(channel, 0, length);
}

void PluginProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    m_wasBypassed = true;
    m_gateIsClosed.store(false, std::memory_order_relaxed);
    // The default version would leave the right side silent, since the guitar comes in mono. A
    // stereo input goes through as it is.
    if (const int inputs = getMainBusNumInputChannels(); inputs > 0)
        spreadLeft(buffer, inputs);
}

void PluginProcessor::processStereo(std::span<float> left, std::span<float> right) noexcept {
    if (peakOf(left) >= clippingLevel)
        m_interfaceClipped.store(true, std::memory_order_relaxed);

    // The first guard keeps a broken input away from the capacitors of the amplifier, which would
    // take a long time to recover. The second one is for the amplifier itself.
    m_inputTrim.process(left);
    [[maybe_unused]] const bool brokenInput = m_inputGuard.process(left);
    keepHighest(m_inputPeak, peakOf(left));
    remember(left);
    // Before the pedals, which would raise the hum, and before the echo, whose tail goes on.
    m_gate.process(left);
    m_gateIsClosed.store(m_gate.isClosed(), std::memory_order_relaxed);
    m_pedals.process(left);
    m_amplifier.process(left);
    if (m_guard.process(left)) {
        m_pedals.reset();
        m_amplifier.reset();
    }
    m_cabinet.process(left, isNonRealtime());

    std::ranges::copy(left, right.begin());
    m_echo.process(left, right);
    keepHighest(m_echoPeak, peakOf(left));
    m_reverb.process(left, right);
    // Their loops would keep a broken value for ever.
    const bool leftIsBroken = m_effectGuards[0].process(left);
    const bool rightIsBroken = m_effectGuards[1].process(right);
    if (leftIsBroken || rightIsBroken) {
        m_echo.reset();
        m_reverb.reset();
    }

    // A render never waits for the tuner.
    m_tunerGain.setTarget(m_tunerIsOpen && m_tunerIsSilent && !isNonRealtime() ? 0.0f : 1.0f);
    for (std::size_t i = 0; i < left.size(); ++i) {
        m_curtainGain = m_curtain.next();
        const float gain = m_output.next() * m_curtainGain * m_tunerGain.next();
        left[i] *= gain;
        right[i] *= gain;
    }
    const bool leftClipped = silverland::applyCeiling(left);
    const bool rightClipped = silverland::applyCeiling(right);
    if (leftClipped || rightClipped)
        m_outputClipped.store(true, std::memory_order_relaxed);
    keepHighest(m_outputPeak, std::max(peakOf(left), peakOf(right)));
}

void PluginProcessor::setTuner(bool isOpen, bool isSilent) noexcept {
    m_tunerIsSilent = isSilent;
    // What was heard before it opened is another string.
    if (isOpen && !m_tunerIsOpen) {
        m_guitarStart = m_guitarWritten.load(std::memory_order_acquire);
        m_guitarRead = m_guitarStart;
        m_readsWithoutSound = 0;
    }
    m_tunerIsOpen = isOpen;
}

void PluginProcessor::remember(std::span<const float> guitar) noexcept {
    if (!m_tunerIsOpen.load(std::memory_order_relaxed))
        return;
    std::size_t written = m_guitarWritten.load(std::memory_order_relaxed);
    for (const float sample : guitar)
        m_guitar[written++ % guitarLength].store(sample, std::memory_order_relaxed);
    m_guitarWritten.store(written, std::memory_order_release);
}

double PluginProcessor::copyGuitar(std::vector<float>& destination, double seconds) {
    const double rate = getSampleRate();
    const auto count = static_cast<std::size_t>(seconds * rate);
    const std::size_t written = m_guitarWritten.load(std::memory_order_acquire);
    // A host that stops, or bypasses the plugin, must not leave the last note on the dial.
    m_readsWithoutSound = written == m_guitarRead ? m_readsWithoutSound + 1 : 0;
    m_guitarRead = written;
    if (count == 0 || written < m_guitarStart + count || count > guitarLength / 2 ||
        m_readsWithoutSound > 8)
        return 0.0;
    destination.resize(count);
    for (std::size_t i = 0; i < count; ++i)
        destination[i] =
            m_guitar[(written - count + i) % guitarLength].load(std::memory_order_relaxed);
    return rate;
}

PluginProcessor::Levels PluginProcessor::takeLevels() noexcept {
    return {m_inputPeak.exchange(0.0f),      m_outputPeak.exchange(0.0f),
            m_echoPeak.exchange(0.0f),       m_interfaceClipped.exchange(false),
            m_outputClipped.exchange(false), m_gateIsClosed};
}

double PluginProcessor::getTailLengthSeconds() const {
    // The longest reverb, after a few repeats of the longest echo. The host must not cut them at
    // the end of a render.
    return 20.0;
}

void PluginProcessor::getStateInformation(juce::MemoryBlock& destination) {
    auto state = m_parameters.copyState();
    state.setProperty(stateVersionProperty, stateVersion, nullptr);
    state.setProperty(presetProperty, m_presets.currentName(), nullptr);
    state.setProperty(editorWidthProperty, editorWidth.load(), nullptr);
    state.setProperty(tuningForkProperty, static_cast<double>(tuningFork.load()), nullptr);
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destination);
}

void PluginProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (xml == nullptr || !xml->hasTagName(stateType))
        return;

    auto state = juce::ValueTree::fromXml(*xml);
    convert(state);
    // An undo in the host can bring another sound back while a note rings: like a choice in the
    // menu, it must not come out at the level of the former one. An undo of one knob, the Output
    // included, must leave the echo and the reverb alone.
    const auto name = state[presetProperty].toString();
    const Panel now = panel();
    int moved = 0;
    bool hasOutputMoved = false;
    for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
        const auto& spec = silverland::parameterSpecs[i];
        const auto parameter = static_cast<Parameter>(i);
        const auto child = state.getChildWithProperty("id", spec.id);
        const float value =
            child.isValid() ? static_cast<float>(child["value"]) : spec.defaultValue;
        if (!belongsToPresets(parameter) ||
            std::abs(value - now.values[i]) < 0.001f * (spec.maximum - spec.minimum))
            continue;
        ++moved;
        hasOutputMoved = hasOutputMoved || parameter == Parameter::output;
    }
    const bool isOtherSound =
        (moved > 0 && name != m_presets.currentName()) || (moved > 1 && hasOutputMoved);
    if (isOtherSound)
        m_presets.announceSoundChange();
    m_parameters.replaceState(state);
    m_presets.recall(name);
    if (isOtherSound)
        m_presets.announceSoundChange();
    // Nor must it touch an open window: its size, and the A of the tuner.
    if (getActiveEditor() == nullptr) {
        editorWidth = static_cast<int>(state[editorWidthProperty]);
        const auto fork = static_cast<float>(state.getProperty(tuningForkProperty, 440.0));
        tuningFork = std::isfinite(fork) ? std::clamp(fork, lowestFork, highestFork) : 440.0f;
    }
    m_cabinet.placeMicrophone(panel()[Parameter::microphonePosition]);
}

juce::AudioProcessorEditor* PluginProcessor::createEditor() {
    return new PluginEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new PluginProcessor();
}
