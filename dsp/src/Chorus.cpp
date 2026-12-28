#include "silverland/dsp/Chorus.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace silverland {

namespace {

// 47 kohm, and 10 kohm behind 6.8 nF beside it: x1 below 410 Hz, x5.7 above 2.3 kHz.
constexpr double emphasisLowHertz = 410.0;
constexpr double emphasisHighHertz = 2341.0;
// The same filter before the delay and after it: one pole, then two.
constexpr double firstPoleHertz = 6600.0;
constexpr double secondPoleHertz = 6900.0;
constexpr double secondPoleQ = 1.0;
constexpr double lowsBeforeHertz = 48.2;
constexpr double lowsAfterHertz = 14.6;

/// The bucket brigade gives up around here, in volts.
constexpr double bucketVolts = 2.2;

// The page of the schematic gives the fastest rate, 3.5 Hz, and the resistors around the knob give
// the slowest. The delay is an estimate, from the clock of the chip and recordings of the pedal.
constexpr double fastestHertz = 3.5;
constexpr double slowestShare = 10.0 / 110.0;
constexpr double middleSeconds = 0.0062;
constexpr double deepestSeconds = 0.0024;
constexpr double knobSeconds = 0.05;
constexpr double entranceSeconds = 0.01;

} // namespace

double Chorus::Filter::process(double input) noexcept SILVERLAND_NONBLOCKING {
    const double output = b0 * input + state1;
    state1 = b1 * input - a1 * output + state2;
    state2 = b2 * input - a2 * output;
    return output;
}

void Chorus::prepare(double sampleRate) {
    m_sampleRate = sampleRate;
    m_delay.prepare(static_cast<std::size_t>((middleSeconds + deepestSeconds) * sampleRate * 1.1) +
                    8);
    m_knobCoefficient = 1 - std::exp(-1 / (knobSeconds * sampleRate));
    m_entranceStep = 1 / (entranceSeconds * sampleRate);

    const auto warped = [&](double hertz) {
        return std::tan(std::numbers::pi * std::min(hertz, 0.45 * sampleRate) / sampleRate);
    };
    const auto highPass = [&](double hertz) {
        const double k = warped(hertz);
        return Filter{1 / (1 + k), -1 / (1 + k), 0.0, (k - 1) / (k + 1), 0.0};
    };
    const auto onePole = [&](double hertz) {
        const double k = warped(hertz);
        return Filter{k / (1 + k), k / (1 + k), 0.0, (k - 1) / (k + 1), 0.0};
    };
    /// 1 in the lows, `to / from` in the highs.
    const auto shelf = [&](double from, double to) {
        const double zero = warped(from);
        const double pole = warped(to);
        const double scale = pole / zero / (1 + pole);
        return Filter{scale * (1 + zero), scale * (zero - 1), 0.0, (pole - 1) / (pole + 1), 0.0};
    };
    const auto twoPoles = [&](double hertz, double q) {
        const double k = warped(hertz);
        const double scale = 1 / (1 + k / q + k * k);
        return Filter{k * k * scale, 2 * k * k * scale, k * k * scale, 2 * (k * k - 1) * scale,
                      (1 - k / q + k * k) * scale};
    };
    m_before = {highPass(lowsBeforeHertz), shelf(emphasisLowHertz, emphasisHighHertz),
                onePole(firstPoleHertz), twoPoles(secondPoleHertz, secondPoleQ)};
    m_after = {highPass(lowsAfterHertz), shelf(emphasisHighHertz, emphasisLowHertz),
               onePole(firstPoleHertz), twoPoles(secondPoleHertz, secondPoleQ)};
    reset();
}

void Chorus::reset() noexcept SILVERLAND_NONBLOCKING {
    for (auto* filters : {&m_before, &m_after})
        for (Filter& filter : *filters)
            filter.state1 = filter.state2 = 0.0;
    m_delay.reset();
    m_phase = 0.0;
    m_depth = m_depthTarget;
    m_entrance = 0.0;
}

void Chorus::setControls(const ChorusControls& controls) noexcept SILVERLAND_NONBLOCKING {
    const double share =
        slowestShare + (1 - slowestShare) * static_cast<double>(controls.rate) / 10;
    m_step = fastestHertz * share / m_sampleRate;
    m_depthTarget = deepestSeconds * static_cast<double>(controls.depth) / 10;
}

double Chorus::process(double volts) noexcept SILVERLAND_NONBLOCKING {
    m_depth += m_knobCoefficient * (m_depthTarget - m_depth);
    m_phase += m_step;
    if (m_phase >= 1.0)
        m_phase -= 1.0;
    const double triangle = 4 * std::abs(m_phase - 0.5) - 1;

    m_entrance = std::min(m_entrance + m_entranceStep, 1.0);
    double late = volts * m_entrance * m_entrance * (3 - 2 * m_entrance);
    for (Filter& filter : m_before)
        late = filter.process(late);
    m_delay.write(static_cast<float>(bucketVolts * std::tanh(late / bucketVolts)));
    late = static_cast<double>(m_delay.at((middleSeconds + m_depth * triangle) * m_sampleRate));
    for (Filter& filter : m_after)
        late = filter.process(late);
    return volts + late;
}

} // namespace silverland
