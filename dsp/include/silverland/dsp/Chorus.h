#pragma once

#include "silverland/dsp/DelayLine.h"
#include "silverland/dsp/Realtime.h"

#include <array>

namespace silverland {

struct ChorusControls {
    bool on = false;
    float rate = 3.0f;
    float depth = 5.0f;
};

/// The blue chorus of 1979: the guitar, plus itself a few milliseconds late, on a delay that a
/// triangle moves. The highs are raised before the delay and lowered after it, which hides the hiss
/// of the original and makes its saturation softer (docs/adr/0008-pedales.md).
/// In volts, at the rate of the host.
class Chorus {
public:
    /// Allocates. Not for the audio thread.
    void prepare(double sampleRate);
    void reset() noexcept SILVERLAND_NONBLOCKING;
    void setControls(const ChorusControls& controls) noexcept SILVERLAND_NONBLOCKING;

    [[nodiscard]] double process(double volts) noexcept SILVERLAND_NONBLOCKING;

private:
    /// First and second-order filters. Their coefficients never move.
    struct Filter {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double state1 = 0.0, state2 = 0.0;
        double process(double input) noexcept SILVERLAND_NONBLOCKING;
    };
    static constexpr std::size_t filterCount = 4;

    double m_sampleRate = 48000.0;
    std::array<Filter, filterCount> m_before{}; // lows, emphasis, then three poles
    std::array<Filter, filterCount> m_after{};
    DelayLine m_delay;
    double m_phase = 0.0;
    double m_step = 0.0;
    double m_depth = 0.0;
    double m_depthTarget = 0.0;
    double m_knobCoefficient = 1.0;
    /// The guitar enters the empty delay gradually. Otherwise it would come out all at once, a few
    /// milliseconds after the pedal was switched on.
    double m_entrance = 0.0;
    double m_entranceStep = 1.0;
};

} // namespace silverland
