#include "AllocationProbe.h"
#include "PluginEditor.h"
#include "TestSupport.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <limits>
#include <random>

using namespace test;
using silverland::Parameter;

namespace {

constexpr float infinity = std::numeric_limits<float>::infinity();
constexpr float notANumber = std::numeric_limits<float>::quiet_NaN();

/// A plugin ready to play, with the JUCE message loop that its parameters need.
struct Fixture {
    Fixture() { plugin.prepareToPlay(sampleRate, blockSize); }

    juce::ScopedJuceInitialiser_GUI juce;
    PluginProcessor plugin;
};

/// The output of a plugin that has never played before.
template <typename NextLength>
std::vector<float> renderFresh(const std::vector<float>& input, NextLength nextLength) {
    Fixture fixture;
    return render(fixture.plugin, input, nextLength);
}

std::vector<float> renderFresh(const std::vector<float>& input) {
    return renderFresh(input, [] { return blockSize; });
}

} // namespace

TEST_CASE("the output does not depend on the block size") {
    const auto input = pluck(24000);
    const auto reference = renderFresh(input);

    for (const int length : {1, 17, 64, 441})
        CHECK(largestDifference(renderFresh(input, [=] { return length; }), reference) < 1.0e-6f);

    std::mt19937 random(1);
    std::uniform_int_distribution<int> lengths(1, blockSize);
    CHECK(largestDifference(renderFresh(input, [&] { return lengths(random); }), reference) <
          1.0e-6f);
}

TEST_CASE("a block longer than announced is still processed correctly") {
    const auto input = pluck(24000);
    const auto reference = renderFresh(input);
    CHECK(largestDifference(renderFresh(input, [] { return 5000; }), reference) < 1.0e-6f);
}

TEST_CASE("a fault in the input never reaches the output, and the sound comes back") {
    const float fault = GENERATE(notANumber, infinity, -infinity, 1.0e30f);
    Fixture fixture;

    const std::vector<float> steady(24000, 0.1f);
    const auto healthy = render(fixture.plugin, steady).back();

    auto input = steady;
    input[100] = fault;
    const auto output = render(fixture.plugin, input);

    CHECK(allFinite(output));
    CHECK(peak(output) <= 1.0f);
    // 100 ms after the fault, plus the length of the built-in cabinet.
    CHECK(std::abs(output[100 + 4800 + 1920] - healthy) < 1.0e-4f);
}

TEST_CASE("the output never exceeds 0 dBFS") {
    Fixture fixture;
    set(fixture.plugin, Parameter::inputTrim, 12.0f);
    set(fixture.plugin, Parameter::output, 12.0f);
    CHECK(peak(render(fixture.plugin, pluck(24000, 16.0f))) == 1.0f); // +24 dBFS in
}

TEST_CASE("silence in gives silence out") {
    Fixture fixture;
    render(fixture.plugin, pluck(24000));
    const auto output = render(fixture.plugin, std::vector<float>(48000, 0.0f));
    CHECK(peak({output.begin() + 24000, output.end()}) == 0.0f);
}

TEST_CASE("processing does not allocate") {
    Fixture fixture;
    juce::AudioBuffer<float> buffer(2, blockSize);
    juce::MidiBuffer midi;

    for (int block = 0; block < 200; ++block) {
        set(fixture.plugin, Parameter::output, block % 2 == 0 ? -6.0f : 0.0f);
        set(fixture.plugin, Parameter::cabinet, block % 20 < 10 ? 1.0f : 0.0f);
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
        delete new int(1); // NOLINT: the point is to allocate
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

    PluginProcessor restored;
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    restored.prepareToPlay(sampleRate, blockSize);
    CHECK(largestDifference(render(restored, input), expected) == 0.0f);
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
