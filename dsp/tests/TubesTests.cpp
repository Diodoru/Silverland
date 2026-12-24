#include "silverland/dsp/CurveTable.h"
#include "silverland/dsp/Tubes.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>

using namespace silverland;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

// Typical operating points printed in the manufacturers' datasheets. Tubes themselves vary by 20 %.
TEST_CASE("the triodes match their datasheets") {
    struct Point {
        TriodeLaw law;
        double grid, plate;                // volts
        double current, slope, resistance; // amperes, amperes per volt, ohms
    };
    // RCA 12AX7 and GE 12AT7. The grid of the 12AT7 comes from its cathode resistor.
    for (const Point& point : {Point{tube12AX7, -2.0, 250.0, 1.2e-3, 1.6e-3, 62.5e3},
                               Point{tube12AX7, -1.0, 100.0, 0.5e-3, 1.25e-3, 80.0e3},
                               Point{tube12AT7, -2.0, 250.0, 10.0e-3, 5.5e-3, 10.9e3},
                               Point{tube12AT7, -1.0, 100.0, 3.7e-3, 4.0e-3, 15.0e3}}) {
        const auto current = [&](double grid, double plate) {
            return triodeCurrent(point.law, point.grid + grid, point.plate + plate);
        };
        CAPTURE(point.law.mu, point.plate);
        CHECK_THAT(current(0.0, 0.0), WithinRel(point.current, 0.2));
        CHECK_THAT((current(0.05, 0.0) - current(-0.05, 0.0)) / 0.1, WithinRel(point.slope, 0.2));
        CHECK_THAT(2 / (current(0.0, 1.0) - current(0.0, -1.0)), WithinRel(point.resistance, 0.2));
    }
}

TEST_CASE("the output tube matches its datasheet") {
    const auto current = [](double grid, double screen, double plate) {
        return pentodeDrive(tube6L6GC, grid, screen) * pentodeKnee(tube6L6GC, plate).value;
    };
    // GE 6L6GC, class A, class A at 350 V, and one tube of a class AB1 pair at rest.
    CHECK_THAT(current(-14.0, 250.0, 250.0), WithinRel(72.0e-3, 0.1));
    CHECK_THAT(current(-18.0, 250.0, 350.0), WithinRel(54.0e-3, 0.1));
    CHECK_THAT(current(-37.0, 400.0, 450.0), WithinRel(58.0e-3, 0.1));

    const double conductance = (current(-14.0, 250.0, 260.0) - current(-14.0, 250.0, 240.0)) / 20;
    CHECK_THAT(1 / conductance, WithinRel(22.5e3, 0.2));
    const double slope = (current(-13.5, 250.0, 250.0) - current(-14.5, 250.0, 250.0)) / 1.0;
    CHECK_THAT(slope, WithinRel(6.0e-3, 0.2));
}

TEST_CASE("no current flows through a tube without plate voltage") {
    CHECK(triodeCurrent(tube12AX7, 0.0, 0.0) == 0.0);
    CHECK(pentodeKnee(tube6L6GC, -10.0).value == 0.0);
    CHECK(pentodeKnee(tube6L6GC, -10.0).slope == 0.0);
}

TEST_CASE("the slopes used by the solver are those of the curves") {
    constexpr double step = 1.0e-4;
    for (const double plate : {1.0, 20.0, 150.0, 400.0})
        CHECK_THAT(pentodeKnee(tube6L6GC, plate).slope,
                   WithinRel((pentodeKnee(tube6L6GC, plate + step).value -
                              pentodeKnee(tube6L6GC, plate - step).value) /
                                 (2 * step),
                             1.0e-5));
    for (const double volts : {-0.3, 0.0, 0.3, 5.0})
        CHECK_THAT(gridConductionSlope(volts, 0.4), WithinAbs((gridConduction(volts + step, 0.4) -
                                                               gridConduction(volts - step, 0.4)) /
                                                                  (2 * step),
                                                              1.0e-5));
}

TEST_CASE("a grid draws nothing when it is clearly negative, and bends without a kink") {
    CHECK(gridConduction(-0.4, 0.4) == 0.0);
    CHECK(gridConduction(-5.0, 0.4) == 0.0);
    CHECK_THAT(gridConduction(0.4, 0.4), WithinAbs(0.4, 1.0e-12));
    CHECK(gridConduction(3.0, 0.4) == 3.0);
}

TEST_CASE("a table reads like the curve it was made from") {
    const CurveTable table(-3.0, 3.0, [](double x) { return std::tanh(x); });
    for (double x = -2.95; x < 2.95; x += 0.0137) {
        const auto point = table.at(x);
        CHECK_THAT(point.value, WithinAbs(std::tanh(x), 1.0e-7));
        CHECK_THAT(point.slope, WithinAbs(1 - std::tanh(x) * std::tanh(x), 1.0e-3));
    }
}

TEST_CASE("beyond its ends a table stays flat, and a value that is not a number is not hidden") {
    const CurveTable table(-1.0, 1.0, [](double x) { return x; });
    CHECK(table.at(1.0e30).value == 1.0);
    CHECK(table.at(1.0e30).slope == 0.0);
    CHECK(table.at(-1.0e30).value == -1.0);
    CHECK(std::isnan(table.at(std::numeric_limits<double>::quiet_NaN()).value));
}
