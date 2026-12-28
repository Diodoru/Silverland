#include "silverland/dsp/Compressor.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace silverland {

namespace {

constexpr double supply = 9.0;
constexpr double thermalVolts = 0.02585;

// The amplifier sees the difference between the signal and the same one through 2 kohm, held by
// 15 kohm and 10 nF: 12 % of the lows, all of the highs. Its load, 150 kohm and 1 nF, takes back
// exactly what that adds.
constexpr double trimmerOhms = 2.0e3;
constexpr double shelfOhms = 15.0e3;
constexpr double shelfFarads = 10.0e-9;
constexpr double loadOhms = 150.0e3;
constexpr double loadFarads = 1.0e-9;

constexpr double inputHertz = 21.0;  // 10 nF into 1 Mohm, beside the first transistor
constexpr double outputHertz = 53.0; // 50 nF into 60 kohm
constexpr double outputShare = 50.0 / 60.0;

// How far the phase splitter can go down and up from where it rests.
constexpr double lowestVolts = 1.9;
constexpr double highestVolts = 2.5;

constexpr double envelopeOhms = 150.0e3;
constexpr double envelopeFarads = 10.0e-6;
/// Two junctions between the capacitor and the current that it commands.
constexpr double envelopeDrop = 1.3;
constexpr double leastBiasOhms = 27.0e3;
constexpr double mostBiasOhms = 527.0e3;

constexpr double rectifierFarads = 10.0e-9;
constexpr double rectifierOhms = 1.0e6;
constexpr double transistorSaturation = 6.7e-15; // 2N3904
constexpr double transistorGain = 200.0;
constexpr double diodeSaturation = 2.5e-9; // 1N914
constexpr double diodeSlope = 1.75;
constexpr double mostCollectorAmperes = 0.03;

constexpr double knobSeconds = 0.02;

double onePole(double hertz, double sampleRate) noexcept {
    return 1 - std::exp(-2 * std::numbers::pi * hertz / sampleRate);
}

double limited(double volts) noexcept SILVERLAND_NONBLOCKING {
    const double room = volts < 0 ? lowestVolts : highestVolts;
    return room * std::tanh(volts / room);
}

} // namespace

/// Returns the current that the transistor takes from the envelope.
double Compressor::Rectifier::process(double volts, double farads) noexcept SILVERLAND_NONBLOCKING {
    // Under a third of a volt nothing conducts but the resistor.
    double candidate = volts - charge;
    if (std::abs(candidate) > 0.3) {
        candidate = std::clamp(base, -0.8, 0.8);
        for (int i = 0; i < 12; ++i) {
            const double forward =
                transistorSaturation / transistorGain * std::exp(candidate / thermalVolts);
            const double backward =
                diodeSaturation * std::exp(-candidate / (diodeSlope * thermalVolts));
            const double error = farads * (volts - candidate - charge) - candidate / rectifierOhms -
                                 forward + backward;
            const double slope = farads + 1 / rectifierOhms + forward / thermalVolts +
                                 backward / (diodeSlope * thermalVolts);
            const double step = std::clamp(error / slope, -0.1, 0.1);
            candidate += step;
            if (std::abs(step) < 5.0e-4)
                break;
        }
    } else {
        candidate -= candidate / (rectifierOhms * farads);
    }
    base = candidate;
    charge = volts - candidate;
    return candidate < 0.3
               ? 0.0
               : std::min(transistorSaturation * std::exp(std::min(candidate, 0.9) / thermalVolts),
                          mostCollectorAmperes);
}

void Compressor::prepare(double sampleRate) noexcept {
    m_sampleRate = sampleRate;
    const double beside = shelfOhms * trimmerOhms / (shelfOhms + trimmerOhms);
    m_inputCoefficient = onePole(inputHertz, sampleRate);
    m_shelfCoefficient = 1 - std::exp(-1 / (beside * shelfFarads * sampleRate));
    m_loadCoefficient = 1 - std::exp(-1 / (loadOhms * loadFarads * sampleRate));
    m_outputCoefficient = onePole(outputHertz, sampleRate);
    m_knobCoefficient = 1 - std::exp(-1 / (knobSeconds * sampleRate));
    reset();
}

void Compressor::reset() noexcept SILVERLAND_NONBLOCKING {
    m_biasOhms = m_biasOhmsTarget;
    m_volume = m_volumeTarget;
    m_inputLows = 0.0;
    m_shelf = 0.0;
    m_load = 0.0;
    m_outputLows = 0.0;
    m_envelope = supply;
    m_rectifiers = {};
}

void Compressor::setControls(const CompressorControls& controls) noexcept SILVERLAND_NONBLOCKING {
    // A reverse taper: each step of the knob adds the same number of decibels.
    m_biasOhmsTarget = mostBiasOhms * std::pow(leastBiasOhms / mostBiasOhms,
                                               static_cast<double>(controls.sensitivity) / 10);
    const double knob = static_cast<double>(controls.output) / 10;
    m_volumeTarget = outputShare * knob * std::sqrt(knob); // as loud as the guitar near 5
}

double Compressor::process(double volts) noexcept SILVERLAND_NONBLOCKING {
    m_biasOhms += m_knobCoefficient * (m_biasOhmsTarget - m_biasOhms);
    m_volume += m_knobCoefficient * (m_volumeTarget - m_volume);

    m_inputLows += m_inputCoefficient * (volts - m_inputLows);
    const double guitar = volts - m_inputLows;
    m_shelf += m_shelfCoefficient * (guitar * shelfOhms / (shelfOhms + trimmerOhms) - m_shelf);

    const double biasAmperes = std::max(m_envelope - envelopeDrop, 0.0) / m_biasOhms;
    const double amperes = biasAmperes * std::tanh((guitar - m_shelf) / (2 * thermalVolts));
    m_load += m_loadCoefficient * (amperes * loadOhms - m_load);
    const double heard = limited(m_load);

    const double farads = rectifierFarads * m_sampleRate;
    const double drawn =
        m_rectifiers[0].process(heard, farads) + m_rectifiers[1].process(-heard, farads);
    m_envelope += ((supply - m_envelope) / envelopeOhms - drawn) / (envelopeFarads * m_sampleRate);
    m_envelope = std::max(m_envelope, 0.0);

    m_outputLows += m_outputCoefficient * (heard - m_outputLows);
    return m_volume * (heard - m_outputLows);
}

} // namespace silverland
