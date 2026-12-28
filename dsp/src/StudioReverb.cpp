#include "silverland/dsp/StudioReverb.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace silverland {

namespace {

struct Reflection {
    double seconds;
    float left;
    float right;
};

struct Room {
    double size; // of the delay lines
    double diffuserSize;
    float diffusion;
    float reflections;       // level of the first reflections
    double reflectionSpread; // how far apart they are
    double brightness;       // decay time of the highs, relative to the lows
    double movementSeconds;  // of the delay lines
    float octave;            // sent back one octave higher
    float level;             // so that all rooms are about as loud
};

constexpr std::array<Room, 4> rooms{{
    // Close walls: clear reflections first, then a short and dark tail.
    {0.42, 0.55, 0.60f, 0.75f, 0.45, 0.35, 0.00005, 0.0f, 0.48f},
    // A sheet of steel: dense at once, bright, no reflection.
    {0.62, 1.00, 0.72f, 0.00f, 1.00, 0.75, 0.00018, 0.0f, 0.61f},
    // Far walls: a few late reflections, a slow and warm bloom.
    {1.35, 1.60, 0.66f, 0.35f, 1.60, 0.40, 0.00030, 0.0f, 0.90f},
    // A cloud with an octave floating above.
    {1.50, 1.90, 0.74f, 0.00f, 1.00, 0.55, 0.00060, 0.50f, 1.00f},
}};

/// Mutually prime enough for the echoes never to line up.
constexpr std::array<double, 8> lineSeconds{0.02973, 0.03307, 0.03719, 0.04111,
                                            0.04517, 0.04993, 0.05519, 0.06067};
constexpr std::array<double, 8> movementHertz{0.31, 0.37, 0.43, 0.53, 0.61, 0.71, 0.83, 0.97};
constexpr std::array<std::array<double, 4>, 2> diffuserSeconds{
    {{0.00477, 0.00359, 0.01273, 0.00931}, {0.00511, 0.00333, 0.01199, 0.01009}}};
constexpr std::array<Reflection, 8> reflections{{
    {0.0071, 0.80f, 0.35f},
    {0.0113, 0.30f, 0.72f},
    {0.0187, 0.62f, 0.28f},
    {0.0229, -0.25f, 0.58f},
    {0.0311, 0.48f, -0.30f},
    {0.0397, 0.22f, 0.44f},
    {0.0503, -0.36f, 0.20f},
    {0.0617, 0.18f, -0.30f},
}};

constexpr double largestSize = 1.5;
constexpr double largestDiffuser = 1.9;
constexpr double octaveWindowSeconds = 0.09;
constexpr int samplesPerControl = 32;
constexpr float silent = 1.0e-4f;

const Room& roomOf(ReverbMode mode) noexcept SILVERLAND_NONBLOCKING {
    return rooms[static_cast<std::size_t>(mode)];
}

} // namespace

float StudioReverb::Diffuser::process(float input, float gain) noexcept SILVERLAND_NONBLOCKING {
    const float delayed = delay.at(length - 1);
    const float inside = input - gain * delayed;
    delay.write(inside);
    return delayed + gain * inside;
}

float StudioReverb::Cut::process(float input) noexcept SILVERLAND_NONBLOCKING {
    const float output = b0 * input + state1;
    state1 = b1 * input - a1 * output + state2;
    state2 = b2 * input - a2 * output;
    return output;
}

void StudioReverb::prepare(double sampleRate) {
    m_sampleRate = sampleRate;
    const auto samples = [&](double seconds) {
        return static_cast<std::size_t>(seconds * sampleRate) + 8;
    };
    for (DelayLine& delay : m_preDelay)
        delay.prepare(samples(static_cast<double>(longestPreDelay) / 1000 +
                              reflections.back().seconds * largestDiffuser));
    for (std::size_t side = 0; side < 2; ++side)
        for (std::size_t i = 0; i < diffuserCount; ++i)
            m_diffusers[side][i].delay.prepare(samples(diffuserSeconds[side][i] * largestDiffuser));
    for (std::size_t i = 0; i < lineCount; ++i)
        m_lines[i].delay.prepare(samples(lineSeconds[i] * largestSize + 0.002));
    m_octave.prepare(samples(octaveWindowSeconds));
    m_octaveTone.setFrequency(4500.0, sampleRate);
    m_octaveLows.setFrequency(250.0, sampleRate);

    m_preDelayCoefficient = 1 - std::exp(-1 / (0.05 * sampleRate));
    m_dry.prepare(sampleRate);
    m_wet.prepare(sampleRate);
    m_door.prepare(sampleRate);
    setControls(m_controls);
    reset();
}

void StudioReverb::reset() noexcept SILVERLAND_NONBLOCKING {
    enter(m_controls.mode);
    m_dry.reset();
    m_wet.reset();
    m_door.setTarget(m_controls.on ? 1.0f : 0.0f);
    m_door.reset();
    m_preDelaySamples = static_cast<double>(m_controls.preDelayMilliseconds) / 1000 * m_sampleRate;
    m_samplesToNextControl = 0;
}

void StudioReverb::empty() noexcept SILVERLAND_NONBLOCKING {
    for (DelayLine& delay : m_preDelay)
        delay.reset();
    for (auto& side : m_diffusers)
        for (Diffuser& diffuser : side)
            diffuser.delay.reset();
    for (Line& line : m_lines) {
        line.delay.reset();
        line.state = 0.0f;
    }
    for (auto& side : m_cuts)
        for (Cut& cut : side) {
            cut.state1 = 0.0f;
            cut.state2 = 0.0f;
        }
    m_octave.reset();
    m_octaveTone.reset();
    m_octaveLows.reset();
    m_octaveSample = 0.0f;
    m_isEmpty = true;
}

/// Changes rooms: other lengths, and nothing left of the former one.
void StudioReverb::enter(ReverbMode mode) noexcept SILVERLAND_NONBLOCKING {
    m_mode = mode;
    empty();
    const Room& room = roomOf(mode);
    for (std::size_t side = 0; side < 2; ++side)
        for (std::size_t i = 0; i < diffuserCount; ++i)
            m_diffusers[side][i].length = static_cast<std::size_t>(
                diffuserSeconds[side][i] * room.diffuserSize * m_sampleRate);
    for (std::size_t i = 0; i < lineCount; ++i) {
        m_lines[i].length = lineSeconds[i] * room.size * m_sampleRate;
        m_phases[i] = static_cast<double>(i);
    }
    m_octavePhase = 0.0;
    setDecay(static_cast<double>(m_controls.decaySeconds));
    setCuts();
}

/// Each line loses 60 dB in the decay time, its highs sooner.
void StudioReverb::setDecay(double seconds) noexcept SILVERLAND_NONBLOCKING {
    m_decay = seconds;
    const Room& room = roomOf(m_mode);
    const double ratio = room.brightness;
    double kept = 0.0;
    for (Line& line : m_lines) {
        const double decades = -3 * line.length / (seconds * m_sampleRate);
        line.gain = static_cast<float>(std::pow(10.0, decades));
        line.damping = static_cast<float>(
            std::clamp(std::numbers::ln10 / 4 * decades * (1 - 1 / (ratio * ratio)), 0.0, 0.9));
        kept += static_cast<double>(line.gain) / lineCount;
    }
    // The longer the tail, the more it holds: without this the octave would build up for ever.
    m_octaveGain =
        static_cast<float>(static_cast<double>(room.octave) * std::sqrt(1 - kept * kept));
    // And the louder it gets. A long decay must sound longer more than stronger.
    m_level = static_cast<float>(static_cast<double>(room.level) * std::pow(2.5 / seconds, 0.35));
}

void StudioReverb::setCuts() noexcept SILVERLAND_NONBLOCKING {
    const auto design = [&](Cut& cut, double hertz, bool isLowCut) {
        const double angle =
            2 * std::numbers::pi * std::min(hertz, 0.45 * m_sampleRate) / m_sampleRate;
        const double cosine = std::cos(angle);
        const double alpha = std::sin(angle) / std::numbers::sqrt2;
        const double scale = 1 / (1 + alpha);
        const double b1 = isLowCut ? -(1 + cosine) : 1 - cosine;
        cut.b0 = static_cast<float>(std::abs(b1) / 2 * scale);
        cut.b1 = static_cast<float>(b1 * scale);
        cut.b2 = cut.b0;
        cut.a1 = static_cast<float>(-2 * cosine * scale);
        cut.a2 = static_cast<float>((1 - alpha) * scale);
    };
    for (auto& side : m_cuts) {
        design(side[0], static_cast<double>(m_controls.lowCutHertz), true);
        design(side[1], static_cast<double>(m_controls.highCutHertz), false);
    }
}

void StudioReverb::setControls(const ReverbControls& controls) noexcept SILVERLAND_NONBLOCKING {
    const bool hasNewCuts = controls.lowCutHertz != m_controls.lowCutHertz ||
                            controls.highCutHertz != m_controls.highCutHertz;
    m_controls = controls;
    if (hasNewCuts)
        setCuts();
    // Up to half way only the reverb changes: the guitar keeps its level.
    const float mix = controls.mix / 5;
    m_dry.setTarget(controls.on ? std::min(1.0f, 2 - mix) : 1.0f);
    m_wet.setTarget(std::min(1.0f, mix));
}

/// Reads a short memory at double speed through two windows that take turns.
float StudioReverb::octaveUp(float input) noexcept SILVERLAND_NONBLOCKING {
    m_octave.write(input);
    const double window = octaveWindowSeconds * m_sampleRate;
    m_octavePhase += 1 / window;
    if (m_octavePhase >= 1.0)
        m_octavePhase -= 1.0;
    const double other = m_octavePhase < 0.5 ? m_octavePhase + 0.5 : m_octavePhase - 0.5;
    const auto head = [&](double phase) {
        const double weight = std::sin(std::numbers::pi * phase);
        return static_cast<float>(weight * weight) * m_octave.at(1 + (1 - phase) * (window - 4));
    };
    return head(m_octavePhase) + head(other);
}

void StudioReverb::process(std::span<float> left,
                           std::span<float> right) noexcept SILVERLAND_NONBLOCKING {
    const double preDelay =
        static_cast<double>(m_controls.preDelayMilliseconds) / 1000 * m_sampleRate;
    const float matrixGain = 1 / std::sqrt(static_cast<float>(lineCount));

    for (std::size_t i = 0; i < left.size(); ++i) {
        const float dry = m_dry.next();
        const float wet = m_wet.next();
        const bool mustClose = !m_controls.on || m_controls.mode != m_mode;
        m_door.setTarget(mustClose ? 0.0f : 1.0f);
        const float door = m_door.next();

        if (mustClose && door < silent) {
            if (m_controls.mode != m_mode)
                enter(m_controls.mode);
            else if (!m_isEmpty)
                empty(); // once: a switched off reverb costs nothing
            left[i] *= dry;
            right[i] *= dry;
            continue;
        }
        m_isEmpty = false;

        if (--m_samplesToNextControl <= 0) {
            m_samplesToNextControl = samplesPerControl;
            const auto target = static_cast<double>(m_controls.decaySeconds);
            if (std::abs(target - m_decay) > 0.001 * target)
                setDecay(m_decay + 0.05 * (target - m_decay));
        }

        const Room& room = roomOf(m_mode);
        m_preDelaySamples += m_preDelayCoefficient * (preDelay - m_preDelaySamples);
        m_preDelay[0].write(left[i] * door);
        m_preDelay[1].write(right[i] * door);

        float firstLeft = 0.0f;
        float firstRight = 0.0f;
        if (room.reflections > 0.0f) {
            for (const Reflection& reflection : reflections) {
                const float heard = m_preDelay[0].at(static_cast<std::size_t>(
                    m_preDelaySamples + reflection.seconds * room.reflectionSpread * m_sampleRate));
                firstLeft += reflection.left * heard;
                firstRight += reflection.right * heard;
            }
            firstLeft *= room.reflections;
            firstRight *= room.reflections;
        }

        std::array<float, 2> entering{m_preDelay[0].at(m_preDelaySamples + 1),
                                      m_preDelay[1].at(m_preDelaySamples + 1)};
        for (std::size_t side = 0; side < 2; ++side) {
            entering[side] += m_octaveGain * m_octaveSample;
            for (Diffuser& diffuser : m_diffusers[side])
                entering[side] = diffuser.process(entering[side], room.diffusion);
        }

        Lines lines;
        for (std::size_t k = 0; k < lineCount; ++k) {
            Line& line = m_lines[k];
            m_phases[k] += 2 * std::numbers::pi * movementHertz[k] / m_sampleRate;
            if (m_phases[k] > 2 * std::numbers::pi)
                m_phases[k] -= 2 * std::numbers::pi;
            const double movement =
                room.movementSeconds * m_sampleRate * (1 + std::sin(m_phases[k]));
            const float heard = line.delay.at(line.length + movement);
            line.state = heard * line.gain * (1 - line.damping) + line.damping * line.state;
            lines[k] = line.state;
        }

        // Signs chosen so that the two sides have nothing in common.
        const float tailLeft =
            lines[0] - lines[2] + lines[4] - lines[6] + 0.5f * (lines[1] + lines[5]);
        const float tailRight =
            lines[1] - lines[3] + lines[5] - lines[7] + 0.5f * (lines[2] + lines[6]);

        if (room.octave > 0.0f)
            m_octaveSample = m_octaveTone.low(
                m_octaveLows.high(std::tanh(octaveUp((tailLeft + tailRight) / 2))));

        // The fast Walsh-Hadamard transform: every line feeds all the others and no energy is lost.
        for (std::size_t span = 1; span < lineCount; span *= 2)
            for (std::size_t start = 0; start < lineCount; start += 2 * span)
                for (std::size_t k = start; k < start + span; ++k) {
                    const float a = lines[k];
                    const float b = lines[k + span];
                    lines[k] = a + b;
                    lines[k + span] = a - b;
                }
        for (std::size_t k = 0; k < lineCount; ++k)
            m_lines[k].delay.write(matrixGain * lines[k] + entering[k % 2]);

        const float gain = wet * door * m_level;
        left[i] = dry * left[i] +
                  gain * m_cuts[0][1].process(m_cuts[0][0].process(0.35f * tailLeft + firstLeft));
        right[i] =
            dry * right[i] +
            gain * m_cuts[1][1].process(m_cuts[1][0].process(0.35f * tailRight + firstRight));
    }
}

} // namespace silverland
