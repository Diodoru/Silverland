#include "silverland/dsp/FaultGuard.h"

#include <algorithm>
#include <cmath>

namespace silverland {

namespace {
constexpr double silenceSeconds = 0.02;
constexpr double fadeSeconds = 0.03;
constexpr float ceiling = 1.0f;
} // namespace

void FaultGuard::prepare(double sampleRate) noexcept {
    m_silentSamples = static_cast<int>(silenceSeconds * sampleRate);
    m_fadeStep = static_cast<float>(1.0 / (fadeSeconds * sampleRate));
    reset();
}

void FaultGuard::reset() noexcept SILVERLAND_NONBLOCKING {
    m_silentSamplesLeft = 0;
    m_gain = 1.0f;
}

bool FaultGuard::process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING {
    bool faulty = false;

    for (float& sample : samples) {
        // Written so that a NaN, for which every comparison is false, counts as a fault.
        if (!(std::abs(sample) < faultLevel)) {
            faulty = true;
            m_silentSamplesLeft = m_silentSamples;
            m_gain = 0.0f;
        }

        if (m_silentSamplesLeft > 0) {
            --m_silentSamplesLeft;
            sample = 0.0f;
        } else if (m_gain < 1.0f) {
            m_gain = std::min(1.0f, m_gain + m_fadeStep);
            sample *= m_gain;
        }
    }

    return faulty;
}

bool applyCeiling(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING {
    bool hasActed = false;
    for (float& sample : samples) {
        // Written so that a NaN, for which every comparison is false, is caught as well.
        if (!(std::abs(sample) <= ceiling)) {
            hasActed = true;
            sample = std::isfinite(sample) ? std::copysign(ceiling, sample) : 0.0f;
        }
    }
    return hasActed;
}

} // namespace silverland
