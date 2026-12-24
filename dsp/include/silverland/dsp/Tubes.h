#pragma once

#include "silverland/dsp/CurveTable.h"
#include "silverland/dsp/Realtime.h"

namespace silverland {

// Static laws of the tubes, from Norman Koren's "Improved vacuum tube models for SPICE". Volts and
// amperes, relative to the cathode. The parameters are not the ones he published: those give a
// fifth of the right current in a 12AX7 at 100 V. Ours are fitted to the current, gain and
// resistance printed in the datasheets, which is what the tests check.

struct TriodeLaw {
    double mu;
    double exponent;
    double kg1;
    double kp;
    double kvb;
};

inline constexpr TriodeLaw tube12AX7{104.0, 1.1, 966.8, 704.9, 9934.0};
inline constexpr TriodeLaw tube12AT7{68.17, 1.131, 380.0, 348.9, 6984.0};

[[nodiscard]] double triodeCurrent(const TriodeLaw& law, double grid, double plate) noexcept;

/// Koren's pentode ignores that the current keeps rising with the plate voltage. `earlyVolts` adds
/// it: without it, the output tubes would not damp the loudspeaker at all.
struct PentodeLaw {
    double mu;
    double exponent;
    double kg1;
    double kp;
    double kvb;
    double earlyVolts;
};

inline constexpr PentodeLaw tube6L6GC{8.7, 1.35, 1900.0, 48.0, 12.0, 1600.0};

/// At a fixed screen voltage, the current of a pentode is the product of these two functions.
[[nodiscard]] double pentodeDrive(const PentodeLaw& law, double grid, double screen) noexcept;
[[nodiscard]] CurveTable::Point pentodeKnee(const PentodeLaw& law,
                                            double plate) noexcept SILVERLAND_NONBLOCKING;

/// The current that a grid starts to draw when it goes positive, times the resistance in its way:
/// zero below -halfWidth, the voltage itself above halfWidth, and a smooth bend in between.
[[nodiscard]] double gridConduction(double volts, double halfWidth) noexcept SILVERLAND_NONBLOCKING;
[[nodiscard]] double gridConductionSlope(double volts,
                                         double halfWidth) noexcept SILVERLAND_NONBLOCKING;

} // namespace silverland
