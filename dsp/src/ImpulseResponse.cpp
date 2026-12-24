#include "silverland/dsp/ImpulseResponse.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <utility>

namespace silverland {

namespace {

constexpr double lowestSampleRate = 8000.0;
constexpr double highestSampleRate = 384000.0;
constexpr double cutFadeSeconds = 0.01;

double gainAt(const std::vector<float>& samples, double radiansPerSample) {
    const std::complex<double> rotation = std::polar(1.0, -radiansPerSample);
    std::complex<double> phase = 1.0;
    std::complex<double> sum;
    for (const float sample : samples) {
        sum += static_cast<double>(sample) * phase;
        phase *= rotation;
    }
    return std::abs(sum);
}

/// Root mean square gain over what a guitar speaker reproduces. The frequencies are spaced evenly
/// on a logarithmic scale, as the energy of a guitar roughly is.
double guitarBandGain(const std::vector<float>& samples, double sampleRate) {
    constexpr double lowest = 80.0;
    constexpr double highest = 5000.0;
    constexpr int count = 64;

    double sum = 0.0;
    for (int i = 0; i < count; ++i) {
        const double frequency = lowest * std::pow(highest / lowest, i / (count - 1.0));
        const double gain = gainAt(samples, 2 * std::numbers::pi * frequency / sampleRate);
        sum += gain * gain;
    }
    return std::sqrt(sum / count);
}

/// Blackman-Harris window over -1 to 1.
double window(double position) {
    const double angle = std::numbers::pi * position;
    return 0.35875 + 0.48829 * std::cos(angle) + 0.14128 * std::cos(2 * angle) +
           0.01168 * std::cos(3 * angle);
}

double sinc(double x) {
    const double angle = std::numbers::pi * x;
    return std::abs(angle) < 1.0e-9 ? 1.0 : std::sin(angle) / angle;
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

    const double gain = guitarBandGain(samples, response.sampleRate);
    if (gain < 1.0e-6)
        return ImpulseResponseError::silent;
    for (float& sample : samples)
        sample = static_cast<float>(static_cast<double>(sample) / gain);

    response.samples = std::move(samples);
    return ImpulseResponseError::none;
}

ImpulseResponse resampled(const ImpulseResponse& response, double sampleRate) {
    if (response.sampleRate == sampleRate)
        return response;

    // Windowed-sinc interpolation, cut at the lower of the two Nyquist frequencies.
    constexpr double zeroCrossings = 32.0;
    const double step = response.sampleRate / sampleRate;
    const double cutoff = std::min(1.0, 1.0 / step);
    const double reach = zeroCrossings / cutoff;
    const auto inputLength = static_cast<double>(response.samples.size());

    ImpulseResponse result;
    result.sampleRate = sampleRate;
    result.samples.resize(static_cast<std::size_t>(std::ceil(inputLength / step)));

    for (std::size_t i = 0; i < result.samples.size(); ++i) {
        const double centre = static_cast<double>(i) * step;
        const auto first = static_cast<std::size_t>(std::max(0.0, std::ceil(centre - reach)));
        const auto last =
            static_cast<std::size_t>(std::min(inputLength - 1.0, std::floor(centre + reach)));

        double sum = 0.0;
        for (std::size_t j = first; j <= last; ++j) {
            const double distance = centre - static_cast<double>(j);
            sum += static_cast<double>(response.samples[j]) * sinc(cutoff * distance) *
                   window(distance / reach);
        }
        // `step` keeps the gain: there are 1 / step as many samples to add up.
        result.samples[i] = static_cast<float>(sum * cutoff * step);
    }

    return result;
}

ImpulseResponse makeFallbackCabinet() {
    constexpr double sampleRate = 48000.0;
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
