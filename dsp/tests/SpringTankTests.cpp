#include "silverland/dsp/SpringTank.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <random>
#include <vector>

using namespace silverland;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

std::vector<float> impulseResponse(double rate, double seconds) {
    SpringTank tank;
    tank.prepare(rate);
    std::vector<float> response(static_cast<std::size_t>(seconds * rate));
    for (std::size_t i = 0; i < response.size(); ++i)
        response[i] = tank.process(i == 0 ? 1.0f : 0.0f)[0];
    return response;
}

/// One octave around a frequency.
std::vector<double> band(const std::vector<float>& samples, double frequency, double rate) {
    const double angle = 2 * std::numbers::pi * frequency / rate;
    const double alpha = std::sin(angle) / (2 * 1.41);
    std::vector<double> result(samples.size());
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto x = static_cast<double>(samples[i]);
        const double y =
            (alpha * (x - x2) + 2 * std::cos(angle) * y1 - (1 - alpha) * y2) / (1 + alpha);
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        result[i] = y;
    }
    return result;
}

double energy(const std::vector<double>& samples, double from, double to, double rate) {
    double sum = 0.0;
    for (auto i = static_cast<std::size_t>(from * rate); i < static_cast<std::size_t>(to * rate);
         ++i)
        sum += samples[i] * samples[i];
    return 10 * std::log10(sum / rate + 1.0e-30);
}

/// Seconds to lose 60 dB, from one second of the tail.
double decay(const std::vector<float>& response, double frequency, double rate) {
    const auto filtered = band(response, frequency, rate);
    return 60 / (energy(filtered, 0.3, 0.7, rate) - energy(filtered, 1.3, 1.7, rate));
}

} // namespace

TEST_CASE("nothing leaves the springs before they have been travelled") {
    const double rate = GENERATE(44100.0, 48000.0, 96000.0);
    const auto response = impulseResponse(rate, 0.1);
    const auto first = std::ranges::find_if(response, [](float x) { return x != 0.0f; });
    const double seconds = static_cast<double>(first - response.begin()) / rate;
    CHECK(seconds > 0.032);
    CHECK(seconds < 0.036);
}

TEST_CASE("the highs arrive after the lows, which makes the drip of a spring") {
    constexpr double rate = 48000.0;
    const auto response = impulseResponse(rate, 0.075);
    const auto arrival = [&](double frequency) {
        const auto filtered = band(response, frequency, rate);
        const auto loudest =
            std::ranges::max_element(filtered, {}, [](double sample) { return std::abs(sample); });
        return static_cast<double>(loudest - filtered.begin()) / rate;
    };
    CHECK(arrival(1500.0) > arrival(300.0) + 0.002);
    CHECK(arrival(3000.0) > arrival(1500.0) + 0.002);
}

TEST_CASE("the springs ring for a few seconds, the highs less than the lows, at every rate") {
    const double rate = GENERATE(44100.0, 48000.0, 96000.0);
    CAPTURE(rate);
    const auto response = impulseResponse(rate, 1.8);
    CHECK_THAT(decay(response, 500.0, rate), WithinRel(3.6, 0.2));
    CHECK_THAT(decay(response, 3000.0, rate), WithinRel(2.2, 0.25));

    // An impulse of one sample holds less energy at a higher rate: count it back.
    const double level =
        energy(band(response, 1000.0, rate), 0.03, 0.5, rate) + 20 * std::log10(rate / 48000.0);
    const auto reference = impulseResponse(48000.0, 0.6);
    CHECK_THAT(level, WithinAbs(energy(band(reference, 1000.0, 48000.0), 0.03, 0.5, 48000.0), 1.0));
}

TEST_CASE("almost nothing comes out above the transition of the springs") {
    // A Fourier transform and not a band filter, whose slopes would let the mids through.
    constexpr double rate = 48000.0;
    const auto response = impulseResponse(rate, 0.5);
    const auto level = [&](double from) {
        double sum = 0.0;
        for (int i = 0; i < 40; ++i) {
            const double step = 2 * std::numbers::pi * (from + 23.0 * i) / rate;
            std::complex<double> component;
            for (std::size_t n = 0; n < response.size(); ++n)
                component += static_cast<double>(response[n]) *
                             std::polar(1.0, -step * static_cast<double>(n));
            sum += std::norm(component);
        }
        return 10 * std::log10(sum);
    };
    CHECK(level(8000.0) < level(1000.0) - 30.0);
}

TEST_CASE("the springs never run away, and a reset empties them") {
    const double rate = GENERATE(8000.0, 44100.0, 192000.0);
    SpringTank tank;
    tank.prepare(rate);
    std::minstd_rand random(3);
    float peak = 0.0f;
    for (int i = 0; i < static_cast<int>(5 * rate); ++i)
        peak = std::max(
            peak, std::abs(tank.process(static_cast<float>(random()) / 1073741823.5f - 1.0f)[0]));
    CHECK(peak < 10.0f);

    tank.reset();
    for (int i = 0; i < static_cast<int>(0.2 * rate); ++i)
        REQUIRE((tank.process(0.0f) == std::array{0.0f, 0.0f}));
}
