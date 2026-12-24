#pragma once

#include "silverland/dsp/Realtime.h"

#include <span>

namespace silverland {

/// Hearing protection. When the signal stops making sense (NaN, infinity, runaway level), the
/// output goes silent at once, stays silent for a moment, then fades back in.
class FaultGuard {
public:
    /// +40 dBFS: no playing gets there, only a filter or a feedback loop that has blown up.
    static constexpr float faultLevel = 100.0f;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept SILVERLAND_NONBLOCKING;

    /// Returns true if a fault was found. The caller must then clear the state of whatever
    /// produced the samples, or the fault will come back.
    [[nodiscard]] bool process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING;

private:
    int m_silentSamples = 0;
    int m_silentSamplesLeft = 0;
    float m_fadeStep = 1.0f;
    float m_gain = 1.0f;
};

/// The last stage of the chain: nothing leaves above 0 dBFS, whatever happened before.
/// Returns true if it had to act, so that this digital clipping is never taken for the amplifier.
[[nodiscard]] bool applyCeiling(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING;

} // namespace silverland
