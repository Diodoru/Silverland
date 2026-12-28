#include "silverland/dsp/FaultGuard.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using silverland::applyCeiling;
using silverland::FaultGuard;

namespace {
constexpr double sampleRate = 48000.0;
constexpr float infinity = std::numeric_limits<float>::infinity();
constexpr float notANumber = std::numeric_limits<float>::quiet_NaN();
} // namespace

TEST_CASE("the guard leaves a healthy signal untouched") {
    FaultGuard guard;
    guard.prepare(sampleRate);

    // +24 dBFS is far too loud, but it is still a signal.
    std::vector<float> samples{0.0f, 0.5f, -1.0f, 16.0f, -16.0f};
    const auto original = samples;

    CHECK_FALSE(guard.process(samples));
    CHECK(samples == original);
}

TEST_CASE("the guard silences a fault, then recovers within 100 ms") {
    const float fault = GENERATE(notANumber, infinity, -infinity, 1.0e6f, -1.0e6f);

    FaultGuard guard;
    guard.prepare(sampleRate);

    std::vector<float> samples(4800, 0.5f);
    samples[100] = fault;

    CHECK(guard.process(samples));
    CHECK(std::ranges::all_of(samples, [](float s) { return std::isfinite(s); }));
    CHECK(std::ranges::all_of(samples, [](float s) { return std::abs(s) <= 0.5f; }));
    CHECK(samples[99] == 0.5f);
    CHECK(samples[100] == 0.0f);
    CHECK(samples.back() == 0.5f);

    CHECK_FALSE(guard.process(samples));
}

TEST_CASE("the sound comes back gently after a fault") {
    FaultGuard guard;
    guard.prepare(sampleRate);
    std::vector<float> samples(4800, 0.5f);
    samples[100] = notANumber;
    CHECK(guard.process(samples));
    // Silence for 20 ms, then 30 ms to come back: whatever broke must not hurt the ears.
    CHECK(std::ranges::all_of(samples.begin() + 100, samples.begin() + 100 + 950,
                              [](float s) { return s == 0.0f; }));
    float largest = 0.0f;
    for (std::size_t i = 1050; i < samples.size(); ++i)
        largest = std::max(largest, samples[i] - samples[i - 1]);
    CHECK(largest < 0.5f / 1000);
    CHECK(samples[100 + 960 + 720] < 0.3f);
}

TEST_CASE("the ceiling holds for any input, and says when it acts") {
    std::vector<float> loud{0.25f, 1.5f, -20.0f, infinity, -infinity, notANumber};
    CHECK(applyCeiling(loud));
    CHECK(loud == std::vector<float>{0.25f, 1.0f, -1.0f, 0.0f, 0.0f, 0.0f});

    std::vector<float> fine{0.0f, 1.0f, -1.0f, 0.5f};
    const auto original = fine;
    CHECK_FALSE(applyCeiling(fine));
    CHECK(fine == original);
}
