#include "AllocationProbe.h"
#include "TestSupport.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <atomic>
#include <memory>
#include <thread>

using namespace test;

namespace {

std::vector<float> run(CabinetSlot& cabinet, std::vector<float> samples, bool offline = false) {
    for (std::size_t start = 0; start < samples.size(); start += blockSize)
        cabinet.process(std::span(samples).subspan(
                            start, std::min<std::size_t>(blockSize, samples.size() - start)),
                        offline);
    return samples;
}

/// What the cabinet should do, computed sample by sample.
std::vector<float> convolved(const std::vector<float>& input, float position, double rate) {
    const auto response = silverland::resampled(silverland::makeCabinet(position), rate);
    std::vector<float> output(input.size());
    for (std::size_t i = 0; i < output.size(); ++i) {
        double sum = 0.0;
        for (std::size_t j = 0; j <= i && j < response.samples.size(); ++j)
            sum += static_cast<double>(response.samples[j]) * static_cast<double>(input[i - j]);
        output[i] = static_cast<float>(sum);
    }
    return output;
}

} // namespace

TEST_CASE("the cabinet is heard from the first sample, without delay, at every rate") {
    const double rate = GENERATE(44100.0, 48000.0, 96000.0);
    CabinetSlot cabinet;
    cabinet.prepare(rate, blockSize);
    const auto input = pluck(4800);
    CHECK(largestDifference(run(cabinet, input), convolved(input, 5.0f, rate)) < 1.0e-5f);
}

TEST_CASE("a microphone moved before playing is already in place") {
    CabinetSlot cabinet;
    cabinet.placeMicrophone(1.0f);
    cabinet.prepare(sampleRate, blockSize);
    const auto input = pluck(4800);
    CHECK(largestDifference(run(cabinet, input), convolved(input, 1.0f, sampleRate)) < 1.0e-5f);
}

TEST_CASE("a microphone moved during a render is in place at once") {
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize);
    cabinet.placeMicrophone(9.0f);
    const auto input = pluck(4800);
    CHECK(largestDifference(run(cabinet, input, true), convolved(input, 9.0f, sampleRate)) <
          1.0e-5f);
}

TEST_CASE("a microphone moved while playing arrives without a click") {
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize);
    std::vector<float> note(48000);
    for (std::size_t i = 0; i < note.size(); ++i)
        note[i] = 0.1f * static_cast<float>(std::sin(0.02 * static_cast<double>(i)));

    const auto largestStep = [](const std::vector<float>& samples) {
        float largest = 0.0f;
        for (std::size_t i = 1; i < samples.size(); ++i)
            largest = std::max(largest, std::abs(samples[i] - samples[i - 1]));
        return largest;
    };
    run(cabinet, note);
    const auto before = run(cabinet, note);
    cabinet.placeMicrophone(0.0f);
    // JUCE prepares the new response on a thread of its own.
    std::vector<float> during;
    for (int i = 0; i < 20; ++i) {
        const auto block = run(cabinet, std::vector<float>(note.begin(), note.begin() + 4824));
        during.insert(during.end(), block.begin(), block.end());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    // 4824 samples are close to a whole number of periods; the joints cost a little.
    CHECK(largestStep(during) < 1.6f * largestStep(before));
    const auto after = run(cabinet, note);
    CHECK(std::abs(peak(after) - peak(before)) > 0.01f * peak(before));
}

TEST_CASE("collecting a new cabinet does not allocate on the audio thread more than JUCE does") {
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize);
    std::vector<float> block(blockSize, 0.1f);
    cabinet.placeMicrophone(3.0f);
    std::size_t allocations = 0;
    {
        const AllocationProbe probe;
        cabinet.process(block, false);
        allocations = probe.count();
    }
    CHECK(allocations == 0);
}

// Proves the absence of data races only under ThreadSanitizer, in the Linux CI.
TEST_CASE("the microphone can move while playing") {
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize);
    std::atomic<bool> stop{false};
    std::thread mover([&] {
        for (int i = 0; i < 60; ++i)
            cabinet.placeMicrophone(static_cast<float>(i % 11));
        stop = true;
    });
    bool healthy = true;
    while (!stop)
        healthy = allFinite(run(cabinet, pluck(blockSize))) && healthy;
    mover.join();
    CHECK(healthy);
}
