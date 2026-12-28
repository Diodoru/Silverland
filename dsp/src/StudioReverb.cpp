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

constexpr std::array<Room, 5> rooms{{
    // Close walls: clear reflections first, then a short and dark tail.
    {0.42, 0.55, 0.60f, 0.75f, 0.45, 0.35, 0.00025, 0.0f, 0.48f},
    // A sheet of steel: dense at once, bright, no reflection.
    {0.62, 1.00, 0.72f, 0.00f, 1.00, 0.75, 0.00018, 0.0f, 0.61f},
    // Far walls: a few late reflections, a slow and warm bloom.
    {1.35, 1.60, 0.66f, 0.35f, 1.60, 0.40, 0.00030, 0.0f, 0.90f},
    // A cloud with an octave floating above.
    {1.50, 1.90, 0.74f, 0.00f, 1.00, 0.55, 0.00060, 0.50f, 1.00f},
    // The springs of the amplifier. Only the level counts: the tank has its own lines.
    {1.00, 1.00, 0.00f, 0.00f, 1.00, 1.00, 0.00000, 0.0f, 0.74f},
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
constexpr double brightnessHertz = 4000.0;
/// In front of the springs of an AB763: a 500 pF capacitor that keeps the lows out, or the tail
/// would rumble, and a small tube that saturates when it is pushed.
constexpr double springHertz = 318.0;
constexpr float springDrive = 2.0f;
constexpr double octaveWindowSeconds = 0.12;
/// How far a head may move to fall in step with the other one: a period of the lowest note.
constexpr double octaveSearchSeconds = 0.015;
constexpr int samplesPerControl = 8;
constexpr double glideSeconds = 0.02;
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

double StudioReverb::Cut::process(double input) noexcept SILVERLAND_NONBLOCKING {
    const double output = b0 * input + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1;
    x1 = input;
    y2 = y1;
    y1 = output;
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
    m_octave.prepare(samples(octaveWindowSeconds + octaveSearchSeconds + 0.02));
    m_octaveTone.setFrequency(4500.0, sampleRate);
    m_octaveLows.setFrequency(250.0, sampleRate);
    m_springs.prepare(sampleRate);
    m_springLows.setFrequency(springHertz, sampleRate);

    m_preDelayCoefficient = 1 - std::exp(-1 / (0.05 * sampleRate));
    m_glideCoefficient = 1 - std::exp(-samplesPerControl / (glideSeconds * sampleRate));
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
            cut.x1 = cut.x2 = 0.0;
            cut.y1 = cut.y2 = 0.0;
        }
    m_octave.reset();
    m_octaveTone.reset();
    m_octaveLows.reset();
    m_octaveSample = 0.0f;
    m_springs.reset();
    m_springLows.reset();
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
    m_octaveHeads = {{{0.0, 0.0}, {0.5, 0.0}}};
}

/// Nothing sounds yet: every control goes straight to its place.
void StudioReverb::settle() noexcept SILVERLAND_NONBLOCKING {
    m_preDelaySamples = static_cast<double>(m_controls.preDelayMilliseconds) / 1000 * m_sampleRate;
    setDecay(static_cast<double>(m_controls.decaySeconds));
    setCuts(static_cast<double>(m_controls.lowCutHertz),
            static_cast<double>(m_controls.highCutHertz));
    m_isEmpty = false;
}

/// The controls that are too costly to compute at each sample move in small steps, evenly to the
/// ear: a jump of the knob or of a preset does not click.
void StudioReverb::glide() noexcept SILVERLAND_NONBLOCKING {
    const auto towards = [&](double from, float target) {
        const double ratio = static_cast<double>(target) / from;
        return std::abs(ratio - 1) < 0.001 ? from : from * std::pow(ratio, m_glideCoefficient);
    };
    if (const double decay = towards(m_decay, m_controls.decaySeconds); decay != m_decay)
        setDecay(decay);
    const double low = towards(m_lowCut, m_controls.lowCutHertz);
    const double high = towards(m_highCut, m_controls.highCutHertz);
    if (low != m_lowCut || high != m_highCut)
        setCuts(low, high);
}

/// Each line loses 60 dB in the decay time, its highs sooner.
void StudioReverb::setDecay(double seconds) noexcept SILVERLAND_NONBLOCKING {
    m_decay = seconds;
    m_springs.setDecay(seconds);
    const Room& room = roomOf(m_mode);
    const double cosine =
        std::cos(2 * std::numbers::pi * std::min(brightnessHertz / m_sampleRate, 0.45));
    double kept = 0.0;
    for (Line& line : m_lines) {
        const double decades = -3 * line.length / (seconds * m_sampleRate);
        line.gain = static_cast<float>(std::pow(10.0, decades));
        // The pole of a first-order low-pass that loses, at that frequency, what makes the highs
        // die in their own time.
        const double loss = std::pow(10.0, 2 * decades * (1 / room.brightness - 1));
        const double b = 1 - loss * cosine;
        const double c = 1 - loss;
        line.damping = static_cast<float>(
            c < 1.0e-9 ? 0.0 : (b - std::sqrt(std::max(b * b - c * c, 0.0))) / c);
        kept += static_cast<double>(line.gain) / lineCount;
    }
    // The longer the tail, the more it holds: without this the octave would build up for ever.
    m_octaveGain =
        static_cast<float>(static_cast<double>(room.octave) * std::sqrt(1 - kept * kept));
    // And the louder it gets. A long decay must sound longer more than stronger.
    m_level = static_cast<float>(static_cast<double>(room.level) * std::pow(2.5 / seconds, 0.35));
}

void StudioReverb::setCuts(double low, double high) noexcept SILVERLAND_NONBLOCKING {
    m_lowCut = low;
    m_highCut = high;
    const auto design = [&](Cut& cut, double hertz, bool isLowCut) {
        const double angle =
            2 * std::numbers::pi * std::min(hertz, 0.45 * m_sampleRate) / m_sampleRate;
        const double cosine = std::cos(angle);
        const double alpha = std::sin(angle) / std::numbers::sqrt2;
        const double scale = 1 / (1 + alpha);
        const double b1 = isLowCut ? -(1 + cosine) : 1 - cosine;
        cut.b0 = std::abs(b1) / 2 * scale;
        cut.b1 = b1 * scale;
        cut.b2 = cut.b0;
        cut.a1 = -2 * cosine * scale;
        cut.a2 = (1 - alpha) * scale;
    };
    for (auto& side : m_cuts) {
        design(side[0], low, true);
        design(side[1], high, false);
    }
}

void StudioReverb::setControls(const ReverbControls& controls) noexcept SILVERLAND_NONBLOCKING {
    m_controls = controls;
    // Up to half way only the reverb changes: the guitar keeps its level.
    const float mix = controls.mix / 5;
    m_dry.setTarget(controls.on ? std::min(1.0f, 2 - mix) : 1.0f);
    m_wet.setTarget(std::min(1.0f, mix));
}

/// Reads a short memory at double speed, with two heads that take turns. A head that starts again
/// first looks for the place where the sound looks like what the other head is playing: otherwise
/// the two would cancel each other on some notes, and the octave would be out of tune.
float StudioReverb::octaveUp(float input) noexcept SILVERLAND_NONBLOCKING {
    m_octave.write(input);
    const double window = octaveWindowSeconds * m_sampleRate;
    float sum = 0.0f;
    for (std::size_t i = 0; i < m_octaveHeads.size(); ++i) {
        OctaveHead& head = m_octaveHeads[i];
        head.phase += 1 / window;
        if (head.phase >= 1.0) {
            head.phase -= 1.0;
            const OctaveHead& other = m_octaveHeads[1 - i];
            head.offset = bestOffset(window, other.offset + (1 - other.phase) * window);
        }
        const double weight = std::sin(std::numbers::pi * head.phase);
        sum += static_cast<float>(weight * weight) *
               m_octave.at(2 + head.offset + (1 - head.phase) * window);
    }
    return sum;
}

/// A fixed amount of work whatever the sample rate, so that no block is late.
double StudioReverb::bestOffset(double from,
                                double reference) const noexcept SILVERLAND_NONBLOCKING {
    constexpr int offsets = 150;
    constexpr int points = 64;
    const double step = octaveSearchSeconds * m_sampleRate / offsets;
    const double spacing = 0.0003 * m_sampleRate;
    const auto sampleAt = [&](double delay) {
        return m_octave.at(static_cast<std::size_t>(2 + delay));
    };
    std::array<float, points> pattern;
    for (int k = 0; k < points; ++k)
        pattern[static_cast<std::size_t>(k)] = sampleAt(reference + k * spacing);

    double best = 0.0;
    float highest = -1.0f;
    for (int i = 0; i < offsets; ++i) {
        float product = 0.0f;
        float energy = 1.0e-9f;
        for (int k = 0; k < points; ++k) {
            const float sample = sampleAt(from + i * step + k * spacing);
            product += sample * pattern[static_cast<std::size_t>(k)];
            energy += sample * sample;
        }
        const float likeness = product / std::sqrt(energy);
        if (likeness > highest) {
            highest = likeness;
            best = i * step;
        }
    }
    return best;
}

/// One sample of the network of delay lines.
std::array<float, 2>
StudioReverb::ring(std::array<float, 2> entering) noexcept SILVERLAND_NONBLOCKING {
    const Room& room = roomOf(m_mode);
    const float matrixGain = 1 / std::sqrt(static_cast<float>(lineCount));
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
        const double movement = room.movementSeconds * m_sampleRate * (1 + std::sin(m_phases[k]));
        const float heard = line.delay.at(line.length + movement);
        line.state = heard * line.gain * (1 - line.damping) + line.damping * line.state;
        lines[k] = line.state;
    }

    // Signs chosen so that the two sides have nothing in common.
    const float tailLeft = lines[0] - lines[2] + lines[4] - lines[6] + 0.5f * (lines[1] + lines[5]);
    const float tailRight =
        lines[1] - lines[3] + lines[5] - lines[7] + 0.5f * (lines[2] + lines[6]);

    if (room.octave > 0.0f)
        m_octaveSample =
            m_octaveTone.low(m_octaveLows.high(std::tanh(octaveUp((tailLeft + tailRight) / 2))));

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
    return {0.35f * tailLeft, 0.35f * tailRight};
}

/// One sample of the springs.
std::array<float, 2>
StudioReverb::shake(std::array<float, 2> entering) noexcept SILVERLAND_NONBLOCKING {
    const float played = m_springLows.high((entering[0] + entering[1]) / 2);
    return m_springs.process(std::tanh(springDrive * played) / springDrive);
}

void StudioReverb::process(std::span<float> left,
                           std::span<float> right) noexcept SILVERLAND_NONBLOCKING {
    const double preDelay =
        static_cast<double>(m_controls.preDelayMilliseconds) / 1000 * m_sampleRate;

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
        if (m_isEmpty)
            settle();
        if (--m_samplesToNextControl <= 0) {
            m_samplesToNextControl = samplesPerControl;
            glide();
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

        const std::array<float, 2> entering{m_preDelay[0].at(m_preDelaySamples + 1),
                                            m_preDelay[1].at(m_preDelaySamples + 1)};
        const auto [tailLeft, tailRight] =
            m_mode == ReverbMode::spring ? shake(entering) : ring(entering);

        const auto cut = [&](std::size_t side, float sample) {
            auto& [low, high] = m_cuts[side];
            return static_cast<float>(high.process(low.process(static_cast<double>(sample))));
        };
        const float gain = wet * door * m_level;
        left[i] = dry * left[i] + gain * cut(0, tailLeft + firstLeft);
        right[i] = dry * right[i] + gain * cut(1, tailRight + firstRight);
    }
}

} // namespace silverland
