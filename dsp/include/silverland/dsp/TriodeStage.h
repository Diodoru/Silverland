#pragma once

#include "silverland/dsp/CurveTable.h"
#include "silverland/dsp/Realtime.h"
#include "silverland/dsp/Tubes.h"

namespace silverland {

/// The static curve of a triode with its plate resistor, shared by the stages that have the same.
/// `supplyVolts` is measured from the cathode.
class TriodeCurve {
public:
    TriodeCurve(const TriodeLaw& law, double supplyVolts, double plateOhms);

    [[nodiscard]] double plateCurrent(double gridToCathode) const noexcept SILVERLAND_NONBLOCKING {
        return m_current.at(gridToCathode).value;
    }
    [[nodiscard]] double plateOhms() const noexcept SILVERLAND_NONBLOCKING { return m_plateOhms; }
    /// What the tube puts in parallel with its plate resistor, at a given grid voltage.
    [[nodiscard]] double internalOhms(double gridToCathode) const noexcept;

private:
    TriodeLaw m_law;
    double m_supplyVolts;
    double m_plateOhms;
    CurveTable m_current;
};

/// One 12AX7 gain stage. Voltages are deviations from rest, except inside the tube.
///
/// Two things make it answer to the playing: its cathode capacitor, whose charge moves the bias
/// after a strong attack, and its grid, which draws current from the network before it as soon as
/// it goes positive.
class TriodeStage {
public:
    TriodeStage(const TriodeCurve& curve, double cathodeOhms, double cathodeFarads);

    void prepare(double sampleRate) noexcept;
    void reset() noexcept SILVERLAND_NONBLOCKING;

    /// The impedance that the next network must use for its source.
    [[nodiscard]] double outputOhms() const noexcept { return m_outputOhms; }

    /// The cathode voltage and plate current at rest.
    [[nodiscard]] double restingBias() const noexcept { return m_restingCathode; }
    [[nodiscard]] double restingCurrent() const noexcept { return m_restingCurrent; }

    /// Drives the grid through `network`, itself driven by `source`. `injected` is a current that
    /// comes to the grid from elsewhere. Returns the plate voltage.
    template <typename Network>
    double process(Network& network, double source,
                   double injected = 0.0) noexcept SILVERLAND_NONBLOCKING {
        const double open =
            network.memory() + network.direct() * source + network.resistance() * injected;
        const double load = gridCurrent(open, network.resistance());
        network.advance(source, load - injected);
        m_grid = open - network.resistance() * load;
        return amplify(m_grid);
    }

    /// The grid voltage of the last sample, for the measurements.
    [[nodiscard]] double grid() const noexcept { return m_grid; }

private:
    double gridCurrent(double openVolts, double sourceOhms) const noexcept SILVERLAND_NONBLOCKING;
    double amplify(double grid) noexcept SILVERLAND_NONBLOCKING;

    const TriodeCurve& m_curve;
    double m_cathodeOhms;
    double m_cathodeFarads;
    double m_restingCathode = 0.0;
    double m_restingCurrent = 0.0;
    double m_outputOhms = 0.0;

    double m_cathodeStep = 0.0;
    double m_cathode = 0.0;
    double m_grid = 0.0;
};

} // namespace silverland
