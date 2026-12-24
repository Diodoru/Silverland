#include "silverland/dsp/SmoothedGain.h"

#include <cmath>

namespace silverland {

namespace {
constexpr double timeConstantSeconds = 0.01;
constexpr float settledDistance = 1.0e-6f;
} // namespace

void SmoothedGain::prepare(double sampleRate) noexcept {
    m_coefficient = static_cast<float>(1.0 - std::exp(-1.0 / (timeConstantSeconds * sampleRate)));
    m_current = m_target;
}

void SmoothedGain::reset() noexcept SILVERLAND_NONBLOCKING {
    m_current = m_target;
}

void SmoothedGain::setTarget(float gain) noexcept SILVERLAND_NONBLOCKING {
    m_target = gain;
}

float SmoothedGain::next() noexcept SILVERLAND_NONBLOCKING {
    const float distance = m_target - m_current;
    m_current =
        std::abs(distance) < settledDistance ? m_target : m_current + m_coefficient * distance;
    return m_current;
}

void SmoothedGain::process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING {
    for (float& sample : samples)
        sample *= next();
}

} // namespace silverland
