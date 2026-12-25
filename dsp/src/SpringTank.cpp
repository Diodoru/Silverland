#include "silverland/dsp/SpringTank.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace silverland {

namespace {

/// The highest frequency that a spring carries.
constexpr double transitionHertz = 4300.0;
/// Strength of the dispersion: how much later the highs arrive.
constexpr float dispersion = 0.62f;
/// Travel times, in seconds. The first sound comes after 33 ms, as in a Fender tank. The ways back
/// are shorter and all different, which fills the silence that would follow it.
constexpr std::array<double, 4> thereSeconds{0.0331, 0.0367, 0.0397, 0.0433};
constexpr std::array<double, 4> backSeconds{0.0173, 0.0229, 0.0293, 0.0347};
/// What is left of the amplitude after a round trip.
constexpr float roundTripGain = 0.89f;
/// The highs die first.
constexpr double dampingHertz = 3200.0;
/// The transducers pick up the springs with opposite signs, so that they do not add up at first.
constexpr std::array<float, 4> pickup{0.5f, -0.5f, 0.5f, -0.5f};

} // namespace

SpringTank::SpringTank() {
    prepare(48000.0);
}

void SpringTank::prepare(double sampleRate) {
    // An all-pass chain in z^-k repeats its band k times: only the first one, up to the transition,
    // is kept. The part of k that is not whole is made by a first-order all-pass filter.
    const double stretch = sampleRate / (2 * transitionHertz);
    m_stretch =
        std::clamp<std::size_t>(static_cast<std::size_t>(stretch - 0.2), 1, longestStretch - 1);
    const double rest = std::max(stretch - static_cast<double>(m_stretch), 0.0);
    m_fraction = static_cast<float>((1 - rest) / (1 + rest));

    const auto size = [&](Way& way, const std::array<double, springCount>& seconds) {
        for (std::size_t s = 0; s < springCount; ++s)
            way.travelSamples[s] = static_cast<std::size_t>(seconds[s] * sampleRate);
        way.travel.assign(std::ranges::max(way.travelSamples) + 1, Lanes{});
        way.past.assign(longestStretch, Stages{});
    };
    size(m_there, thereSeconds);
    size(m_back, backSeconds);

    const auto lowPass = [&](double hertz, double q) {
        const double angle = 2 * std::numbers::pi * hertz / sampleRate;
        const double alpha = std::sin(angle) / (2 * q);
        const double scale = 1 / (1 + alpha);
        Filter filter;
        filter.b1 = static_cast<float>((1 - std::cos(angle)) * scale);
        filter.b0 = filter.b1 / 2;
        filter.b2 = filter.b0;
        filter.a1 = static_cast<float>(-2 * std::cos(angle) * scale);
        filter.a2 = static_cast<float>((1 - alpha) * scale);
        return filter;
    };
    // Sixth-order Butterworth: silent where the chain repeats itself.
    m_output = {lowPass(3900.0, 0.5176), lowPass(3900.0, 0.7071), lowPass(3900.0, 1.9319)};
    m_damping = static_cast<float>(1 - std::exp(-2 * std::numbers::pi * dampingHertz / sampleRate));
    reset();
}

void SpringTank::reset() noexcept SILVERLAND_NONBLOCKING {
    for (Way* way : {&m_there, &m_back}) {
        std::ranges::fill(way->past, Stages{});
        way->lastIn = {};
        way->lastOut = {};
        std::ranges::fill(way->travel, Lanes{});
        way->position = 0;
    }
    for (Filter& filter : m_output) {
        filter.state1 = 0.0f;
        filter.state2 = 0.0f;
    }
    m_dampingState = {};
    m_returning = {};
    m_time = 0;
}

float SpringTank::Filter::process(float input) noexcept SILVERLAND_NONBLOCKING {
    const float output = b0 * input + state1;
    state1 = b1 * input - a1 * output + state2;
    state2 = b2 * input - a2 * output;
    return output;
}

void SpringTank::disperse(Way& way, Lanes& lanes) noexcept SILVERLAND_NONBLOCKING {
    Stages& now = way.past[m_time % longestStretch];
    const Stages& then = way.past[(m_time - m_stretch) % longestStretch];
    for (std::size_t stage = 0; stage < stagesPerWay; ++stage) {
        const Lanes& past = then[stage];
        Lanes& present = now[stage];
        Lanes& lastIn = way.lastIn[stage];
        Lanes& lastOut = way.lastOut[stage];
        for (std::size_t s = 0; s < springCount; ++s) {
            const float delayed = m_fraction * (past[s] - lastOut[s]) + lastIn[s];
            lastIn[s] = past[s];
            lastOut[s] = delayed;
            const float inside = lanes[s] - dispersion * delayed;
            present[s] = inside;
            lanes[s] = dispersion * inside + delayed;
        }
    }
}

SpringTank::Lanes SpringTank::travel(Way& way, const Lanes& lanes) noexcept SILVERLAND_NONBLOCKING {
    const std::size_t length = way.travel.size();
    way.travel[way.position] = lanes;
    Lanes arriving;
    for (std::size_t s = 0; s < springCount; ++s)
        arriving[s] = way.travel[(way.position + length - way.travelSamples[s]) % length][s];
    way.position = (way.position + 1) % length;
    return arriving;
}

float SpringTank::process(float input) noexcept SILVERLAND_NONBLOCKING {
    Lanes lanes;
    for (std::size_t s = 0; s < springCount; ++s)
        lanes[s] = input + m_returning[s];
    disperse(m_there, lanes);
    lanes = travel(m_there, lanes);

    float heard = 0.0f;
    float sum = 0.0f;
    for (std::size_t s = 0; s < springCount; ++s) {
        heard += pickup[s] * lanes[s];
        sum += lanes[s];
    }

    // At the far end the springs exchange their energy: a rotation, which loses nothing.
    for (std::size_t s = 0; s < springCount; ++s)
        lanes[s] = 0.5f * sum - lanes[s];
    disperse(m_back, lanes);
    lanes = travel(m_back, lanes);
    for (std::size_t s = 0; s < springCount; ++s) {
        m_dampingState[s] += m_damping * (lanes[s] - m_dampingState[s]);
        m_returning[s] = -roundTripGain * m_dampingState[s];
    }
    ++m_time;

    for (Filter& filter : m_output)
        heard = filter.process(heard);
    return heard;
}

} // namespace silverland
