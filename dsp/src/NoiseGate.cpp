#include "silverland/dsp/NoiseGate.h"

#include <algorithm>
#include <cmath>

namespace silverland {

namespace {

/// Longer than one period of the lowest string, tuned down to D.
constexpr double windowSeconds = 0.014;
constexpr double openingSeconds = 0.0002;
constexpr double closingSeconds = 0.025;
/// Whatever the level, a gate that closes ends in silence.
constexpr double fadingSeconds = 0.2;
constexpr double driftSeconds = 0.05;
constexpr double turningSeconds = 0.02;
constexpr float closingRatio = 0.5f; // 6 dB
constexpr float silence = 1.0e-6f;

float coefficientOf(double seconds, double sampleRate) noexcept {
    return static_cast<float>(1.0 - std::exp(-1.0 / (seconds * sampleRate)));
}

/// One step towards a target. The last one lands on it: a float too close to it would not move.
float glide(float from, float target, float coefficient) noexcept SILVERLAND_NONBLOCKING {
    const float next = from + coefficient * (target - from);
    return std::abs(target - next) < silence || next == from ? target : next;
}

} // namespace

void NoiseGate::prepare(double sampleRate) noexcept {
    m_turning = coefficientOf(turningSeconds, sampleRate);
    m_opening = coefficientOf(openingSeconds, sampleRate);
    m_closing = coefficientOf(closingSeconds, sampleRate);
    m_fading = coefficientOf(fadingSeconds, sampleRate);
    m_drift = coefficientOf(driftSeconds, sampleRate);
    m_windowLength = std::max(1, static_cast<int>(windowSeconds * sampleRate));
    reset();
}

void NoiseGate::reset() noexcept SILVERLAND_NONBLOCKING {
    m_threshold = m_target;
    m_offset = 0.0f;
    m_highest = 0.0f;
    m_formerHighest = 0.0f;
    m_elapsed = 0;
    m_isOpen = m_threshold <= 0.0f;
    m_fade = m_isOpen ? 1.0f : 0.0f;
    m_gain = m_fade;
}

void NoiseGate::setThreshold(float level) noexcept SILVERLAND_NONBLOCKING {
    m_target = level;
}

void NoiseGate::process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING {
    for (float& sample : samples) {
        // The highest peak of this window and of the one before: it holds still between two peaks
        // of a string.
        m_offset += m_drift * (sample - m_offset);
        m_highest = std::max(m_highest, std::abs(sample - m_offset));
        const float level = std::max(m_highest, m_formerHighest);
        if (++m_elapsed >= m_windowLength) {
            m_formerHighest = m_highest;
            m_highest = 0.0f;
            m_elapsed = 0;
        }

        const bool isTurning = m_threshold != m_target;
        m_threshold = glide(m_threshold, m_target, m_turning);
        if (level >= m_threshold) {
            m_isOpen = true;
            m_fade = 1.0f;
        } else if (level < closingRatio * m_threshold) {
            m_isOpen = false;
        }

        if (m_isOpen) {
            // At once for a pick, gently for the knob.
            m_gain = glide(m_gain, 1.0f, isTurning ? m_closing : m_opening);
        } else {
            m_fade = glide(m_fade, 0.0f, m_fading);
            const float ratio = std::min(level / (closingRatio * m_threshold), 1.0f);
            const float target = m_fade * ratio * ratio * ratio * ratio;
            if (target < m_gain)
                m_gain = glide(m_gain, target, m_closing);
        }
        sample *= m_gain;
    }
}

} // namespace silverland
