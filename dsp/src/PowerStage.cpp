#include "silverland/dsp/PowerStage.h"

#include "silverland/dsp/RootFinding.h"
#include "silverland/dsp/Tubes.h"

#include <algorithm>
#include <cmath>

namespace silverland {

namespace {

// Phase inverter of the AB763: 12AT7, 82 and 100 kohm plates, 470 ohm cathode, 22 kohm tail.
constexpr double inverterSupply = 410.0;
constexpr double inverterTypicalCathode = 90.0;
constexpr double risingPlateOhms = 100.0e3;
constexpr double fallingPlateOhms = 82.0e3;
constexpr double cathodeOhms = 470.0;
constexpr double tailOhms = 22.0e3;
constexpr double inverterRange = 40.0;
constexpr double inverterGridHalfWidth = 1.0;
constexpr double inverterGridOhms = 2000.0;

// From the inverter to the output tubes. The source impedance lies between that of a conducting
// inverter tube (16 kohm) and that of a tube cut off (its plate resistor).
constexpr double sourceOhms = 45.0e3;
constexpr double couplingFarads = 0.1e-6;
constexpr double gridLeakOhms = 220.0e3;
constexpr double gridPathOhms = 1500.0 + 1000.0;
constexpr double outputGridHalfWidth = 2.0;
constexpr double parallelOhms = sourceOhms * gridLeakOhms / (sourceOhms + gridLeakOhms);
constexpr double division = gridLeakOhms / (sourceOhms + gridLeakOhms);

// Two 6L6GC in push-pull, 4.2 kohm plate to plate, into 8 ohms.
constexpr double plateSupply = 410.0;
constexpr double screenSupply = 400.0;
constexpr double outputBias = -42.0;
constexpr double halfTurnsRatio = 11.456; // sqrt(4200 / 8) / 2

/// The reservoir of the supply. With its resistance it sets how fast the voltage falls and returns.
constexpr double supplyFarads = 50.0e-6;

// The output transformer, and an open-back guitar speaker: resonance near 90 Hz, impedance rising
// again above 1 kHz.
constexpr double transformerHenries = 0.04;
constexpr double transformerFarads = 0.5e-6; // 1 nF between the plates
constexpr double coilOhms = 6.4;
constexpr double coilHenries = 0.8e-3;
constexpr double eddyOhms = 30.0;
constexpr double coneOhms = 50.0;
constexpr double coneFarads = 170.0e-6;
constexpr double coneHenries = 18.0e-3;

// Feedback returns to 100 ohms under the tail of the inverter.
constexpr double feedbackShuntOhms = 100.0;
constexpr double presenceFarads = 1.5e-6;

/// Far above what the output transformer can deliver.
constexpr double speakerLimit = 400.0;

/// Volts, 140 dB below full scale.
constexpr double tolerance = 1.0e-5;

/// The voltage on the grid of an output tube, from rest, and its slope with that of the inverter.
CurveTable::Point outputGrid(double inverterPlate, double shift) noexcept SILVERLAND_NONBLOCKING {
    const double open = (inverterPlate - shift) * division;
    const double grid = open + outputBias;
    constexpr double share = parallelOhms / (parallelOhms + gridPathOhms);
    return {open - share * gridConduction(grid, outputGridHalfWidth),
            division * (1 - share * gridConductionSlope(grid, outputGridHalfWidth))};
}

} // namespace

PhaseInverter::PhaseInverter()
    : m_first(tube12AT7, inverterSupply - inverterTypicalCathode, fallingPlateOhms),
      m_second(tube12AT7, inverterSupply - inverterTypicalCathode, risingPlateOhms),
      m_restingCathode(zeroOfDecreasing(
          [this](double cathode) {
              return m_first.plateCurrent(-cathode) + m_second.plateCurrent(-cathode) -
                     cathode / cathodeOhms;
          },
          0.0, 12.0)),
      m_rising(-inverterRange, inverterRange,
               [this](double input) {
                   return risingPlateOhms * (m_second.plateCurrent(-m_restingCathode) -
                                             m_second.plateCurrent(-cathodeAt(input)));
               }),
      m_falling(-inverterRange, inverterRange,
                [this](double input) {
                    return fallingPlateOhms * (m_first.plateCurrent(-m_restingCathode) -
                                               m_first.plateCurrent(input - cathodeAt(input)));
                }),
      m_conductionVolts(zeroOfDecreasing([this](double input) { return cathodeAt(input) - input; },
                                         0.0, inverterRange)) {}

/// The common cathode, relative to the resting voltage of the grids. They sit at the bottom of the
/// cathode resistor, which is also the top of the tail.
double PhaseInverter::cathodeAt(double input) const {
    const double restingCurrent = m_restingCathode / cathodeOhms;
    return zeroOfDecreasing(
        [&](double cathode) {
            return m_first.plateCurrent(input - cathode) + m_second.plateCurrent(-cathode) -
                   restingCurrent - (cathode - m_restingCathode) / (cathodeOhms + tailOhms);
        },
        -inverterRange, 2 * inverterRange);
}

PowerStage::PowerStage()
    : m_drive(outputBias - 60.0, 10.0,
              [](double grid) { return pentodeDrive(tube6L6GC, grid, screenSupply); }) {
    prepare(m_sampleRate);
}

void PowerStage::prepare(double sampleRate) noexcept {
    m_sampleRate = sampleRate;
    m_couplingStep = 1 / (sourceOhms * couplingFarads * sampleRate);

    using Speaker = decltype(m_speaker);
    m_speaker.begin(sampleRate);
    m_speaker.inductor(0, Speaker::ground, transformerHenries);
    m_speaker.capacitor(0, Speaker::ground, transformerFarads);
    m_speaker.resistor(0, 1, coilOhms);
    m_speaker.inductor(1, 2, coilHenries);
    m_speaker.resistor(1, 2, eddyOhms);
    m_speaker.resistor(2, Speaker::ground, coneOhms);
    m_speaker.capacitor(2, Speaker::ground, coneFarads);
    m_speaker.inductor(2, Speaker::ground, coneHenries);
    m_speaker.finish(0);

    configure(820.0, 2500.0);
    reset();
}

void PowerStage::reset() noexcept SILVERLAND_NONBLOCKING {
    m_speaker.reset();
    m_feedback.reset();
    m_speakerMemory = 0.0;
    m_feedbackMemory = 0.0;
    m_risingShift = 0.0;
    m_fallingShift = 0.0;
    m_speakerVolts = 0.0;
    m_feedbackVolts = 0.0;
    m_input = 0.0;
    m_iterations = 0;
    m_supply = plateSupply;
    m_screenShare = 1.0;
    m_screenGain = 1.0;
}

void PowerStage::configure(double feedbackOhms,
                           double presenceOhms) noexcept SILVERLAND_NONBLOCKING {
    using Feedback = decltype(m_feedback);
    m_feedback.begin(m_sampleRate);
    m_feedback.source(0, feedbackOhms);
    m_feedback.resistor(0, Feedback::ground, feedbackShuntOhms);
    m_feedback.resistor(0, 1, presenceOhms);
    m_feedback.capacitor(1, Feedback::ground, presenceFarads);
    m_feedback.finish(0);
    m_feedbackMemory = m_feedback.memory();
}

void PowerStage::setSupplyResistance(double ohms) noexcept SILVERLAND_NONBLOCKING {
    m_supplyOhms = ohms;
    m_supplyStep = ohms > 0.0 ? std::min(1.0, 1 / (ohms * supplyFarads * m_sampleRate)) : 1.0;
}

void PowerStage::updateSupply(double drawn) noexcept SILVERLAND_NONBLOCKING {
    if (m_supplyOhms == 0.0 && m_supply == plateSupply)
        return;
    const double target = plateSupply - m_supplyOhms * (drawn - 2 * restingCurrent());
    m_supply += m_supplyStep * (target - m_supply);
    // Koren's law seen from another screen voltage: the same curve, stretched both ways.
    m_screenShare = m_supply / plateSupply;
    m_screenGain = std::pow(m_screenShare, tube6L6GC.exponent);
}

double PowerStage::restingCurrent() const noexcept {
    return m_drive.at(outputBias).value * pentodeKnee(tube6L6GC, plateSupply).value;
}

double PowerStage::inverterGridCurrent(double openVolts,
                                       double ohms) const noexcept SILVERLAND_NONBLOCKING {
    // The feedback of the previous sample is close enough here: it only shifts the threshold.
    return gridConduction(openVolts - m_feedbackVolts - m_inverter.conductionVolts(),
                          inverterGridHalfWidth) /
           (ohms + inverterGridOhms);
}

PowerStage::Attempt PowerStage::attempt(double input,
                                        double speakerVolts) const noexcept SILVERLAND_NONBLOCKING {
    const double feedbackShare = m_feedback.direct();
    const double difference = input - m_feedbackMemory - feedbackShare * speakerVolts;
    const auto rising = m_inverter.rising(difference);
    const auto falling = m_inverter.falling(difference);
    const auto drive = [this](double grid) noexcept {
        const auto point = m_drive.at((outputBias + grid) / m_screenShare);
        return CurveTable::Point{point.value * m_screenGain,
                                 point.slope * m_screenGain / m_screenShare};
    };
    const auto risingGrid = outputGrid(rising.value, m_risingShift);
    const auto fallingGrid = outputGrid(falling.value, m_fallingShift);
    const auto risingDrive = drive(risingGrid.value);
    const auto fallingDrive = drive(fallingGrid.value);

    // One plate goes down while the other goes up.
    const double risingPlate = m_supply - halfTurnsRatio * speakerVolts;
    const double fallingPlate = m_supply + halfTurnsRatio * speakerVolts;
    const auto risingKnee = pentodeKnee(tube6L6GC, risingPlate);
    const auto fallingKnee = pentodeKnee(tube6L6GC, fallingPlate);

    const double current = halfTurnsRatio * (risingDrive.value * risingKnee.value -
                                             fallingDrive.value * fallingKnee.value);

    // A higher loudspeaker voltage means less current, so the error below decreases and has exactly
    // one zero. The curves of the inverter go back a little past 7 V, where the table of its tube
    // ends, but that weighs less than a fifth of the last term of the error.
    const double currentSlope =
        halfTurnsRatio *
        (-feedbackShare *
             (risingDrive.slope * risingGrid.slope * rising.slope * risingKnee.value -
              fallingDrive.slope * fallingGrid.slope * falling.slope * fallingKnee.value) -
         halfTurnsRatio *
             (risingDrive.value * risingKnee.slope + fallingDrive.value * fallingKnee.slope));

    const double ohms = m_speaker.resistance();
    return {m_speakerMemory + ohms * current - speakerVolts,
            ohms * currentSlope - 1,
            current,
            risingDrive.value * risingKnee.value + fallingDrive.value * fallingKnee.value,
            rising.value,
            risingGrid.value,
            falling.value,
            fallingGrid.value};
}

double PowerStage::amplify(double input) noexcept SILVERLAND_NONBLOCKING {
    // Newton's method from the previous voltage, kept between two bounds that only get closer. If
    // it ever runs out of steps, the last voltage is used: it is between the bounds.
    double low = -speakerLimit;
    double high = speakerLimit;
    double volts = m_speakerVolts;
    Attempt result = attempt(input, volts);
    m_iterations = 0;
    while (std::abs(result.error) > tolerance && m_iterations < maximumIterations) {
        (result.error > 0.0 ? low : high) = volts;
        // Newton's method can go round in circles between the bends of the curves. Past a number of
        // steps that music does not reach, every other one halves the interval instead.
        const bool isCircling = m_iterations >= 16 && m_iterations % 2 == 0;
        const double next = volts - result.error / result.slope;
        volts = next > low && next < high && !isCircling ? next : (low + high) / 2;
        result = attempt(input, volts);
        ++m_iterations;
    }
    m_speakerVolts = volts;

    // The capacitors between the inverter and the output tubes.
    m_risingShift += m_couplingStep * (result.risingPlate - m_risingShift - result.risingGrid);
    m_fallingShift += m_couplingStep * (result.fallingPlate - m_fallingShift - result.fallingGrid);

    updateSupply(result.drawn);
    m_speaker.advance(0.0, -result.current);
    m_speakerMemory = m_speaker.memory();
    m_feedbackVolts = m_feedbackMemory + m_feedback.direct() * volts;
    m_feedback.advance(volts);
    m_feedbackMemory = m_feedback.memory();
    // An error that is not a number leaves the voltage as it was: it must still reach the guard.
    return std::isnan(result.error) ? result.error : volts;
}

} // namespace silverland
