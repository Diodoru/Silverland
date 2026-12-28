#include "silverland/dsp/Oversampler.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

using namespace silverland;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double rate = 48000.0;
constexpr double inner = rate * Oversampler::factorAt(rate);

/// Complex amplitude of a frequency that is a multiple of 10 Hz.
std::complex<double> componentOf(const std::vector<double>& samples, double frequency) {
    const auto length = static_cast<std::size_t>(rate / 10);
    std::complex<double> sum;
    for (std::size_t i = samples.size() - length; i < samples.size(); ++i)
        sum += samples[i] *
               std::polar(1.0, -2 * std::numbers::pi * frequency * static_cast<double>(i) / rate);
    return 2.0 * sum / static_cast<double>(length);
}

std::vector<double> passThrough(double frequency) {
    Oversampler oversampler;
    std::vector<double> samples(9600);
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] = oversampler.process(
            std::cos(2 * std::numbers::pi * frequency * static_cast<double>(i) / rate),
            [](double sample) { return sample; });
    return samples;
}

} // namespace

TEST_CASE("oversampling is transparent over the audible band") {
    const double frequency = GENERATE(100.0, 1000.0, 5000.0, 10000.0, 18000.0);
    CHECK_THAT(std::abs(componentOf(passThrough(frequency), frequency)), WithinAbs(1.0, 1.0e-3));
}

TEST_CASE("oversampling delays a guitar by a tenth of a millisecond or so") {
    const auto phaseAt = [](double frequency) {
        return std::arg(componentOf(passThrough(frequency), frequency));
    };
    const double groupDelay = -(phaseAt(1050.0) - phaseAt(950.0)) / (2 * std::numbers::pi * 100.0);
    CHECK(groupDelay > 0.0);
    CHECK(groupDelay < 0.00015);
}

TEST_CASE("what is created above the audible band does not come back into it") {
    // A tone born at the inner rate, that a plain decimation would fold down to 10 kHz.
    const double created = GENERATE(rate - 10000.0, rate + 10000.0, 2 * rate - 10000.0);
    Oversampler oversampler;
    std::vector<double> samples(9600);
    int time = 0;
    for (double& sample : samples)
        sample = oversampler.process(
            0.0, [&](double) { return std::cos(2 * std::numbers::pi * created * time++ / inner); });
    CHECK(std::abs(componentOf(samples, 10000.0)) < 1.0e-4); // -80 dB
}

TEST_CASE("the inner rate is about the same whatever the host does") {
    for (const double host : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        CAPTURE(host);
        CHECK(host * Oversampler::factorAt(host) > 170.0e3);
        CHECK(host * Oversampler::factorAt(host) < 200.0e3);
        Oversampler oversampler;
        oversampler.prepare(host);
        int calls = 0;
        double loudest = 0.0;
        for (int i = 0; i < 4800; ++i) {
            const double sample = oversampler.process(
                std::cos(2 * std::numbers::pi * 5000 * i / host), [&](double volts) {
                    ++calls;
                    return volts;
                });
            if (i > 2400)
                loudest = std::max(loudest, std::abs(sample));
        }
        CHECK(calls == 4800 * Oversampler::factorAt(host));
        CHECK_THAT(loudest, WithinAbs(1.0, 0.01));
    }
}

TEST_CASE("at 96 kHz too, what is created above the band does not come back into it") {
    constexpr double host = 96000.0;
    Oversampler oversampler;
    oversampler.prepare(host);
    double real = 0.0;
    double imaginary = 0.0;
    int time = 0;
    for (int i = 0; i < 19200; ++i) {
        const double sample = oversampler.process(0.0, [&](double) {
            return std::cos(2 * std::numbers::pi * (host - 10000) * time++ / (2 * host));
        });
        if (i >= 9600) {
            real += sample * std::cos(2 * std::numbers::pi * 10000 * i / host) / 4800;
            imaginary += sample * std::sin(2 * std::numbers::pi * 10000 * i / host) / 4800;
        }
    }
    CHECK(std::hypot(real, imaginary) < 1.0e-3); // -60 dB
}
