#include "AllocationProbe.h"
#include "PluginEditor.h"
#include "TestSupport.h"
#include "silverland/dsp/Oversampler.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <atomic>
#include <limits>
#include <memory>
#include <random>
#include <thread>

using namespace test;
using silverland::Parameter;

namespace {

constexpr float infinity = std::numeric_limits<float>::infinity();
constexpr float notANumber = std::numeric_limits<float>::quiet_NaN();

/// A plugin ready to play, with the JUCE message loop that its parameters need.
struct Fixture {
    explicit Fixture(double rate = sampleRate) { plugin.prepareToPlay(rate, blockSize); }

    juce::ScopedJuceInitialiser_GUI juce;

private:
    // On the heap, as in a host: it is too large for the stack.
    std::unique_ptr<PluginProcessor> m_owner = std::make_unique<PluginProcessor>();

public:
    PluginProcessor& plugin = *m_owner;
};

/// Plays, switches the cabinet, plays again, with blocks of the given lengths.
template <typename NextLength>
std::vector<float> renderWithSwitch(double rate, bool startsOn, NextLength nextLength) {
    Fixture fixture(rate);
    set(fixture.plugin, Parameter::cabinet, startsOn ? 1.0f : 0.0f);
    fixture.plugin.prepareToPlay(rate, blockSize);

    const auto input = pluck(9000);
    auto output = render(fixture.plugin, input, nextLength);
    set(fixture.plugin, Parameter::cabinet, startsOn ? 0.0f : 1.0f);
    const auto after = render(fixture.plugin, input, nextLength);
    output.insert(output.end(), after.begin(), after.end());
    return output;
}

} // namespace

TEST_CASE("the output does not depend on the block size, cabinet on, off or switched") {
    const double rate = GENERATE(44100.0, 48000.0, 96000.0);
    const bool startsOn = GENERATE(true, false);
    CAPTURE(rate, startsOn);
    const auto reference = renderWithSwitch(rate, startsOn, [] { return blockSize; });

    // 5000 is longer than announced: the plugin must cope with that as well.
    for (const int length : {17, 64, 441, 5000}) {
        CAPTURE(length);
        const auto output = renderWithSwitch(rate, startsOn, [=] { return length; });
        CHECK(largestDifference(output, reference) < 1.0e-6f);
    }

    std::mt19937 random(1);
    std::uniform_int_distribution<int> lengths(1, blockSize);
    const auto output = renderWithSwitch(rate, startsOn, [&] { return lengths(random); });
    CHECK(largestDifference(output, reference) < 1.0e-6f);
}

TEST_CASE("a fault in the input is silenced, never blasted, and the sound comes back") {
    const float fault = GENERATE(notANumber, infinity, -infinity, 1.0e30f);
    const double rate = GENERATE(44100.0, 48000.0, 96000.0);
    CAPTURE(fault, rate);

    const auto input = pluck(static_cast<int>(rate));
    Fixture healthy(rate);
    const auto expected = render(healthy.plugin, input);

    auto faulty = input;
    faulty[9600] = fault;
    Fixture fixture(rate);
    const auto output = render(fixture.plugin, faulty);

    CHECK(allFinite(output));
    // Cutting a note short moves the bias of the tubes a little, as in a real amplifier.
    CHECK(peak(output) < 1.1f * peak(expected));
    // The sound is back after 100 ms. The slowest capacitor of the amplifier, 80 ms, then needs
    // half a second to forget the interruption completely.
    const auto audible = 9600 + static_cast<std::ptrdiff_t>(0.1 * rate);
    CHECK(peak({output.begin() + audible, output.begin() + audible + 4800}) >
          0.5f * peak({expected.begin() + audible, expected.begin() + audible + 4800}));
    const auto recovered = 9600 + static_cast<std::ptrdiff_t>(0.6 * rate);
    CHECK(largestDifference({output.begin() + recovered, output.end()},
                            {expected.begin() + recovered, expected.end()}) < 1.0e-4f);
}

TEST_CASE("turning the trim or the output does not click, and lands on the right level") {
    const auto parameter = GENERATE(Parameter::inputTrim, Parameter::output);
    Fixture fixture;
    std::vector<float> note(19200);
    for (std::size_t i = 0; i < note.size(); ++i)
        note[i] = 0.003f * static_cast<float>(std::sin(0.0144 * static_cast<double>(i)));

    const auto largestStep = [](const std::vector<float>& samples) {
        float largest = 0.0f;
        for (std::size_t i = 1; i < samples.size(); ++i)
            largest = std::max(largest, std::abs(samples[i] - samples[i - 1]));
        return largest;
    };
    render(fixture.plugin, note);
    const auto before = render(fixture.plugin, note);
    set(fixture.plugin, parameter, -12.0f);
    const auto during = render(fixture.plugin, note);
    CHECK(largestStep(during) < 1.2f * largestStep(before));

    const auto after = render(fixture.plugin, note);
    CHECK(std::abs(juce::Decibels::gainToDecibels(peak(after) / peak(before)) + 12.0f) < 0.2f);
}

TEST_CASE("every control of the front panel reaches the sound") {
    const auto input = pluck(9600, 0.05f);
    for (std::size_t i = silverland::Preset::firstParameter; i < silverland::parameterSpecs.size();
         ++i) {
        const auto parameter = static_cast<Parameter>(i);
        CAPTURE(spec(parameter).id);
        const auto play = [&](float value) {
            Fixture fixture;
            if (parameter == Parameter::dwell)
                set(fixture.plugin, Parameter::reverb, 8.0f);
            // The supply only gives way to an amplifier that works.
            set(fixture.plugin, Parameter::inputTrim, parameter == Parameter::sag ? 12.0f : 0.0f);
            set(fixture.plugin, parameter, value);
            fixture.plugin.prepareToPlay(sampleRate, blockSize);
            return render(fixture.plugin, input);
        };
        const auto lowest = play(spec(parameter).minimum);
        const auto highest = play(spec(parameter).maximum);
        CHECK(largestDifference(lowest, highest) > 0.05f * std::max(peak(lowest), peak(highest)));
    }
}

TEST_CASE("the built-in cabinet follows its settings, and a file takes over") {
    Fixture fixture;
    const auto input = pluck(9600);
    const auto play = [&] {
        fixture.plugin.prepareToPlay(sampleRate, blockSize);
        return render(fixture.plugin, input);
    };
    const auto original = play();
    set(fixture.plugin, Parameter::cabinetModel, 3.0f);
    const auto other = play();
    CHECK(largestDifference(original, other) > 0.05f * peak(original));

    const WavFile wav(impulse());
    REQUIRE(fixture.plugin.loadCabinet(wav.file()).wasOk());
    CHECK_FALSE(fixture.plugin.cabinet().isBuiltIn());
    const auto file = play();
    set(fixture.plugin, Parameter::cabinetModel, 0.0f);
    CHECK(largestDifference(play(), file) == 0.0f);

    fixture.plugin.useBuiltInCabinet();
    CHECK(largestDifference(play(), original) == 0.0f);
}

TEST_CASE("the cabinet changes while playing, without a restart and without a click") {
    Fixture fixture;
    render(fixture.plugin, pluck(4800));
    set(fixture.plugin, Parameter::cabinetModel, 2.0f);
    CHECK(fixture.plugin.cabinet().isBuiltIn());

    // The message loop runs the timer of the plugin, as it would in a host.
    juce::Timer::callAfterDelay(300,
                                [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
    const auto input = pluck(24000);
    const auto changed = render(fixture.plugin, input);

    Fixture reference;
    set(reference.plugin, Parameter::cabinetModel, 2.0f);
    reference.plugin.prepareToPlay(sampleRate, blockSize);
    render(reference.plugin, pluck(4800));
    const auto expected = render(reference.plugin, input);
    CHECK(largestDifference({changed.begin() + 12000, changed.end()},
                            {expected.begin() + 12000, expected.end()}) < 1.0e-4f);
}

TEST_CASE("a preset sets the front panel and the output, not the trim") {
    Fixture fixture;
    set(fixture.plugin, Parameter::inputTrim, -7.0f);
    const auto& preset = GENERATE(from_range(silverland::presets));
    CAPTURE(preset.name);
    fixture.plugin.apply(preset);

    const auto value = [&](std::size_t index) {
        return fixture.plugin.parameters()
            .getRawParameterValue(silverland::parameterSpecs[index].id)
            ->load();
    };
    for (std::size_t i = 0; i < preset.values.size(); ++i)
        CHECK(std::abs(value(silverland::Preset::firstParameter + i) - preset.values[i]) < 1.0e-4f);
    CHECK(std::abs(value(static_cast<std::size_t>(Parameter::output)) - preset.output) < 1.0e-4f);
    CHECK(std::abs(value(static_cast<std::size_t>(Parameter::inputTrim)) + 7.0f) < 1.0e-4f);
}

// The filter is ours because the feedback loop lives in the core. JUCE's is an independent opinion
// on what such a filter should do.
TEST_CASE("our oversampling agrees with the one of JUCE") {
    juce::dsp::Oversampling<float> reference(
        1, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR);
    reference.initProcessing(4800);
    silverland::Oversampler ours;

    for (const double frequency : {100.0, 1000.0, 5000.0, 10000.0, 16000.0}) {
        CAPTURE(frequency);
        juce::AudioBuffer<float> buffer(1, 4800);
        std::vector<float> output(4800);
        for (int i = 0; i < 4800; ++i) {
            const double sample =
                std::sin(juce::MathConstants<double>::twoPi * frequency * i / sampleRate);
            buffer.setSample(0, i, static_cast<float>(sample));
            output[static_cast<std::size_t>(i)] =
                static_cast<float>(ours.process(sample, [](double x) { return x; }));
        }
        reference.reset();
        juce::dsp::AudioBlock<float> block(buffer);
        reference.processSamplesUp(block);
        reference.processSamplesDown(block);

        const auto level = [](const float* samples) {
            double sum = 0.0;
            for (int i = 2400; i < 4800; ++i)
                sum += static_cast<double>(samples[i]) * static_cast<double>(samples[i]);
            return 10 * std::log10(sum);
        };
        CHECK(std::abs(level(output.data()) - level(buffer.getReadPointer(0))) < 0.1);
    }
}

TEST_CASE("bypassed, the guitar still reaches both sides") {
    Fixture fixture;
    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;
    const auto input = pluck(blockSize);
    buffer.clear();
    buffer.copyFrom(0, 0, input.data(), blockSize);
    fixture.plugin.processBlockBypassed(buffer, midi);

    for (int i = 0; i < blockSize; ++i) {
        REQUIRE(buffer.getSample(0, i) == input[static_cast<std::size_t>(i)]);
        REQUIRE(buffer.getSample(1, i) == input[static_cast<std::size_t>(i)]);
    }
}

TEST_CASE("bypassed, a stereo input goes through untouched") {
    Fixture fixture;
    const auto stereo = juce::AudioChannelSet::stereo();
    REQUIRE(fixture.plugin.setBusesLayout({{stereo}, {stereo}}));

    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;
    juce::FloatVectorOperations::fill(buffer.getWritePointer(0), 0.1f, blockSize);
    juce::FloatVectorOperations::fill(buffer.getWritePointer(1), 0.2f, blockSize);
    fixture.plugin.processBlockBypassed(buffer, midi);
    CHECK(buffer.getSample(0, 0) == 0.1f);
    CHECK(buffer.getSample(1, 0) == 0.2f);
}

TEST_CASE("coming back from the bypass does not play old notes") {
    const WavFile wav(longDecay());
    Fixture fixture;
    REQUIRE(fixture.plugin.loadCabinet(wav.file()).wasOk());
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    REQUIRE(peak(render(fixture.plugin, pluck(9600))) > 0.01f);

    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;
    buffer.clear();
    fixture.plugin.processBlockBypassed(buffer, midi);
    CHECK(peak(render(fixture.plugin, silence(48000))) == 0.0f);
}

TEST_CASE("the output never exceeds 0 dBFS") {
    Fixture fixture;
    set(fixture.plugin, Parameter::inputTrim, 12.0f);
    set(fixture.plugin, Parameter::output, 12.0f);
    CHECK_FALSE(fixture.plugin.takeOutputClipped());
    CHECK(peak(render(fixture.plugin, pluck(24000, 16.0f))) == 1.0f); // +24 dBFS in
    CHECK(fixture.plugin.takeOutputClipped());
    CHECK_FALSE(fixture.plugin.takeOutputClipped());
}

TEST_CASE("silence in gives silence out") {
    Fixture fixture;
    render(fixture.plugin, pluck(24000));
    // The capacitors of the amplifier empty themselves for ever, but quickly become inaudible.
    const auto output = render(fixture.plugin, std::vector<float>(96000, 0.0f));
    CHECK(peak({output.begin() + 72000, output.end()}) < 1.0e-6f); // -120 dBFS
}

TEST_CASE("processing does not allocate") {
    Fixture fixture;
    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;

    for (int block = 0; block < 200; ++block) {
        set(fixture.plugin, Parameter::output, block % 2 == 0 ? -6.0f : 0.0f);
        set(fixture.plugin, Parameter::cabinet, block % 20 < 10 ? 1.0f : 0.0f);
        set(fixture.plugin, Parameter::volume, static_cast<float>(block % 10));
        set(fixture.plugin, Parameter::dirtyPower, block % 6 < 3 ? 1.0f : 0.0f);
        set(fixture.plugin, Parameter::reverb, block % 30 < 15 ? 6.0f : 0.0f);
        set(fixture.plugin, Parameter::sag, static_cast<float>(block % 7));
        buffer.copyFrom(0, 0, pluck(blockSize).data(), blockSize);

        std::size_t allocations = 0;
        {
            const AllocationProbe probe;
            fixture.plugin.processBlock(buffer, midi);
            allocations = probe.count();
        }
        REQUIRE(allocations == 0);
    }
}

TEST_CASE("the allocation probe works") {
    std::size_t allocations = 0;
    {
        const AllocationProbe probe;
        // Not a new expression: the compiler is allowed to remove those.
        ::operator delete(::operator new(16));
        allocations = probe.count();
    }
    CHECK(allocations >= 1);
}

TEST_CASE("both outputs carry the left input") {
    Fixture fixture;
    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;
    buffer.copyFrom(0, 0, pluck(blockSize).data(), blockSize);
    juce::FloatVectorOperations::fill(buffer.getWritePointer(1), 0.5f, blockSize);
    fixture.plugin.processBlock(buffer, midi);

    for (int i = 0; i < blockSize; ++i)
        REQUIRE(buffer.getSample(0, i) == buffer.getSample(1, i));
    CHECK(std::abs(buffer.getSample(0, 0)) < 0.01f);
}

TEST_CASE("the plugin reports no latency") {
    Fixture fixture;
    CHECK(fixture.plugin.getLatencySamples() == 0);
}

TEST_CASE("the state survives a round trip") {
    const WavFile wav(impulse());
    juce::MemoryBlock state;
    {
        Fixture fixture;
        set(fixture.plugin, Parameter::inputTrim, -3.5f);
        set(fixture.plugin, Parameter::output, 4.2f);
        set(fixture.plugin, Parameter::cabinet, 0.0f);
        REQUIRE(fixture.plugin.loadCabinet(wav.file()).wasOk());
        fixture.plugin.getStateInformation(state);
    }

    Fixture fixture;
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));

    const auto value = [&](Parameter parameter) {
        return fixture.plugin.parameters().getRawParameterValue(spec(parameter).id)->load();
    };
    CHECK(std::abs(value(Parameter::inputTrim) + 3.5f) < 1.0e-4f);
    CHECK(std::abs(value(Parameter::output) - 4.2f) < 1.0e-4f);
    CHECK(value(Parameter::cabinet) == 0.0f);
    CHECK(fixture.plugin.cabinet().file() == wav.file());
}

TEST_CASE("a restored project renders like the original from the first sample") {
    const WavFile wav(impulse());
    const auto input = pluck(9600);

    Fixture original;
    REQUIRE(original.plugin.loadCabinet(wav.file()).wasOk());
    original.plugin.prepareToPlay(sampleRate, blockSize);
    const auto expected = render(original.plugin, input);

    juce::MemoryBlock state;
    original.plugin.getStateInformation(state);

    const auto restored = std::make_unique<PluginProcessor>();
    restored->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    restored->prepareToPlay(sampleRate, blockSize);
    CHECK(largestDifference(render(*restored, input), expected) == 0.0f);
}

TEST_CASE("a foreign or damaged state is ignored") {
    Fixture fixture;
    set(fixture.plugin, Parameter::output, -6.0f);

    const std::vector<char> garbage(200, 'x');
    fixture.plugin.setStateInformation(garbage.data(), static_cast<int>(garbage.size()));
    fixture.plugin.setStateInformation(nullptr, 0);

    const auto* output = fixture.plugin.parameters().getRawParameterValue("output");
    CHECK(std::abs(output->load() + 6.0f) < 1.0e-4f);
}

TEST_CASE("a value that is not a number is not kept in the project") {
    Fixture fixture;
    juce::MemoryBlock state;
    fixture.plugin.getStateInformation(state);
    auto xml =
        juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    REQUIRE(xml != nullptr);
    auto* saved = xml->getChildByAttribute("id", "output");
    REQUIRE(saved != nullptr);
    saved->setAttribute("value", "nan");
    juce::AudioProcessor::copyXmlToBinary(*xml, state);

    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(fixture.plugin.parameters().getRawParameterValue("output")->load() == 0.0f);
}

TEST_CASE("a parameter added since the project was saved takes its default, and keeps it") {
    juce::MemoryBlock state;
    {
        Fixture fixture;
        fixture.plugin.getStateInformation(state);
        auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(),
                                                          static_cast<int>(state.getSize()));
        xml->removeChildElement(xml->getChildByAttribute("id", "cabinet"), true);
        juce::AudioProcessor::copyXmlToBinary(*xml, state);
    }

    // The second round matters: JUCE writes back a parameter it did not find without its value.
    for (int round = 0; round < 3; ++round) {
        Fixture fixture;
        fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        CHECK(fixture.plugin.parameters().getRawParameterValue("cabinet")->load() == 1.0f);
        fixture.plugin.getStateInformation(state);
    }
}

TEST_CASE("a project saved before the amplifier existed opens with a playable front panel") {
    Fixture original;
    juce::MemoryBlock state;
    original.plugin.getStateInformation(state);
    auto xml =
        juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    for (std::size_t i = silverland::Preset::firstParameter; i < silverland::parameterSpecs.size();
         ++i)
        xml->removeChildElement(xml->getChildByAttribute("id", silverland::parameterSpecs[i].id),
                                true);
    juce::AudioProcessor::copyXmlToBinary(*xml, state);

    Fixture fixture;
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    for (const auto& description : silverland::parameterSpecs) {
        CAPTURE(description.id);
        CHECK(fixture.plugin.parameters().getRawParameterValue(description.id)->load() ==
              description.defaultValue);
    }
}

// Proves the absence of data races only under ThreadSanitizer, in the Linux CI.
TEST_CASE("the host can save and restore while playing") {
    Fixture fixture;
    std::atomic<bool> stop{false};
    std::thread host([&] {
        for (int i = 0; i < 200; ++i) {
            juce::MemoryBlock state;
            fixture.plugin.getStateInformation(state);
            fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        }
        stop = true;
    });

    bool healthy = true;
    while (!stop)
        healthy = allFinite(render(fixture.plugin, pluck(blockSize))) && healthy;
    host.join();
    CHECK(healthy);
}

TEST_CASE("only mono and stereo are accepted") {
    Fixture fixture;
    const auto mono = juce::AudioChannelSet::mono();
    const auto stereo = juce::AudioChannelSet::stereo();
    const auto accepts = [&](const juce::AudioChannelSet& in, const juce::AudioChannelSet& out) {
        return fixture.plugin.isBusesLayoutSupported({{in}, {out}});
    };

    CHECK(accepts(mono, stereo));
    CHECK(accepts(mono, mono));
    CHECK(accepts(stereo, stereo));
    CHECK_FALSE(accepts(juce::AudioChannelSet::create5point1(), stereo));
    CHECK_FALSE(accepts(juce::AudioChannelSet::disabled(), stereo));
}

TEST_CASE("the editor can be opened and closed repeatedly") {
    Fixture fixture;
    for (int i = 0; i < 20; ++i) {
        const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
        REQUIRE(editor != nullptr);
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
        CHECK(image.getWidth() > 0);
    }
}

// Hidden: run it by name to look at the front panel without a host.
//   silverland_plugin_tests "[snapshot]"
TEST_CASE("write a picture of the editor", "[.][snapshot]") {
    Fixture fixture;
    const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
    const auto file = juce::File::getCurrentWorkingDirectory().getChildFile("editor.png");
    file.deleteFile();
    juce::FileOutputStream stream(file);
    REQUIRE(juce::PNGImageFormat().writeImageToStream(
        editor->createComponentSnapshot(editor->getLocalBounds(), true, 1.5f), stream));
}
