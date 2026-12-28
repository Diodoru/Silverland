#pragma once

#include "silverland/dsp/Realtime.h"

#include <span>

namespace silverland {

/// Silences the hum of the guitar when nobody plays (docs/adr/0009-gate.md). Under the threshold
/// the level falls five times faster than it comes, so that a note fades instead of being cut.
/// Works sample by sample: the result does not depend on how the host cuts its blocks.
class NoiseGate {
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept SILVERLAND_NONBLOCKING;

    /// A peak level: 1 is full scale. At 0 the gate is off, and the sound goes through untouched.
    void setThreshold(float level) noexcept SILVERLAND_NONBLOCKING;
    void process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING;

    /// True while it takes most of the sound away.
    [[nodiscard]] bool isClosed() const noexcept SILVERLAND_NONBLOCKING { return m_gain < 0.5f; }

private:
    float m_threshold = 0.0f;
    float m_opening = 1.0f;
    float m_closing = 1.0f;
    float m_drift = 1.0f;
    int m_windowLength = 1;

    float m_offset = 0.0f; // what the converter adds, slower than any note
    float m_highest = 0.0f;
    float m_formerHighest = 0.0f;
    int m_elapsed = 0;
    float m_gain = 1.0f;
};

} // namespace silverland
