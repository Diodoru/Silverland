#include "silverland/dsp/SmoothedGain.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using Catch::Matchers::WithinAbs;
using silverland::SmoothedGain;

namespace {
constexpr double sampleRate = 48000.0;

std::vector<float> glide(std::size_t blockSize) {
    SmoothedGain gain;
    gain.prepare(sampleRate);
    gain.setTarget(0.25f);

    std::vector<float> samples(4800, 1.0f);
    for (std::size_t start = 0; start < samples.size(); start += blockSize)
        gain.process(
            std::span(samples).subspan(start, std::min(blockSize, samples.size() - start)));
    return samples;
}
} // namespace

TEST_CASE("a gain glides to its target without a step") {
    const auto samples = glide(512);

    // The glide starts from 1: the very first sample must not jump either.
    float previous = 1.0f;
    float largestStep = 0.0f;
    for (const float sample : samples) {
        largestStep = std::max(largestStep, std::abs(sample - previous));
        previous = sample;
    }

    CHECK(largestStep < 0.002f);
    CHECK_THAT(samples.back(), WithinAbs(0.25, 1.0e-3));
}

TEST_CASE("a gain lands on its target, to the bit") {
    // The last steps are too small for a float: it used to stop a hair before.
    for (const double rate : {44100.0, 48000.0, 96000.0, 192000.0}) {
        SmoothedGain gain;
        gain.setTarget(0.4f);
        gain.prepare(rate);
        gain.setTarget(1.0f);
        std::vector<float> samples(static_cast<std::size_t>(rate / 2), 1.0f);
        gain.process(samples);
        CHECK(samples.back() == 1.0f);
    }
}

TEST_CASE("a gliding gain does not depend on the block size") {
    const auto reference = glide(4800);
    for (const std::size_t blockSize : {1u, 17u, 64u, 441u})
        CHECK(glide(blockSize) == reference);
}

TEST_CASE("resetting a gain jumps to the target") {
    SmoothedGain gain;
    gain.prepare(sampleRate);
    gain.setTarget(0.5f);
    gain.reset();

    std::vector<float> samples(1, 1.0f);
    gain.process(samples);
    CHECK_THAT(samples[0], WithinAbs(0.5, 1.0e-7));
}
