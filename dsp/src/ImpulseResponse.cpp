#include "silverland/dsp/ImpulseResponse.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <utility>

namespace silverland {

namespace {

constexpr double lowestSampleRate = 8000.0;
constexpr double highestSampleRate = 384000.0;
constexpr double cutFadeSeconds = 0.01;

/// Bandwidth over which the average power gain is brought to 0 dB: about what a guitar speaker
/// lets through.
constexpr double referenceBandwidth = 5000.0;

double energy(const std::vector<float>& samples) {
    double sum = 0.0;
    for (const float sample : samples)
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    return sum;
}

void cutTo(std::vector<float>& samples, std::size_t length, std::size_t fadeLength) {
    if (samples.size() <= length)
        return;

    samples.resize(length);
    fadeLength = std::min(fadeLength, length);
    for (std::size_t i = 0; i < fadeLength; ++i)
        samples[length - 1 - i] *= static_cast<float>(i) / static_cast<float>(fadeLength);
}

/// Second-order filters from the Audio EQ Cookbook (R. Bristow-Johnson).
class Biquad {
public:
    static Biquad highPass(double sampleRate, double frequency, double q) {
        const Angle a(sampleRate, frequency, q);
        return {(1 + a.cosine) / 2, -(1 + a.cosine), (1 + a.cosine) / 2,
                1 + a.alpha,        -2 * a.cosine,   1 - a.alpha};
    }

    static Biquad lowPass(double sampleRate, double frequency, double q) {
        const Angle a(sampleRate, frequency, q);
        return {(1 - a.cosine) / 2, 1 - a.cosine,  (1 - a.cosine) / 2,
                1 + a.alpha,        -2 * a.cosine, 1 - a.alpha};
    }

    static Biquad peak(double sampleRate, double frequency, double q, double decibels) {
        const Angle a(sampleRate, frequency, q);
        const double gain = std::pow(10.0, decibels / 40.0);
        return {1 + a.alpha * gain, -2 * a.cosine, 1 - a.alpha * gain,
                1 + a.alpha / gain, -2 * a.cosine, 1 - a.alpha / gain};
    }

    double process(double input) {
        const double output = m_b0 * input + m_state1;
        m_state1 = m_b1 * input - m_a1 * output + m_state2;
        m_state2 = m_b2 * input - m_a2 * output;
        return output;
    }

private:
    struct Angle {
        Angle(double sampleRate, double frequency, double q)
            : cosine(std::cos(2 * std::numbers::pi * frequency / sampleRate)),
              alpha(std::sin(2 * std::numbers::pi * frequency / sampleRate) / (2 * q)) {}
        double cosine;
        double alpha;
    };

    Biquad(double b0, double b1, double b2, double a0, double a1, double a2)
        : m_b0(b0 / a0), m_b1(b1 / a0), m_b2(b2 / a0), m_a1(a1 / a0), m_a2(a2 / a0) {}

    double m_b0, m_b1, m_b2, m_a1, m_a2;
    double m_state1 = 0.0;
    double m_state2 = 0.0;
};

} // namespace

ImpulseResponseError conditionImpulseResponse(ImpulseResponse& response) {
    if (!(response.sampleRate >= lowestSampleRate && response.sampleRate <= highestSampleRate))
        return ImpulseResponseError::badSampleRate;
    if (response.samples.empty())
        return ImpulseResponseError::empty;
    if (!std::ranges::all_of(response.samples, [](float sample) { return std::isfinite(sample); }))
        return ImpulseResponseError::notFinite;

    std::vector<float> samples = response.samples;
    cutTo(samples, static_cast<std::size_t>(maximumImpulseResponseSeconds * response.sampleRate),
          static_cast<std::size_t>(cutFadeSeconds * response.sampleRate));

    const double total = energy(samples);
    if (total < 1.0e-12)
        return ImpulseResponseError::silent;

    // The energy of a given response is inversely proportional to its sample rate, hence a level
    // that does not depend on the rate of the file.
    const double gain = std::sqrt(2.0 * referenceBandwidth / (response.sampleRate * total));
    for (float& sample : samples)
        sample = static_cast<float>(static_cast<double>(sample) * gain);

    response.samples = std::move(samples);
    return ImpulseResponseError::none;
}

ImpulseResponse makeFallbackCabinet(double sampleRate) {
    constexpr double lengthSeconds = 0.04;

    ImpulseResponse response;
    response.sampleRate = sampleRate;
    response.samples.resize(static_cast<std::size_t>(lengthSeconds * sampleRate));

    std::initializer_list<Biquad> design{
        Biquad::highPass(sampleRate, 80.0, 0.9),  Biquad::peak(sampleRate, 120.0, 1.0, 3.0),
        Biquad::peak(sampleRate, 450.0, 0.8, -4), Biquad::peak(sampleRate, 2600.0, 1.0, 5.0),
        Biquad::lowPass(sampleRate, 5000.0, 0.9), Biquad::lowPass(sampleRate, 5500.0, 0.6),
    };
    std::vector<Biquad> filters(design);

    for (std::size_t i = 0; i < response.samples.size(); ++i) {
        double value = i == 0 ? 1.0 : 0.0;
        for (Biquad& filter : filters)
            value = filter.process(value);
        response.samples[i] = static_cast<float>(value);
    }

    [[maybe_unused]] const auto error = conditionImpulseResponse(response);
    return response;
}

} // namespace silverland
