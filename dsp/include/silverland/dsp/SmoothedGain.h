#pragma once

#include "silverland/dsp/Realtime.h"

#include <span>

namespace silverland {

/// A gain that glides to its target, so that turning a knob does not click.
/// Works sample by sample: the result does not depend on how the host cuts its blocks.
class SmoothedGain {
public:
    void prepare(double sampleRate) noexcept;

    /// Jumps to the target, for a stream that starts from silence.
    void reset() noexcept SILVERLAND_NONBLOCKING;

    void setTarget(float gain) noexcept SILVERLAND_NONBLOCKING;
    [[nodiscard]] float next() noexcept SILVERLAND_NONBLOCKING;
    void process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING;

private:
    float m_target = 1.0f;
    float m_current = 1.0f;
    float m_coefficient = 1.0f;
};

} // namespace silverland
