#pragma once

#include "silverland/dsp/Realtime.h"

#include <array>

namespace silverland {

struct FuzzControls {
    bool on = false;
    float volume = 6.0f;
    float fuzz = 7.0f;
};

/// The round fuzz of 1966: two germanium transistors that bias each other through 100 kohm, solved
/// as one circuit (docs/adr/0008-pedales.md). Its input is so low that the pickup itself is a part
/// of it: straight from the guitar it is warm and cleans up under the fingers, behind another pedal
/// it is brighter and rougher. In volts, at the rate of the oversampler.
class Fuzz {
public:
    Fuzz() noexcept;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept SILVERLAND_NONBLOCKING;
    /// `isFirst`: nothing between the guitar and this pedal.
    void setControls(const FuzzControls& controls, bool isFirst) noexcept SILVERLAND_NONBLOCKING;

    [[nodiscard]] double process(double volts) noexcept SILVERLAND_NONBLOCKING;

    /// The voltages at rest, with the signs of NPN transistors: first base, first collector, second
    /// emitter, second collector.
    using Nodes = std::array<double, 4>;
    [[nodiscard]] const Nodes& bias() const noexcept { return m_bias; }
    /// The same during the last sample, and whether they were really found. For the tests.
    [[nodiscard]] const Nodes& nodes() const noexcept { return m_nodes; }
    [[nodiscard]] bool isSettled() const noexcept { return m_isSettled; }

private:
    /// What surrounds the transistors during one sample: every capacitor as a resistor next to a
    /// source that remembers.
    struct Surroundings {
        double sourceVolts = 0.0;
        double sourceConductance = 0.0;
        double emitterConductance = 0.0; // the fuzz knob and its capacitor
        double emitterAmperes = 0.0;
        double millerConductance = 0.0;
        double firstMiller = 0.0;
        double secondMiller = 0.0;
    };
    static bool solve(Nodes& nodes, const Surroundings& around,
                      int iterations) noexcept SILVERLAND_NONBLOCKING;

    double m_sampleRate = 192000.0;
    double m_knobCoefficient = 1.0;
    double m_outputCoefficient = 0.0;

    double m_fuzz = 0.7, m_fuzzTarget = 0.7;
    double m_volume = 0.5, m_volumeTarget = 0.5;
    double m_sourceOhms = 6.0e3, m_sourceOhmsTarget = 6.0e3;
    double m_sourceHenries = 2.3, m_sourceHenriesTarget = 2.3;

    Nodes m_bias{};
    Nodes m_nodes{};
    bool m_isSettled = true;
    double m_sourceAmperes = 0.0;
    double m_coilVolts = 0.0;
    double m_inputCharge = 0.0;
    double m_emitterCharge = 0.0;
    double m_emitterAmperes = 0.0;
    double m_firstMillerCharge = 0.0, m_firstMillerAmperes = 0.0;
    double m_secondMillerCharge = 0.0, m_secondMillerAmperes = 0.0;
    double m_outputLows = 0.0;
};

} // namespace silverland
