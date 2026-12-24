#include "silverland/dsp/Tubes.h"

#include <algorithm>
#include <cmath>

namespace silverland {

namespace {

/// ln(1 + e^x) without overflow.
double softPlus(double x) {
    return x > 40.0 ? x : std::log1p(std::exp(x));
}

} // namespace

double triodeCurrent(const TriodeLaw& law, double grid, double plate) noexcept {
    if (plate <= 0.0)
        return 0.0;
    const double drive =
        plate / law.kp *
        softPlus(law.kp * (1 / law.mu + grid / std::sqrt(law.kvb + plate * plate)));
    return 2 * std::pow(drive, law.exponent) / law.kg1;
}

double pentodeDrive(const PentodeLaw& law, double grid, double screen) noexcept {
    const double drive = screen / law.kp * softPlus(law.kp * (1 / law.mu + grid / screen));
    return 2 * std::pow(drive, law.exponent) / law.kg1;
}

CurveTable::Point pentodeKnee(const PentodeLaw& law, double plate) noexcept SILVERLAND_NONBLOCKING {
    if (plate <= 0.0)
        return {};
    const double ratio = plate / law.kvb;
    const double knee = std::atan(ratio);
    const double rise = 1 + plate / law.earlyVolts;
    return {knee * rise, knee / law.earlyVolts + rise / (law.kvb * (1 + ratio * ratio))};
}

double gridConduction(double volts, double halfWidth) noexcept SILVERLAND_NONBLOCKING {
    if (volts <= -halfWidth)
        return 0.0;
    if (volts >= halfWidth)
        return volts;
    const double x = volts + halfWidth;
    return x * x / (4 * halfWidth);
}

double gridConductionSlope(double volts, double halfWidth) noexcept SILVERLAND_NONBLOCKING {
    return std::clamp((volts + halfWidth) / (2 * halfWidth), 0.0, 1.0);
}

} // namespace silverland
