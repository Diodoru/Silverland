#include "silverland/dsp/TapeEcho.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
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

TEST_CASE("the echo dies at nine and holds at ten") {
    const auto after = [](float feedback) {
        const auto echo =
            makeEcho({.on = true, .milliseconds = 100.0f, .feedback = feedback, .mix = 10.0f});
        Sound sound(480000);
        burst(sound);
        echo->process(sound.left, sound.right);
        return loudest(std::span(sound.left).last(9600)) /
               loudest(std::span(sound.left).subspan(4800, 4800));
    };
    CHECK(after(9.0f) < 0.1f);
    CHECK(after(10.0f) > 0.5f);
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

namespace {

std::vector<float> tone(double hertz, float level, std::size_t length) {
    std::vector<float> samples(length);
    for (std::size_t i = 0; i < length; ++i)
        samples[i] = level * static_cast<float>(std::sin(2 * std::numbers::pi * hertz *
                                                         static_cast<double>(i) / 48000));
    return samples;
}

/// Level of one frequency over the last half second.
double levelOf(const std::vector<float>& samples, double hertz) {
    double real = 0.0;
    double imaginary = 0.0;
    for (std::size_t i = samples.size() - 24000; i < samples.size(); ++i) {
        const double angle = 2 * std::numbers::pi * hertz * static_cast<double>(i) / 48000;
        real += static_cast<double>(samples[i]) * std::cos(angle);
        imaginary += static_cast<double>(samples[i]) * std::sin(angle);
    }
    return std::hypot(real, imaginary) / 12000;
}

/// The echo alone, without the guitar.
std::vector<float> repeatsOf(EchoControls controls, double hertz, float level = 0.3f) {
    controls.on = true;
    controls.milliseconds = 100.0f;
    controls.feedback = 0.0f;
    controls.modulation = 0.0f;
    controls.mix = 10.0f;
    const auto echo = makeEcho(controls);
    auto left = tone(hertz, level, 48000);
    auto right = left;
    echo->process(left, right);
    return left;
}

} // namespace

// A click is a sudden bend of the wave: its second difference. The tone alone makes 0.0002.
TEST_CASE("no control of the echo clicks, even when a preset makes it jump") {
    constexpr EchoControls base{
        .on = true, .milliseconds = 300.0f, .modulation = 0.0f, .mix = 5.0f};
    std::vector<EchoControls> others(13, base);
    others[0].mode = EchoMode::twoHeads;
    others[1].mode = EchoMode::pingPong;
    others[2].feedback = 9.0f;
    others[3].drive = 10.0f;
    others[4].bass = 0.0f;
    others[5].treble = 0.0f;
    others[6].treble = 10.0f;
    others[7].width = 10.0f;
    others[8].width = 0.0f;
    others[9].mix = 10.0f;
    others[10].on = false;
    others[11].modulation = 10.0f;
    others[12].milliseconds = 700.0f;
    for (std::size_t i = 0; i < others.size(); ++i)
        for (const bool isBack : {false, true}) {
            CAPTURE(i, isBack);
            const auto echo = makeEcho(isBack ? others[i] : base);
            auto left = tone(220.0, 0.2f, 96000);
            auto right = left;
            echo->process(std::span(left).first(48000), std::span(right).first(48000));
            echo->setControls(isBack ? base : others[i]);
            echo->process(std::span(left).subspan(48000), std::span(right).subspan(48000));
            float sharpest = 0.0f;
            for (const auto* side : {&left, &right})
                for (std::size_t k = 47990; k < side->size(); ++k)
                    sharpest = std::max(sharpest,
                                        std::abs((*side)[k] - 2 * (*side)[k - 1] + (*side)[k - 2]));
            CHECK(sharpest < 0.006f);
        }
}

TEST_CASE("each knob of the echo does what its name says") {
    // Drive: the third harmonic of a firm note.
    const auto harmonic = [](float drive) {
        const auto sound = repeatsOf({.drive = drive}, 200.0, 0.5f);
        return levelOf(sound, 600.0) / levelOf(sound, 200.0);
    };
    CHECK(harmonic(10.0f) > 3 * harmonic(0.0f));
    CHECK(levelOf(repeatsOf({.bass = 10.0f}, 80.0), 80.0) >
          2 * levelOf(repeatsOf({.bass = 0.0f}, 80.0), 80.0));
    CHECK(levelOf(repeatsOf({.treble = 10.0f}, 5000.0), 5000.0) >
          4 * levelOf(repeatsOf({.treble = 0.0f}, 5000.0), 5000.0));

    // Width: closed, both sides are the same. Open, one is late.
    const auto difference = [](float width) {
        const auto echo = makeEcho(
            {.on = true, .milliseconds = 100.0f, .modulation = 0.0f, .width = width, .mix = 5.0f});
        Sound sound(24000);
        burst(sound);
        echo->process(sound.left, sound.right);
        float largest = 0.0f;
        for (std::size_t i = 0; i < sound.left.size(); ++i)
            largest = std::max(largest, std::abs(sound.left[i] - sound.right[i]));
        return largest;
    };
    CHECK(difference(0.0f) == 0.0f);
    CHECK(difference(10.0f) > 0.05f);
}

TEST_CASE("the second head plays the dotted note, before the first") {
    const auto echo = makeEcho({.on = true,
                                .mode = EchoMode::twoHeads,
                                .milliseconds = 400.0f,
                                .feedback = 0.0f,
                                .modulation = 0.0f,
                                .width = 10.0f,
                                .mix = 5.0f});
    Sound sound(24000);
    sound.left[0] = sound.right[0] = 0.5f;
    echo->process(sound.left, sound.right);
    const auto timeOfTheRepeat = [](const std::vector<float>& side) {
        const auto late = std::span(side).subspan(4800);
        const auto top =
            std::ranges::max_element(late, {}, [](float sample) { return std::abs(sample); });
        return 100 + static_cast<double>(top - late.begin()) / 48;
    };
    CHECK_THAT(timeOfTheRepeat(sound.left), WithinAbs(400.0, 1.0));
    CHECK_THAT(timeOfTheRepeat(sound.right), WithinAbs(300.0, 1.0));
}

TEST_CASE("the wow of the tape bends the pitch, and stays musical") {
    const auto echo = makeEcho(
        {.on = true, .milliseconds = 100.0f, .feedback = 0.0f, .modulation = 10.0f, .mix = 10.0f});
    auto left = tone(1000.0, 0.2f, 144000);
    auto right = left;
    echo->process(left, right);
    // The pitch, from the time between two rises through zero, ten periods apart.
    std::vector<double> rises;
    for (std::size_t i = 24000; i < left.size(); ++i)
        if (left[i - 1] < 0 && left[i] >= 0)
            rises.push_back(static_cast<double>(i) -
                            static_cast<double>(left[i]) /
                                static_cast<double>(left[i] - left[i - 1]));
    double deepest = 0.0;
    for (std::size_t i = 10; i < rises.size(); ++i)
        deepest = std::max(deepest, std::abs(480 / (rises[i] - rises[i - 10]) - 1));
    CHECK(deepest > 0.007);
    CHECK(deepest < 0.02); // a third of a semitone
}

TEST_CASE("switched on, the echo starts at its new time at once") {
    auto controls = busy;
    controls.on = false;
    controls.mode = EchoMode::single;
    controls.modulation = 0.0f;
    controls.milliseconds = 1200.0f;
    const auto echo = makeEcho(controls);
    Sound before(4800);
    echo->process(before.left, before.right);
    controls.on = true;
    controls.milliseconds = 115.0f;
    echo->setControls(controls);
    const auto late = [&] {
        Sound sound(24000);
        burst(sound);
        echo->process(sound.left, sound.right);
        return sound;
    }();
    CHECK(loudest(std::span(late.left).subspan(600, 4800)) < 1.0e-6f);
    CHECK(loudest(std::span(late.left).subspan(5520, 600)) > 0.01f);
}

TEST_CASE("a value that is not a number leaves the echo with a reset") {
    const auto echo = makeEcho(busy);
    Sound sound(4800);
    sound.left[100] = std::numeric_limits<float>::quiet_NaN();
    echo->process(sound.left, sound.right);
    echo->reset();
    Sound after(48000);
    burst(after);
    const auto fresh = makeEcho(busy);
    Sound reference(48000);
    burst(reference);
    echo->process(after.left, after.right);
    fresh->process(reference.left, reference.right);
    CHECK(after.left == reference.left);
    CHECK(after.right == reference.right);
}
