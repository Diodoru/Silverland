#pragma once

#include "silverland/dsp/Realtime.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <vector>

namespace silverland {

/// A circular buffer that can be read between two samples.
class DelayLine {
public:
    /// Allocates. Not for the audio thread.
    void prepare(std::size_t longestDelay) {
        m_samples.assign(std::bit_ceil(longestDelay + 4), 0.0f);
        m_position = 0;
        m_written = 0;
    }

    /// Forgets everything at once, whatever the length: what was written before is no longer read.
    void reset() noexcept SILVERLAND_NONBLOCKING { m_written = 0; }

    void write(float sample) noexcept SILVERLAND_NONBLOCKING {
        m_position = (m_position + 1) & mask();
        m_samples[m_position] = sample;
        m_written = std::min(m_written + 1, m_samples.size());
    }

    /// `delay` in samples: 0 is the last one written.
    [[nodiscard]] float at(std::size_t delay) const noexcept SILVERLAND_NONBLOCKING {
        return delay < m_written ? m_samples[(m_position - delay) & mask()] : 0.0f;
    }

    /// Cubic interpolation, which keeps the highs of a delay that moves. From 1 sample on.
    [[nodiscard]] float at(double delay) const noexcept SILVERLAND_NONBLOCKING {
        const double bounded = std::clamp(delay, 1.0, static_cast<double>(m_samples.size() - 3));
        const auto whole = static_cast<std::size_t>(bounded);
        const auto t = static_cast<float>(bounded - static_cast<double>(whole));
        const float before = at(whole - 1);
        const float a = at(whole);
        const float b = at(whole + 1);
        const float after = at(whole + 2);
        const float slopeA = (b - before) / 2;
        const float slopeB = (after - a) / 2;
        const float rise = b - a;
        return a + t * (slopeA +
                        t * (3 * rise - 2 * slopeA - slopeB + t * (slopeA + slopeB - 2 * rise)));
    }

private:
    [[nodiscard]] std::size_t mask() const noexcept SILVERLAND_NONBLOCKING {
        return m_samples.size() - 1;
    }

    std::vector<float> m_samples = std::vector<float>(8, 0.0f);
    std::size_t m_position = 0;
    std::size_t m_written = 0;
};

/// A first-order low-pass filter.
class OnePole {
public:
    void setFrequency(double hertz, double sampleRate) noexcept SILVERLAND_NONBLOCKING;
    void reset() noexcept SILVERLAND_NONBLOCKING { m_state = 0.0f; }

    float low(float input) noexcept SILVERLAND_NONBLOCKING {
        m_state += m_coefficient * (input - m_state);
        return m_state;
    }
    float high(float input) noexcept SILVERLAND_NONBLOCKING { return input - low(input); }

private:
    float m_coefficient = 1.0f;
    float m_state = 0.0f;
};

} // namespace silverland
