#include "silverland/dsp/ImpulseResponse.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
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

} // namespace silverland
