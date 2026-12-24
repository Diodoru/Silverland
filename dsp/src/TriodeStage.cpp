#include "silverland/dsp/TriodeStage.h"

#include "silverland/dsp/RootFinding.h"

namespace silverland {

namespace {

// A 12AX7 grid starts to draw current just below 0 V, then looks like a resistor of about 2 kohm.
constexpr double gridHalfWidth = 0.4;
constexpr double gridOhms = 2000.0;

} // namespace

TriodeCurve::TriodeCurve(const TriodeLaw& law, double supplyVolts, double plateOhms)
    : m_law(law), m_supplyVolts(supplyVolts), m_plateOhms(plateOhms),
      m_current(-12.0, 2.0, [&](double grid) {
          return zeroOfDecreasing(
              [&](double current) {
                  return triodeCurrent(law, grid, supplyVolts - plateOhms * current) - current;
              },
              0.0, supplyVolts / plateOhms);
      }) {}

double TriodeCurve::internalOhms(double gridToCathode) const noexcept {
    constexpr double difference = 1.0;
    const double plate = m_supplyVolts - m_plateOhms * plateCurrent(gridToCathode);
    return 2 * difference /
           (triodeCurrent(m_law, gridToCathode, plate + difference) -
            triodeCurrent(m_law, gridToCathode, plate - difference));
}

TriodeStage::TriodeStage(const TriodeCurve& curve, double cathodeOhms, double cathodeFarads)
    : m_curve(curve), m_cathodeOhms(cathodeOhms), m_cathodeFarads(cathodeFarads) {
    m_restingCathode = zeroOfDecreasing(
        [&](double cathode) { return curve.plateCurrent(-cathode) - cathode / cathodeOhms; }, 0.0,
        8.0);
    m_restingCurrent = curve.plateCurrent(-m_restingCathode);

    m_outputOhms = 1 / (1 / curve.plateOhms() + 1 / curve.internalOhms(-m_restingCathode));
    reset();
}

void TriodeStage::prepare(double sampleRate) noexcept {
    m_cathodeStep = 1 / (m_cathodeFarads * sampleRate);
    reset();
}

void TriodeStage::reset() noexcept SILVERLAND_NONBLOCKING {
    m_cathode = m_restingCathode;
    m_grid = 0.0;
}

double TriodeStage::gridCurrent(double openVolts,
                                double sourceOhms) const noexcept SILVERLAND_NONBLOCKING {
    return gridConduction(openVolts - m_cathode, gridHalfWidth) / (sourceOhms + gridOhms);
}

double TriodeStage::amplify(double grid) noexcept SILVERLAND_NONBLOCKING {
    const double current = m_curve.plateCurrent(grid - m_cathode);
    m_cathode += m_cathodeStep * (current - m_cathode / m_cathodeOhms);
    return -m_curve.plateOhms() * (current - m_restingCurrent);
}

} // namespace silverland
