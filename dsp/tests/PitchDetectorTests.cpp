#include "silverland/dsp/PitchDetector.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using namespace silverland;
using Catch::Matchers::WithinAbs;

namespace {

/// A plucked string whose first harmonic is weak, as near the bridge.
std::vector<float> string(double hertz, double rate, double level = 0.03) {
    std::vector<float> samples(static_cast<std::size_t>(PitchDetector::windowSeconds * rate));
    std::mt19937 random(3);
    std::normal_distribution<double> noise(0.0, 1.0e-3);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double time = static_cast<double>(i) / rate;
        double sum = 0.0;
        for (int h = 1; h < 9; ++h)
            if (h * hertz < 5000)
                sum += (h == 1 ? 0.4 : 1.0 / h) * std::exp(-time * (0.5 + 0.3 * h)) *
                       std::sin(2 * std::numbers::pi * h * hertz * time + h);
        samples[i] = static_cast<float>(level * (sum + noise(random)));
    }
    return samples;
}

} // namespace

TEST_CASE("the tuner hears every string to a cent, at every rate") {
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    PitchDetector detector;
    for (const double hertz : {41.2, 61.74, 82.41, 110.0, 146.83, 196.0, 246.94, 329.63, 659.26})
        for (const double cents : {-31.0, 0.0, 8.0}) {
            CAPTURE(rate, hertz, cents);
            const double played = hertz * std::exp2(cents / 1200);
            const double heard = detector.detect(string(played, rate), rate);
            REQUIRE(heard > 0.0);
            CHECK(std::abs(1200 * std::log2(heard / played)) < 1.0);
        }
}

TEST_CASE("without a note, the tuner says nothing") {
    PitchDetector detector;
    CHECK(detector.detect(std::vector<float>(5280, 0.0f), 48000.0) == 0.0);
    CHECK(detector.detect(string(110.0, 48000.0, 1.0e-4), 48000.0) == 0.0);
    CHECK(detector.detect(std::vector<float>(100, 0.1f), 48000.0) == 0.0);
    std::mt19937 random(5);
    std::normal_distribution<float> noise(0.0f, 0.05f);
    std::vector<float> hiss(5280);
    for (float& sample : hiss)
        sample = noise(random);
    CHECK(detector.detect(hiss, 48000.0) == 0.0);
    hiss[7] = std::numeric_limits<float>::quiet_NaN();
    CHECK(detector.detect(hiss, 48000.0) == 0.0);
}

TEST_CASE("a pitch has a name, an octave and an error in cents") {
    const Note a = noteOf(440.0);
    CHECK(std::string(a.name()) == "A");
    CHECK(a.octave() == 4);
    CHECK_THAT(a.cents, WithinAbs(0.0, 1.0e-9));

    const Note low = noteOf(82.41);
    CHECK(std::string(low.name()) == "E");
    CHECK(low.octave() == 2);
    CHECK_THAT(low.cents, WithinAbs(0.0, 0.2));

    CHECK_THAT(noteOf(440.0 * std::exp2(30.0 / 1200)).cents, WithinAbs(30.0, 1.0e-6));
    CHECK(std::string(noteOf(440.0 * std::exp2(60.0 / 1200)).name()) == "A#");
    CHECK_THAT(noteOf(432.0, 432.0).cents, WithinAbs(0.0, 1.0e-9));
}
