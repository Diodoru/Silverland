#include "silverland/dsp/Overdrive.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace silverland {

namespace {

constexpr double knobSeconds = 0.02;

// The input follower: 470 nF into 130 kohm, then 1 uF into 10 kohm.
constexpr double inputHertz = 16.0;

// The gain stage.
constexpr double groundOhms = 1.8e3;
constexpr double groundFarads = 220.0e-9;
constexpr double feedbackOhms = 10.0e3;
constexpr double driveOhms = 1.0e6;
constexpr double feedbackFarads = 82.0e-12;
/// An OPA2134 under 9 V, around 4.5 V.
constexpr double railVolts = 3.6;

// The low-pass filter and the tone knob.
constexpr double toneOhms = 1.0e3;
constexpr double toneFarads = 220.0e-9;
constexpr double referenceOhms = 10.0e3;
constexpr double knobOhms = 20.0e3;
constexpr double wiperOhms = 220.0;
constexpr double wiperFarads = 100.0e-9;

// The accent, and its red LED.
constexpr double leastAccentOhms = 1.0e3;
constexpr double accentOhms = 25.0e3;
constexpr double ledSaturation = 2.6e-17;
constexpr double ledVolts = 2 * 0.02585;

// The way out: 220 nF into 100 kohm, and for jazz 470 nF behind 160 ohms.
constexpr double levelHertz = 7.2;
constexpr double jazzHertz = 2100.0;

/// The output of an op-amp: straight, then flat, with a short bend.
double railed(double volts) noexcept SILVERLAND_NONBLOCKING {
    const double share = volts / railVolts;
    const double square = share * share;
    const double fourth = square * square;
    return volts / std::sqrt(std::sqrt(std::sqrt(1 + fourth * fourth)));
}

} // namespace

void Overdrive::prepare(double sampleRate) noexcept {
    m_sampleRate = sampleRate;
    const auto onePole = [&](double hertz) {
        return 1 - std::exp(-2 * std::numbers::pi * hertz / sampleRate);
    };
    m_knobCoefficient = 1 - std::exp(-1 / (knobSeconds * sampleRate));
    m_inputCoefficient = onePole(inputHertz);
    m_levelCoefficient = onePole(levelHertz);
    m_jazzCoefficient = onePole(jazzHertz);
    reset();
}

void Overdrive::reset() noexcept SILVERLAND_NONBLOCKING {
    m_now = m_target;
    m_inputLows = 0.0;
    m_groundCharge = m_groundAmperes = 0.0;
    m_feedbackCharge = m_feedbackAmperes = 0.0;
    m_toneCharge = m_toneAmperes = 0.0;
    m_wiperCharge = m_wiperAmperes = 0.0;
    m_ledVolts = 0.0;
    m_levelLows = 0.0;
    m_jazz = 0.0;
}

void Overdrive::setControls(const OverdriveControls& controls) noexcept SILVERLAND_NONBLOCKING {
    const auto share = [](float knob) { return static_cast<double>(knob) / 10; };
    const auto audio = [](double position) { return (std::pow(36.0, position) - 1) / 35; };
    m_target.driveOhms = feedbackOhms + driveOhms * audio(share(controls.drive));
    m_target.accentOhms = leastAccentOhms + accentOhms * share(controls.accent);
    m_target.tone = share(controls.tone);
    m_target.level = audio(share(controls.level));
    m_target.jazz = controls.rock ? 0.0 : 1.0;
}

/// A non-inverting stage, x6.6 to x560. When the output reaches the supply the op-amp lets go of
/// its other input, and the capacitors go on from there.
double Overdrive::gain(double volts) noexcept SILVERLAND_NONBLOCKING {
    // Trapezoidal rule: a capacitor is a resistor next to a source that remembers.
    const double groundStep = 1 / (2 * groundFarads * m_sampleRate);
    const double groundSeries = groundOhms + groundStep;
    const double groundMemory = m_groundCharge + groundStep * m_groundAmperes;
    const double feedbackStep = 2 * feedbackFarads * m_sampleRate;
    const double feedbackMemory = feedbackStep * m_feedbackCharge + m_feedbackAmperes;
    const double feedback = 1 / m_now.driveOhms + feedbackStep;

    const double wanted =
        volts + ((volts - groundMemory) / groundSeries + feedbackMemory) / feedback;
    const double output = railed(wanted);

    const double other = (output * feedback - feedbackMemory + groundMemory / groundSeries) /
                         (feedback + 1 / groundSeries);
    m_groundAmperes = (other - groundMemory) / groundSeries;
    m_groundCharge = groundMemory + groundStep * m_groundAmperes;
    const double across = output - other;
    m_feedbackAmperes = feedbackStep * across - feedbackMemory;
    m_feedbackCharge = across;
    return output;
}

/// The tone knob goes from one input of the op-amp to the other, and its wiper to the ground: on
/// one side it takes highs away, on the other it adds some. The accent is the resistor that sets
/// how much, with the LED across it.
double Overdrive::accent(double volts) noexcept SILVERLAND_NONBLOCKING {
    const double toPlus = 1 / (knobOhms * m_now.tone + 50.0);
    const double toMinus = 1 / (knobOhms * (1 - m_now.tone) + 50.0);

    const double toneStep = 2 * toneFarads * m_sampleRate;
    const double toneMemory = toneStep * m_toneCharge + m_toneAmperes;
    const double wiperStep = 1 / (2 * wiperFarads * m_sampleRate);
    const double wiperSeries = 1 / (wiperOhms + wiperStep);
    const double wiperMemory = m_wiperCharge + wiperStep * m_wiperAmperes;

    // Two nodes: the input, which the op-amp copies on the other side of the knob, and the wiper.
    // Input: (volts - input) / 1k = C input' + input / 10k + (input - wiper) toPlus
    // Wiper: (input - wiper) (toPlus + toMinus) = (wiper - memory) wiperSeries
    const double both = toPlus + toMinus;
    const double wiperShare = both / (both + wiperSeries);
    const double wiperOffset = wiperMemory * wiperSeries / (both + wiperSeries);
    const double input = (volts / toneOhms + toneMemory + toPlus * wiperOffset) /
                         (1 / toneOhms + 1 / referenceOhms + toneStep + toPlus * (1 - wiperShare));
    const double wiper = wiperShare * input + wiperOffset;

    m_toneAmperes = toneStep * input - toneMemory;
    m_toneCharge = input;
    m_wiperAmperes = (wiper - wiperMemory) * wiperSeries;
    m_wiperCharge = wiperMemory + wiperStep * m_wiperAmperes;

    // What goes through the knob on the other side must come from the output, through the accent.
    const double amperes = (input - wiper) * toMinus;
    // The LED only takes from what the knob would hold, and never reaches 2 V: the answer is under
    // both. From above, every step comes closer.
    const double highest = std::min(amperes * m_now.accentOhms, 2.0);
    double across = std::min(m_ledVolts, highest);
    for (int i = 0; i < 20; ++i) {
        const double light = ledSaturation * std::exp(across / ledVolts);
        const double error = amperes - across / m_now.accentOhms - light;
        const double step = error / (1 / m_now.accentOhms + light / ledVolts);
        across = std::min(across + step, highest);
        if (std::abs(step) < 1.0e-3)
            break;
    }
    m_ledVolts = across;
    return railed(input + across);
}

double Overdrive::process(double volts) noexcept SILVERLAND_NONBLOCKING {
    m_now.driveOhms += m_knobCoefficient * (m_target.driveOhms - m_now.driveOhms);
    m_now.accentOhms += m_knobCoefficient * (m_target.accentOhms - m_now.accentOhms);
    m_now.tone += m_knobCoefficient * (m_target.tone - m_now.tone);
    m_now.level += m_knobCoefficient * (m_target.level - m_now.level);
    m_now.jazz += m_knobCoefficient * (m_target.jazz - m_now.jazz);

    m_inputLows += m_inputCoefficient * (volts - m_inputLows);
    const double played = accent(gain(volts - m_inputLows));
    m_levelLows += m_levelCoefficient * (played - m_levelLows);
    const double level = m_now.level * (played - m_levelLows);
    m_jazz += m_jazzCoefficient * (level - m_jazz);
    return level + m_now.jazz * (m_jazz - level);
}

} // namespace silverland
