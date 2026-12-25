#include "silverland/dsp/Cabinet.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

using namespace silverland;

namespace {

double decibelsAt(const ImpulseResponse& response, double frequency) {
    std::complex<double> sum;
    for (std::size_t i = 0; i < response.samples.size(); ++i)
        sum += static_cast<double>(response.samples[i]) *
               std::polar(1.0, -2 * std::numbers::pi * frequency * static_cast<double>(i) /
                                   response.sampleRate);
    return 20 * std::log10(std::abs(sum));
}

} // namespace

TEST_CASE("every built-in cabinet has the outline of a guitar speaker") {
    const auto model = GENERATE(CabinetModel::open1x12, CabinetModel::open2x12,
                                CabinetModel::open4x10, CabinetModel::closed4x12);
    const auto microphone =
        GENERATE(Microphone::dynamic, Microphone::ribbon, Microphone::condenser);
    const float position = GENERATE(0.0f, 5.0f, 10.0f);
    CAPTURE(model, microphone, position);
    const auto cabinet = makeCabinet({model, microphone, position});

    REQUIRE(std::ranges::all_of(cabinet.samples, [](float x) { return std::isfinite(x); }));
    CHECK(decibelsAt(cabinet, 30.0) < decibelsAt(cabinet, 110.0) - 10.0);
    // At the edge of the cone a microphone may well hear more low mids than bite.
    if (position <= 5.0f)
        CHECK(decibelsAt(cabinet, 2500.0) > decibelsAt(cabinet, 500.0));
    // Even the brightest: a condenser in front of the centre of a small cone.
    CHECK(decibelsAt(cabinet, 10000.0) < decibelsAt(cabinet, 1000.0) - 10.0);
    CHECK(std::abs(20 * std::log10(averageGain(cabinet, 300.0, 5000.0) /
                                   averageGain(makeCabinet(), 300.0, 5000.0))) < 0.1);
    // Nothing is left of the sound where the response is cut.
    CHECK(std::abs(cabinet.samples.back()) < 1.0e-4f);
}

TEST_CASE("the microphone gets darker from the centre to the edge") {
    const auto brilliance = [](float position) {
        const auto cabinet = makeCabinet({.position = position});
        return decibelsAt(cabinet, 4000.0) - decibelsAt(cabinet, 400.0);
    };
    CHECK(brilliance(0.0f) > brilliance(5.0f) + 4.0);
    CHECK(brilliance(5.0f) > brilliance(10.0f) + 4.0);
}

// The voicing accepted by ear on 2026-12-25 (docs/listening/journal.md): a few values of the
// default cabinet, so that nobody moves it without knowing.
TEST_CASE("the default cabinet is the one that was approved") {
    const auto cabinet = makeCabinet();
    CHECK(std::abs(decibelsAt(cabinet, 126.0) - 2.4) < 0.1);
    CHECK(std::abs(decibelsAt(cabinet, 400.0) + 4.2) < 0.1);
    CHECK(std::abs(decibelsAt(cabinet, 2540.0) - 3.5) < 0.1);
    CHECK(std::abs(decibelsAt(cabinet, 5080.0) + 5.5) < 0.1);
}
