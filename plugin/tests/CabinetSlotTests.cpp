#include "AllocationProbe.h"
#include "TestSupport.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <limits>
#include <thread>

using namespace test;

namespace {

std::vector<float> run(CabinetSlot& cabinet, std::vector<float> samples, bool enabled = true,
                       bool offline = false) {
    for (std::size_t start = 0; start < samples.size(); start += blockSize)
        cabinet.process(std::span(samples).subspan(
                            start, std::min<std::size_t>(blockSize, samples.size() - start)),
                        enabled, offline);
    return samples;
}

std::vector<float> scaled(std::vector<float> samples, float gain) {
    for (float& sample : samples)
        sample *= gain;
    return samples;
}

} // namespace

TEST_CASE("a response loaded before playing is active from the first sample, without delay") {
    const WavFile wav(impulse());
    CabinetSlot cabinet;
    REQUIRE(cabinet.load(wav.file()).wasOk());
    cabinet.prepare(sampleRate, blockSize);

    const auto input = pluck(4800);
    CHECK(largestDifference(run(cabinet, input), scaled(input, impulseGain())) < 1.0e-6f);
}

TEST_CASE("a response loaded during a render is active at once") {
    const WavFile wav(impulse());
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize);
    REQUIRE(cabinet.load(wav.file()).wasOk());

    const auto input = pluck(4800);
    CHECK(largestDifference(run(cabinet, input, true, true), scaled(input, impulseGain())) <
          1.0e-6f);
}

TEST_CASE("a response loaded while playing arrives without a click") {
    const WavFile wav(impulse());
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize);

    // A constant input: any jump in the output comes from the change of cabinet.
    const std::vector<float> steady(blockSize, 0.1f);
    std::vector<float> output;
    const auto play = [&](int blocks) {
        for (int i = 0; i < blocks; ++i) {
            const auto block = run(cabinet, steady);
            output.insert(output.end(), block.begin(), block.end());
            juce::Thread::sleep(1); // the new response is prepared on a background thread
        }
    };

    play(20);
    output.clear();
    REQUIRE(cabinet.load(wav.file()).wasOk());
    play(200);

    float largestStep = 0.0f;
    for (std::size_t i = 1; i < output.size(); ++i)
        largestStep = std::max(largestStep, std::abs(output[i] - output[i - 1]));

    CHECK(largestStep < 0.001f);
    CHECK(std::abs(output.back() - 0.1f * impulseGain()) < 1.0e-5f);
}

TEST_CASE("the level of a cabinet does not depend on the project sample rate") {
    const WavFile wav(impulse(100), 48000.0);
    CabinetSlot cabinet;
    REQUIRE(cabinet.load(wav.file()).wasOk());
    cabinet.prepare(96000.0, blockSize);

    // A steady input settles on the gain at 0 Hz.
    const auto output = run(cabinet, std::vector<float>(9600, 0.1f));
    CHECK(std::abs(output.back() - 0.1f * impulseGain(48000.0)) < 1.0e-3f);
}

TEST_CASE("switched off, the cabinet lets the signal through") {
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize);

    const auto input = pluck(9600);
    auto output = run(cabinet, input, false);
    // The switch fades: compare once it has settled.
    CHECK(largestDifference({output.begin() + 4800, output.end()},
                            {input.begin() + 4800, input.end()}) < 1.0e-6f);
}

TEST_CASE("an unusable file is refused and the cabinet stays") {
    const WavFile good(impulse());
    const WavFile silent(std::vector<float>(100, 0.0f));
    const WavFile broken({1.0f, std::numeric_limits<float>::quiet_NaN()});
    const juce::File missing = good.file().getSiblingFile("silverland-missing.wav");

    juce::TemporaryFile notAudio(".wav");
    REQUIRE(notAudio.getFile().replaceWithText("not audio"));

    CabinetSlot cabinet;
    REQUIRE(cabinet.load(good.file()).wasOk());
    for (const auto& file : {silent.file(), broken.file(), missing, notAudio.getFile()}) {
        CHECK(cabinet.load(file).failed());
        CHECK(cabinet.file() == good.file());
    }
}

TEST_CASE("a missing file in a saved project is remembered") {
    const auto missing = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("silverland-missing.wav");
    CabinetSlot cabinet;
    cabinet.restore(missing);
    cabinet.prepare(sampleRate, blockSize);

    CHECK(cabinet.file() == missing);
    CHECK(cabinet.description().contains("introuvable"));
    CHECK(peak(run(cabinet, pluck(4800))) > 0.01f);
}

TEST_CASE("collecting a new response does not allocate on the audio thread") {
    const WavFile wav(impulse());
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize);
    std::vector<float> samples = pluck(blockSize);

    for (int round = 0; round < 5; ++round) {
        REQUIRE(cabinet.load(wav.file()).wasOk());
        for (int block = 0; block < 100; ++block) {
            std::size_t allocations = 0;
            {
                const AllocationProbe probe;
                cabinet.process(samples, true, false);
                allocations = probe.count();
            }
            REQUIRE(allocations == 0);
            juce::Thread::sleep(block < 20 ? 1 : 0);
        }
    }
}

TEST_CASE("cabinets can be changed from another thread while playing") {
    const WavFile first(impulse());
    const WavFile second(impulse(20));
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize);

    std::atomic<bool> stop{false};
    std::thread loader([&] {
        for (int i = 0; i < 200; ++i)
            juce::ignoreUnused(cabinet.load(i % 2 == 0 ? first.file() : second.file()));
        stop = true;
    });

    bool healthy = true;
    while (!stop)
        healthy = allFinite(run(cabinet, pluck(blockSize))) && healthy;
    loader.join();
    CHECK(healthy);
}
