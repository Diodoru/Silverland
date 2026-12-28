#include "silverland/dsp/TapeEcho.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <random>
#include <span>
#include <vector>

using namespace silverland;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

struct Sound {
    explicit Sound(std::size_t length) : left(length), right(length) {}
    std::vector<float> left, right;
};

std::unique_ptr<TapeEcho> makeEcho(const EchoControls& controls, double rate = 48000.0) {
    auto echo = std::make_unique<TapeEcho>();
    echo->setControls(controls);
    echo->prepare(rate);
    return echo;
}

void burst(Sound& sound, float level = 0.3f) {
    for (std::size_t i = 0; i < 480; ++i)
        sound.left[i] = sound.right[i] = level * std::sin(static_cast<float>(i) * 0.13f);
}

float loudest(std::span<const float> samples) {
    float peak = 0.0f;
    for (const float sample : samples)
        peak = std::max(peak, std::abs(sample));
    return peak;
}

double energy(std::span<const float> samples) {
    double sum = 0.0;
    for (const float sample : samples)
        sum += static_cast<double>(sample) * static_cast<double>(sample);
    return sum;
}

/// Everything on, moving, and different from one side to the other.
constexpr EchoControls busy{.on = true,
                            .mode = EchoMode::twoHeads,
                            .milliseconds = 173.0f,
                            .feedback = 6.0f,
                            .modulation = 7.0f,
                            .drive = 6.0f,
                            .width = 8.0f,
                            .mix = 5.0f};

} // namespace

TEST_CASE("a switched off echo changes nothing at all") {
    const auto echo = makeEcho({.on = false, .mix = 10.0f});
    Sound sound(4800);
    burst(sound);
    const auto original = sound.left;
    echo->process(sound.left, sound.right);
    CHECK(sound.left == original);
    CHECK(sound.right == original);
}

TEST_CASE("the first repeat comes at the time of the knob, at every rate") {
    const double rate = GENERATE(44100.0, 48000.0, 96000.0);
    const auto echo = makeEcho({.on = true,
                                .milliseconds = 250.0f,
                                .feedback = 0.0f,
                                .modulation = 0.0f,
                                .width = 0.0f,
                                .mix = 5.0f},
                               rate);
    Sound sound(static_cast<std::size_t>(rate));
    sound.left[0] = sound.right[0] = 0.5f;
    echo->process(sound.left, sound.right);
    const auto late = std::span(sound.left).subspan(static_cast<std::size_t>(0.1 * rate));
    const auto top =
        std::ranges::max_element(late, {}, [](float sample) { return std::abs(sample); });
    const double seconds = 0.1 + static_cast<double>(top - late.begin()) / rate;
    CHECK_THAT(seconds, WithinAbs(0.25, 0.001));
    // The guitar itself is untouched up to half way.
    CHECK_THAT(sound.left[0], WithinAbs(0.5, 1.0e-6));
}

TEST_CASE("the ping-pong goes from one side to the other") {
    const auto echo = makeEcho({.on = true,
                                .mode = EchoMode::pingPong,
                                .milliseconds = 200.0f,
                                .feedback = 7.0f,
                                .modulation = 0.0f,
                                .width = 10.0f,
                                .mix = 10.0f});
    Sound sound(48000);
    burst(sound);
    echo->process(sound.left, sound.right);
    const auto window = [](const std::vector<float>& side, int repeat) {
        return energy(std::span(side).subspan(static_cast<std::size_t>(9600 * repeat - 100), 1200));
    };
    CHECK(window(sound.left, 1) > 100 * window(sound.right, 1));
    CHECK(window(sound.right, 2) > 100 * window(sound.left, 2));
    CHECK(window(sound.left, 3) > 100 * window(sound.right, 3));
}

TEST_CASE("each repeat is weaker, and even the strongest feedback stays bounded") {
    const auto echo =
        makeEcho({.on = true, .milliseconds = 100.0f, .feedback = 5.0f, .mix = 10.0f});
    Sound sound(48000);
    burst(sound);
    echo->process(sound.left, sound.right);
    float former = 1.0f;
    for (std::size_t repeat = 1; repeat < 5; ++repeat) {
        const float level = loudest(std::span(sound.left).subspan(4800 * repeat, 2400));
        CHECK(level < former);
        CHECK(level > 0.0f);
        former = level;
    }

    const auto endless = makeEcho({.on = true,
                                   .milliseconds = 100.0f,
                                   .feedback = 10.0f,
                                   .drive = GENERATE(0.0f, 10.0f),
                                   .bass = 10.0f,
                                   .treble = 10.0f,
                                   .mix = 10.0f});
    Sound loud(480000);
    std::minstd_rand random(1);
    for (std::size_t i = 0; i < loud.left.size(); ++i)
        loud.left[i] = loud.right[i] = static_cast<float>(random()) / 1073741823.5f - 1.0f;
    endless->process(loud.left, loud.right);
    CHECK(std::ranges::all_of(loud.left, [](float x) { return std::abs(x) < 4.0f; }));
}

TEST_CASE("the time can be turned while playing without a click") {
    const auto echo =
        makeEcho({.on = true, .milliseconds = 300.0f, .modulation = 0.0f, .mix = 10.0f});
    Sound sound(96000);
    for (std::size_t i = 0; i < sound.left.size(); ++i)
        sound.left[i] = sound.right[i] = 0.1f * std::sin(static_cast<float>(i) * 0.02f);
    const std::span left(sound.left);
    const std::span right(sound.right);
    echo->process(left.first(48000), right.first(48000));
    echo->setControls({.on = true, .milliseconds = 700.0f, .modulation = 0.0f, .mix = 10.0f});
    echo->process(left.subspan(48000), right.subspan(48000));

    const auto largestStep = [](std::span<const float> samples) {
        float largest = 0.0f;
        for (std::size_t i = 1; i < samples.size(); ++i)
            largest = std::max(largest, std::abs(samples[i] - samples[i - 1]));
        return largest;
    };
    // The tape runs up to a few times faster while it catches up: the pitch bends, nothing breaks.
    CHECK(largestStep(left.subspan(47000)) < 6 * largestStep(left.subspan(30000, 15000)));
}

TEST_CASE("the echo does not care about the length of the blocks") {
    const auto play = [](std::size_t length) {
        const auto echo = makeEcho(busy);
        Sound sound(24000);
        burst(sound);
        for (std::size_t start = 0; start < sound.left.size(); start += length) {
            const auto count = std::min(length, sound.left.size() - start);
            echo->setControls(busy);
            echo->process(std::span(sound.left).subspan(start, count),
                          std::span(sound.right).subspan(start, count));
        }
        return sound;
    };
    const auto reference = play(24000);
    for (const std::size_t length : {1u, 17u, 512u}) {
        const auto sound = play(length);
        CHECK(sound.left == reference.left);
        CHECK(sound.right == reference.right);
    }
}

TEST_CASE("switched off and on again, the echo has forgotten everything") {
    const auto echo = makeEcho(busy);
    Sound sound(24000);
    burst(sound);
    echo->process(sound.left, sound.right);
    auto off = busy;
    off.on = false;
    echo->setControls(off);
    Sound rest(24000);
    echo->process(rest.left, rest.right);
    CHECK(loudest(std::span(rest.left).subspan(12000)) == 0.0f);
    echo->setControls(busy);
    Sound again(24000);
    echo->process(again.left, again.right);
    CHECK(loudest(again.left) == 0.0f);
}
