#pragma once

#include "silverland/dsp/Realtime.h"

namespace silverland {

struct OverdriveControls {
    bool on = false;
    float drive = 4.0f;
    float accent = 5.0f;
    float tone = 5.0f;
    float level = 2.0f;
    bool rock = true; // jazz: darker and softer
};

/// An overdrive that behaves like a Dumble preamplifier, with the controls of the one that is sold
/// next to the Dirty Wonderland. The circuit of that pedal is not public; this one is its likely
/// ancestor (docs/adr/0008-pedales.md). No diode in the gain stage: its op-amp runs out of supply.
/// The accent stage has a single LED, which rounds one half of the wave only.
/// In volts, at the rate of the oversampler.
class Overdrive {
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept SILVERLAND_NONBLOCKING;
    void setControls(const OverdriveControls& controls) noexcept SILVERLAND_NONBLOCKING;

    [[nodiscard]] double process(double volts) noexcept SILVERLAND_NONBLOCKING;

private:
    double gain(double volts) noexcept SILVERLAND_NONBLOCKING;
    double accent(double volts) noexcept SILVERLAND_NONBLOCKING;

    /// Every knob, sliding.
    struct Position {
        double driveOhms = 1.0e5;
        double accentOhms = 1.35e4;
        double tone = 0.5;
        double level = 0.5;
        double jazz = 0.0;
    };

    double m_sampleRate = 192000.0;
    double m_knobCoefficient = 1.0;
    double m_inputCoefficient = 0.0;
    double m_levelCoefficient = 0.0;
    double m_jazzCoefficient = 0.0;
    Position m_target;
    Position m_now;

    double m_inputLows = 0.0;
    double m_groundCharge = 0.0; // volts across 220 nF, to the reference
    double m_groundAmperes = 0.0;
    double m_feedbackCharge = 0.0; // volts across 82 pF
    double m_feedbackAmperes = 0.0;
    double m_toneCharge = 0.0; // 220 nF of the low-pass filter
    double m_toneAmperes = 0.0;
    double m_wiperCharge = 0.0; // 100 nF of the tone knob
    double m_wiperAmperes = 0.0;
    double m_ledVolts = 0.0;
    double m_levelLows = 0.0;
    double m_jazz = 0.0;
};

} // namespace silverland
