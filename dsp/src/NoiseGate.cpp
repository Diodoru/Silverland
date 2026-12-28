#include "silverland/dsp/NoiseGate.h"

#include <algorithm>
#include <cmath>

namespace silverland {

namespace {

/// Longer than one period of the lowest string, tuned down to D.
constexpr double windowSeconds = 0.014;
constexpr double openingSeconds = 0.0002;
constexpr double closingSeconds = 0.025;
constexpr double driftSeconds = 0.05;
constexpr float settledDistance = 1.0e-6f;

float coefficientOf(double seconds, double sampleRate) noexcept {
    return static_cast<float>(1.0 - std::exp(-1.0 / (seconds * sampleRate)));
}

} // namespace

void NoiseGate::prepare(double sampleRate) noexcept {
    m_opening = coefficientOf(openingSeconds, sampleRate);
    m_closing = coefficientOf(closingSeconds, sampleRate);
    m_drift = coefficientOf(driftSeconds, sampleRate);
    m_windowLength = std::max(1, static_cast<int>(windowSeconds * sampleRate));
    reset();
}

void NoiseGate::reset() noexcept SILVERLAND_NONBLOCKING {
    m_offset = 0.0f;
    m_highest = 0.0f;
    m_formerHighest = 0.0f;
    m_elapsed = 0;
    m_gain = m_threshold > 0.0f ? 0.0f : 1.0f;
}

void NoiseGate::setThreshold(float level) noexcept SILVERLAND_NONBLOCKING {
    m_threshold = level;
}

void NoiseGate::process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING {
    for (float& sample : samples) {
        // The highest peak of this window and of the one before: it holds still between two peaks
        // of a string, so that the gain does not shake under a low note.
        m_offset += m_drift * (sample - m_offset);
        m_highest = std::max(m_highest, std::abs(sample - m_offset));
        const float level = std::max(m_highest, m_formerHighest);
        if (++m_elapsed >= m_windowLength) {
            m_formerHighest = m_highest;
            m_highest = 0.0f;
            m_elapsed = 0;
        }

        float target = 1.0f;
        if (level < m_threshold) {
            const float ratio = level / m_threshold;
            target = ratio * ratio * ratio * ratio;
        }
        const float distance = target - m_gain;
        m_gain = std::abs(distance) < settledDistance
                     ? target
                     : m_gain + (distance > 0.0f ? m_opening : m_closing) * distance;
        sample *= m_gain;
    }
}

} // namespace silverland
