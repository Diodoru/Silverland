#include "silverland/dsp/PitchDetector.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace silverland {

namespace {

/// Enough for the highest note, and four times less work than at the rate of the host.
constexpr double slowRate = 11000.0;
/// -66 dBFS: below that, it is the noise of the interface.
constexpr double quietest = 0.0005;
/// A note repeats itself this well, at least.
constexpr double clearest = 0.86;
/// The first peak that is nearly as good as the best one is the period; the next ones are twice,
/// three times that long.
constexpr double nearlyBest = 0.93;

struct Peak {
    double place = 0.0;
    double height = 0.0;
};

/// The top of the parabola through three points.
Peak topAround(const std::vector<double>& values, std::size_t i) {
    const double before = values[i - 1];
    const double here = values[i];
    const double after = values[i + 1];
    const double bend = before - 2 * here + after;
    const double shift = bend == 0.0 ? 0.0 : std::clamp((before - after) / (2 * bend), -0.5, 0.5);
    return {static_cast<double>(i) + shift, here - (before - after) * shift / 4};
}

} // namespace

double PitchDetector::detect(std::span<const float> samples, double sampleRate) {
    const auto step = std::max<std::size_t>(static_cast<std::size_t>(sampleRate / slowRate), 1);
    const double rate = sampleRate / static_cast<double>(step);
    const std::size_t count = samples.size() / step;
    const auto longest = static_cast<std::size_t>(rate / lowestHertz) + 2;
    if (count < 2 * longest)
        return 0.0;

    // The average of each group of samples is filter enough for a guitar string.
    m_slow.resize(count);
    double mean = 0.0;
    for (std::size_t i = 0; i < count; ++i) {
        float sum = 0.0f;
        for (std::size_t k = 0; k < step; ++k)
            sum += samples[i * step + k];
        m_slow[i] = sum / static_cast<float>(step);
        mean += static_cast<double>(m_slow[i]) / static_cast<double>(count);
    }
    double power = 0.0;
    for (float& sample : m_slow) {
        sample -= static_cast<float>(mean);
        power += static_cast<double>(sample) * static_cast<double>(sample);
    }
    // Written so that a value that is not a number ends here too.
    if (!(power / static_cast<double>(count) > quietest * quietest) || !std::isfinite(power))
        return 0.0;

    m_likeness.assign(longest, 0.0);
    for (std::size_t lag = 0; lag < longest; ++lag) {
        double product = 0.0;
        double energy = 1.0e-12;
        for (std::size_t i = 0; i + longest < count; ++i) {
            const auto a = static_cast<double>(m_slow[i]);
            const auto b = static_cast<double>(m_slow[i + lag]);
            product += a * b;
            energy += a * a + b * b;
        }
        m_likeness[lag] = 2 * product / energy;
    }

    // After the first descent below zero, every hill is a candidate.
    std::size_t start = 1;
    while (start + 1 < longest && m_likeness[start] > 0)
        ++start;
    const auto shortest = static_cast<std::size_t>(rate / highestHertz);
    double best = 0.0;
    for (std::size_t i = std::max(start, shortest); i + 1 < longest; ++i)
        if (m_likeness[i] >= m_likeness[i - 1] && m_likeness[i] > m_likeness[i + 1])
            best = std::max(best, topAround(m_likeness, i).height);
    if (best < clearest)
        return 0.0;

    double period = 0.0;
    for (std::size_t i = std::max(start, shortest); i + 1 < longest; ++i)
        if (m_likeness[i] >= m_likeness[i - 1] && m_likeness[i] > m_likeness[i + 1] &&
            topAround(m_likeness, i).height > nearlyBest * best) {
            period = topAround(m_likeness, i).place;
            break;
        }
    if (period == 0.0)
        return 0.0;

    // Several periods later the same error of place is several times smaller.
    for (int periods = 2; period * periods + 2 < static_cast<double>(longest); ++periods) {
        const auto around = static_cast<std::size_t>(std::lround(period * periods));
        std::size_t top = around;
        for (const std::size_t i : {around - 1, around + 1})
            if (m_likeness[i] > m_likeness[top])
                top = i;
        if (m_likeness[top] < clearest || top + 1 >= longest)
            break;
        period = topAround(m_likeness, top).place / periods;
    }
    return rate / period;
}

const char* Note::name() const noexcept {
    constexpr std::array<const char*, 12> names{"C",  "C#", "D",  "D#", "E",  "F",
                                                "F#", "G",  "G#", "A",  "A#", "B"};
    return names[static_cast<std::size_t>(((number % 12) + 12) % 12)];
}

Note noteOf(double hertz, double tuningFork) noexcept {
    const double exact = 69 + 12 * std::log2(hertz / tuningFork);
    const double nearest = std::round(exact);
    return {static_cast<int>(nearest), 100 * (exact - nearest)};
}

} // namespace silverland
