#include "silverland/dsp/Cabinet.h"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace silverland {

namespace {

constexpr double designRate = 48000.0;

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

/// An open-back 12-inch cabinet with a close dynamic microphone, half way between the centre of the
/// cone and its edge unless `position`, from 0 to 10, says otherwise.
ImpulseResponse draw(double position) {
    std::vector<Biquad> filters{
        // The open back lets the lows go round; the close microphone gives some of them back.
        highPass(75.0, 0.8), peak(115.0, 1.2, 4.0), peak(230.0, 2.0, 1.5), peak(420.0, 1.1, -3.5),
        peak(780.0, 3.0, 1.5),
        // The paper cone stops moving as one piece, and rings at frequencies of its own.
        peak(1150.0, 4.0, -2.0), peak(1600.0, 3.0, 2.0), peak(2050.0, 5.0, -2.0),
        peak(2650.0, 2.0, 5.0), peak(3300.0, 5.0, -2.5), peak(3900.0, 4.0, 4.0),
        peak(4700.0, 6.0, -3.5),
        // Then it goes silent, steeply.
        lowPass(5000.0, 1.1), lowPass(5600.0, 0.6), peak(6600.0, 5.0, -6.0),
        peak(8200.0, 4.0, 4.0)};
    // The highs leave the cone from its centre.
    if (const double towardsCentre = (5.0 - position) / 5; towardsCentre != 0.0) {
        filters.push_back(highShelf(2200.0, 4.5 * towardsCentre));
        filters.push_back(peak(4200.0, 1.5, 2.5 * towardsCentre));
    }

    ImpulseResponse response;
    response.sampleRate = designRate;
    response.samples.resize(static_cast<std::size_t>(cabinetSeconds * designRate));
    for (std::size_t i = 0; i < response.samples.size(); ++i) {
        double value = i == 0 ? 1.0 : 0.0;
        for (Biquad& filter : filters)
            value = filter.process(value);
        response.samples[i] = static_cast<float>(value);
    }
    return response;
}

void scale(ImpulseResponse& response, double gain) {
    for (float& sample : response.samples)
        sample = static_cast<float>(static_cast<double>(sample) * gain);
}

} // namespace

ImpulseResponse makeCabinet(float microphonePosition) {
    // 0 dB on average over what a guitar speaker reproduces.
    ImpulseResponse cabinet = draw(5.0);
    scale(cabinet, 1 / averageGain(cabinet, 80.0, 5000.0));
    if (microphonePosition == 5.0f)
        return cabinet;

    // As loud everywhere, where the ear hears a guitar. Otherwise the brightest place would always
    // seem the best.
    ImpulseResponse moved = draw(static_cast<double>(microphonePosition));
    scale(moved, averageGain(cabinet, 300.0, 5000.0) / averageGain(moved, 300.0, 5000.0));
    return moved;
}

} // namespace silverland
