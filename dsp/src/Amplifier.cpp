#include "silverland/dsp/Amplifier.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace silverland {

namespace {

// The preamplifier of the AB763. Three 12AX7 with the same plate resistor and supply.
constexpr double plateSupply = 280.0;
constexpr double plateOhms = 100.0e3;
constexpr double cathodeFarads = 25.0e-6;

/// Knobs and switches move every 4 samples of the host, with this time constant. Any rarer, and the
/// steps of a volume knob can be heard as a faint zip.
constexpr int samplesPerControl = 4;
constexpr double controlSeconds = 0.02;
constexpr double settledDistance = 1.0e-5;

// The reverb of the AB763: a 500 pF capacitor keeps the lows out of the springs, a 12AT7 drives
// them and saturates near 9 V, another triode brings their signal back through 3 nF and 470 kohm.
// The lows are cut twice, or the tail would rumble under the low strings.
constexpr double sendHertz = 318.0;
constexpr double returnHertz = 385.0;
constexpr double driverVolts = 9.0;
constexpr double sendFadeSeconds = 0.05;
constexpr double returnOhms = 470.0e3;
/// The recovery stage and the losses of the tank, together. Chosen so that the reverb is as loud as
/// the guitar near 8.
constexpr double recoveryGain = 0.5;

/// A potentiometer whose resistance at mid course is `middle` of the total.
double audioTaper(double position, double middle) noexcept SILVERLAND_NONBLOCKING {
    const double root = 1 / middle - 1;
    return (std::pow(root * root, position) - 1) / (root * root - 1);
}

/// A resistor changed by a switch. It slides on a logarithmic scale, so that nothing clicks.
double switched(double off, double on, double position) noexcept SILVERLAND_NONBLOCKING {
    return off * std::pow(on / off, position);
}

/// No track of a potentiometer ever measures zero.
double track(double share, double ohms) noexcept SILVERLAND_NONBLOCKING {
    return std::max(share, 0.0) * ohms + 10.0;
}

} // namespace

// The third tube shares its 820 ohm and 25 uF with the one that brings the reverb back, and that
// rests at the same current: alone, it sees twice the resistance and half the capacitance.
Amplifier::Amplifier()
    : m_curve(tube12AX7, plateSupply, plateOhms), m_first(m_curve, 1500.0, cathodeFarads),
      m_second(m_curve, 1500.0, cathodeFarads), m_third(m_curve, 1640.0, cathodeFarads / 2) {
    setControls({});
    prepare(m_sampleRate);
}

void Amplifier::prepare(double sampleRate) {
    m_sampleRate = sampleRate * Oversampler::factor;
    m_controlCoefficient = 1 - std::exp(-samplesPerControl / (controlSeconds * sampleRate));

    m_first.prepare(m_sampleRate);
    m_second.prepare(m_sampleRate);
    m_third.prepare(m_sampleRate);
    m_power.prepare(m_sampleRate);
    m_tank.prepare(sampleRate);
    m_sendCoefficient = 1 - std::exp(-2 * std::numbers::pi * sendHertz / sampleRate);
    m_fadeCoefficient = 1 - std::exp(-1 / (sendFadeSeconds * sampleRate));
    m_returnCoefficient = 1 - std::exp(-2 * std::numbers::pi * returnHertz / sampleRate);
    reset();
}

void Amplifier::reset() noexcept SILVERLAND_NONBLOCKING {
    m_oversampler.reset();
    m_input.reset();
    m_first.reset();
    m_toneStack.reset();
    m_second.reset();
    m_mixer.reset();
    m_third.reset();
    m_masterNetwork.reset();
    m_power.reset();
    m_nodes = {};
    m_tank.reset();
    m_sendLows = 0.0;
    m_returnLows = 0.0;
    m_sendSum = 0.0;
    m_returnVolts = 0.0;
    m_returnStep = 0.0;

    m_positions = m_targets;
    m_samplesToNextControl = 0;
    configure();
    m_sendFade = 1.0; // nothing is playing yet, and the first note deserves its reverb
}

void Amplifier::setControls(const AmplifierControls& controls) noexcept SILVERLAND_NONBLOCKING {
    const auto knob = [](float value) {
        return std::clamp(static_cast<double>(value) / 10, 0.0, 1.0);
    };
    const auto toggle = [](bool isOn) { return isOn ? 1.0 : 0.0; };
    m_targets =
        std::bit_cast<decltype(m_targets)>(Positions{.treble = knob(controls.treble),
                                                     .middle = knob(controls.middle),
                                                     .bass = knob(controls.bass),
                                                     .bright = toggle(controls.bright),
                                                     .mid = toggle(controls.mid),
                                                     .deep = toggle(controls.deep),
                                                     .reverbSend = knob(controls.reverbSend),
                                                     .reverbReturn = knob(controls.reverbReturn),
                                                     .contour = knob(controls.contour),
                                                     .dirty = toggle(controls.dirty),
                                                     .gain = knob(controls.gain),
                                                     .master = knob(controls.master),
                                                     .play = toggle(controls.play)});
}

void Amplifier::moveControls() noexcept SILVERLAND_NONBLOCKING {
    if (m_positions == m_targets)
        return;
    for (std::size_t i = 0; i < controlCount; ++i) {
        const double distance = m_targets[i] - m_positions[i];
        m_positions[i] = std::abs(distance) < settledDistance
                             ? m_targets[i]
                             : m_positions[i] + m_controlCoefficient * distance;
    }
    configure();
}

void Amplifier::configure() noexcept SILVERLAND_NONBLOCKING {
    const auto position = std::bit_cast<Positions>(m_positions);

    {
        // Two 68 kohm resistors in parallel, and the capacitance seen on the first grid.
        using Input = decltype(m_input);
        m_input.begin(m_sampleRate);
        m_input.source(0, 34.0e3);
        m_input.resistor(0, Input::ground, 1.0e6);
        m_input.capacitor(0, Input::ground, 150.0e-12);
        m_input.finish(0);
    }
    {
        // Tone stack, gain and second grid: one network, because each loads the others.
        using Stack = decltype(m_toneStack);
        enum : Stack::Node {
            plate,
            trebleTop,
            slope,
            bassTop,
            midTop,
            trebleWiper,
            grid,
            brightEnd
        };
        const double treble = audioTaper(position.treble, 0.2);
        const double bass = audioTaper(position.bass, 0.15);
        const double gain = audioTaper(position.gain, 0.25);

        m_toneStack.begin(m_sampleRate);
        m_toneStack.source(plate, m_first.outputOhms());
        m_toneStack.capacitor(plate, trebleTop, 250.0e-12);
        m_toneStack.resistor(plate, slope, 100.0e3);
        m_toneStack.capacitor(slope, bassTop, 0.1e-6);
        m_toneStack.capacitor(slope, midTop, 0.047e-6);
        m_toneStack.resistor(trebleTop, trebleWiper, track(1 - treble, 250.0e3));
        m_toneStack.resistor(trebleWiper, bassTop, track(treble, 250.0e3));
        m_toneStack.resistor(bassTop, midTop, track(bass, 250.0e3));
        m_toneStack.resistor(midTop, Stack::ground,
                             track(position.middle, 10.0e3) + switched(1.0, 12.0e3, position.mid));
        m_toneStack.resistor(trebleWiper, grid, track(1 - gain, 1.0e6));
        m_toneStack.resistor(grid, Stack::ground, track(gain, 1.0e6));
        m_toneStack.capacitor(trebleWiper, brightEnd, 120.0e-12);
        m_toneStack.resistor(brightEnd, grid, switched(100.0e6, 1.0, position.bright));
        m_toneStack.capacitor(grid, Stack::ground, 100.0e-12);
        m_toneStack.finish(grid);
    }
    {
        // Where the dry signal meets the return of the reverb. The switch lowers the resistor that
        // throws away most of the gain of the second tube.
        using Mixer = decltype(m_mixer);
        enum : Mixer::Node { plate, coupled, grid };
        m_mixer.begin(m_sampleRate);
        m_mixer.source(plate, m_second.outputOhms());
        m_mixer.capacitor(plate, coupled, 0.02e-6);
        m_mixer.resistor(coupled, grid, switched(3.3e6, 680.0e3, position.dirty));
        m_mixer.capacitor(coupled, grid, 10.0e-12);
        m_mixer.resistor(grid, Mixer::ground, 220.0e3);
        m_mixer.resistor(grid, Mixer::ground, 470.0e3);
        m_mixer.capacitor(grid, Mixer::ground, 100.0e-12);
        m_mixer.finish(grid);
    }
    {
        // The two channel resistors of the AB763, the contour, the master, and the input of the
        // inverter, whose small capacitor keeps the lows firm: 500 pF, as in the heads of the
        // series.
        using Master = decltype(m_masterNetwork);
        enum : Master::Node { plate, mixed, cutEnd, darkEnd, top, wiper, deepEnd, grid };
        const double master = audioTaper(position.master, 0.2);
        const double darker = std::max(1 - 2 * position.contour, 0.0);
        const double brighter = std::max(2 * position.contour - 1, 0.0);

        m_masterNetwork.begin(m_sampleRate);
        m_masterNetwork.source(plate, m_third.outputOhms());
        m_masterNetwork.resistor(plate, mixed, 220.0e3);
        m_masterNetwork.resistor(mixed, Master::ground, 220.0e3);
        // Contour: to the left the highs leak to the ground, to the right the lows are held back.
        m_masterNetwork.resistor(mixed, cutEnd,
                                 std::min(15.0e3 / std::max(darker * darker, 1.0e-6), 10.0e6));
        m_masterNetwork.capacitor(cutEnd, Master::ground, 1.0e-9);
        m_masterNetwork.resistor(mixed, top, 1.0e3 + 3.0e6 * brighter * brighter);
        m_masterNetwork.capacitor(mixed, top, 470.0e-12);
        m_masterNetwork.resistor(top, wiper, track(1 - master, 1.0e6));
        m_masterNetwork.resistor(wiper, Master::ground, track(master, 1.0e6));
        m_masterNetwork.capacitor(wiper, grid, 500.0e-12);
        // Deep lets the lows through and takes some highs away. As in a real amplifier, 10 megohms
        // across an open switch empty its capacitor. Any more, and the charge left by a loud note
        // comes out as a thump when the switch closes.
        m_masterNetwork.capacitor(wiper, deepEnd, 10.0e-9);
        m_masterNetwork.resistor(deepEnd, grid, switched(10.0e6, 1.0, position.deep));
        m_masterNetwork.resistor(mixed, darkEnd, switched(10.0e6, 1.0, position.deep));
        m_masterNetwork.capacitor(darkEnd, Master::ground, 330.0e-12);
        // The grid resistor returns to the tail, which follows the signal: it looks larger.
        m_masterNetwork.resistor(grid, Master::ground, 1.8e6);
        m_masterNetwork.capacitor(grid, Master::ground, 40.0e-12);
        m_masterNetwork.finish(grid);
    }
    m_power.setFeedbackResistor(switched(820.0, 4700.0, position.dirty));
    m_playGain = position.play;

    // The send is about the density of the reverb: half of the level that it adds is taken back.
    const double send = std::pow(4.0, 2 * position.reverbSend - 1);
    m_sendGain = 0.6 * send;
    m_returnGain = recoveryGain * audioTaper(position.reverbReturn, 0.2) / std::sqrt(send);
    // At zero the springs are not computed. They are emptied first, or turning the knob back up
    // would play what they held.
    const bool isOn = position.reverbReturn > 0.0;
    if (m_reverbIsOn && !isOn) {
        m_tank.reset();
        m_sendLows = 0.0;
        m_returnLows = 0.0;
    }
    // Opened in the middle of a note, the springs must not be struck by it.
    if (isOn && !m_reverbIsOn)
        m_sendFade = 0.0;
    m_reverbIsOn = isOn;
}

double Amplifier::processVolts(double guitar) noexcept SILVERLAND_NONBLOCKING {
    const double plate1 = m_first.process(m_input, guitar);
    const double plate2 = m_second.process(m_toneStack, plate1);
    m_sendSum += plate2;
    m_returnVolts += m_returnStep;
    const double plate3 = m_third.process(m_mixer, plate2, m_returnVolts / returnOhms);
    const double speaker = m_power.process(m_masterNetwork, plate3);
    m_nodes = {m_first.grid(), plate1, m_second.grid(), plate2,
               m_third.grid(), plate3, m_power.input(), speaker};
    return speaker;
}

/// What the springs give back for one sample of the host, in volts before the 470 kohm.
double Amplifier::reverbReturn(double plate) noexcept SILVERLAND_NONBLOCKING {
    if (!m_reverbIsOn)
        return 0.0;
    m_sendLows += m_sendCoefficient * (plate - m_sendLows);
    m_sendFade += m_fadeCoefficient * (1 - m_sendFade);
    const double driven =
        driverVolts * std::tanh(m_sendGain * m_sendFade * (plate - m_sendLows) / driverVolts);
    const auto springs = static_cast<double>(m_tank.process(static_cast<float>(driven)));
    m_returnLows += m_returnCoefficient * (springs - m_returnLows);
    return m_returnGain * (springs - m_returnLows);
}

void Amplifier::process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING {
    // Three triodes turn the signal upside down: turn it back, as if the loudspeaker was wired so.
    constexpr double outputScale = -1 / outputVolts;

    for (float& sample : samples) {
        if (m_samplesToNextControl == 0) {
            m_samplesToNextControl = samplesPerControl;
            moveControls();
        }
        --m_samplesToNextControl;

        const double output =
            m_oversampler.process(static_cast<double>(sample) * inputVolts,
                                  [this](double volts) { return processVolts(volts); });
        sample = static_cast<float>(output * outputScale * m_playGain);

        // The springs answer one sample late, in a straight line from one sample to the next.
        const double target = reverbReturn(m_sendSum / Oversampler::factor);
        m_returnStep = (target - m_returnVolts) / Oversampler::factor;
        m_sendSum = 0.0;
    }
}

} // namespace silverland
