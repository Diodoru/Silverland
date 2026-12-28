#include "silverland/dsp/ImpulseResponse.h"

#include "silverland/dsp/Cabinet.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <complex>
#include <numbers>

using namespace silverland;
using Catch::Matchers::WithinAbs;

namespace {

/// Gain at a frequency in dB, independent of the sample rate of the response.
double decibelsAt(const ImpulseResponse& response, double frequency) {
    std::complex<double> sum;
    for (std::size_t i = 0; i < response.samples.size(); ++i)
        sum += static_cast<double>(response.samples[i]) *
               std::polar(1.0, -2 * std::numbers::pi * frequency * static_cast<double>(i) /
                                   response.sampleRate);
    return 20 * std::log10(std::abs(sum));
}

} // namespace

// The interpolation should start just before the first sample. That part is cut rather than
// delaying the sound, which costs up to 0.12 dB at 10 kHz, where a guitar speaker is almost silent.
TEST_CASE("resampling a cabinet keeps its sound") {
    const auto original = resampled(makeCabinet(), GENERATE(44100.0, 48000.0, 96000.0));
    const auto other = resampled(original, GENERATE(44100.0, 48000.0, 96000.0));

    for (const double frequency : {80.0, 200.0, 1000.0, 3000.0, 5000.0, 8000.0, 10000.0}) {
        CAPTURE(original.sampleRate, other.sampleRate, frequency);
        CHECK_THAT(decibelsAt(other, frequency), WithinAbs(decibelsAt(original, frequency), 0.2));
    }
}

TEST_CASE("resampling to the same rate changes nothing") {
    const auto cabinet = makeCabinet();
    CHECK(resampled(cabinet, cabinet.sampleRate).samples == cabinet.samples);
}

TEST_CASE("the average gain is that of the response") {
    ImpulseResponse half{{0.5f}, 48000.0};
    CHECK_THAT(averageGain(half, 80.0, 5000.0), WithinAbs(0.5, 1.0e-9));
}
