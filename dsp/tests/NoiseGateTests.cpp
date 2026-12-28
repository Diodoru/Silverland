#include "silverland/dsp/NoiseGate.h"
#include "silverland/dsp/Parameters.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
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

TEST_CASE("a note that dies fades once, without shaking") {
    constexpr double rate = 48000;
    const double hertz = GENERATE(73.4, 82.4, 110.0, 246.9, 659.0);
    const double fade = GENERATE(0.3, 1.0);
    CAPTURE(hertz, fade);
    auto gate = make(rate);
    const auto note = tone(hertz, 6 * fade, rate, 0.05f, fade);
    auto played = note;
    gate.process(played);
    // The gain, read where the string is far enough from zero.
    float lowest = 1.0f;
    float rise = 0.0f;
    for (std::size_t i = 2400; i < note.size(); ++i) {
        const double time = static_cast<double>(i) / rate;
        if (std::abs(note[i]) < 0.02f * std::exp(static_cast<float>(-time / fade)))
            continue;
        const float gain = played[i] / note[i];
        rise = std::max(rise, gain - lowest);
        lowest = std::min(lowest, gain);
    }
    CHECK(rise < 0.01f);
    CHECK(lowest < 0.01f);
}

TEST_CASE("the gate closes soon after a note is stopped, without a click") {
    constexpr double rate = 48000;
    auto gate = make(rate);
    auto sound = hum(1.0, rate, 0.3f * threshold);
    const auto note = tone(110, 0.5, rate, 0.1f);
    for (std::size_t i = 0; i < note.size(); ++i)
        sound[i] += note[i] * std::min(1.0f, static_cast<float>(note.size() - i) / 240.0f);
    const float step = [&] {
        float largest = 0.0f;
        for (std::size_t i = note.size() + 1; i < sound.size(); ++i)
            largest = std::max(largest, std::abs(sound[i] - sound[i - 1]));
        return largest;
    }();
    gate.process(sound);
    const std::span after = std::span(sound).subspan(note.size());
    CHECK(peak(after.subspan(static_cast<std::size_t>(0.2 * rate))) < 0.03f * threshold);
    for (std::size_t i = 1; i < after.size(); ++i)
        REQUIRE(std::abs(after[i] - after[i - 1]) <= 1.05f * step);
}

TEST_CASE("the offset of a converter does not hold the gate open") {
    constexpr double rate = 48000;
    auto gate = make(rate);
    std::vector<float> offset(48000, 2 * threshold);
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
