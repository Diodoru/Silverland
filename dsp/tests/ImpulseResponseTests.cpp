#include "silverland/dsp/ImpulseResponse.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <complex>
#include <limits>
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

TEST_CASE("the fallback cabinet has the outline of a guitar speaker") {
    const auto cabinet = makeFallbackCabinet();

    CHECK(decibelsAt(cabinet, 30.0) < decibelsAt(cabinet, 200.0) - 10.0);
    CHECK(decibelsAt(cabinet, 2500.0) > decibelsAt(cabinet, 450.0));
    CHECK(decibelsAt(cabinet, 10000.0) < decibelsAt(cabinet, 1000.0) - 15.0);
}

// The interpolation should start just before the first sample. That part is cut rather than
// delaying the sound, which costs up to 0.12 dB at 10 kHz, where a guitar speaker is almost silent.
TEST_CASE("resampling a cabinet keeps its sound") {
    const auto original = resampled(makeFallbackCabinet(), GENERATE(44100.0, 48000.0, 96000.0));
    const auto other = resampled(original, GENERATE(44100.0, 48000.0, 96000.0));

    for (const double frequency : {80.0, 200.0, 1000.0, 3000.0, 5000.0, 8000.0, 10000.0}) {
        CAPTURE(original.sampleRate, other.sampleRate, frequency);
        CHECK_THAT(decibelsAt(other, frequency), WithinAbs(decibelsAt(original, frequency), 0.2));
    }
}

TEST_CASE("resampling to the same rate changes nothing") {
    const auto cabinet = makeFallbackCabinet();
    CHECK(resampled(cabinet, cabinet.sampleRate).samples == cabinet.samples);
}

TEST_CASE("cabinets are brought to an average gain of 0 dB, whatever the level of the file") {
    auto response = makeFallbackCabinet();
    for (float& sample : response.samples)
        sample *= 0.01f;
    REQUIRE(conditionImpulseResponse(response) == ImpulseResponseError::none);

    double sum = 0.0;
    int count = 0;
    for (double frequency = 80.0; frequency <= 5000.0; frequency *= 1.05, ++count)
        sum += std::pow(10.0, decibelsAt(response, frequency) / 10);
    CHECK_THAT(10 * std::log10(sum / count), WithinAbs(0.0, 0.1));
}

TEST_CASE("a long response is cut and faded out") {
    ImpulseResponse response{std::vector<float>(480000, 0.1f), 48000.0};
    REQUIRE(conditionImpulseResponse(response) == ImpulseResponseError::none);
    CHECK(response.samples.size() == 24000);
    CHECK(response.samples.back() == 0.0f);
}

TEST_CASE("an unusable response is refused and left untouched") {
    const float notANumber = std::numeric_limits<float>::quiet_NaN();

    ImpulseResponse empty{{}, 48000.0};
    CHECK(conditionImpulseResponse(empty) == ImpulseResponseError::empty);

    ImpulseResponse silent{std::vector<float>(100, 0.0f), 48000.0};
    CHECK(conditionImpulseResponse(silent) == ImpulseResponseError::silent);

    ImpulseResponse broken{{1.0f, notANumber}, 48000.0};
    CHECK(conditionImpulseResponse(broken) == ImpulseResponseError::notFinite);
    CHECK(broken.samples.size() == 2);

    ImpulseResponse noRate{{1.0f}, 0.0};
    CHECK(conditionImpulseResponse(noRate) == ImpulseResponseError::badSampleRate);
}
