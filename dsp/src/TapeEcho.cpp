#include "silverland/dsp/TapeEcho.h"

#include <cmath>
#include <cstddef>
#include <numbers>

namespace silverland {

namespace {

constexpr double glideSeconds = 0.08;
constexpr int samplesPerControl = 8;
constexpr double wowHertz = 0.7;
constexpr double flutterHertz = 6.3;
constexpr double wowSeconds = 0.0022;
constexpr double flutterSeconds = 0.00012;
/// The second head plays the dotted note that falls between two repeats of the first.
constexpr double secondHead = 0.75;
/// At the end of its course the feedback goes a little over 1: the echo then sustains by itself,
/// and the saturation of the tape keeps it bounded.
constexpr float strongestFeedback = 1.08f;
/// Below this power the repeats are inaudible, and the tape can be wiped.
constexpr float silent = 1.0e-4f;

/// From 0 to 10 to a frequency, evenly in octaves.
double frequency(float knob, double lowest, double highest) noexcept SILVERLAND_NONBLOCKING {
    return lowest * std::pow(highest / lowest, static_cast<double>(knob) / 10);
}

} // namespace

void TapeEcho::prepare(double sampleRate) {
    m_sampleRate = sampleRate;
    const auto longestDelay =
        static_cast<std::size_t>((static_cast<double>(longest) / 1000 + 0.05) * sampleRate);
    for (DelayLine& tape : m_tape)
        tape.prepare(longestDelay);
    m_delayCoefficient = 1 - std::exp(-1 / (glideSeconds * sampleRate));
    for (SmoothedGain* gain : {&m_power, &m_dry, &m_wet, &m_feedback, &m_width, &m_drive,
                               &m_modulation, &m_bass, &m_treble, &m_door})
        gain->prepare(sampleRate);
    setControls(m_controls);
    reset();
}

void TapeEcho::reset() noexcept SILVERLAND_NONBLOCKING {
    for (DelayLine& tape : m_tape)
        tape.reset();
    for (Wear& wear : m_wear) {
        wear.lows.reset();
        wear.highs.reset();
        wear.moreHighs.reset();
    }
    for (SmoothedGain* gain : {&m_power, &m_dry, &m_wet, &m_feedback, &m_width, &m_drive,
                               &m_modulation, &m_bass, &m_treble})
        gain->reset();
    m_wowPhase = 0.0;
    m_flutterPhase = 0.0;
    m_samplesToNextControl = 0;
    m_isEmpty = true;
}

void TapeEcho::setControls(const EchoControls& controls) noexcept SILVERLAND_NONBLOCKING {
    m_controls = controls;
    m_power.setTarget(controls.on ? 1.0f : 0.0f);
    // Up to half way only the echo changes: the guitar keeps its level.
    const float mix = controls.mix / 5;
    m_dry.setTarget(controls.on ? std::min(1.0f, 2 - mix) : 1.0f);
    m_wet.setTarget(std::min(1.0f, mix));
    m_feedback.setTarget(controls.feedback / 10 * strongestFeedback);
    m_width.setTarget(controls.width / 10);
    m_drive.setTarget(1.0f + controls.drive * controls.drive * 0.06f);
    m_modulation.setTarget(controls.modulation * controls.modulation / 100);
    m_bass.setTarget(controls.bass);
    m_treble.setTarget(controls.treble);
}

void TapeEcho::setTone(float bass, float treble) noexcept SILVERLAND_NONBLOCKING {
    m_heardBass = bass;
    m_heardTreble = treble;
    const double lowest = frequency(10 - bass, 30.0, 500.0);
    const double highest = frequency(treble, 1200.0, 12000.0);
    for (Wear& wear : m_wear) {
        wear.lows.setFrequency(lowest, m_sampleRate);
        wear.highs.setFrequency(highest, m_sampleRate);
        wear.moreHighs.setFrequency(1.5 * highest, m_sampleRate);
    }
}

float TapeEcho::wearOut(Wear& wear, float sample) const noexcept SILVERLAND_NONBLOCKING {
    return wear.moreHighs.low(wear.highs.low(wear.lows.high(sample)));
}

void TapeEcho::process(std::span<float> left,
                       std::span<float> right) noexcept SILVERLAND_NONBLOCKING {
    const double target = static_cast<double>(m_controls.milliseconds) / 1000 * m_sampleRate;
    const double wowStep = 2 * std::numbers::pi * wowHertz / m_sampleRate;
    const double flutterStep = 2 * std::numbers::pi * flutterHertz / m_sampleRate;

    for (std::size_t i = 0; i < left.size(); ++i) {
        const float power = m_power.next();
        const float dry = m_dry.next();
        const float wet = m_wet.next() * power;
        const float feedback = m_feedback.next();
        const float width = m_width.next();
        const float drive = m_drive.next();
        const auto modulation = static_cast<double>(m_modulation.next());
        const float bass = m_bass.next();
        const float treble = m_treble.next();

        if (!m_controls.on && power < silent) {
            // Wiped once, then left alone: a switched off echo costs nothing.
            if (!m_isEmpty)
                reset();
            continue;
        }
        if (m_isEmpty) {
            // Nothing is on the tape yet: no need to slide from the former time, or mode.
            m_isEmpty = false;
            m_delay = m_followedDelay = target;
            setTone(bass, treble);
            m_mode = m_controls.mode;
            m_door.setTarget(1.0f);
            m_door.reset();
        }
        m_door.setTarget(m_mode == m_controls.mode ? 1.0f : 0.0f);
        const float door = m_door.next();
        if (door < silent)
            m_mode = m_controls.mode;

        if (--m_samplesToNextControl <= 0) {
            m_samplesToNextControl = samplesPerControl;
            if (bass != m_heardBass || treble != m_heardTreble)
                setTone(bass, treble);
        }

        // Twice in a row: the motor takes some time to change its speed too.
        m_followedDelay += m_delayCoefficient * (target - m_followedDelay);
        m_delay += m_delayCoefficient * (m_followedDelay - m_delay);
        m_wowPhase += wowStep;
        m_flutterPhase += flutterStep;
        if (m_wowPhase > 2 * std::numbers::pi)
            m_wowPhase -= 2 * std::numbers::pi;
        if (m_flutterPhase > 2 * std::numbers::pi)
            m_flutterPhase -= 2 * std::numbers::pi;
        const double wow = modulation * wowSeconds * m_sampleRate * (1 + std::sin(m_wowPhase));
        const double otherWow = modulation * wowSeconds * m_sampleRate *
                                (1 + std::sin(m_wowPhase + 2 * static_cast<double>(width)));
        const double flutter =
            modulation * flutterSeconds * m_sampleRate * (1 + std::sin(m_flutterPhase));

        const float first = m_tape[0].at(m_delay + wow + flutter);
        const float second = m_tape[1].at(m_delay + otherWow + flutter);

        const auto record = [&](std::size_t track, float sample) {
            const float worn = wearOut(m_wear[track], door * sample);
            m_tape[track].write(std::tanh(drive * worn) / drive);
        };

        float echoLeft = 0.0f;
        float echoRight = 0.0f;
        const float middle = (left[i] + right[i]) / 2 * power;
        switch (m_mode) {
        case EchoMode::pingPong: {
            // The guitar enters on one side only, and each repeat crosses over.
            record(0, middle + feedback * second);
            record(1, feedback * first);
            const float near = 0.5f + width / 2;
            const float far = 0.5f - width / 2;
            echoLeft = near * first + far * second;
            echoRight = far * first + near * second;
            break;
        }
        case EchoMode::twoHeads: {
            record(0, middle + feedback * first);
            record(1, middle + feedback * second);
            const float early = 0.8f * m_tape[1].at(secondHead * m_delay + otherWow + flutter);
            const float near = 0.5f + width / 2;
            const float far = 0.5f - width / 2;
            echoLeft = near * first + far * early;
            echoRight = far * first + near * early;
            break;
        }
        case EchoMode::single:
            // The wider, the later the second side: up to 18 ms, a doubling more than an echo. Read
            // before anything is recorded, as the first side: closed, they are the same.
            echoLeft = first;
            echoRight = m_tape[1].at(m_delay + otherWow + flutter +
                                     0.018 * static_cast<double>(width) * m_sampleRate);
            record(0, left[i] * power + feedback * first);
            record(1, right[i] * power + feedback * second);
            break;
        }

        left[i] = dry * left[i] + wet * door * echoLeft;
        right[i] = dry * right[i] + wet * door * echoRight;
    }
}

} // namespace silverland
