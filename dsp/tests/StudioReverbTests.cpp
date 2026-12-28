#include "silverland/dsp/StudioReverb.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <future>
#include <limits>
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

constexpr std::array modes{ReverbMode::room, ReverbMode::plate, ReverbMode::hall,
                           ReverbMode::shimmer, ReverbMode::spring};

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

/// Not the shimmer: its octave keeps feeding the tail, which lasts longer than the control says.
TEST_CASE("the tail lasts what the control says, at every rate") {
    const auto mode =
        GENERATE(ReverbMode::room, ReverbMode::plate, ReverbMode::hall, ReverbMode::spring);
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
        auto controls = open(mode, 2.0f);
        controls.highCutHertz = 1000.0f;
        const auto response = impulseResponse(controls, 2.0);
        return energy(response.left, 0.0, 0.03) / energy(response.left, 0.0, 2.0);
    };
    const double room = early(ReverbMode::room);
    const double plate = early(ReverbMode::plate);
    const double hall = early(ReverbMode::hall);
    const double shimmer = early(ReverbMode::shimmer);
    CAPTURE(room, plate, hall, shimmer);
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

namespace {

/// Energy of a sound at one frequency, over its last two seconds (Goertzel, Hann window).
double energyAt(const std::vector<float>& samples, double frequency) {
    constexpr std::size_t length = 96000;
    const double turn = 2 * std::numbers::pi * frequency / 48000;
    const double window = 2 * std::numbers::pi / static_cast<double>(length);
    double last = 0.0;
    double previous = 0.0;
    const std::size_t start = samples.size() - length;
    for (std::size_t i = 0; i < length; ++i) {
        const double weight = 0.5 - 0.5 * std::cos(window * static_cast<double>(i));
        const double next =
            weight * static_cast<double>(samples[start + i]) + 2 * std::cos(turn) * last - previous;
        previous = last;
        last = next;
    }
    return last * last + previous * previous - 2 * std::cos(turn) * last * previous;
}

/// Time to lose 60 dB around a frequency, seen through a filter steep enough to hide the others.
double decayAt(const std::vector<float>& response, double frequency) {
    std::vector<double> band(response.begin(), response.end());
    const double angle = 2 * std::numbers::pi * frequency / 48000;
    const double alpha = std::sin(angle) / 4;
    for (int pass = 0; pass < 4; ++pass) {
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        for (double& sample : band) {
            const double y =
                (alpha * (sample - x2) + 2 * std::cos(angle) * y1 - (1 - alpha) * y2) / (1 + alpha);
            x2 = x1;
            x1 = sample;
            y2 = y1;
            y1 = y;
            sample = y;
        }
    }
    const auto level = [&](double from) {
        double sum = 1.0e-300;
        for (auto i = static_cast<std::size_t>(from * 48000);
             i < static_cast<std::size_t>((from + 0.2) * 48000); ++i)
            sum += band[i] * band[i];
        return decibels(sum);
    };
    return 60 * 0.5 / (level(0.25) - level(0.75));
}

} // namespace

TEST_CASE("the octave of the shimmer is in tune, down to the low strings") {
    const double note = GENERATE(110.0, 196.0);
    CAPTURE(note);
    auto controls = open(ReverbMode::shimmer, 4.0f);
    const auto reverb = make(controls);
    Sound sound(4.0);
    for (std::size_t i = 0; i < sound.left.size(); ++i)
        sound.left[i] = sound.right[i] = static_cast<float>(
            0.2 * std::sin(2 * std::numbers::pi * note * static_cast<double>(i) / 48000));
    reverb->process(sound.left, sound.right);
    double inTune = 0.0;
    double around = 0.0;
    for (double f = 2 * note * std::exp2(-1.0 / 6); f < 2 * note * std::exp2(1.0 / 6); f += 0.5) {
        const double energyHere = energyAt(sound.left, f);
        around += energyHere;
        if (std::abs(1200 * std::log2(f / (2 * note))) < 15)
            inTune += energyHere;
    }
    CHECK(inTune > 0.7 * around);
}

TEST_CASE("the highs die sooner than the rest, less so on the plate") {
    const auto ratio = [](ReverbMode mode) {
        const auto response = impulseResponse(open(mode, 2.5f), 1.5);
        return decayAt(response.left, 4000) / decayAt(response.left, 500);
    };
    const double room = ratio(ReverbMode::room);
    const double plate = ratio(ReverbMode::plate);
    const double hall = ratio(ReverbMode::hall);
    CAPTURE(room, plate, hall);
    CHECK(room < 0.5);
    CHECK(hall < 0.55);
    CHECK(plate > 1.3 * room);
    CHECK(plate < 0.9);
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
    const double rate = GENERATE(44100.0, 96000.0);
    CAPTURE(rate);
    struct Tail {
        float peak = 0.0f;
        float rest = 0.0f;
    };
    const auto shake = [rate](ReverbMode mode) {
        const auto reverb = make(open(mode, 12.0f), rate);
        std::minstd_rand random(2);
        // Every tail has settled after 3 s. The shimmer outlives its fader: it needs 14 s to fade.
        Sound loud(6.0);
        for (std::size_t i = 0; i < loud.left.size(); ++i)
            loud.left[i] = loud.right[i] = static_cast<float>(random()) / 1073741823.5f - 1.0f;
        reverb->process(loud.left, loud.right);
        Sound rest(16.0);
        reverb->process(rest.left, rest.right);
        return Tail{loudest(loud.left), loudest(std::span(rest.left).last(48000))};
    };
    // Side by side: each one takes a while.
    std::vector<std::future<Tail>> tails;
    tails.reserve(modes.size());
    for (const auto mode : modes)
        tails.push_back(std::async(std::launch::async, shake, mode));
    for (std::size_t i = 0; i < modes.size(); ++i) {
        CAPTURE(modes[i]);
        const Tail tail = tails[i].get();
        CHECK(tail.peak < 6.0f);
        CHECK(tail.rest < 0.02f * tail.peak);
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

// A click is a sudden bend of the wave: its second difference. The tone alone makes 0.0002.
TEST_CASE("no control of the reverb clicks, even when a preset makes it jump") {
    constexpr ReverbControls base{.on = true, .mode = ReverbMode::plate, .mix = 3.0f};
    std::vector<ReverbControls> others(11, base);
    others[0].highCutHertz = 1000.0f;
    others[1].highCutHertz = 16000.0f;
    others[2].lowCutHertz = 1000.0f;
    others[3].lowCutHertz = 20.0f;
    others[4].decaySeconds = 0.3f;
    others[5].decaySeconds = 12.0f;
    others[6].preDelayMilliseconds = 250.0f;
    others[7].mode = ReverbMode::hall;
    others[8].on = false;
    others[9].mix = 10.0f;
    others[10].mode = ReverbMode::spring;
    for (std::size_t i = 0; i < others.size(); ++i)
        for (const bool isBack : {false, true}) {
            CAPTURE(i, isBack);
            const auto reverb = make(isBack ? others[i] : base);
            Sound sound(1.2);
            for (std::size_t k = 0; k < sound.left.size(); ++k)
                sound.left[k] = sound.right[k] = static_cast<float>(
                    0.2 * std::sin(2 * std::numbers::pi * 220 * static_cast<double>(k) / 48000));
            const std::span left(sound.left);
            const std::span right(sound.right);
            reverb->process(left.first(33600), right.first(33600));
            reverb->setControls(isBack ? base : others[i]);
            reverb->process(left.subspan(33600), right.subspan(33600));
            float sharpest = 0.0f;
            for (const auto side : {left, right})
                for (std::size_t k = 33590; k < side.size(); ++k)
                    sharpest =
                        std::max(sharpest, std::abs(side[k] - 2 * side[k - 1] + side[k - 2]));
            CHECK(sharpest < 0.004f);
        }
}

TEST_CASE("the decay answers while the tail rings") {
    const auto tail = [](float before, float after) {
        const auto reverb = make(open(ReverbMode::hall, before));
        Sound sound(1.5);
        sound.left[0] = sound.right[0] = 1.0f;
        const std::span left(sound.left);
        const std::span right(sound.right);
        reverb->process(left.first(12000), right.first(12000));
        reverb->setControls(open(ReverbMode::hall, after));
        reverb->process(left.subspan(12000), right.subspan(12000));
        return decibels(energy(sound.left, 1.0, 1.5));
    };
    const double kept = tail(4.0f, 4.0f);
    CHECK(tail(4.0f, 0.5f) < kept - 40);
    CHECK(tail(0.5f, 4.0f) > tail(0.5f, 0.5f) + 30);
}

TEST_CASE("the reverb waits for the pre-delay") {
    const auto mode = GENERATE(ReverbMode::plate, ReverbMode::spring);
    CAPTURE(mode);
    const auto start = [mode](float preDelay) {
        auto controls = open(mode, 2.0f);
        controls.preDelayMilliseconds = preDelay;
        const auto response = impulseResponse(controls, 0.5);
        const float threshold = 0.05f * loudest(std::span(response.left).subspan(1));
        std::size_t first = 1; // the sample 0 is the dry sound
        while (std::abs(response.left[first]) < threshold)
            ++first;
        return static_cast<double>(first) / 48;
    };
    const double none = start(0.0f);
    CHECK(none < 60.0);
    CHECK(std::abs(start(120.0f) - none - 120) < 1.0);
}

TEST_CASE("the reverb does not care about the blocks while its controls move") {
    const auto play = [](std::size_t length) {
        const auto reverb = make(open(ReverbMode::hall, 1.0f));
        Sound sound(0.6);
        for (std::size_t i = 0; i < 4800; ++i)
            sound.left[i] = sound.right[i] = 0.3f * std::sin(static_cast<float>(i) * 0.05f);
        for (std::size_t start = 0; start < sound.left.size(); start += length) {
            if (start == 9600)
                reverb->setControls(
                    {.on = true, .mode = ReverbMode::hall, .decaySeconds = 6.0f, .mix = 5.0f});
            reverb->process(std::span(sound.left).subspan(start, length),
                            std::span(sound.right).subspan(start, length));
        }
        return sound;
    };
    const auto reference = play(9600);
    for (const std::size_t length : {1u, 5u, 300u}) {
        const auto sound = play(length);
        CHECK(sound.left == reference.left);
        CHECK(sound.right == reference.right);
    }
}

TEST_CASE("a value that is not a number leaves the reverb with a reset") {
    const auto controls = open(ReverbMode::shimmer, 3.0f);
    const auto broken = make(controls);
    Sound fault(0.1);
    fault.left[100] = std::numeric_limits<float>::quiet_NaN();
    broken->process(fault.left, fault.right);
    broken->reset();
    const auto fresh = make(controls);
    Sound after(1.0);
    after.left[0] = after.right[0] = 1.0f;
    auto reference = after;
    broken->process(after.left, after.right);
    fresh->process(reference.left, reference.right);
    CHECK(after.left == reference.left);
    CHECK(after.right == reference.right);
}

TEST_CASE("the springs drip after a silence, and the fader sets how long they shake") {
    const auto response = impulseResponse(open(ReverbMode::spring, 2.5f), 1.5);
    // The time to travel along the first of them, then nothing before the return of the wave.
    CHECK(loudest(std::span(response.left).subspan(1, 1500)) == 0.0f);
    CHECK(loudest(std::span(response.left).subspan(1500, 2400)) > 0.01f);
    CHECK(decayAt(response.left, 3000) < 0.8 * decayAt(response.left, 500));

    const auto tail = [](float decay) {
        const auto sound = impulseResponse(open(ReverbMode::spring, decay), 1.5);
        return decibels(energy(sound.left, 1.0, 1.5));
    };
    CHECK(tail(6.0f) > tail(1.0f) + 25);
}

TEST_CASE("the springs hear both sides, and not the lows") {
    const auto play = [](double hertz, float left, float right) {
        const auto reverb = make(open(ReverbMode::spring, 2.5f));
        Sound sound(1.0);
        for (std::size_t i = 0; i < sound.left.size(); ++i) {
            const auto wave = static_cast<float>(
                0.1 * std::sin(2 * std::numbers::pi * hertz * static_cast<double>(i) / 48000));
            sound.left[i] = left * wave;
            sound.right[i] = right * wave;
        }
        reverb->process(sound.left, sound.right);
        return decibels(energy(sound.left, 0.2, 1.0) + energy(sound.right, 0.2, 1.0));
    };
    // The mix of `open` leaves nothing of the dry sound.
    CHECK(std::abs(play(500.0, 1.0f, 0.0f) - play(500.0, 0.0f, 1.0f)) < 0.1);
    CHECK(play(500.0, 0.0f, 1.0f) > -30.0);
    CHECK(play(50.0, 1.0f, 1.0f) < play(500.0, 1.0f, 1.0f) - 10);
}

TEST_CASE("whatever closes a reverb, nothing of its tail comes back") {
    const auto mode = GENERATE(ReverbMode::room, ReverbMode::plate, ReverbMode::hall,
                               ReverbMode::shimmer, ReverbMode::spring);
    const bool isSwitchedOff = GENERATE(true, false); // or another mode is chosen
    CAPTURE(mode, isSwitchedOff);
    const auto controls = open(mode, 8.0f);
    const auto reverb = make(controls);
    Sound note(0.5);
    for (std::size_t i = 0; i < note.left.size(); ++i)
        note.left[i] = note.right[i] = 0.3f * std::sin(static_cast<float>(i) * 0.06f);
    reverb->process(note.left, note.right);
    CHECK(loudest(std::span(note.left).last(4800)) > 0.01f);

    auto closed = controls;
    if (isSwitchedOff)
        closed.on = false;
    else
        closed.mode = mode == ReverbMode::hall ? ReverbMode::plate : ReverbMode::hall;
    reverb->setControls(closed);
    Sound rest(0.3);
    reverb->process(rest.left, rest.right);
    CHECK(loudest(std::span(rest.left).last(4800)) < 1.0e-6f);

    reverb->setControls(controls);
    Sound again(0.5);
    reverb->process(again.left, again.right);
    CHECK(loudest(again.left) < 1.0e-6f);
    CHECK(loudest(again.right) < 1.0e-6f);

    // And it is still a reverb.
    Sound later(0.5);
    later.left[0] = later.right[0] = 1.0f;
    reverb->process(later.left, later.right);
    CHECK(loudest(std::span(later.left).subspan(1)) > 0.01f);
}
