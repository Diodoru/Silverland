#pragma once

#include "silverland/dsp/Realtime.h"

#include <array>
#include <cstddef>

namespace silverland {

/// Splits the band in two halves with two chains of all-pass filters: minimum delay, no ripple.
/// Works on pairs of samples at the high rate, so every filter runs at the low rate.
template <std::size_t coefficientCount>
class HalfBand {
public:
    explicit constexpr HalfBand(const std::array<double, coefficientCount>& coefficients)
        : m_coefficients(coefficients) {}

    void reset() noexcept SILVERLAND_NONBLOCKING {
        m_inputs = {};
        m_outputs = {};
    }

    [[nodiscard]] std::array<double, 2> up(double sample) noexcept SILVERLAND_NONBLOCKING {
        std::array<double, 2> pair{sample, sample};
        filter(pair);
        return pair;
    }

    [[nodiscard]] double down(double first, double second) noexcept SILVERLAND_NONBLOCKING {
        std::array<double, 2> pair{second, first};
        filter(pair);
        return (pair[0] + pair[1]) / 2;
    }

private:
    void filter(std::array<double, 2>& pair) noexcept SILVERLAND_NONBLOCKING {
        for (std::size_t i = 0; i < coefficientCount; ++i) {
            double& sample = pair[i % 2];
            const double output = m_coefficients[i] * (sample - m_outputs[i]) + m_inputs[i];
            m_inputs[i] = sample;
            m_outputs[i] = output;
            sample = output;
        }
    }

    std::array<double, coefficientCount> m_coefficients;
    std::array<double, coefficientCount> m_inputs{};
    std::array<double, coefficientCount> m_outputs{};
};

/// Runs a process between 176 and 192 kHz whatever the host does: at four times its rate, twice at
/// 96 kHz, and once at 192 kHz, where there is nothing left to gain
/// (docs/adr/0003-oversampling-et-latence.md).
class Oversampler {
public:
    [[nodiscard]] static constexpr int factorAt(double sampleRate) noexcept {
        return sampleRate < 70.0e3 ? 4 : sampleRate < 140.0e3 ? 2 : 1;
    }

    Oversampler();
    void prepare(double sampleRate) noexcept { m_factor = factorAt(sampleRate); }
    void reset() noexcept SILVERLAND_NONBLOCKING;

    template <typename Process>
    double process(double sample, Process process) noexcept SILVERLAND_NONBLOCKING {
        if (m_factor == 1)
            return process(sample);
        // At 96 kHz the sound is where the first stage would have brought it.
        const auto twice = [&](double half) {
            const std::array<double, 2> quarters = m_secondUp.up(half);
            const double first = process(quarters[0]);
            const double second = process(quarters[1]);
            return m_secondDown.down(first, second);
        };
        if (m_factor == 2)
            return twice(sample);
        std::array<double, 2> pair = m_firstUp.up(sample);
        for (double& half : pair)
            half = twice(half);
        return m_firstDown.down(pair[0], pair[1]);
    }

private:
    int m_factor = 4;
    HalfBand<8> m_firstUp;
    HalfBand<4> m_secondUp;
    HalfBand<4> m_secondDown;
    HalfBand<8> m_firstDown;
};

} // namespace silverland
