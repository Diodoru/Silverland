#pragma once

#include "silverland/dsp/Realtime.h"

#include <array>

namespace silverland {

struct CompressorControls {
    bool on = false;
    float output = 3.0f;
    float sensitivity = 5.0f;
};

/// The little red compressor of the seventies: a CA3080 whose gain is a current. The sound that
/// comes out empties a capacitor through two transistors, one for each half of the wave, and that
/// capacitor feeds the current back. It fills again through 150 kohm, in a second and a half: the
/// sustain (docs/adr/0008-pedales.md). In volts, at the rate of the oversampler.
class Compressor {
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept SILVERLAND_NONBLOCKING;
    void setControls(const CompressorControls& controls) noexcept SILVERLAND_NONBLOCKING;

    [[nodiscard]] double process(double volts) noexcept SILVERLAND_NONBLOCKING;

private:
    /// One of the two rectifiers: a transistor behind a small capacitor, and a diode that empties
    /// it.
    struct Rectifier {
        double charge = 0.0; // volts across the capacitor
        double base = 0.0;
        double process(double volts, double farads) noexcept SILVERLAND_NONBLOCKING;
    };

    double m_sampleRate = 192000.0;
    double m_inputCoefficient = 0.0;
    double m_shelfCoefficient = 0.0;
    double m_loadCoefficient = 0.0;
    double m_outputCoefficient = 0.0;
    double m_knobCoefficient = 0.0;

    double m_biasOhms = 1.0e5;
    double m_biasOhmsTarget = 1.0e5;
    double m_volume = 0.0;
    double m_volumeTarget = 0.0;

    double m_inputLows = 0.0;
    double m_shelf = 0.0;
    double m_load = 0.0;
    double m_outputLows = 0.0;
    double m_envelope = 9.0;
    std::array<Rectifier, 2> m_rectifiers{};
};

} // namespace silverland
