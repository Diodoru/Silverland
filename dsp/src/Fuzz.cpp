#include "silverland/dsp/Fuzz.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace silverland {

namespace {

constexpr double supply = 9.0;
constexpr double thermalVolts = 0.02585;

constexpr double firstLoadOhms = 33.0e3;
constexpr double secondLoadOhms = 8.2e3 + 470.0;
/// The output is taken between the two: it only sees the smaller one.
constexpr double outputShare = 470.0 / secondLoadOhms;
constexpr double feedbackOhms = 100.0e3;
constexpr double fuzzOhms = 1.0e3;
constexpr double inputFarads = 2.2e-6;
constexpr double emitterFarads = 20.0e-6;
constexpr double outputHertz = 31.8; // 10 nF into 500 kohm

// A pair of AC128. Their slowness is most of the warmth.
constexpr double saturation = 1.0e-6;
constexpr double firstGain = 85.0;
constexpr double secondGain = 120.0;
constexpr double reverseGain = 8.0;
constexpr double millerFarads = 110.0e-12;

// The neck pickup of a Stratocaster, or what comes out of a pedal.
constexpr double pickupOhms = 6.0e3;
constexpr double pickupHenries = 2.3;
constexpr double pedalOhms = 1.0e3;

constexpr double knobSeconds = 0.02;
constexpr int mostIterations = 12;
constexpr double settledVolts = 5.0e-4;
constexpr double openVolts = 0.10;

/// The knob never quite reaches either end of its track.
double aboveWiper(double fuzz) noexcept SILVERLAND_NONBLOCKING {
    return fuzzOhms * (0.001 + 0.989 * (1 - fuzz));
}
double belowWiper(double fuzz) noexcept SILVERLAND_NONBLOCKING {
    return fuzzOhms - aboveWiper(fuzz);
}

struct Transistor {
    double base = 0.0, collector = 0.0;                // currents into the terminals
    double baseByEmitter = 0.0, baseByCollector = 0.0; // slopes, per junction
    double collectorByEmitter = 0.0, collectorByCollector = 0.0;
};

/// Ebers and Moll: two diodes that share a base.
Transistor conduct(double baseEmitter, double baseCollector,
                   double gain) noexcept SILVERLAND_NONBLOCKING {
    const double forward = saturation * std::exp(std::min(baseEmitter, 0.6) / thermalVolts);
    const double backward = saturation * std::exp(std::min(baseCollector, 0.6) / thermalVolts);
    Transistor result;
    result.collector = forward - backward - (backward - saturation) / reverseGain;
    result.base = (forward - saturation) / gain + (backward - saturation) / reverseGain;
    result.collectorByEmitter = forward / thermalVolts;
    result.collectorByCollector = -backward * (1 + 1 / reverseGain) / thermalVolts;
    result.baseByEmitter = forward / gain / thermalVolts;
    result.baseByCollector = backward / reverseGain / thermalVolts;
    return result;
}

/// Four equations, the right-hand side in the fifth column. Gauss-Jordan, with pivots: a transistor
/// that conducts makes the matrix anything but symmetrical.
std::array<double, 4>
solution(std::array<std::array<double, 5>, 4>& m) noexcept SILVERLAND_NONBLOCKING {
    for (std::size_t i = 0; i < 4; ++i) {
        const auto here = m.begin() + static_cast<std::ptrdiff_t>(i);
        std::iter_swap(here, std::max_element(here, m.end(), [i](const auto& a, const auto& b) {
                           return std::abs(a[i]) < std::abs(b[i]);
                       }));
        const double scale = 1 / m[i][i];
        for (double& value : m[i])
            value *= scale;
        for (std::size_t row = 0; row < 4; ++row) {
            if (row == i)
                continue;
            const double factor = m[row][i];
            for (std::size_t k = 0; k < 5; ++k)
                m[row][k] -= factor * m[i][k];
        }
    }
    return {m[0][4], m[1][4], m[2][4], m[3][4]};
}

} // namespace

Fuzz::Fuzz() noexcept {
    // At rest the capacitors do nothing, and the knob is 1 kohm wherever it stands.
    m_bias = {0.15, 0.55, 0.40, 5.0};
    Surroundings atRest;
    atRest.emitterConductance = 1 / fuzzOhms;
    solve(m_bias, atRest, 400);
    prepare(m_sampleRate);
}

void Fuzz::prepare(double sampleRate) noexcept {
    m_sampleRate = sampleRate;
    m_knobCoefficient = 1 - std::exp(-1 / (knobSeconds * sampleRate));
    m_outputCoefficient = 1 - std::exp(-2 * std::numbers::pi * outputHertz / sampleRate);
    reset();
}

void Fuzz::reset() noexcept SILVERLAND_NONBLOCKING {
    m_fuzz = m_fuzzTarget;
    m_volume = m_volumeTarget;
    m_sourceOhms = m_sourceOhmsTarget;
    m_sourceHenries = m_sourceHenriesTarget;

    m_nodes = m_bias;
    m_sourceAmperes = 0.0;
    m_coilVolts = 0.0;
    m_inputCharge = -m_bias[0];
    m_emitterCharge = m_bias[2] * belowWiper(m_fuzz) / fuzzOhms;
    m_emitterAmperes = 0.0;
    m_firstMillerCharge = m_bias[1] - m_bias[0];
    m_secondMillerCharge = m_bias[3] - m_bias[1];
    m_firstMillerAmperes = m_secondMillerAmperes = 0.0;
    m_outputLows = (supply - m_bias[3]) * outputShare;
}

void Fuzz::setControls(const FuzzControls& controls, bool isFirst) noexcept SILVERLAND_NONBLOCKING {
    m_fuzzTarget = static_cast<double>(controls.fuzz) / 10;
    m_volumeTarget = (std::pow(36.0, static_cast<double>(controls.volume) / 10) - 1) / 35;
    m_sourceOhmsTarget = isFirst ? pickupOhms : pedalOhms;
    m_sourceHenriesTarget = isFirst ? pickupHenries : 0.0;
}

/// Newton's method on the currents that meet at the four nodes. The steps are bounded, so that a
/// wrong guess never leaves the range of the exponentials; if it does not settle, the last guess is
/// close enough for one sample. Returns whether it did.
bool Fuzz::solve(Nodes& nodes, const Surroundings& around,
                 int iterations) noexcept SILVERLAND_NONBLOCKING {
    constexpr double feedback = 1 / feedbackOhms;
    constexpr double firstLoad = 1 / firstLoadOhms;
    constexpr double secondLoad = 1 / secondLoadOhms;
    const double miller = around.millerConductance;

    for (int iteration = 0; iteration < iterations; ++iteration) {
        const auto [b, c, e, d] = nodes;
        const Transistor first = conduct(b, b - c, firstGain);
        const Transistor second = conduct(c - e, c - d, secondGain);
        const double firstMiller = miller * (c - b) - around.firstMiller;
        const double secondMiller = miller * (d - c) - around.secondMiller;

        std::array<std::array<double, 5>, 4> m{};
        // First base.
        m[0][4] = around.sourceConductance * (around.sourceVolts - b) + feedback * (e - b) -
                  first.base + firstMiller;
        m[0][0] = around.sourceConductance + feedback + first.baseByEmitter +
                  first.baseByCollector + miller;
        m[0][1] = -first.baseByCollector - miller;
        m[0][2] = -feedback;
        // First collector, second base.
        m[1][4] =
            firstLoad * (supply - c) - first.collector - second.base - firstMiller + secondMiller;
        m[1][0] = first.collectorByEmitter + first.collectorByCollector - miller;
        m[1][1] = firstLoad - first.collectorByCollector + second.baseByEmitter +
                  second.baseByCollector + 2 * miller;
        m[1][2] = -second.baseByEmitter;
        m[1][3] = -second.baseByCollector - miller;
        // Second emitter.
        const double byEmitter = second.baseByEmitter + second.collectorByEmitter;
        const double byCollector = second.baseByCollector + second.collectorByCollector;
        m[2][4] = second.base + second.collector - feedback * (e - b) -
                  around.emitterConductance * e + around.emitterAmperes;
        m[2][0] = -feedback;
        m[2][1] = -byEmitter - byCollector;
        m[2][2] = byEmitter + feedback + around.emitterConductance;
        m[2][3] = byCollector;
        // Second collector.
        m[3][4] = secondLoad * (supply - d) - second.collector - secondMiller;
        m[3][1] = second.collectorByEmitter + second.collectorByCollector - miller;
        m[3][2] = -second.collectorByEmitter;
        m[3][3] = secondLoad - second.collectorByCollector + miller;

        const Nodes step = solution(m);

        // Only a junction that opens can run away: it goes a few times 26 mV past the place where
        // it starts to conduct, no further. The second collector has no junction to hold it: it
        // stays between the saturation of its transistor and a little more than the battery, or the
        // next steps would crawl back from far outside.
        const std::array<double, 3> across{b, b - c, c - e};
        const std::array<double, 3> opening{step[0], step[0] - step[1], step[1] - step[2]};
        double share = 1.0;
        for (std::size_t i = 0; i < across.size(); ++i) {
            const double room = std::max(openVolts - across[i], 0.0) + 0.08;
            if (opening[i] > room)
                share = std::min(share, room / opening[i]);
        }
        for (std::size_t i = 0; i < 4; ++i)
            nodes[i] += share * step[i];
        nodes[3] = std::clamp(nodes[3], nodes[1] - 0.25, supply + 3);
        const double largest = std::max({std::abs(step[0]), std::abs(step[1]), std::abs(step[2])});
        // The error left is the square of this step over twice 26 mV.
        if (largest < settledVolts && std::abs(step[3]) < 0.02)
            return true;
    }
    return false;
}

double Fuzz::process(double volts) noexcept SILVERLAND_NONBLOCKING {
    m_fuzz += m_knobCoefficient * (m_fuzzTarget - m_fuzz);
    m_volume += m_knobCoefficient * (m_volumeTarget - m_volume);
    m_sourceOhms += m_knobCoefficient * (m_sourceOhmsTarget - m_sourceOhms);
    m_sourceHenries += m_knobCoefficient * (m_sourceHenriesTarget - m_sourceHenries);

    // Trapezoidal rule. The transistors were PNP: everything is upside down here, the guitar too.
    Surroundings around;
    const double coilStep = 2 * m_sourceHenries * m_sampleRate;
    const double inputStep = 1 / (2 * inputFarads * m_sampleRate);
    around.sourceConductance = 1 / (m_sourceOhms + coilStep + inputStep);
    around.sourceVolts = -volts + coilStep * m_sourceAmperes + m_coilVolts - m_inputCharge -
                         inputStep * m_sourceAmperes;

    // The knob: a part above its wiper, a part below, and the capacitor from there to the ground.
    const double above = 1 / aboveWiper(m_fuzz);
    const double below = 1 / belowWiper(m_fuzz);
    const double emitterStep = 2 * emitterFarads * m_sampleRate;
    const double emitterMemory = emitterStep * m_emitterCharge + m_emitterAmperes;
    const double wiper = above + below + emitterStep;
    around.emitterConductance = above * (1 - above / wiper);
    around.emitterAmperes = above * emitterMemory / wiper;

    around.millerConductance = 2 * millerFarads * m_sampleRate;
    around.firstMiller = around.millerConductance * m_firstMillerCharge + m_firstMillerAmperes;
    around.secondMiller = around.millerConductance * m_secondMillerCharge + m_secondMillerAmperes;

    m_isSettled = solve(m_nodes, around, mostIterations);

    const double amperes = around.sourceConductance * (around.sourceVolts - m_nodes[0]);
    m_coilVolts = coilStep * (amperes - m_sourceAmperes) - m_coilVolts;
    m_inputCharge += inputStep * (amperes + m_sourceAmperes);
    m_sourceAmperes = amperes;

    m_emitterCharge = (above * m_nodes[2] + emitterMemory) / wiper;
    m_emitterAmperes = emitterStep * m_emitterCharge - emitterMemory;
    m_firstMillerCharge = m_nodes[1] - m_nodes[0];
    m_firstMillerAmperes = around.millerConductance * m_firstMillerCharge - around.firstMiller;
    m_secondMillerCharge = m_nodes[3] - m_nodes[1];
    m_secondMillerAmperes = around.millerConductance * m_secondMillerCharge - around.secondMiller;

    const double played = (supply - m_nodes[3]) * outputShare;
    m_outputLows += m_outputCoefficient * (played - m_outputLows);
    return m_volume * (played - m_outputLows);
}

} // namespace silverland
