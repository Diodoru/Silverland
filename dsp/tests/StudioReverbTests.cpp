#include "silverland/dsp/StudioReverb.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <random>
#include <span>
#include <vector>

using namespace silverland;
using Catch::Matchers::WithinRel;

namespace {

struct Sound {
    explicit Sound(double seconds, double rate = 48000.0)
        : left(static_cast<std::size_t>(seconds * rate)), right(left.size()) {}
    std::vector<float> left, right;
};

constexpr std::array<ReverbMode, 4> modes{ReverbMode::room, ReverbMode::plate, ReverbMode::hall,
                                          ReverbMode::shimmer};

ReverbControls open(ReverbMode mode, float decay) {
    return {.on = true,
            .mode = mode,
            .preDelayMilliseconds = 0.0f,
            .decaySeconds = decay,
            .lowCutHertz = 20.0f,
            .highCutHertz = 16000.0f,
            .mix = 10.0f};
}

std::unique_ptr<StudioReverb> make(const ReverbControls& controls, double rate = 48000.0) {
    auto reverb = std::make_unique<StudioReverb>();
    reverb->setControls(controls);
    reverb->prepare(rate);
    return reverb;
}

Sound impulseResponse(const ReverbControls& controls, double seconds, double rate = 48000.0) {
    const auto reverb = make(controls, rate);
    Sound sound(seconds, rate);
    sound.left[0] = sound.right[0] = 1.0f;
    reverb->process(sound.left, sound.right);
    return sound;
}

double energy(const std::vector<float>& samples, double from, double to, double rate = 48000.0) {
    double sum = 1.0e-30;
    const auto last = std::min(static_cast<std::size_t>(to * rate), samples.size());
    for (auto i = static_cast<std::size_t>(from * rate); i < last; ++i)
        sum += static_cast<double>(samples[i]) * static_cast<double>(samples[i]);
    return sum;
}

double decibels(double energy) {
    return 10 * std::log10(energy);
}

float loudest(std::span<const float> samples) {
    float peak = 0.0f;
    for (const float sample : samples)
        peak = std::max(peak, std::abs(sample));
    return peak;
}

} // namespace

TEST_CASE("a switched off reverb changes nothing at all") {
    auto controls = open(ReverbMode::hall, 3.0f);
    controls.on = false;
    const auto reverb = make(controls);
    Sound sound(0.2);
    for (std::size_t i = 0; i < sound.left.size(); ++i)
        sound.left[i] = sound.right[i] = std::sin(static_cast<float>(i) * 0.1f);
    const auto original = sound.left;
    reverb->process(sound.left, sound.right);
    CHECK(sound.left == original);
    CHECK(sound.right == original);
}

TEST_CASE("the tail lasts what the control says, at every rate") {
    const auto mode = GENERATE(ReverbMode::room, ReverbMode::plate, ReverbMode::hall);
    const float decay = GENERATE(1.0f, 4.0f);
    const double rate = GENERATE(44100.0, 96000.0);
    CAPTURE(mode, decay, rate);
    const auto seconds = static_cast<double>(decay);
    // Without the highs, which die sooner in every room.
    auto controls = open(mode, decay);
    controls.highCutHertz = 1000.0f;
    const auto response = impulseResponse(controls, 0.3 + seconds, rate);
    const double start = decibels(energy(response.left, 0.25, 0.4, rate));
    const double end =
        decibels(energy(response.left, 0.25 + 0.4 * seconds, 0.4 + 0.4 * seconds, rate));
    CHECK_THAT(60 * 0.4 * seconds / (start - end), WithinRel(seconds, 0.12));
}

TEST_CASE("each room has its own character") {
    // How the sound begins: the share of the energy that comes in the first 30 ms.
    const auto early = [](ReverbMode mode) {
        const auto response = impulseResponse(open(mode, 2.0f), 2.0);
        return energy(response.left, 0.0, 0.03) / energy(response.left, 0.0, 2.0);
    };
    const double room = early(ReverbMode::room);
    const double plate = early(ReverbMode::plate);
    const double hall = early(ReverbMode::hall);
    const double shimmer = early(ReverbMode::shimmer);
    CHECK(room > 2 * hall);
    CHECK(hall > 1.2 * shimmer);
    CHECK(plate > 2 * shimmer);

    // The shimmer sends a note back one octave higher; the hall does not.
    const auto octave = [](ReverbMode mode) {
        const auto reverb = make(open(mode, 4.0f));
        Sound sound(3.0);
        for (std::size_t i = 0; i < 48000; ++i)
            sound.left[i] = sound.right[i] = static_cast<float>(
                0.2 * std::sin(2 * std::numbers::pi * 440 * static_cast<double>(i) / 48000));
        reverb->process(sound.left, sound.right);
        const auto level = [&](double frequency) {
            double real = 0.0;
            double imaginary = 0.0;
            for (std::size_t i = 72000; i < 120000; ++i) {
                const double angle =
                    2 * std::numbers::pi * frequency * static_cast<double>(i) / 48000;
                real += static_cast<double>(sound.left[i]) * std::cos(angle);
                imaginary += static_cast<double>(sound.left[i]) * std::sin(angle);
            }
            return std::hypot(real, imaginary);
        };
        // The pitch shifter spreads the octave over its neighbours.
        double around = 0.0;
        for (int offset = -24; offset <= 24; ++offset)
            around += level(880.0 + offset);
        return around;
    };
    CHECK(octave(ReverbMode::shimmer) > 20 * octave(ReverbMode::hall));
}

TEST_CASE("the two sides are different, and about as loud") {
    for (const auto mode : modes) {
        CAPTURE(mode);
        const auto response = impulseResponse(open(mode, 2.0f), 2.0);
        double cross = 0.0;
        for (std::size_t i = 0; i < response.left.size(); ++i)
            cross += static_cast<double>(response.left[i]) * static_cast<double>(response.right[i]);
        const double left = energy(response.left, 0.0, 2.0);
        const double right = energy(response.right, 0.0, 2.0);
        CHECK(std::abs(cross) / std::sqrt(left * right) < 0.3);
        CHECK(std::abs(decibels(left / right)) < 2.0);
    }
}

TEST_CASE("the rooms are about as loud as each other") {
    std::vector<double> levels;
    for (const auto mode : modes) {
        const auto reverb = make(open(mode, 2.5f));
        Sound sound(8.0);
        std::minstd_rand random(1);
        float low = 0.0f;
        for (std::size_t i = 0; i < sound.left.size(); ++i) {
            low += 0.1f * (static_cast<float>(random()) / 1073741823.5f - 1.0f - low);
            sound.left[i] = sound.right[i] = low;
        }
        reverb->process(sound.left, sound.right);
        levels.push_back(decibels(energy(sound.left, 6.0, 8.0)));
    }
    const auto [lowest, highest] = std::ranges::minmax(levels);
    CHECK(highest - lowest < 3.0);
}

TEST_CASE("the longest tails stay bounded and die in the end") {
    for (const auto mode : modes) {
        CAPTURE(mode);
        const auto reverb = make(open(mode, 12.0f), GENERATE(44100.0, 96000.0));
        std::minstd_rand random(2);
        Sound loud(20.0);
        for (std::size_t i = 0; i < loud.left.size(); ++i)
            loud.left[i] = loud.right[i] = static_cast<float>(random()) / 1073741823.5f - 1.0f;
        reverb->process(loud.left, loud.right);
        const float peak = loudest(loud.left);
        CHECK(peak < 6.0f);
        Sound rest(20.0);
        reverb->process(rest.left, rest.right);
        CHECK(loudest(std::span(rest.left).last(48000)) < 0.02f * peak);
    }
}

TEST_CASE("the reverb does not care about the length of the blocks") {
    const auto play = [](std::size_t length) {
        const auto reverb = make({.on = true, .mode = ReverbMode::shimmer, .mix = 5.0f});
        Sound sound(0.6);
        for (std::size_t i = 0; i < 4800; ++i)
            sound.left[i] = sound.right[i] = 0.3f * std::sin(static_cast<float>(i) * 0.05f);
        for (std::size_t start = 0; start < sound.left.size(); start += length) {
            const auto count = std::min(length, sound.left.size() - start);
            // The controls move at the same moments whatever the blocks.
            reverb->setControls({.on = true, .mode = ReverbMode::shimmer, .mix = 5.0f});
            reverb->process(std::span(sound.left).subspan(start, count),
                            std::span(sound.right).subspan(start, count));
        }
        return sound;
    };
    const auto reference = play(28800);
    for (const std::size_t length : {1u, 17u, 512u}) {
        const auto sound = play(length);
        CHECK(sound.left == reference.left);
        CHECK(sound.right == reference.right);
    }
}

TEST_CASE("changing rooms, or closing the door, is silent and forgets the former room") {
    const auto reverb = make(open(ReverbMode::hall, 8.0f));
    Sound sound(1.0);
    for (std::size_t i = 0; i < sound.left.size(); ++i)
        sound.left[i] = sound.right[i] = 0.3f * std::sin(static_cast<float>(i) * 0.03f);
    reverb->process(sound.left, sound.right);
    const float before = loudest(sound.left);

    reverb->setControls(open(ReverbMode::room, 0.5f));
    Sound rest(1.0);
    reverb->process(rest.left, rest.right);
    float largestStep = 0.0f;
    for (std::size_t i = 1; i < rest.left.size(); ++i)
        largestStep = std::max(largestStep, std::abs(rest.left[i] - rest.left[i - 1]));
    CHECK(largestStep < 0.1f * before);
    CHECK(loudest(std::span(rest.left).last(24000)) < 1.0e-4f);

    auto closed = open(ReverbMode::room, 0.5f);
    closed.on = false;
    reverb->setControls(closed);
    Sound after(0.5);
    reverb->process(after.left, after.right);
    CHECK(loudest(std::span(after.left).last(9600)) == 0.0f);
}
