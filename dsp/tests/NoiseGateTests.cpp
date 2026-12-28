#include "silverland/dsp/NoiseGate.h"
#include "silverland/dsp/Parameters.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

using namespace silverland;

namespace {

constexpr float threshold = 0.003f; // -50 dBFS

std::vector<float> tone(double hertz, double seconds, double rate, float level,
                        double fadeSeconds = 1.0e9) {
    std::vector<float> samples(static_cast<std::size_t>(seconds * rate));
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double time = static_cast<double>(i) / rate;
        samples[i] = level * static_cast<float>(std::sin(2 * std::numbers::pi * hertz * time) *
                                                std::exp(-time / fadeSeconds));
    }
    return samples;
}

/// The hum of a pickup: the mains and its harmonics.
std::vector<float> hum(double seconds, double rate, float level) {
    auto samples = tone(50, seconds, rate, 0.6f * level);
    const auto third = tone(150, seconds, rate, 0.3f * level);
    const auto fifth = tone(250, seconds, rate, 0.1f * level);
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] += third[i] + fifth[i];
    return samples;
}

NoiseGate make(double rate, float level = threshold) {
    NoiseGate gate;
    gate.setThreshold(level);
    gate.prepare(rate);
    return gate;
}

float peak(std::span<const float> samples) {
    float highest = 0.0f;
    for (const float sample : samples)
        highest = std::max(highest, std::abs(sample));
    return highest;
}

} // namespace

TEST_CASE("switched off, the gate leaves the sound untouched, to the bit") {
    auto gate = make(48000, 0.0f);
    const auto input = hum(0.5, 48000, 1.0e-4f);
    auto output = input;
    gate.process(output);
    CHECK(output == input);
    CHECK_FALSE(gate.isClosed());

    // And again after it has served.
    gate.setThreshold(threshold);
    output = input;
    gate.process(output);
    CHECK(gate.isClosed());
    gate.setThreshold(0.0f);
    output = input;
    gate.process(output);
    output = input;
    gate.process(output);
    CHECK(output == input);
}

TEST_CASE("the gate silences the hum and lets the notes through") {
    const double rate = GENERATE(44100.0, 48000.0, 96000.0, 192000.0);
    CAPTURE(rate);
    auto gate = make(rate);
    auto noise = hum(1.0, rate, threshold * decibelsToGain(-10.0f));
    const float before = peak(noise);
    gate.process(noise);
    CHECK(peak(noise) < 0.012f * before); // 38 dB lower
    CHECK(gate.isClosed());

    // A note six decibels over the threshold, on the lowest string tuned down to D.
    const auto note = tone(73.4, 0.5, rate, 2 * threshold);
    auto played = note;
    gate.process(played);
    CHECK_FALSE(gate.isClosed());
    const auto settled = static_cast<std::size_t>(0.02 * rate);
    float largest = 0.0f;
    for (std::size_t i = settled; i < note.size(); ++i)
        largest = std::max(largest, std::abs(played[i] - note[i]));
    CHECK(largest < 1.0e-3f * threshold);
}

TEST_CASE("the gate opens on the pick, not after it") {
    constexpr double rate = 48000;
    auto gate = make(rate);
    std::vector<float> quiet(4800);
    gate.process(quiet);
    const auto pick = tone(330, 0.1, rate, 0.1f, 0.02);
    auto played = pick;
    gate.process(played);
    // The first millisecond already holds most of its peak, and the second one all of it.
    CHECK(peak(std::span(played).first(48)) > 0.85f * peak(std::span(pick).first(48)));
    CHECK(peak(std::span(played).subspan(48, 48)) > 0.99f * peak(std::span(pick).subspan(48, 48)));
}

/// What the gate does to the level, in decibels: a very small high tone rides on the sound.
std::vector<double> gainOver(NoiseGate& gate, std::span<const float> sound) {
    std::vector<double> gains(sound.size());
    for (std::size_t i = 0; i < sound.size(); ++i) {
        // One sample at a time: the gain is what comes out for what goes in.
        std::array<float, 1> sample{sound[i] + 1.0e-7f};
        const float before = sample[0];
        gate.process(sample);
        gains[i] = 20 * std::log10(std::max(1.0e-9, static_cast<double>(sample[0] / before)));
    }
    return gains;
}

/// When the gain goes under a level for good, in seconds.
double timeUnder(std::span<const double> gains, double level, double rate) {
    std::size_t last = 0;
    for (std::size_t i = 0; i < gains.size(); ++i)
        if (gains[i] > level)
            last = i;
    return static_cast<double>(last) / rate;
}

// The hum beats against the string. A gate that follows the level too closely opens again and
// again while the note dies.
TEST_CASE("a note that dies over the hum fades once, without fluttering") {
    constexpr double rate = 48000;
    const double hertz = GENERATE(73.4, 82.4, 110.0, 146.8, 246.9, 329.6);
    const float loudness = GENERATE(0.0001f, 0.0005f);
    const float second = GENERATE(0.0f, 0.3f); // another string, two beats per second away
    CAPTURE(hertz, loudness, second);
    auto sound = hum(12, rate, loudness);
    const auto note = tone(hertz, 12, rate, 0.1f, 1.5);
    const auto other = tone(hertz + 2, 12, rate, 0.1f * second, 1.5);
    for (std::size_t i = 0; i < sound.size(); ++i)
        sound[i] += note[i] + other[i];
    auto gate = make(rate, 3.16f * loudness);
    const auto gains = gainOver(gate, std::span<const float>(sound));

    int openings = 0;
    double lowest = 0.0;
    for (std::size_t i = 24000; i < gains.size(); ++i) {
        lowest = std::min(lowest, gains[i]);
        if (gains[i] > -30 && gains[i] > lowest + 1) {
            ++openings;
            lowest = gains[i];
        }
    }
    CHECK(openings == 0);
    CHECK(gains.back() < -80);
    // It fades, it is not cut.
    const double fade = timeUnder(gains, -40, rate) - timeUnder(gains, -3, rate);
    CAPTURE(fade);
    CHECK(fade > 0.35);
    CHECK(fade < 1.0);
}

TEST_CASE("the gate opens at its threshold, and closes six decibels lower") {
    constexpr double rate = 48000;
    const auto stays = [&](float before, float after) {
        auto gate = make(rate);
        auto first = tone(73.4, 0.5, rate, before * threshold);
        gate.process(first);
        auto second = tone(73.4, 1.0, rate, after * threshold);
        gate.process(second);
        return !gate.isClosed();
    };
    CHECK_FALSE(stays(0.0f, 0.9f)); // a tone that starts at once overshoots a little
    CHECK(stays(0.0f, 1.02f));
    CHECK(stays(2.0f, 0.51f));
    CHECK_FALSE(stays(2.0f, 0.48f));
}

TEST_CASE("the gate closes soon after a note is stopped, without a click") {
    constexpr double rate = 48000;
    auto gate = make(rate);
    auto sound = hum(1.0, rate, 0.3f * threshold);
    const auto note = tone(110, 0.5, rate, 0.1f);
    for (std::size_t i = 0; i < note.size(); ++i)
        sound[i] += note[i] * std::min(1.0f, static_cast<float>(note.size() - i) / 240.0f);
    float step = 0.0f;
    for (std::size_t i = note.size() + 1; i < sound.size(); ++i)
        step = std::max(step, std::abs(sound[i] - sound[i - 1]));

    auto played = sound;
    gate.process(played);
    const std::span after = std::span(played).subspan(note.size());
    for (std::size_t i = 1; i < after.size(); ++i)
        REQUIRE(std::abs(after[i] - after[i - 1]) <= 1.05f * step);

    gate = make(rate);
    const auto gains = gainOver(gate, std::span<const float>(sound));
    const double delay = timeUnder(gains, -20, rate) - 0.5;
    CAPTURE(delay);
    CHECK(delay > 0.06);
    CHECK(delay < 0.11);
}

TEST_CASE("the knob of the gate does not click, even at one stroke") {
    constexpr double rate = 48000;
    const auto largestStep = [](std::span<const float> samples) {
        float largest = 0.0f;
        for (std::size_t i = 1; i < samples.size(); ++i)
            largest = std::max(largest, std::abs(samples[i] - samples[i - 1]));
        return largest;
    };
    for (const std::size_t phase : {0u, 55u, 109u, 164u}) {
        CAPTURE(phase);
        auto sound = tone(110, 1.0, rate, 0.3f * threshold);
        const float natural = largestStep(sound);
        auto gate = make(rate);
        const std::span all(sound);
        gate.process(all.first(24000 + phase));
        CHECK(gate.isClosed());
        gate.setThreshold(0.0f);
        gate.process(all.subspan(24000 + phase));
        CHECK_FALSE(gate.isClosed());
        CHECK(largestStep(all) < 2 * natural);
    }
}

TEST_CASE("after a reset the gate is a new one") {
    constexpr double rate = 48000;
    auto used = make(rate);
    auto loud = tone(110, 0.3, rate, 0.5f);
    for (float& sample : loud)
        sample += 0.1f;
    used.process(loud);
    used.reset();
    auto fresh = make(rate);
    auto first = tone(196, 0.3, rate, 2 * threshold, 0.1);
    auto second = first;
    used.process(first);
    fresh.process(second);
    CHECK(first == second);
}

TEST_CASE("the offset of a converter does not hold the gate open") {
    constexpr double rate = 48000;
    auto gate = make(rate);
    std::vector<float> offset(9600, 2 * threshold);
    gate.process(offset);
    CHECK(gate.isClosed());
}

TEST_CASE("the gate does not depend on the size of the blocks") {
    constexpr double rate = 48000;
    auto whole = hum(0.5, rate, 0.5f * threshold);
    const auto note = tone(196, 0.5, rate, 0.05f, 0.1);
    for (std::size_t i = 0; i < whole.size(); ++i)
        whole[i] += note[i];
    auto cut = whole;
    auto first = make(rate);
    first.process(whole);
    auto second = make(rate);
    std::minstd_rand random(3);
    for (std::size_t start = 0; start < cut.size();) {
        const auto length = std::min<std::size_t>(1 + random() % 300, cut.size() - start);
        second.process(std::span(cut).subspan(start, length));
        start += length;
    }
    CHECK(cut == whole);
}
