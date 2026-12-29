#include "AllocationProbe.h"
#include "PluginEditor.h"
#include "TestSupport.h"
#include "silverland/dsp/Oversampler.h"
#include "silverland/dsp/Presets.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <atomic>
#include <cstdio>
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <thread>

using namespace test;
using silverland::Parameter;
using silverland::ParameterSpec;

namespace {

constexpr float infinity = std::numeric_limits<float>::infinity();
constexpr float notANumber = std::numeric_limits<float>::quiet_NaN();

/// Everything on, so that nothing escapes the test.
void openEverything(PluginProcessor& plugin) {
    for (const auto parameter : {Parameter::compressorOn, Parameter::driveOn, Parameter::fuzzOn,
                                 Parameter::chorusOn, Parameter::echoOn, Parameter::spaceOn})
        set(plugin, parameter, 1.0f);
    set(plugin, Parameter::echoMode, 2.0f);
    set(plugin, Parameter::spaceMode, 3.0f);
}

} // namespace

TEST_CASE("the output does not depend on the block size") {
    const double rate = GENERATE(44100.0, 48000.0, 96000.0);
    const bool hasEffects = GENERATE(false, true);
    CAPTURE(rate, hasEffects);
    // The core gives the same bits whatever the blocks (dsp/tests). The cabinet does not quite:
    // JUCE cuts its Fourier transforms according to the blocks, and rounds differently. The long
    // tails of the effects then add these roundings up, still 80 dB below the sound.
    const float tolerance = hasEffects ? 1.0e-4f : 1.0e-6f;
    const auto play = [&](auto nextLength) {
        Fixture fixture;
        if (hasEffects)
            openEverything(fixture.plugin);
        fixture.plugin.prepareToPlay(rate, blockSize);
        return renderStereo(fixture.plugin, pluck(24000), nextLength);
    };
    const auto reference = play([] { return blockSize; });

    // 5000 is longer than announced: the plugin must cope with that as well.
    for (const int length : {17, 64, 441, 5000}) {
        CAPTURE(length);
        const auto output = play([=] { return length; });
        CHECK(largestDifference(output.left, reference.left) < tolerance);
        CHECK(largestDifference(output.right, reference.right) < tolerance);
    }
    std::mt19937 random(1);
    std::uniform_int_distribution<int> lengths(1, blockSize);
    const auto output = play([&] { return lengths(random); });
    CHECK(largestDifference(output.left, reference.left) < tolerance);
}

TEST_CASE("a fault in the input is silenced, never blasted, and the sound comes back") {
    const float fault = GENERATE(notANumber, infinity, -infinity, 1.0e30f);
    const double rate = GENERATE(44100.0, 96000.0);
    CAPTURE(fault, rate);

    const auto input = pluck(static_cast<int>(rate));
    // Without the reverb, whose tail remembers the interruption for as long as it lasts.
    Fixture healthy(rate);
    set(healthy.plugin, Parameter::spaceOn, 0.0f);
    healthy.plugin.prepareToPlay(rate, blockSize);
    const auto expected = render(healthy.plugin, input);

    auto faulty = input;
    faulty[9600] = fault;
    Fixture fixture(rate);
    set(fixture.plugin, Parameter::spaceOn, 0.0f);
    fixture.plugin.prepareToPlay(rate, blockSize);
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
                            {expected.begin() + recovered, expected.end()}) < 2.0e-4f);
}

TEST_CASE("turning the input or the output does not click, and lands on the right level") {
    const auto parameter = GENERATE(Parameter::inputTrim, Parameter::output);
    Fixture fixture;
    set(fixture.plugin, Parameter::output, 0.0f);
    set(fixture.plugin, Parameter::spaceOn, 0.0f);
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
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

TEST_CASE("every control reaches the sound") {
    const auto input = pluck(12000);
    for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
        const auto parameter = static_cast<Parameter>(i);
        CAPTURE(spec(parameter).id);
        const auto play = [&](float value) {
            Fixture fixture;
            openEverything(fixture.plugin);
            set(fixture.plugin, Parameter::echoTime,
                60.0f); // several repeats in a quarter of a second
            // The pedals are only heard, and paid for, when their own controls are tested.
            if (parameter < Parameter::compressorOn || parameter > Parameter::chorusDepth)
                for (const auto pedal : {Parameter::compressorOn, Parameter::driveOn,
                                         Parameter::fuzzOn, Parameter::chorusOn})
                    set(fixture.plugin, pedal, 0.0f);
            set(fixture.plugin, parameter, value);
            fixture.plugin.prepareToPlay(sampleRate, blockSize);
            return renderStereo(fixture.plugin, input, [] { return blockSize; });
        };
        if (parameter == Parameter::echoSync)
            continue; // it needs a tempo: tested below
        const auto lowest = play(spec(parameter).minimum);
        const auto highest = play(spec(parameter).maximum);
        CHECK(std::max(largestDifference(lowest.left, highest.left),
                       largestDifference(lowest.right, highest.right)) >
              0.01f * std::max(peak(lowest.left), peak(highest.left)));
    }
}

// The levels of the sounds are far apart. Without a silence in between, the tail of a loud one came
// out at the level of a soft one, 12 dB too high.
TEST_CASE("choosing another sound while playing lets go of the former one at once") {
    const auto factory = silverland::factoryPresets();
    Fixture fixture;
    // A strong guitar: 450 mV, six strings.
    std::vector<float> chord(12000);
    for (std::size_t i = 0; i < chord.size(); ++i) {
        const double time = static_cast<double>(i) / sampleRate;
        double sum = 0.0;
        for (const double hertz : {82.4, 123.5, 164.8, 196.0, 246.9, 329.6})
            sum += std::sin(2 * juce::MathConstants<double>::pi * hertz * time);
        chord[i] = static_cast<float>(0.103 * sum / 4.5 * std::exp(-2 * time) *
                                      std::min(1.0, (0.25 - time) / 0.02)); // no sudden stop
    }
    int tried = 0;
    std::map<std::size_t, float> alone; // the peak of each second sound, played on its own
    for (std::size_t a = 0; a < factory.size(); ++a)
        for (std::size_t b = 0; b < factory.size(); ++b) {
            // The worst ones, from a sound that is turned down to one that is turned up: 36 sounds
            // make too many pairs to play them all.
            if (factory[b].panel()[Parameter::output] - factory[a].panel()[Parameter::output] < 16)
                continue;
            ++tried;
            CAPTURE(factory[a].name, factory[b].name);
            fixture.plugin.presets().load(static_cast<int>(a));
            fixture.plugin.prepareToPlay(sampleRate, blockSize);
            const auto before = render(fixture.plugin, chord);
            [[maybe_unused]] const auto levels = fixture.plugin.takeLevels();
            fixture.plugin.presets().load(static_cast<int>(b));
            const auto after = render(fixture.plugin, silence(12000));
            CHECK_FALSE(fixture.plugin.takeLevels().outputClipped);
            CHECK(peak(after) < 1.1f * peak(before));
            CHECK(peak({after.begin() + 4800, after.end()}) < 1.0e-4f);
            // And the new one plays. Not to the bit: its microphone is moved by the message thread,
            // which does not run here. From one edge of the speaker to the other, that is 5 dB.
            const auto played = render(fixture.plugin, chord);
            if (!alone.contains(b)) {
                fixture.plugin.prepareToPlay(sampleRate, blockSize);
                alone[b] = peak(render(fixture.plugin, chord));
            }
            CHECK(peak(played) > 0.4f * alone[b]);
        }
    CHECK(tried > 5);
}

// Version 0.4 failed this: the springs of the amplifier went on, and nothing in the rack stopped
// them.
TEST_CASE("with the echo and the reverb switched off, nothing rings after the note") {
    Fixture fixture;
    const auto count = silverland::factoryPresets().size();
    for (std::size_t i = 0; i < count; ++i) {
        CAPTURE(silverland::factoryPresets()[i].name);
        fixture.plugin.presets().load(static_cast<int>(i));
        set(fixture.plugin, Parameter::echoOn, 0.0f);
        set(fixture.plugin, Parameter::spaceOn, 0.0f);
        fixture.plugin.prepareToPlay(sampleRate, blockSize);
        std::vector<float> note(24000, 0.0f);
        for (std::size_t k = 0; k < 480; ++k)
            note[k] = 0.05f * std::sin(static_cast<float>(k) * 0.08f);
        const auto sound = renderStereo(fixture.plugin, note, [] { return blockSize; });
        const auto energy = [&](std::size_t from, std::size_t to) {
            // Step by step: the capacitors of the fuzz take half a second to settle, at 5 Hz, which
            // nobody hears.
            double sum = 0.0;
            for (std::size_t k = from + 1; k < to; ++k)
                sum += std::pow(static_cast<double>(sound.left[k] - sound.left[k - 1]), 2);
            return sum;
        };
        CHECK(energy(4800, 24000) < 1.0e-6 * energy(0, 1920));
        CHECK(sound.left == sound.right);
    }
}

TEST_CASE("in standby the amplifier is silent, and it plays again after") {
    Fixture fixture;
    set(fixture.plugin, Parameter::spaceOn, 0.0f); // in the rack, its tail rings to the end
    const auto input = pluck(24000);
    CHECK(peak(render(fixture.plugin, input)) > 0.01f);
    set(fixture.plugin, Parameter::play, 0.0f);
    render(fixture.plugin, silence(48000));
    CHECK(peak(render(fixture.plugin, input)) < 1.0e-4f);
    set(fixture.plugin, Parameter::play, 1.0f);
    render(fixture.plugin, silence(4800));
    CHECK(peak(render(fixture.plugin, input)) > 0.01f);
}

TEST_CASE("the echo follows the tempo of the host when asked to") {
    struct Transport final : juce::AudioPlayHead {
        juce::Optional<PositionInfo> getPosition() const override {
            PositionInfo info;
            info.setBpm(120.0);
            return info;
        }
    } transport;
    // 460 ms is not a note at this tempo. The closest one, 1/4, lasts 500 ms.
    const auto play = [&](float milliseconds, bool isSynchronised) {
        Fixture fixture;
        fixture.plugin.setPlayHead(&transport);
        set(fixture.plugin, Parameter::echoOn, 1.0f);
        set(fixture.plugin, Parameter::echoTime, milliseconds);
        set(fixture.plugin, Parameter::echoSync, isSynchronised ? 1.0f : 0.0f);
        fixture.plugin.prepareToPlay(sampleRate, blockSize);
        const auto sound = render(fixture.plugin, pluck(48000));
        CHECK(fixture.plugin.tempo() == 120.0);
        fixture.plugin.setPlayHead(nullptr);
        return sound;
    };
    const auto synchronised = play(460.0f, true);
    // Not to the bit: the knob rounds its 500 ms, the note does not.
    CHECK(largestDifference(synchronised, play(500.0f, false)) < 0.001f * peak(synchronised));
    CHECK(largestDifference(synchronised, play(460.0f, false)) > 0.01f * peak(synchronised));

    silverland::Panel panel;
    panel[Parameter::echoTime] = 460.0f;
    panel[Parameter::echoSync] = 1.0f;
    CHECK(panel.echo(0.0).milliseconds == 460.0f); // a host without a tempo
}

TEST_CASE("without echo nor reverb both sides are the same, with them they are not") {
    Fixture fixture;
    set(fixture.plugin, Parameter::spaceOn, 0.0f);
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    const auto dry = renderStereo(fixture.plugin, pluck(24000), [] { return blockSize; });
    CHECK(dry.left == dry.right);
    openEverything(fixture.plugin);
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    const auto wide = renderStereo(fixture.plugin, pluck(24000), [] { return blockSize; });
    CHECK(largestDifference(wide.left, wide.right) > 0.01f * peak(wide.left));
}

TEST_CASE("a mono output carries both sides") {
    const auto openWide = [](PluginProcessor& plugin) {
        openEverything(plugin);
        set(plugin, Parameter::echoWidth, 10.0f);
        set(plugin, Parameter::echoTime, 60.0f);
        plugin.prepareToPlay(sampleRate, blockSize);
    };
    const auto input = pluck(blockSize * 40);
    Fixture stereo;
    openWide(stereo.plugin);
    const auto both = renderStereo(stereo.plugin, input, [] { return blockSize; });

    Fixture fixture;
    const auto mono = juce::AudioChannelSet::mono();
    REQUIRE(fixture.plugin.setBusesLayout({{mono}, {mono}}));
    openWide(fixture.plugin);
    juce::MidiBuffer midi;
    std::vector<float> heard;
    for (int block = 0; block < 40; ++block) {
        juce::AudioBuffer<float> buffer(1, blockSize);
        buffer.copyFrom(0, 0, input.data() + static_cast<std::ptrdiff_t>(block) * blockSize,
                        blockSize);
        fixture.plugin.processBlock(buffer, midi);
        heard.insert(heard.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + blockSize);
    }
    std::vector<float> middle(both.left.size());
    for (std::size_t i = 0; i < middle.size(); ++i)
        middle[i] = (both.left[i] + both.right[i]) / 2;
    CHECK(largestDifference(heard, middle) < 1.0e-6f);
    CHECK(largestDifference(heard, both.left) > 0.01f * peak(heard)); // one side is not enough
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
    Fixture fixture;
    openEverything(fixture.plugin);
    REQUIRE(peak(render(fixture.plugin, pluck(9600))) > 0.01f);

    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;
    buffer.clear();
    fixture.plugin.processBlockBypassed(buffer, midi);
    CHECK(peak(render(fixture.plugin, silence(48000))) < 1.0e-6f);
}

TEST_CASE("the output never exceeds 0 dBFS") {
    Fixture fixture;
    openEverything(fixture.plugin);
    set(fixture.plugin, Parameter::inputTrim, 12.0f);
    set(fixture.plugin, Parameter::output, 12.0f);
    set(fixture.plugin, Parameter::gain, 10.0f);
    set(fixture.plugin, Parameter::dirty, 1.0f);
    CHECK_FALSE(fixture.plugin.takeLevels().outputClipped);
    CHECK(peak(render(fixture.plugin, pluck(24000, 16.0f))) == 1.0f); // +24 dBFS in
    const auto levels = fixture.plugin.takeLevels();
    CHECK(levels.outputClipped);
    CHECK(levels.interfaceClipped);
    CHECK(levels.output == 1.0f);
    CHECK_FALSE(fixture.plugin.takeLevels().outputClipped);
}

TEST_CASE("the input meter shows what the amplifier receives") {
    Fixture fixture;
    set(fixture.plugin, Parameter::inputTrim, -6.0f);
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    render(fixture.plugin, std::vector<float>(blockSize, 0.5f));
    const auto levels = fixture.plugin.takeLevels();
    CHECK(std::abs(levels.input - 0.5f * silverland::decibelsToGain(-6.0f)) < 1.0e-4f);
    CHECK_FALSE(levels.interfaceClipped);
}

TEST_CASE("silence in gives silence out") {
    Fixture fixture;
    render(fixture.plugin, pluck(24000));
    render(fixture.plugin, silence(480000));
    // The capacitors and the springs empty themselves for ever, but quickly become inaudible.
    CHECK(peak(render(fixture.plugin, silence(24000))) < 1.0e-5f); // -100 dBFS
}

TEST_CASE("processing does not allocate, whatever moves") {
    Fixture fixture;
    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;
    std::mt19937 random(5);
    std::uniform_real_distribution<float> share(0.0f, 1.0f);

    for (int block = 0; block < 400; ++block) {
        for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
            const auto& description = silverland::parameterSpecs[i];
            // The switches rest long enough for the effects to close and open completely.
            if (description.kind != ParameterSpec::Kind::knob && block % 40 != 0)
                continue;
            fixture.plugin.parameters()
                .getParameter(description.id)
                ->setValueNotifyingHost(share(random));
        }
        if (block % 25 == 10) // the whole chain starts afresh
            fixture.plugin.presets().load(block / 25 % 15);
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
#if defined(SILVERLAND_KEEPS_OPERATORS)
    SKIP("it counts nothing with ThreadSanitizer");
#endif
    std::size_t allocations = 0;
    {
        const AllocationProbe probe;
        // Not a new expression: the compiler is allowed to remove those.
        ::operator delete(::operator new(16));
        allocations = probe.count();
    }
    CHECK(allocations >= 1);
}

TEST_CASE("the plugin reports no latency") {
    Fixture fixture;
    CHECK(fixture.plugin.getLatencySamples() == 0);
}

TEST_CASE("the state survives a round trip") {
    juce::MemoryBlock state;
    std::array<float, silverland::parameterCount> expected{};
    {
        Fixture fixture;
        for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
            const auto parameter = static_cast<Parameter>(i);
            const auto& description = spec(parameter);
            const float value =
                description.kind == ParameterSpec::Kind::knob
                    ? description.minimum + 0.3f * (description.maximum - description.minimum)
                    : description.maximum;
            set(fixture.plugin, parameter, value);
            expected[i] = get(fixture.plugin, parameter);
        }
        fixture.plugin.editorWidth = 1400;
        fixture.plugin.getStateInformation(state);
    }

    Fixture fixture;
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
        CAPTURE(silverland::parameterSpecs[i].id);
        CHECK(std::abs(get(fixture.plugin, static_cast<Parameter>(i)) - expected[i]) <
              1.0e-3f * std::max(1.0f, std::abs(expected[i])));
    }
    CHECK(fixture.plugin.editorWidth == 1400);
}

TEST_CASE("a restored project renders like the original from the first sample") {
    const auto input = pluck(24000);
    Fixture original;
    openEverything(original.plugin);
    set(original.plugin, Parameter::microphonePosition, 2.0f);
    original.plugin.prepareToPlay(sampleRate, blockSize);
    const auto expected = render(original.plugin, input);

    juce::MemoryBlock state;
    original.plugin.getStateInformation(state);
    Fixture restored;
    restored.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    restored.plugin.prepareToPlay(sampleRate, blockSize);
    CHECK(largestDifference(render(restored.plugin, input), expected) == 0.0f);
}

TEST_CASE("a foreign or damaged state is ignored") {
    Fixture fixture;
    set(fixture.plugin, Parameter::output, -6.0f);

    const std::vector<char> garbage(200, 'x');
    fixture.plugin.setStateInformation(garbage.data(), static_cast<int>(garbage.size()));
    fixture.plugin.setStateInformation(nullptr, 0);
    CHECK(std::abs(get(fixture.plugin, Parameter::output) + 6.0f) < 1.0e-4f);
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
    CHECK(get(fixture.plugin, Parameter::output) == 0.0f);
}

// The state that version 0.3 wrote, before the echo, the studio reverb and the presets.
TEST_CASE("a project of the former version opens with its amplifier settings") {
    juce::XmlElement old("Silverland");
    old.setAttribute("stateVersion", 1);
    old.setAttribute("cabinetFile", "C:\\somewhere\\old.wav");
    const auto add = [&](const char* id, double value) {
        auto* parameter = old.createNewChildElement("PARAM");
        parameter->setAttribute("id", id);
        parameter->setAttribute("value", value);
    };
    add("volume", 6.5);
    add("treble", 4.5);
    add("reverb", 3.0);
    add("presence", 7.0);
    add("sag", 5.0);
    add("cabinet", 1.0);
    add("cabinet_model", 2.0);
    add("microphone", 1.0);
    add("dirty_preamp", 1.0);
    add("dirty_power", 0.0);
    juce::MemoryBlock state;
    juce::AudioProcessor::copyXmlToBinary(old, state);

    Fixture fixture;
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(std::abs(get(fixture.plugin, Parameter::gain) - 6.5f) < 0.001f);
    CHECK(std::abs(get(fixture.plugin, Parameter::treble) - 4.5f) < 0.001f);
    // Its springs are now in the rack.
    CHECK(get(fixture.plugin, Parameter::spaceOn) == 1.0f);
    CHECK(get(fixture.plugin, Parameter::spaceMode) == 4.0f);
    CHECK(std::abs(get(fixture.plugin, Parameter::spaceMix) - 1.06f) < 0.02f);
    CHECK(get(fixture.plugin, Parameter::dirty) == 1.0f);
    CHECK(get(fixture.plugin, Parameter::play) == 1.0f);
    CHECK(get(fixture.plugin, Parameter::echoOn) == 0.0f);
    CHECK(allFinite(render(fixture.plugin, pluck(4800))));

    // Saved again, it belongs to this version.
    fixture.plugin.getStateInformation(state);
    const auto xml =
        juce::AudioProcessor::getXmlFromBinary(state.getData(), static_cast<int>(state.getSize()));
    CHECK(xml->getIntAttribute("stateVersion") == 3);
    CHECK(xml->getChildByAttribute("id", "sag") == nullptr);
    CHECK(xml->getChildByAttribute("id", "reverb") == nullptr);
}

/// Lets the timers of the plugin and of its window run. Once per test: JUCE cannot start its loop
/// again.
void wait(int milliseconds) {
    juce::Timer::callAfterDelay(milliseconds,
                                [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
}

// Proves the absence of data races only under ThreadSanitizer, in the Linux CI. As in a host: the
// sound has its own thread, and the window is open on the one of the messages.
TEST_CASE("the host can save and restore while playing") {
    Fixture fixture;
    // Two sounds, so that each restore moves many controls, the microphone included.
    struct Sound {
        juce::MemoryBlock project;
        silverland::Panel panel;
    };
    std::array<Sound, 2> sounds;
    for (std::size_t i = 0; i < sounds.size(); ++i) {
        fixture.plugin.presets().load(static_cast<int>(i));
        fixture.plugin.getStateInformation(sounds[i].project);
        sounds[i].panel = silverland::factoryPresets()[i].panel();
    }
    REQUIRE(sounds[0].panel[Parameter::microphonePosition] !=
            sounds[1].panel[Parameter::microphonePosition]);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
    dynamic_cast<PluginEditor&>(*editor).showPage(3); // the one which reads the most controls

    std::atomic<bool> stop{false};
    bool healthy = true;
    std::thread audio([&] {
        while (!stop)
            healthy = allFinite(render(fixture.plugin, pluck(blockSize))) && healthy;
    });
    std::size_t restored = 0;
    std::thread host([&] {
        while (!stop || restored < sounds.size()) { // both, however slow the computer is
            const auto& project = sounds[restored % sounds.size()].project;
            fixture.plugin.setStateInformation(project.getData(),
                                               static_cast<int>(project.getSize()));
            ++restored;
            juce::MemoryBlock saved;
            fixture.plugin.getStateInformation(saved);
        }
    });
    wait(1000);
    stop = true;
    audio.join();
    host.join();
    CHECK(healthy);
    // Nothing of the former sound is left in the last one.
    const auto& last = sounds[(restored - 1) % sounds.size()].panel;
    for (const auto& parameter : silverland::parameterSpecs) {
        const auto id = static_cast<Parameter>(&parameter - silverland::parameterSpecs.data());
        if (!belongsToPresets(id))
            continue;
        CAPTURE(parameter.id, restored);
        CHECK(std::abs(get(fixture.plugin, id) - last[id]) <
              0.001f * (parameter.maximum - parameter.minimum));
    }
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

namespace {

/// The first component of a kind, wherever it is in the window.
template <typename Kind, typename Condition>
Kind* findChild(juce::Component& parent, Condition condition) {
    for (auto* child : parent.getChildren()) {
        if (child == nullptr)
            continue;
        if (auto* found = dynamic_cast<Kind*>(child); found != nullptr && condition(*found))
            return found;
        if (auto* found = findChild<Kind>(*child, condition))
            return found;
    }
    return nullptr;
}

juce::MouseEvent mouseAt(juce::Component& component, float x, float y) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            {x, y},
            juce::ModifierKeys::leftButtonModifier,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            0.0f,
            &component,
            &component,
            now,
            {x, y},
            now,
            1,
            true};
}

} // namespace

TEST_CASE("the microphone is dragged in one gesture, from where it was taken") {
    struct Gestures final : juce::AudioProcessorListener {
        int begun = 0;
        int ended = 0;
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin(juce::AudioProcessor*, int) override {
            ++begun;
        }
        void audioProcessorParameterChangeGestureEnd(juce::AudioProcessor*, int) override {
            ++ended;
        }
    } gestures;
    Fixture fixture;
    const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
    dynamic_cast<PluginEditor&>(*editor).showPage(2);
    auto* travel = findChild<juce::Slider>(*editor, [](const juce::Slider& slider) {
        return slider.getSliderStyle() == juce::Slider::LinearHorizontal;
    });
    REQUIRE(travel != nullptr);
    fixture.plugin.addListener(&gestures);

    const float start = get(fixture.plugin, Parameter::microphonePosition);
    travel->mouseDown(mouseAt(*travel, 120, 80));
    CHECK(get(fixture.plugin, Parameter::microphonePosition) == start); // no jump
    for (int step = 1; step <= 10; ++step)
        travel->mouseDrag(mouseAt(*travel, 120 - 3.0f * static_cast<float>(step), 80));
    travel->mouseUp(mouseAt(*travel, 90, 80));
    CHECK(gestures.begun == 1);
    CHECK(gestures.ended == 1);
    CHECK(std::abs(get(fixture.plugin, Parameter::microphonePosition) -
                   (start - 300.0f / scene::cab::coneRadius)) < 0.05f);
    fixture.plugin.removeListener(&gestures);
}

TEST_CASE("the tuner names the string, silences the output, and gives it back") {
    Fixture fixture;
    set(fixture.plugin, Parameter::spaceOn, 0.0f);
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    // The A string, a little flat, in whole periods of the phase from one call to the next.
    std::size_t time = 0;
    const auto play = [&](int length) {
        std::vector<float> string(static_cast<std::size_t>(length));
        for (float& sample : string)
            sample =
                0.05f * static_cast<float>(std::sin(2 * juce::MathConstants<double>::pi * 109.0 *
                                                    static_cast<double>(time++) / sampleRate));
        return peak(render(fixture.plugin, string));
    };
    CHECK(play(24000) > 0.01f);
    {
        const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
        dynamic_cast<PluginEditor&>(*editor).showTuner();
        auto* tuner = findChild<TunerPanel>(*editor, [](const TunerPanel&) { return true; });
        REQUIRE(tuner != nullptr);
        play(24000);
        CHECK(play(24000) < 1.0e-4f);
        for (int i = 0; i < 4; ++i) {
            tuner->refresh();
            play(1600);
        }
        CHECK(std::abs(tuner->pitch() - 109.0) < 0.1);

        // A render does not wait for the tuner.
        fixture.plugin.setNonRealtime(true);
        play(24000);
        CHECK(play(24000) > 0.01f);
        fixture.plugin.setNonRealtime(false);

        // The host stops calling: the last note does not stay on the dial for ever.
        for (int i = 0; i < 60; ++i)
            tuner->refresh();
        CHECK(tuner->pitch() == 0.0);
        play(24000);
        for (int i = 0; i < 4; ++i) {
            tuner->refresh();
            play(1600);
        }
        CHECK(tuner->pitch() > 0.0);

        // The string dies: after a moment the tuner has nothing to say.
        render(fixture.plugin, silence(48000));
        for (int i = 0; i < 40; ++i)
            tuner->refresh();
        CHECK(tuner->pitch() == 0.0);
    }
    // The window is closed with the tuner still open.
    play(24000);
    CHECK(play(24000) > 0.01f);
}

TEST_CASE("the gate silences the hum, and neither the tuner nor the tail of the echo") {
    Fixture fixture;
    set(fixture.plugin, Parameter::gain, 9.0f);
    set(fixture.plugin, Parameter::dirty, 1.0f);
    set(fixture.plugin, Parameter::spaceOn, 0.0f);
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    std::vector<float> hum(48000);
    for (std::size_t i = 0; i < hum.size(); ++i)
        hum[i] = 0.001f * static_cast<float>(std::sin(2 * juce::MathConstants<double>::pi * 50.0 *
                                                      static_cast<double>(i) / sampleRate));
    const auto last = [](const std::vector<float>& samples) {
        return peak({samples.end() - 9600, samples.end()});
    };
    const float loud = last(render(fixture.plugin, hum));
    CHECK_FALSE(fixture.plugin.takeLevels().gateIsClosed);
    set(fixture.plugin, Parameter::gate, -48.0f);
    const float quiet = last(render(fixture.plugin, hum));
    CHECK(loud > 0.01f);
    CHECK(quiet < 0.01f * loud);
    CHECK(fixture.plugin.takeLevels().gateIsClosed);

    // The tuner hears a string that is too weak for the gate.
    std::vector<float> string(48000);
    for (std::size_t i = 0; i < string.size(); ++i)
        string[i] =
            0.0015f * static_cast<float>(std::sin(2 * juce::MathConstants<double>::pi * 110.0 *
                                                  static_cast<double>(i) / sampleRate));
    fixture.plugin.setTuner(true, false);
    render(fixture.plugin, string);
    std::vector<float> heard;
    CHECK(fixture.plugin.copyGuitar(heard, 0.1) == sampleRate);
    CHECK(peak(heard) > 0.0014f);
    fixture.plugin.setTuner(false, false);

    // The gate closes on the silence after a note; its repeats are still there.
    set(fixture.plugin, Parameter::echoOn, 1.0f);
    set(fixture.plugin, Parameter::echoTime, 400.0f);
    set(fixture.plugin, Parameter::echoMix, 8.0f);
    auto note = pluck(4800);
    note.resize(28800);
    const auto repeats = render(fixture.plugin, note);
    CHECK(fixture.plugin.takeLevels().gateIsClosed);
    CHECK(peak({repeats.begin() + 19200, repeats.end()}) > 0.01f);
}

TEST_CASE("the gate comes before the pedals, and starts closed after a bypass") {
    Fixture fixture;
    set(fixture.plugin, Parameter::spaceOn, 0.0f);
    set(fixture.plugin, Parameter::fuzzOn, 1.0f);
    set(fixture.plugin, Parameter::fuzzFuzz, 10.0f);
    set(fixture.plugin, Parameter::fuzzVolume, 10.0f);
    set(fixture.plugin, Parameter::gate, -48.0f);
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    std::vector<float> hum(48000);
    for (std::size_t i = 0; i < hum.size(); ++i)
        hum[i] = 0.001f * static_cast<float>(std::sin(2 * juce::MathConstants<double>::pi * 50.0 *
                                                      static_cast<double>(i) / sampleRate));
    // The fuzz would bring the hum far above the threshold.
    const auto last = [](const std::vector<float>& samples) {
        return peak({samples.end() - 9600, samples.end()});
    };
    const float quiet = last(render(fixture.plugin, hum));
    set(fixture.plugin, Parameter::gate, -80.0f);
    CHECK(quiet < 0.01f * last(render(fixture.plugin, hum)));

    // A loud note, then a bypass: the gate does not remember it.
    set(fixture.plugin, Parameter::gate, -48.0f);
    render(fixture.plugin, pluck(9600, 0.5f));
    CHECK_FALSE(fixture.plugin.takeLevels().gateIsClosed);
    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;
    buffer.clear();
    fixture.plugin.processBlockBypassed(buffer, midi);
    render(fixture.plugin, {hum.begin(), hum.begin() + 480});
    CHECK(fixture.plugin.takeLevels().gateIsClosed);
    fixture.plugin.processBlockBypassed(buffer, midi);
    CHECK_FALSE(fixture.plugin.takeLevels().gateIsClosed); // nothing is silenced any more
}

// Version 0.6 failed this: 21 dB too high for a moment, with these two sounds.
TEST_CASE("an undo that brings another sound back does not burst out") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    const auto choose = [&](const char* name) {
        const auto all = presets.presets();
        const auto found =
            std::ranges::find_if(all, [&](const auto& preset) { return preset.name == name; });
        REQUIRE(found != all.end());
        presets.load(static_cast<int>(found - all.begin()));
    };
    choose("Cathedral");
    juce::MemoryBlock cathedral;
    fixture.plugin.getStateInformation(cathedral);
    choose("Arena Lead");
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    const float before = peak(render(fixture.plugin, pluck(24000)));
    fixture.plugin.setStateInformation(cathedral.getData(), static_cast<int>(cathedral.getSize()));
    CHECK(presets.currentName() == "Cathedral");
    CHECK(peak(render(fixture.plugin, silence(24000))) < 1.1f * before);

    // An undo of a single knob is not heard: no silence in the middle of a note.
    set(fixture.plugin, Parameter::treble, 4.0f);
    juce::MemoryBlock state;
    fixture.plugin.getStateInformation(state);
    set(fixture.plugin, Parameter::treble, 6.0f);
    std::vector<float> note(48000);
    for (std::size_t i = 0; i < note.size(); ++i)
        note[i] = 0.05f * std::sin(static_cast<float>(i) * 0.03f);
    render(fixture.plugin, note);
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    const auto after = render(fixture.plugin, note);
    float lowest = 1.0f;
    for (std::size_t start = 0; start + 480 <= after.size(); start += 480)
        lowest = std::min(lowest, peak({after.begin() + static_cast<std::ptrdiff_t>(start),
                                        after.begin() + static_cast<std::ptrdiff_t>(start + 480)}));
    CHECK(lowest > 0.3f * peak(after));
}

// The tail of a reverb tells whether the curtain has fallen: behind it, everything starts afresh.
TEST_CASE("an undo only lets go of the reverb if it brings another sound back") {
    struct Undo {
        const char* what;
        const char* from; // the sound that plays, then the one that comes back
        const char* to;
        float outputMoves;
        float trebleMoves;
        bool letsGo;
    };
    const auto undo =
        GENERATE(Undo{"the output alone", "Cathedral", "Cathedral", 2.0f, 0.0f, false},
                 Undo{"the treble alone", "Cathedral", "Cathedral", 0.0f, 2.0f, false},
                 Undo{"another sound, half undone", "Cathedral", "Cathedral", 12.0f, 2.0f, true},
                 Undo{"another sound at the same level", "Cathedral", "Autre", 0.0f, 0.0f, true});
    CAPTURE(undo.what);
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    const auto choose = [&](const juce::String& name) {
        const auto all = presets.presets();
        const auto found =
            std::ranges::find_if(all, [&](const auto& preset) { return preset.name == name; });
        REQUIRE(found != all.end());
        presets.load(static_cast<int>(found - all.begin()));
    };
    // The same reverb, under another name.
    choose("Cathedral");
    set(fixture.plugin, Parameter::treble, 9.0f);
    REQUIRE(presets.saveAs("Autre").wasOk());
    choose(undo.from);
    const float output = get(fixture.plugin, Parameter::output);
    choose(undo.to);
    set(fixture.plugin, Parameter::output, output - undo.outputMoves);
    set(fixture.plugin, Parameter::treble,
        get(fixture.plugin, Parameter::treble) - undo.trebleMoves);
    juce::MemoryBlock former;
    fixture.plugin.getStateInformation(former);

    choose(undo.from);
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    render(fixture.plugin, pluck(24000, 0.2f));
    const float tail = peak(render(fixture.plugin, silence(4800)));
    REQUIRE(tail > 0.001f);
    fixture.plugin.setStateInformation(former.getData(), static_cast<int>(former.getSize()));
    const auto after = render(fixture.plugin, silence(19200));
    const float rest = peak({after.begin() + 9600, after.end()});
    if (undo.letsGo)
        CHECK(rest < 0.001f * tail);
    else
        CHECK(rest > 0.2f * tail);
}

TEST_CASE("a project that comes after the first preparation is heard from its first note") {
    Fixture fixture;
    fixture.plugin.presets().load(20);
    set(fixture.plugin, Parameter::gain, 3.0f);
    juce::MemoryBlock project;
    fixture.plugin.getStateInformation(project);
    const auto play = [&](bool isPreparedFirst) {
        const auto plugin = std::make_unique<PluginProcessor>(fixture.presetFolder.folder());
        plugin->setRateAndBufferSizeDetails(sampleRate, blockSize);
        if (isPreparedFirst)
            plugin->prepareToPlay(sampleRate, blockSize);
        plugin->setStateInformation(project.getData(), static_cast<int>(project.getSize()));
        if (!isPreparedFirst)
            plugin->prepareToPlay(sampleRate, blockSize);
        return render(*plugin, pluck(4800));
    };
    const auto expected = play(false);
    CHECK(peak(expected) > 0.001f);
    CHECK(peak({expected.begin(), expected.begin() + 480}) > 0.0f);
    // The microphone may still be on its way: the level of each hundredth of a second is enough.
    const auto heard = play(true);
    for (std::ptrdiff_t start = 480; start + 480 <= 4800; start += 480) {
        const float wanted = peak({expected.begin() + start, expected.begin() + start + 480});
        const float got = peak({heard.begin() + start, heard.begin() + start + 480});
        CAPTURE(start, wanted, got);
        CHECK(std::abs(juce::Decibels::gainToDecibels(got / wanted)) < 3.0f);
    }
}

TEST_CASE("the place of the microphone cannot be automated") {
    Fixture fixture;
    for (const auto& parameter : silverland::parameterSpecs) {
        CAPTURE(parameter.id);
        CHECK(fixture.plugin.parameters().getParameter(parameter.id)->isAutomatable() ==
              (&parameter != &spec(Parameter::microphonePosition)));
    }
}

TEST_CASE("alone, the application takes the guitar input of the audio interface") {
    struct Alone {
        Alone() { set(juce::AudioProcessor::wrapperType_Standalone); }
        ~Alone() { set(juce::AudioProcessor::wrapperType_Undefined); }
        static void set(juce::AudioProcessor::WrapperType type) {
            juce::PluginHostType::jucePlugInClientCurrentWrapperType = type;
        }
    } const alone;
    Fixture fixture;
    REQUIRE(fixture.plugin.getMainBusNumInputChannels() == 2);
    const auto heardBy = [&](PluginProcessor& plugin, int channel) {
        plugin.setRateAndBufferSizeDetails(sampleRate, blockSize);
        plugin.prepareToPlay(sampleRate, blockSize);
        const auto note = pluck(blockSize);
        juce::AudioBuffer<float> buffer(2, blockSize);
        buffer.clear();
        buffer.copyFrom(channel, 0, note.data(), blockSize);
        juce::MidiBuffer midi;
        plugin.processBlock(buffer, midi);
        return plugin.takeLevels().input > 0.01f;
    };
    const auto heard = [&](int channel) { return heardBy(fixture.plugin, channel); };
    CHECK(heard(0));
    CHECK_FALSE(heard(1)); // a singer, perhaps
    fixture.plugin.chooseSoundCard(silverland::SoundCard::steinbergUr12);
    CHECK_FALSE(heard(0));
    CHECK(heard(1));
    // And the next time it is started.
    const auto next = std::make_unique<PluginProcessor>(fixture.presetFolder.folder());
    CHECK_FALSE(heardBy(*next, 0));
    CHECK(heardBy(*next, 1));
}

TEST_CASE("the gate says that it is off, and understands it") {
    Fixture fixture;
    auto* gate = fixture.plugin.parameters().getParameter(spec(Parameter::gate).id);
    const auto off = juce::String::fromUTF8("éteint");
    CHECK(gate->getCurrentValueAsText() == off);
    CHECK(gate->getValueForText(off) == 0.0f);
    set(fixture.plugin, Parameter::gate, -55.0f);
    CHECK(gate->getCurrentValueAsText() == "-55.0 dB");
    CHECK(std::abs(gate->getValueForText("-55.0 dB") - 0.5f) < 0.001f);
}

TEST_CASE("the tuning fork is kept in the project, within reason") {
    Fixture fixture;
    fixture.plugin.tuningFork = 432.0f;
    juce::MemoryBlock state;
    fixture.plugin.getStateInformation(state);
    fixture.plugin.tuningFork = 440.0f;
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(fixture.plugin.tuningFork == 432.0f);

    fixture.plugin.tuningFork = 1.0e9f;
    fixture.plugin.getStateInformation(state);
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(fixture.plugin.tuningFork == PluginProcessor::highestFork);
}

TEST_CASE("the audio interface is chosen once, and a project keeps its own input") {
    using silverland::SoundCard;
    Fixture fixture;
    CHECK(fixture.plugin.soundCard() == SoundCard::focusrite);
    CHECK(get(fixture.plugin, Parameter::inputTrim) == 0.0f);
    set(fixture.plugin, Parameter::inputTrim, 3.0f); // by hand
    juce::MemoryBlock project;
    fixture.plugin.getStateInformation(project);

    const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
    dynamic_cast<PluginEditor&>(*editor).showGuide();
    const auto button = [&](const char* name) {
        return findChild<juce::TextButton>(*editor, [name](const juce::TextButton& candidate) {
            return candidate.getButtonText() == name;
        });
    };
    auto* focusrite = button("Focusrite");
    auto* steinberg = button("Steinberg UR12");
    REQUIRE(focusrite != nullptr);
    REQUIRE(steinberg != nullptr);
    CHECK(focusrite->getToggleState());

    steinberg->onClick();
    CHECK(steinberg->getToggleState());
    CHECK_FALSE(focusrite->getToggleState());
    CHECK(std::abs(get(fixture.plugin, Parameter::inputTrim) + 1.28f) < 0.02f);
    CHECK_FALSE(fixture.plugin.presets().isModified()); // the sound is the same
    // A double click on either Input goes back there, not to 0.
    int inputs = 0;
    findChild<Knob>(*editor, [&](const Knob& knob) {
        if (knob.getTitle() == spec(Parameter::inputTrim).name) {
            ++inputs;
            CHECK(std::abs(knob.getDoubleClickReturnValue() + 1.28) < 0.02);
        }
        return false;
    });
    CHECK(inputs == 2);

    // The next track starts right. An older project does not move.
    const auto next = std::make_unique<PluginProcessor>(fixture.presetFolder.folder());
    CHECK(next->soundCard() == SoundCard::steinbergUr12);
    CHECK(std::abs(get(*next, Parameter::inputTrim) + 1.28f) < 0.02f);
    next->setStateInformation(project.getData(), static_cast<int>(project.getSize()));
    CHECK(std::abs(get(*next, Parameter::inputTrim) - 3.0f) < 0.001f);

    // Another window chooses: this one says so the next time the guide opens.
    next->chooseSoundCard(SoundCard::focusrite);
    auto* guide = findChild<InputGuide>(*editor, [](const InputGuide&) { return true; });
    REQUIRE(guide != nullptr);
    guide->setVisible(false);
    guide->setVisible(true);
    CHECK(focusrite->getToggleState());
    steinberg->onClick();

    focusrite->onClick();
    CHECK(fixture.plugin.soundCard() == SoundCard::focusrite);
    CHECK(get(fixture.plugin, Parameter::inputTrim) == 0.0f);
}

TEST_CASE("a damaged file of the audio interface is a Focusrite") {
    const juce::ScopedJuceInitialiser_GUI juce;
    const TemporaryFolder folder;
    REQUIRE(folder.folder().createDirectory().wasOk());
    const auto file = folder.folder().getSiblingFile("sound-card.txt");
    REQUIRE(file.replaceWithData("\0\xff\xfe steinberg", 13));
    const auto plugin = std::make_unique<PluginProcessor>(folder.folder());
    CHECK(plugin->soundCard() == silverland::SoundCard::focusrite);
    CHECK(get(*plugin, Parameter::inputTrim) == 0.0f);
}

TEST_CASE("the size of the window is kept, and an undo in the host does not touch it") {
    Fixture fixture;
    fixture.plugin.editorWidth = 1400;
    juce::MemoryBlock state;
    fixture.plugin.getStateInformation(state);
    fixture.plugin.editorWidth = 0;
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(fixture.plugin.editorWidth == 1400);

    const std::unique_ptr<juce::AudioProcessorEditor> editor(
        fixture.plugin.createEditorAndMakeActive());
    CHECK(editor->getWidth() == 1400);
    CHECK(editor->getHeight() == 900);
    editor->setSize(1120, 720);
    fixture.plugin.tuningFork = 432.0f;
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(fixture.plugin.editorWidth == 1120);
    CHECK(fixture.plugin.tuningFork == 432.0f);
}

TEST_CASE("each control of the pictures turns what is written beside it") {
    namespace amp = scene::amp;
    namespace pedals = scene::pedals;
    namespace rack = scene::rack;
    struct Place {
        int page;
        scene::Point at;
        Parameter parameter;
    };
    constexpr float faderY = (rack::faderTop + rack::faderBottom) / 2;
    const std::vector<Place> places{
        {0, {93, 89}, Parameter::inputTrim},
        {0, {scene::width - 177, 89}, Parameter::gate},
        {0, {scene::width - 93, 89}, Parameter::output},
        {0, pedals::compressorKnobs[0], Parameter::compressorOutput},
        {0, pedals::compressorKnobs[1], Parameter::compressorSensitivity},
        {0, pedals::compressorFoot, Parameter::compressorOn},
        {0, pedals::overdriveKnobs[0], Parameter::driveDrive},
        {0, pedals::overdriveKnobs[1], Parameter::driveAccent},
        {0, pedals::overdriveKnobs[2], Parameter::driveTone},
        {0, pedals::overdriveKnobs[3], Parameter::driveLevel},
        {0, pedals::overdriveSwitch, Parameter::driveRock},
        {0, pedals::overdriveFoot, Parameter::driveOn},
        {0, pedals::fuzzKnobs[0], Parameter::fuzzVolume},
        {0, pedals::fuzzKnobs[1], Parameter::fuzzFuzz},
        {0, pedals::fuzzFoot, Parameter::fuzzOn},
        {0, pedals::chorusKnobs[0], Parameter::chorusRate},
        {0, pedals::chorusKnobs[1], Parameter::chorusDepth},
        {0, {985, 500}, Parameter::chorusOn},
        {1, {amp::knobX[0], amp::knobY}, Parameter::treble},
        {1, {amp::knobX[1], amp::knobY}, Parameter::middle},
        {1, {amp::knobX[2], amp::knobY}, Parameter::bass},
        {1, {amp::knobX[3], amp::knobY}, Parameter::contour},
        {1, {amp::knobX[4], amp::knobY}, Parameter::gain},
        {1, {amp::knobX[5], amp::knobY}, Parameter::master},
        {1, {amp::switchX[0], amp::switchY}, Parameter::bright},
        {1, {amp::switchX[1], amp::switchY}, Parameter::mid},
        {1, {amp::switchX[2], amp::switchY}, Parameter::deep},
        {1, amp::dirty, Parameter::dirty},
        {1, amp::standby, Parameter::play},
        {2, scene::cab::speaker, Parameter::microphonePosition},
        {3, rack::echoMode, Parameter::echoMode},
        {3, {rack::echoKnobX[0], rack::echoKnobY[0]}, Parameter::echoTime},
        {3, {rack::echoKnobX[1], rack::echoKnobY[0]}, Parameter::echoFeedback},
        {3, {rack::echoKnobX[2], rack::echoKnobY[0]}, Parameter::echoModulation},
        {3, {rack::echoKnobX[3], rack::echoKnobY[0]}, Parameter::echoMix},
        {3, {rack::echoKnobX[0], rack::echoKnobY[1]}, Parameter::echoDrive},
        {3, {rack::echoKnobX[1], rack::echoKnobY[1]}, Parameter::echoBass},
        {3, {rack::echoKnobX[2], rack::echoKnobY[1]}, Parameter::echoTreble},
        {3, {rack::echoKnobX[3], rack::echoKnobY[1]}, Parameter::echoWidth},
        {3, rack::echoSync, Parameter::echoSync},
        {3, rack::echoPower, Parameter::echoOn},
        {3, rack::reverbMode, Parameter::spaceMode},
        {3, {rack::faderX[0], faderY}, Parameter::spacePreDelay},
        {3, {rack::faderX[1], faderY}, Parameter::spaceDecay},
        {3, {rack::faderX[2], faderY}, Parameter::spaceLowCut},
        {3, {rack::faderX[3], faderY}, Parameter::spaceHighCut},
        {3, {rack::faderX[4], faderY}, Parameter::spaceMix},
        {3, rack::reverbPower, Parameter::spaceOn}};
    CHECK(places.size() == silverland::parameterCount);

    Fixture fixture;
    const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
    auto& window = dynamic_cast<PluginEditor&>(*editor);
    auto& stage = *window.getChildComponent(0);
    const auto all = [&] {
        std::vector<float> values;
        for (const auto& parameter : silverland::parameterSpecs)
            values.push_back(
                fixture.plugin.parameters().getRawParameterValue(parameter.id)->load());
        return values;
    };
    for (const auto& place : places) {
        CAPTURE(spec(place.parameter).name, place.page, place.at.x, place.at.y);
        window.showPage(place.page);
        auto* under = stage.getComponentAt(juce::Point<float>(place.at.x, place.at.y).toInt());
        const auto before = all();
        if (auto* slider = dynamic_cast<juce::Slider*>(under)) {
            const bool isHigh = slider->getValue() > slider->getMinimum();
            slider->setValue(isHigh ? slider->getMinimum() : slider->getMaximum(),
                             juce::sendNotificationSync);
        } else {
            auto* button = dynamic_cast<juce::Button*>(under);
            REQUIRE(button != nullptr);
            CHECK_FALSE(button->getMouseClickGrabsKeyboardFocus()); // Return belongs to the host
            button->setToggleState(!button->getToggleState(), juce::sendNotificationSync);
        }
        const auto after = all();
        for (std::size_t i = 0; i < after.size(); ++i) {
            CAPTURE(silverland::parameterSpecs[i].id);
            CHECK((after[i] != before[i]) == (i == static_cast<std::size_t>(place.parameter)));
        }
    }
}

TEST_CASE("each button of the header does what it says") {
    Fixture fixture;
    const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
    const auto press = [&](const juce::String& name) {
        auto* button = findChild<juce::Button>(*editor, [&](const juce::Button& candidate) {
            return candidate.getButtonText() == name || candidate.getName() == name;
        });
        CAPTURE(name.toStdString());
        REQUIRE(button != nullptr);
        CHECK_FALSE(button->getMouseClickGrabsKeyboardFocus());
        button->onClick();
    };
    auto* tuner = findChild<TunerPanel>(*editor, [](const TunerPanel&) { return true; });
    auto* guide = findChild<InputGuide>(*editor, [](const InputGuide&) { return true; });
    press("Tuner");
    CHECK(tuner->isVisible());
    CHECK_FALSE(guide->isVisible());
    tuner->setVisible(false);
    press(juce::String::fromUTF8("Régler ma carte son"));
    CHECK(guide->isVisible());
    CHECK_FALSE(tuner->isVisible());
    // The line of help stays over the veil of the panels.
    auto& stage = *guide->getParentComponent();
    const auto* highest = stage.getChildComponent(stage.getNumChildComponents() - 1);
    CHECK(highest != guide);
    CHECK(highest->getBottom() == scene::height);

    // The A of the tuner is in the project: the host must know that there is something to save.
    struct Host final : juce::AudioProcessorListener {
        int changes = 0;
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails& details) override {
            changes += details.nonParameterStateChanged ? 1 : 0;
        }
    } host;
    fixture.plugin.addListener(&host);
    auto* higher = findChild<juce::TextButton>(
        *tuner, [](const juce::TextButton& button) { return button.getButtonText() == "+"; });
    REQUIRE(higher != nullptr);
    higher->onClick();
    CHECK(fixture.plugin.tuningFork == 441.0f);
    CHECK(host.changes == 1);
    fixture.plugin.removeListener(&host);

    auto& presets = fixture.plugin.presets();
    press("Son suivant");
    CHECK(presets.currentIndex() == 1);
    press("Son suivant");
    CHECK(presets.currentIndex() == 2);
    press(juce::String::fromUTF8("Son précédent"));
    CHECK(presets.currentIndex() == 1);
}

TEST_CASE("the guide never says that all is well when it is not") {
    Fixture fixture;
    InputGuide guide(fixture.plugin);
    guide.setVisible(false);
    guide.setVisible(true);
    const auto says = [&](float decibels, bool hasClipped = false) {
        guide.setVisible(false); // forgets what it has heard
        guide.setVisible(true);
        guide.refresh(
            {juce::Decibels::decibelsToGain(decibels), 0.0f, 0.0f, hasClipped, false, false});
        return juce::String::fromUTF8(guide.verdict().text);
    };
    const auto isFine = [&](float decibels) { return says(decibels).startsWith("C'est bon"); };
    CHECK(says(-90).startsWith("Joue un accord"));
    CHECK(says(-29).startsWith("Un peu faible"));
    CHECK(isFine(-27));
    CHECK(isFine(-20));
    CHECK(isFine(-15));
    CHECK(says(-13).startsWith("Fort"));
    CHECK(says(-20, true).startsWith("La carte son sature"));
    CHECK(isFine(-20)); // and the next time the gain has been turned down

    // The Input of another track, or turned by hand: it comes before the level.
    set(fixture.plugin, Parameter::inputTrim, 6.0f);
    CHECK(says(-20).startsWith("INPUT n'est pas"));
    fixture.plugin.chooseSoundCard(silverland::SoundCard::steinbergUr12);
    CHECK(isFine(-20));
    set(fixture.plugin, Parameter::inputTrim, 0.0f);
    CHECK(says(-20).startsWith("INPUT n'est pas"));
}

TEST_CASE("the window follows the sound: its meters, and the lamp of the gate") {
    Fixture fixture;
    set(fixture.plugin, Parameter::gate, -40.0f);
    const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
    const auto lamp = [&] {
        juce::Image image(juce::Image::RGB, editor->getWidth(), editor->getHeight(), true,
                          juce::SoftwareImageType());
        juce::Graphics graphics(image);
        editor->paintEntireComponent(graphics, true);
        const auto colour = image.getPixelAt(scene::width - 149, 49);
        return static_cast<int>(colour.getBlue()) - static_cast<int>(colour.getRed());
    };
    CHECK(lamp() < 40);
    render(fixture.plugin, pluck(4800, 0.5f));
    render(fixture.plugin, silence(24000));
    wait(200);
    CHECK(fixture.plugin.takeLevels().input == 0.0f); // the window has read them
    CHECK(lamp() > 80);
}

TEST_CASE("the microphone is heard when it moves while playing") {
    Fixture fixture;
    set(fixture.plugin, Parameter::spaceOn, 0.0f);
    std::vector<float> high(9600);
    for (std::size_t i = 0; i < high.size(); ++i)
        high[i] = 0.02f * std::sin(static_cast<float>(i) * 0.52f); // 4 kHz
    const auto level = [&] {
        const auto sound = render(fixture.plugin, high);
        return peak({sound.begin() + 4800, sound.end()});
    };
    set(fixture.plugin, Parameter::microphonePosition, 0.0f);
    fixture.plugin.prepareToPlay(sampleRate, blockSize);
    render(fixture.plugin, high);
    const float centre = level();
    set(fixture.plugin, Parameter::microphonePosition, 10.0f);
    wait(200);
    // The convolution takes it on a thread of its own.
    render(fixture.plugin, high);
    juce::Thread::sleep(200);
    render(fixture.plugin, high);
    const float edge = level();
    CHECK(std::max(centre, edge) > 1.3f * std::min(centre, edge));
}

TEST_CASE("the editor can be opened, looked through and closed repeatedly") {
    Fixture fixture;
    for (int i = 0; i < 5; ++i) {
        const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
        REQUIRE(editor != nullptr);
        for (int page = 0; page < Header::pageCount; ++page) {
            dynamic_cast<PluginEditor&>(*editor).showPage(page);
            juce::Image image(juce::Image::RGB, editor->getWidth(), editor->getHeight(), true,
                              juce::SoftwareImageType());
            juce::Graphics graphics(image);
            editor->paintEntireComponent(graphics, true);
            // Something is there: the pictures were found.
            CHECK(image.getPixelAt(image.getWidth() / 2, image.getHeight() / 2).getBrightness() >
                  0.02f);
        }
    }
}

// Hidden: run it by name to look at the interface without a host.
//   silverland_plugin_tests "[snapshot]"
TEST_CASE("write pictures of the editor", "[.][snapshot]") {
    Fixture fixture;
    openEverything(fixture.plugin);
    set(fixture.plugin, Parameter::spaceMode, 2.0f);
    set(fixture.plugin, Parameter::bright, 1.0f);
    render(fixture.plugin, pluck(9600));
    const std::unique_ptr<juce::AudioProcessorEditor> editor(fixture.plugin.createEditor());
    wait(500);
    auto& window = dynamic_cast<PluginEditor&>(*editor);
    auto* tuner = findChild<TunerPanel>(window, [](const TunerPanel&) { return true; });
    auto* guide = findChild<InputGuide>(window, [](const InputGuide&) { return true; });
    for (int page = 0; page <= Header::pageCount + 2; ++page) {
        if (page < Header::pageCount) {
            window.showPage(page);
        } else if (page == Header::pageCount) {
            window.showTuner();
            std::vector<float> string(48000);
            for (std::size_t i = 0; i < string.size(); ++i)
                string[i] = 0.05f * std::sin(static_cast<float>(i) * 0.014488f); // a flat A
            render(fixture.plugin, string);
            for (int i = 0; i < 30; ++i)
                tuner->refresh();
        } else {
            fixture.plugin.chooseSoundCard(page == Header::pageCount + 1
                                               ? silverland::SoundCard::focusrite
                                               : silverland::SoundCard::steinbergUr12);
            tuner->setVisible(false);
            guide->setVisible(false);
            window.showGuide();
        }
        juce::Image image(juce::Image::RGB, editor->getWidth(), editor->getHeight(), true,
                          juce::SoftwareImageType());
        {
            juce::Graphics graphics(image);
            editor->paintEntireComponent(graphics, true);
        }
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile(
            "editor-" + juce::String(page) + ".png");
        file.deleteFile();
        juce::FileOutputStream stream(file);
        REQUIRE(juce::PNGImageFormat().writeImageToStream(image, stream));
    }
}

// The lab measures the core alone. This is the whole plugin, cabinet included.
TEST_CASE("measure the load of the plugin", "[.][load]") {
    for (const double rate : {48000.0, 192000.0})
        for (const int length : {32, 128, 480}) {
            Fixture fixture(rate);
            set(fixture.plugin, Parameter::spaceOn, 0.0f);
            for (const bool isFull : {false, true}) {
                if (isFull)
                    openEverything(fixture.plugin);
                fixture.plugin.prepareToPlay(rate, length);
                juce::AudioBuffer<float> buffer(2, length);
                juce::MidiBuffer midi;
                const auto input = pluck(length, 0.2f);
                std::vector<double> times;
                for (int block = 0; block < static_cast<int>(rate) / length; ++block) {
                    buffer.copyFrom(0, 0, input.data(), length);
                    const auto start = juce::Time::getHighResolutionTicks();
                    fixture.plugin.processBlock(buffer, midi);
                    times.push_back(juce::Time::highResolutionTicksToSeconds(
                        juce::Time::getHighResolutionTicks() - start));
                }
                std::ranges::sort(times);
                const double budget = length / rate / 100;
                std::printf("%6.0f Hz, blocks of %3d, %s: median %5.1f %%, 99th %5.1f %%\n", rate,
                            length, isFull ? "effects on " : "effects off",
                            times[times.size() / 2] / budget,
                            times[times.size() * 99 / 100] / budget);
            }
        }
}
