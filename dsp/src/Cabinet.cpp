#include "silverland/dsp/Cabinet.h"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace silverland {

namespace {

constexpr double designRate = 48000.0;
constexpr double lengthSeconds = 0.06;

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

    static Biquad highShelf(double sampleRate, double frequency, double decibels) {
        const Angle a(sampleRate, frequency, std::numbers::sqrt2 / 2);
        const double gain = std::pow(10.0, decibels / 40.0);
        const double slope = 2 * std::sqrt(gain) * a.alpha;
        const double sum = gain + 1;
        const double difference = gain - 1;
        return {gain * (sum + difference * a.cosine + slope),
                -2 * gain * (difference + sum * a.cosine),
                gain * (sum + difference * a.cosine - slope),
                sum - difference * a.cosine + slope,
                2 * (difference - sum * a.cosine),
                sum - difference * a.cosine - slope};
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

Biquad peak(double frequency, double q, double decibels) {
    return Biquad::peak(designRate, frequency, q, decibels);
}
Biquad highPass(double frequency, double q) {
    return Biquad::highPass(designRate, frequency, q);
}
Biquad lowPass(double frequency, double q) {
    return Biquad::lowPass(designRate, frequency, q);
}
Biquad highShelf(double frequency, double decibels) {
    return Biquad::highShelf(designRate, frequency, decibels);
}

using Filters = std::vector<Biquad>;

// In each list: the box and the low resonance first, then the paper cone, which stops moving as one
// piece and rings at frequencies of its own, then the steep silence above.

Filters open1x12() {
    // The open back lets the lows go round; the close microphone gives some of them back.
    return {highPass(75.0, 0.8),     peak(115.0, 1.2, 4.0),   peak(230.0, 2.0, 1.5),
            peak(420.0, 1.1, -3.5),  peak(780.0, 3.0, 1.5),   peak(1150.0, 4.0, -2.0),
            peak(1600.0, 3.0, 2.0),  peak(2050.0, 5.0, -2.0), peak(2650.0, 2.0, 5.0),
            peak(3300.0, 5.0, -2.5), peak(3900.0, 4.0, 4.0),  peak(4700.0, 6.0, -3.5),
            lowPass(5000.0, 1.1),    lowPass(5600.0, 0.6),    peak(6600.0, 5.0, -6.0),
            peak(8200.0, 4.0, 4.0)};
}

Filters open2x12() {
    // A wider baffle: more lows, and a voice a little clearer.
    return {highPass(68.0, 0.9),     peak(105.0, 1.1, 4.5),  peak(200.0, 1.5, 1.5),
            peak(480.0, 1.0, -3.0),  peak(900.0, 3.0, 1.0),  peak(1350.0, 4.0, -1.5),
            peak(1850.0, 3.0, 2.0),  peak(2400.0, 4.0, 2.5), peak(3000.0, 2.5, 4.0),
            peak(3650.0, 5.0, -2.0), peak(4300.0, 4.0, 4.0), peak(5100.0, 6.0, -4.0),
            lowPass(5500.0, 1.1),    lowPass(6000.0, 0.6),   peak(7200.0, 5.0, -5.0)};
}

Filters open4x10() {
    // Small cones: quicker, scooped, brilliant.
    return {highPass(85.0, 0.9),    peak(135.0, 1.3, 4.0),   peak(280.0, 1.5, 1.0),
            peak(560.0, 0.9, -2.5), peak(1100.0, 3.0, 1.0),  peak(1700.0, 4.0, -1.5),
            peak(2300.0, 3.0, 2.0), peak(3300.0, 1.8, 5.0),  peak(4100.0, 5.0, -2.0),
            peak(4900.0, 3.5, 4.0), peak(6000.0, 6.0, -4.0), lowPass(6300.0, 1.0),
            lowPass(6900.0, 0.6),   peak(8500.0, 5.0, -4.0)};
}

Filters closed4x12() {
    // The closed box pushes the lows and the low mids, and the speakers bark near 2.5 kHz.
    return {highPass(62.0, 1.1),    peak(95.0, 1.4, 4.0),    peak(160.0, 1.5, 2.0),
            peak(480.0, 1.0, 1.5),  peak(700.0, 2.0, 1.5),   peak(1200.0, 3.0, -1.5),
            peak(1750.0, 3.0, 2.5), peak(2450.0, 1.8, 6.0),  peak(3100.0, 5.0, -2.5),
            peak(3700.0, 4.0, 2.5), peak(4500.0, 5.0, -5.0), lowPass(4600.0, 1.2),
            lowPass(5200.0, 0.7),   peak(6200.0, 5.0, -4.0)};
}

/// What a microphone changes, against the dynamic one that the cabinets above were drawn with.
Filters microphoneFilters(Microphone microphone) {
    switch (microphone) {
    case Microphone::ribbon: // round and dark, thick lows
        return {peak(130.0, 0.9, 2.0), peak(450.0, 1.0, 2.0), peak(2800.0, 1.2, -2.0),
                highShelf(3200.0, -4.5)};
    case Microphone::condenser: // even and airy
        return {peak(60.0, 1.0, 1.5), peak(450.0, 0.8, 2.5), peak(2800.0, 1.0, -3.0),
                highShelf(5200.0, 6.0)};
    case Microphone::dynamic:
        break;
    }
    return {};
}

/// The other speakers of the cabinet, heard from the side: later, softer and without highs.
struct Neighbour {
    double seconds;
    double gain;
};

std::vector<Neighbour> neighboursOf(CabinetModel model) {
    switch (model) {
    case CabinetModel::open2x12:
        return {{0.00083, 0.15}};
    case CabinetModel::open4x10:
        return {{0.00068, 0.12}, {0.00074, 0.12}, {0.00101, 0.08}};
    case CabinetModel::closed4x12:
        return {{0.00083, 0.12}, {0.00089, 0.12}, {0.00121, 0.08}};
    case CabinetModel::open1x12:
        break;
    }
    return {};
}

Filters filtersOf(CabinetModel model) {
    switch (model) {
    case CabinetModel::open2x12:
        return open2x12();
    case CabinetModel::open4x10:
        return open4x10();
    case CabinetModel::closed4x12:
        return closed4x12();
    case CabinetModel::open1x12:
        break;
    }
    return open1x12();
}

ImpulseResponse draw(const CabinetSettings& settings) {
    Filters filters = filtersOf(settings.model);
    for (const Biquad& filter : microphoneFilters(settings.microphone))
        filters.push_back(filter);
    // The highs leave the cone from its centre. Half way, nothing changes.
    if (const double towardsCentre = (5.0 - static_cast<double>(settings.position)) / 5;
        towardsCentre != 0.0) {
        filters.push_back(highShelf(2200.0, 4.5 * towardsCentre));
        filters.push_back(peak(4200.0, 1.5, 2.5 * towardsCentre));
    }

    ImpulseResponse response;
    response.sampleRate = designRate;
    response.samples.resize(static_cast<std::size_t>(lengthSeconds * designRate));
    for (std::size_t i = 0; i < response.samples.size(); ++i) {
        double value = i == 0 ? 1.0 : 0.0;
        for (Biquad& filter : filters)
            value = filter.process(value);
        response.samples[i] = static_cast<float>(value);
    }

    const std::vector<float> alone = response.samples;
    for (const Neighbour& neighbour : neighboursOf(settings.model)) {
        const auto delay = static_cast<std::size_t>(neighbour.seconds * designRate);
        Biquad dull = lowPass(1800.0, 0.7);
        for (std::size_t i = delay; i < response.samples.size(); ++i)
            response.samples[i] += static_cast<float>(
                neighbour.gain * dull.process(static_cast<double>(alone[i - delay])));
    }

    [[maybe_unused]] const auto error = conditionImpulseResponse(response);
    return response;
}

/// Where a guitar sounds loud to the ear.
double loudnessOf(const ImpulseResponse& cabinet) {
    return averageGain(cabinet, 300.0, 5000.0);
}

} // namespace

ImpulseResponse makeCabinet(const CabinetSettings& settings) {
    ImpulseResponse cabinet = draw(settings);
    if (settings == CabinetSettings{})
        return cabinet;
    // As loud as the default one. Otherwise the brightest would always seem the best.
    const double scale = loudnessOf(draw({})) / loudnessOf(cabinet);
    for (float& sample : cabinet.samples)
        sample = static_cast<float>(static_cast<double>(sample) * scale);
    return cabinet;
}

} // namespace silverland
