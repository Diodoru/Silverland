#pragma once

#include "silverland/dsp/CurveTable.h"
#include "silverland/dsp/PassiveNetwork.h"
#include "silverland/dsp/Realtime.h"
#include "silverland/dsp/TriodeStage.h"

namespace silverland {

/// The long-tailed pair that turns one signal into two opposite ones: a static curve for each
/// plate, as a deviation from rest, against the voltage between its two inputs.
class PhaseInverter {
public:
    PhaseInverter();

    [[nodiscard]] CurveTable::Point rising(double input) const noexcept SILVERLAND_NONBLOCKING {
        return m_rising.at(input);
    }
    [[nodiscard]] CurveTable::Point falling(double input) const noexcept SILVERLAND_NONBLOCKING {
        return m_falling.at(input);
    }

    /// The input at which the first grid goes positive.
    [[nodiscard]] double conductionVolts() const noexcept { return m_conductionVolts; }

private:
    [[nodiscard]] double cathodeAt(double input) const;

    TriodeCurve m_first;
    TriodeCurve m_second;
    double m_restingCathode;
    CurveTable m_rising;
    CurveTable m_falling;
    double m_conductionVolts;
};

/// Phase inverter, two 6L6GC in class AB, output transformer, loudspeaker and negative feedback.
///
/// All of it is one loop: the loudspeaker voltage drives the tubes that produce it. That voltage is
/// the only unknown, and it is solved at every sample.
class PowerStage {
public:
    PowerStage();

    void prepare(double sampleRate) noexcept;
    void reset() noexcept SILVERLAND_NONBLOCKING;

    /// `feedbackOhms` is the resistor from the loudspeaker back to the inverter: the larger, the
    /// less feedback. `presenceOhms` is the resistor in series with the presence capacitor.
    void configure(double feedbackOhms, double presenceOhms) noexcept SILVERLAND_NONBLOCKING;

    /// Resistance of the power supply. At zero its voltage never moves; the larger, the more it
    /// falls under a strong attack, and the longer it takes to come back.
    void setSupplyResistance(double ohms) noexcept SILVERLAND_NONBLOCKING;

    /// Drives the inverter through `network`, itself driven by `source`. Returns the voltage at the
    /// loudspeaker.
    template <typename Network>
    double process(Network& network, double source) noexcept SILVERLAND_NONBLOCKING {
        const double open = network.memory() + network.direct() * source;
        const double load = inverterGridCurrent(open, network.resistance());
        network.advance(source, load);
        m_input = open - network.resistance() * load;
        return amplify(m_input);
    }

    // For the measurements.

    /// The inverter grid voltage of the last sample.
    [[nodiscard]] double input() const noexcept { return m_input; }
    /// The bias shift of each output tube, caused by its own grid current.
    [[nodiscard]] double biasShift() const noexcept { return (m_risingShift + m_fallingShift) / 2; }
    /// Steps taken by the solver for the last sample.
    [[nodiscard]] int iterations() const noexcept { return m_iterations; }
    [[nodiscard]] double restingCurrent() const noexcept;
    [[nodiscard]] double supply() const noexcept { return m_supply; }

    static constexpr int maximumIterations = 64;

private:
    struct Attempt {
        double error;
        double slope;
        double current; // into the loudspeaker
        double drawn;   // from the supply
        double risingPlate, risingGrid;
        double fallingPlate, fallingGrid;
    };

    double inverterGridCurrent(double openVolts,
                               double sourceOhms) const noexcept SILVERLAND_NONBLOCKING;
    double amplify(double input) noexcept SILVERLAND_NONBLOCKING;
    Attempt attempt(double input, double speakerVolts) const noexcept SILVERLAND_NONBLOCKING;

    PhaseInverter m_inverter;
    CurveTable m_drive;

    PassiveNetwork<3, 5> m_speaker;
    PassiveNetwork<2, 1> m_feedback;
    double m_speakerMemory = 0.0;
    double m_feedbackMemory = 0.0;

    void updateSupply(double drawn) noexcept SILVERLAND_NONBLOCKING;

    double m_supplyOhms = 0.0;
    double m_supplyStep = 1.0;
    double m_supply = 0.0;
    // The screens follow the supply. Their voltage relative to rest, its inverse, and its effect on
    // the current of the tubes.
    double m_screenShare = 1.0;
    double m_screenGain = 1.0;

    double m_sampleRate = 48000.0;
    double m_couplingStep = 0.0;
    double m_risingShift = 0.0;
    double m_fallingShift = 0.0;
    double m_speakerVolts = 0.0;
    double m_feedbackVolts = 0.0;
    double m_input = 0.0;
    int m_iterations = 0;
};

} // namespace silverland
