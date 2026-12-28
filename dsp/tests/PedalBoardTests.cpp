#include "silverland/dsp/Amplifier.h"
#include "silverland/dsp/PedalBoard.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <random>
#include <span>
#include <vector>

using namespace silverland;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double rate = 48000.0;

std::unique_ptr<PedalBoard> makeBoard(const PedalControls& controls, double sampleRate = rate) {
    auto board = std::make_unique<PedalBoard>();
    board->setControls(controls);
    board->prepare(sampleRate);
    return board;
}

/// A sine, in volts at the jack.
std::vector<float> sine(double hertz, double volts, double seconds, double sampleRate = rate) {
    std::vector<float> samples(static_cast<std::size_t>(seconds * sampleRate));
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] = static_cast<float>(
            volts / Amplifier::inputVolts *
            std::sin(2 * std::numbers::pi * hertz * static_cast<double>(i) / sampleRate));
    return samples;
}

std::vector<float> through(const PedalControls& controls, std::vector<float> samples,
                           double sampleRate = rate) {
    makeBoard(controls, sampleRate)->process(samples);
    return samples;
}

/// Level of one frequency over the second half, in volts.
double levelAt(const std::vector<float>& samples, double hertz, double sampleRate = rate) {
    const std::size_t start = samples.size() / 2;
    const auto length = static_cast<double>(samples.size() - start);
    double real = 0.0;
    double imaginary = 0.0;
    for (std::size_t i = start; i < samples.size(); ++i) {
        const double angle = 2 * std::numbers::pi * hertz * static_cast<double>(i) / sampleRate;
        const double window =
            1 - std::cos(2 * std::numbers::pi * static_cast<double>(i - start) / length);
        real += window * static_cast<double>(samples[i]) * std::cos(angle);
        imaginary += window * static_cast<double>(samples[i]) * std::sin(angle);
    }
    return 2 * std::hypot(real, imaginary) / length * Amplifier::inputVolts;
}

double decibels(double ratio) {
    return 20 * std::log10(ratio);
}

/// Output level over input level at a frequency, small enough for everything to be straight.
double gainAt(const PedalControls& controls, double hertz, double sampleRate = rate) {
    return decibels(levelAt(through(controls, sine(hertz, 0.001, 1.0, sampleRate), sampleRate),
                            hertz, sampleRate) /
                    0.001);
}

double distortion(const PedalControls& controls, double volts) {
    const auto sound = through(controls, sine(220.0, volts, 1.0));
    double sum = 0.0;
    for (int h = 2; h < 12; ++h)
        sum += std::pow(levelAt(sound, 220.0 * h), 2);
    return std::sqrt(sum) / levelAt(sound, 220.0);
}

float loudest(std::span<const float> samples) {
    float peak = 0.0f;
    for (const float sample : samples)
        peak = std::max(peak, std::abs(sample));
    return peak;
}

PedalControls compressor(float output, float sensitivity) {
    return {.compressor = {.on = true, .output = output, .sensitivity = sensitivity}};
}
PedalControls overdrive(OverdriveControls controls) {
    controls.on = true;
    return {.overdrive = controls};
}
PedalControls fuzz(float volume, float amount) {
    return {.fuzz = {.on = true, .volume = volume, .fuzz = amount}};
}
PedalControls chorus(float speed, float depth) {
    return {.chorus = {.on = true, .rate = speed, .depth = depth}};
}
PedalControls everything() {
    return {.compressor = {.on = true},
            .overdrive = {.on = true},
            .fuzz = {.on = true},
            .chorus = {.on = true}};
}

} // namespace

TEST_CASE("pedals that are off change nothing, not even one bit") {
    const auto guitar = sine(330.0, 0.3, 0.1);
    CHECK(through({}, guitar) == guitar);

    // The same once they have been used and switched off.
    const auto board = makeBoard(everything());
    auto note = guitar;
    board->process(note);
    board->setControls({});
    std::vector<float> rest(24000, 0.0f);
    board->process(rest);
    auto after = guitar;
    board->process(after);
    CHECK(after == guitar);
}

TEST_CASE("the compressor evens out the notes, soft ones first") {
    const auto level = [](const PedalControls& controls, double volts) {
        return decibels(levelAt(through(controls, sine(220.0, volts, 1.0)), 220.0));
    };
    const auto controls = compressor(5.0f, 5.0f);
    // Four times louder at the guitar, less than one decibel louder at the output.
    CHECK(level(controls, 0.4) - level(controls, 0.1) < 1.0);
    // At the lowest sensitivity a soft note goes through as it is.
    const auto least = compressor(5.0f, 0.0f);
    CHECK_THAT(level(least, 0.02) - level(least, 0.01), WithinAbs(6.0, 0.5));
    CHECK(level(compressor(5.0f, 10.0f), 0.005) > level(least, 0.005) + 20);
    CHECK(level(compressor(10.0f, 5.0f), 0.1) > level(controls, 0.1) + 6);
}

TEST_CASE("the compressor hears both halves of the wave, and keeps the highs") {
    // Narrow pulses, up or down: a single rectifier would only hear one kind.
    const auto level = [](float sign) {
        std::vector<float> pulses(96000, 0.0f);
        for (std::size_t i = 0; i < pulses.size(); ++i)
            if (i % 218 < 24)
                pulses[i] = sign * 0.07f;
        const auto sound = through(compressor(5.0f, 5.0f), pulses);
        double sum = 0.0;
        for (std::size_t i = 48000; i < sound.size(); ++i)
            sum += static_cast<double>(sound[i]) * static_cast<double>(sound[i]);
        return 10 * std::log10(sum);
    };
    CHECK_THAT(level(1.0f), WithinAbs(level(-1.0f), 1.0));
    const auto controls = compressor(5.0f, 0.0f);
    CHECK_THAT(gainAt(controls, 4000.0), WithinAbs(gainAt(controls, 500.0), 2.0));
}

TEST_CASE("the compressor lets a note ring, and breathes again after a loud one") {
    auto note = sine(220.0, 0.3, 2.0);
    for (std::size_t i = 0; i < note.size(); ++i)
        note[i] *= static_cast<float>(std::exp(-3.0 * static_cast<double>(i) / rate));
    const auto fall = [](const std::vector<float>& samples) {
        return decibels(static_cast<double>(loudest(std::span(samples).subspan(9600, 2400)) /
                                            loudest(std::span(samples).subspan(48000, 2400))));
    };
    CHECK(fall(note) > 20.0);
    CHECK(fall(through(compressor(5.0f, 7.0f), note)) < 8.0);

    // A soft note right after a loud one is held down, and has come back two seconds later.
    auto phrase = sine(220.0, 0.005, 3.0);
    const auto loud = sine(220.0, 0.4, 0.3);
    std::ranges::copy(loud, phrase.begin());
    const auto played = through(compressor(5.0f, 6.0f), phrase);
    CHECK(loudest(std::span(played).last(4800)) >
          1.8f * loudest(std::span(played).subspan(16800, 2400)));
}

TEST_CASE("the compressor lets the pick through, then holds the note") {
    const auto played = through(compressor(5.0f, 5.0f), sine(220.0, 0.4, 0.5));
    const auto at = [&](double seconds) {
        return loudest(std::span(played).subspan(static_cast<std::size_t>(seconds * rate), 480));
    };
    CAPTURE(at(0.0), at(0.01), at(0.02), at(0.04), at(0.4));
    CHECK(at(0.0) > 3 * at(0.4));     // it snaps
    CHECK(at(0.04) < 1.5f * at(0.4)); // and has settled 40 ms later
}

TEST_CASE("each knob of the overdrive does what its name says") {
    CHECK(distortion(overdrive({.drive = 1.0f}), 0.05) < 0.01);
    CHECK(distortion(overdrive({.drive = 8.0f}), 0.05) > 0.15);
    CHECK(gainAt(overdrive({.tone = 10.0f}), 3000.0) >
          gainAt(overdrive({.tone = 0.0f}), 3000.0) + 15);
    CHECK_THAT(gainAt(overdrive({.tone = 10.0f}), 100.0),
               WithinAbs(gainAt(overdrive({.tone = 0.0f}), 100.0), 4.0));
    CHECK(gainAt(overdrive({.accent = 10.0f}), 1500.0) >
          gainAt(overdrive({.accent = 0.0f}), 1500.0) + 6);
    CHECK(gainAt(overdrive({.level = 10.0f}), 500.0) >
          gainAt(overdrive({.level = 5.0f}), 500.0) + 12);
    // Jazz takes the highs away and leaves the lows.
    CHECK(gainAt(overdrive({.rock = false}), 4000.0) <
          gainAt(overdrive({.rock = true}), 4000.0) - 4);
    CHECK_THAT(gainAt(overdrive({.rock = false}), 150.0),
               WithinAbs(gainAt(overdrive({.rock = true}), 150.0), 0.5));
    // A mid hump, as every pedal of this family.
    CHECK(gainAt(overdrive({}), 800.0) > gainAt(overdrive({}), 100.0) + 6);
    CHECK(gainAt(overdrive({}), 800.0) > gainAt(overdrive({}), 6000.0) + 6);
}

TEST_CASE("the single diode of the overdrive rounds one half of the wave only") {
    const auto evenHarmonic = [](float accent) {
        const auto sound = through(overdrive({.drive = 3.0f, .accent = accent}), sine(220, 0.1, 1));
        return levelAt(sound, 440.0) / levelAt(sound, 220.0);
    };
    CHECK(evenHarmonic(10.0f) > 0.05);
    CHECK(evenHarmonic(0.0f) < 0.001);
}

TEST_CASE("the fuzz rests where the pair of germanium transistors does") {
    // The first collector sits low and the second one near half of the battery.
    const Fuzz pedal;
    CHECK(pedal.bias()[1] > 0.4);
    CHECK(pedal.bias()[1] < 1.6);
    CHECK(pedal.bias()[3] > 4.0);
    CHECK(pedal.bias()[3] < 6.0);

    std::vector<float> silence(48000, 0.0f);
    CHECK(loudest(through(fuzz(10.0f, 10.0f), silence)) < 1.0e-5f);
}

TEST_CASE("the fuzz squares a firm note, and cleans up when the guitar is turned down") {
    CHECK(distortion(fuzz(8.0f, 10.0f), 0.1) > 0.35);
    CHECK(distortion(fuzz(8.0f, 5.0f), 0.005) < 0.03);
    CHECK(distortion(fuzz(8.0f, 0.0f), 0.1) < distortion(fuzz(8.0f, 10.0f), 0.1));
    CHECK(gainAt(fuzz(8.0f, 10.0f), 400.0) > gainAt(fuzz(8.0f, 0.0f), 400.0) + 15);
    CHECK(gainAt(fuzz(10.0f, 5.0f), 400.0) > gainAt(fuzz(4.0f, 5.0f), 400.0) + 10);
}

TEST_CASE("the transistors of the fuzz are the right way up") {
    // They were PNP: when the guitar pulls their base up they let go, and the output falls. Played
    // firmly, the taller side of the wave is the lower one. The cubes keep its sign.
    double cubes = 0.0;
    double squares = 0.0;
    for (const float sample : through(fuzz(10.0f, 5.0f), sine(220.0, 0.3, 0.5))) {
        const auto value = static_cast<double>(sample);
        cubes += value * value * value;
        squares += value * value;
    }
    CAPTURE(cubes / std::pow(squares, 1.5));
    CHECK(cubes < 0.0);
}

TEST_CASE("the fuzz hears the pickup itself when nothing stands in between") {
    Fuzz pedal;
    const auto gain = [&](double hertz, bool isFirst) {
        pedal.setControls({.on = true, .volume = 10.0f, .fuzz = 3.0f}, isFirst);
        pedal.prepare(4 * rate);
        double real = 0.0;
        double imaginary = 0.0;
        for (int i = 0; i < 96000; ++i) {
            const double angle = 2 * std::numbers::pi * hertz * i / (4 * rate);
            const double played = pedal.process(0.0005 * std::sin(angle));
            if (i >= 48000) {
                real += played * std::cos(angle);
                imaginary += played * std::sin(angle);
            }
        }
        return decibels(std::hypot(real, imaginary));
    };
    // The coil of the pickup holds the highs back in front of such a low input.
    const double behindAPedal = gain(200.0, false) - gain(3000.0, false);
    CHECK(gain(200.0, true) - gain(3000.0, true) > behindAPedal + 4);
}

TEST_CASE("the chorus adds a copy of the guitar, a few milliseconds late") {
    std::vector<float> pick(4800, 0.0f);
    pick[0] = 0.01f;
    const auto sound = through(chorus(3.0f, 0.0f), pick);
    CHECK_THAT(sound[0], WithinAbs(0.01, 1.0e-4)); // the guitar itself
    const auto late = std::span(sound).subspan(48);
    const auto top =
        std::ranges::max_element(late, {}, [](float sample) { return std::abs(sample); });
    const double milliseconds = 1 + static_cast<double>(top - late.begin()) / 48;
    CHECK(milliseconds > 5.0);
    CHECK(milliseconds < 8.0);
}

TEST_CASE("the rate and the depth of the chorus are those of its knobs") {
    // The copy alone: what the pedal adds. Its pitch goes up, then down, at the speed of the knob.
    const auto changesOfPitch = [](float speed, float depth) {
        const auto guitar = sine(1000.0, 0.05, 4.0);
        auto sound = through(chorus(speed, depth), guitar);
        for (std::size_t i = 0; i < sound.size(); ++i)
            sound[i] -= guitar[i];
        std::vector<double> rises;
        for (std::size_t i = 4800; i < sound.size(); ++i)
            if (sound[i - 1] < 0 && sound[i] >= 0)
                rises.push_back(static_cast<double>(i) -
                                static_cast<double>(sound[i] / (sound[i] - sound[i - 1])));
        int changes = 0;
        double deepest = 0.0;
        double former = 0.0;
        for (std::size_t i = 40; i < rises.size(); i += 10) {
            const double bend = 1920 / (rises[i] - rises[i - 40]) - 1;
            deepest = std::max(deepest, std::abs(bend));
            if (std::abs(bend) > 0.0005) {
                changes += former * bend < 0 ? 1 : 0;
                former = bend;
            }
        }
        return std::pair{changes, deepest};
    };
    CHECK(changesOfPitch(5.0f, 0.0f).second < 0.0003);
    const auto [fast, deep] = changesOfPitch(10.0f, 10.0f);
    CHECK(fast >= 24); // 3.5 Hz, twice per turn, over 3.9 s
    CHECK(fast <= 29);
    CHECK(deep > 0.02);
    CHECK(deep < 0.05); // less than a semitone
    CHECK(changesOfPitch(0.0f, 10.0f).first <= 4);
}

TEST_CASE("the pedals stand in the order of the signal") {
    // A compressor in front holds a loud guitar down before the overdrive; after it, it could not.
    PedalControls both = overdrive({.drive = 2.0f});
    const double alone = distortion(both, 0.6);
    both.compressor = {.on = true, .output = 2.0f, .sensitivity = 3.0f};
    CHECK(distortion(both, 0.6) < alone);

    // The fuzz comes after the overdrive: it never gives more than its own small output, whatever
    // is thrown at it.
    PedalControls pushed = overdrive({.drive = 5.0f, .level = 10.0f});
    CHECK(static_cast<double>(loudest(through(pushed, sine(220.0, 0.2, 0.5)))) *
              Amplifier::inputVolts >
          2.0);
    pushed.fuzz = {.on = true, .volume = 10.0f, .fuzz = 7.0f};
    CHECK(static_cast<double>(loudest(through(pushed, sine(220.0, 0.2, 0.5)))) *
              Amplifier::inputVolts <
          0.8);

    // The chorus comes last: it moves the harmonics of the fuzz.
    PedalControls last = fuzz(8.0f, 8.0f);
    last.chorus = {.on = true, .rate = 10.0f, .depth = 10.0f};
    const auto moved = through(last, sine(220.0, 0.1, 1.0));
    const auto still = through(fuzz(8.0f, 8.0f), sine(220.0, 0.1, 1.0));
    CHECK(levelAt(moved, 2200.0 + 40.0) > 3 * levelAt(still, 2200.0 + 40.0));
}

// A step larger than the wave has with either setting is a click.
TEST_CASE("a footswitch or a knob does not click, wherever the wave is") {
    PedalControls turned = everything();
    turned.compressor.output = 8.0f;
    turned.overdrive.accent = 9.0f;
    turned.overdrive.tone = 1.0f;
    turned.fuzz.fuzz = 1.0f;
    turned.chorus.depth = 10.0f;
    struct Move {
        PedalControls from, to;
    };
    const Move move = GENERATE_COPY(
        Move{{}, compressor(3.0f, 5.0f)}, Move{{}, overdrive({})}, Move{{}, fuzz(6.0f, 7.0f)},
        Move{{}, chorus(3.0f, 5.0f)}, Move{{}, everything()},
        Move{overdrive({.drive = 2.0f, .accent = 0.0f}),
             overdrive({.drive = 2.0f, .accent = 10.0f, .rock = false})},
        Move{overdrive({.level = 1.0f}), overdrive({.level = 8.0f})},
        Move{fuzz(6.0f, 2.0f), fuzz(6.0f, 9.0f)}, Move{fuzz(2.0f, 6.0f), fuzz(9.0f, 6.0f)},
        Move{everything(), turned});
    const auto largestStep = [](std::span<const float> samples) {
        float largest = 0.0f;
        for (std::size_t i = 1; i < samples.size(); ++i)
            largest = std::max(largest, std::abs(samples[i] - samples[i - 1]));
        return largest;
    };
    for (const bool isBack : {false, true})
        for (const std::size_t phase : {0u, 109u, 218u}) { // a period lasts 436 samples
            CAPTURE(isBack, phase);
            const auto board = makeBoard(isBack ? move.to : move.from);
            auto samples = sine(110.0, 0.05, 0.8);
            const std::span all(samples);
            const std::size_t moment = 24000 + phase;
            board->process(all.first(moment));
            const float before = largestStep(all.subspan(14400, 9600));
            board->setControls(isBack ? move.from : move.to);
            board->process(all.subspan(moment));
            const float settled = largestStep(all.last(9600));
            CHECK(largestStep(all.subspan(moment - 10)) < 3.5f * std::max(before, settled));
        }
}

TEST_CASE("the chorus comes in without a click, though its delay is empty") {
    // The copy comes out of the delay a few milliseconds after the footswitch: listen to it alone.
    for (const std::size_t phase : {0u, 146u, 292u}) {
        const auto guitar = sine(82.4, 0.2, 0.5);
        auto sound = guitar;
        const std::span all(sound);
        const auto board = makeBoard({});
        board->process(all.first(9600 + phase));
        board->setControls(chorus(3.0f, 0.0f));
        board->process(all.subspan(9600 + phase));
        float early = 0.0f;
        float later = 0.0f;
        for (std::size_t i = 9600; i < sound.size(); ++i) {
            const float step = std::abs((sound[i] - guitar[i]) - (sound[i - 1] - guitar[i - 1]));
            float& largest = i < 14400 ? early : later;
            largest = std::max(largest, step);
        }
        CAPTURE(phase);
        CHECK(early < 1.5f * later);
    }
}

TEST_CASE("the pedals do not care about the length of the blocks") {
    const auto play = [](std::size_t length) {
        const auto board = makeBoard(everything());
        auto samples = sine(330.0, 0.2, 0.2);
        for (std::size_t start = 0; start < samples.size(); start += length) {
            if (start == 4800)
                board->setControls(overdrive({.drive = 8.0f, .tone = 2.0f}));
            board->process(std::span(samples).subspan(start, length));
        }
        return samples;
    };
    const auto reference = play(4800);
    CHECK(play(1) == reference);
    CHECK(play(150) == reference);
}

TEST_CASE("the pedals sound the same at every sample rate, softly and loudly") {
    const double other = GENERATE(44100.0, 96000.0, 192000.0);
    CAPTURE(other);
    for (const auto& controls :
         {compressor(5.0f, 3.0f), overdrive({}), fuzz(8.0f, 5.0f), chorus(0.0f, 0.0f)})
        for (const double hertz : {100.0, 1000.0, 4000.0}) {
            CAPTURE(hertz);
            CHECK_THAT(gainAt(controls, hertz, other), WithinAbs(gainAt(controls, hertz), 0.5));
        }
    // The harmonics of a high and firm note.
    for (const auto& controls :
         {compressor(5.0f, 5.0f), overdrive({.drive = 7.0f}), fuzz(8.0f, 10.0f)}) {
        const auto here = through(controls, sine(1000.0, 0.3, 0.6));
        const auto there = through(controls, sine(1000.0, 0.3, 0.6, other), other);
        for (const double hertz : {1000.0, 2000.0, 3000.0, 5000.0}) {
            const double expected = levelAt(here, hertz);
            if (expected < 0.003)
                continue;
            CAPTURE(hertz);
            CHECK_THAT(decibels(levelAt(there, hertz, other) / expected), WithinAbs(0.0, 1.0));
        }
    }
}

TEST_CASE("the two transistors of the fuzz are solved, whatever is played") {
    const double amount = GENERATE(0.0, 5.0, 7.0, 10.0);
    const double hertz = GENERATE(82.4, 330.0, 1240.0);
    const double volts = GENERATE(0.03, 0.3, 1.0);
    const bool isFirst = GENERATE(true, false);
    CAPTURE(amount, hertz, volts, isFirst);
    Fuzz pedal;
    pedal.setControls({.on = true, .volume = 10.0f, .fuzz = static_cast<float>(amount)}, isFirst);
    pedal.prepare(4 * rate);
    int unsettled = 0;
    double lowest = 9.0;
    double highest = 0.0;
    for (int i = 0; i < 24000; ++i) {
        const double played = pedal.process(
            volts * std::sin(2 * std::numbers::pi * hertz * static_cast<double>(i) / (4 * rate)));
        CHECK_FALSE(std::isnan(played));
        unsettled += pedal.isSettled() ? 0 : 1;
        lowest = std::min(lowest, pedal.nodes()[3]);
        highest = std::max(highest, pedal.nodes()[3]);
    }
    CHECK(unsettled == 0);
    // The collector stays between its saturation and the battery, or a little above: its own
    // capacitance pushes it there when the base moves fast.
    CHECK(lowest > -0.3);
    CHECK(highest < 11.0);
}

TEST_CASE("the fuzz does not add notes that are not in the sound") {
    // Everything that is not a harmonic of a high and firm note comes from the calculation.
    const double hertz = 1240.0;
    const auto sound = through(fuzz(10.0f, 10.0f), sine(hertz, 0.2, 1.0));
    double harmonics = 0.0;
    for (int h = 1; h * hertz < 24000; ++h)
        harmonics += std::pow(levelAt(sound, h * hertz), 2) / 2;
    double total = 0.0;
    double weight = 0.0;
    const std::size_t start = sound.size() / 2;
    for (std::size_t i = start; i < sound.size(); ++i) {
        const double window = 1 - std::cos(2 * std::numbers::pi * static_cast<double>(i - start) /
                                           static_cast<double>(sound.size() - start));
        total += std::pow(window * static_cast<double>(sound[i]) * Amplifier::inputVolts, 2);
        weight += window * window;
    }
    total /= weight;
    CHECK(10 * std::log10(std::max(total - harmonics, 1.0e-12) / harmonics) < -35.0);
}

TEST_CASE("nothing the player does makes the pedals fail") {
    std::mt19937 random(11);
    std::uniform_real_distribution<float> knob(0.0f, 10.0f);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    const double sampleRate = GENERATE(44100.0, 192000.0);
    const auto board = makeBoard({}, sampleRate);
    std::vector<float> samples(256);
    const auto toggle = [&] { return knob(random) > 4.0f; };
    PedalControls controls;
    for (int block = 0; block < 600; ++block) {
        if (block % 12 == 0)
            controls = {.compressor = {toggle(), knob(random), knob(random)},
                        .overdrive = {toggle(), knob(random), knob(random), knob(random),
                                      knob(random), toggle()},
                        .fuzz = {toggle(), knob(random), knob(random)},
                        .chorus = {toggle(), knob(random), knob(random)}};
        board->setControls(controls);
        const float level =
            block % 3 == 0 ? 4.0f : 0.1f; // up to 17 V, with the trim at its highest
        for (float& sample : samples)
            sample = level * noise(random);
        board->process(samples);
        // In volts: the guitar itself, 17 V here, while a pedal fades in or out, and a little more.
        REQUIRE(std::ranges::all_of(samples, [](float x) {
            return static_cast<double>(std::abs(x)) * Amplifier::inputVolts < 22.0;
        }));
    }

    // They must still be pedals afterwards. Without the chorus, which is never twice at the same
    // place of its swing.
    controls = everything();
    controls.chorus.on = false;
    board->setControls(controls);
    std::vector<float> rest(static_cast<std::size_t>(4 * sampleRate), 0.0f);
    board->process(rest);
    CHECK(loudest(std::span(rest).last(4800)) < 1.0e-4f);
    auto survivor = sine(220.0, 0.1, 0.5, sampleRate);
    board->process(survivor);
    const auto reference = through(controls, sine(220.0, 0.1, 0.5, sampleRate), sampleRate);
    CHECK_THAT(
        decibels(levelAt(survivor, 220.0, sampleRate) / levelAt(reference, 220.0, sampleRate)),
        WithinAbs(0.0, 0.5));
}

TEST_CASE("a value that is not a number leaves the pedals with a reset") {
    const auto board = makeBoard(everything());
    std::vector<float> fault(480, 0.0f);
    fault[100] = std::numeric_limits<float>::quiet_NaN();
    board->process(fault);
    board->reset();
    auto after = sine(220.0, 0.1, 0.3);
    board->process(after);
    CHECK(after == through(everything(), sine(220.0, 0.1, 0.3)));
}

// A louder sound always seems better: a pedal must not win that way when it is switched on.
TEST_CASE("switched on as it comes, a pedal is about as loud as the guitar") {
    const auto loudness = [](const PedalControls& controls) {
        // Notes of 200 mV that die away, one after the other.
        std::vector<float> phrase;
        for (const double hertz : {110.0, 196.0, 329.6, 440.0}) {
            auto note = sine(hertz, 0.2, 0.5);
            for (std::size_t i = 0; i < note.size(); ++i)
                note[i] *= static_cast<float>(std::exp(-3.0 * static_cast<double>(i) / rate));
            phrase.insert(phrase.end(), note.begin(), note.end());
        }
        // What an amplifier makes of it, at the edge of its breakup.
        phrase = through(controls, phrase);
        Amplifier amplifier;
        amplifier.setControls({.gain = 5.5f});
        amplifier.prepare(rate);
        amplifier.process(phrase);
        double sum = 0.0;
        for (const float sample : phrase)
            sum += static_cast<double>(sample) * static_cast<double>(sample);
        return 10 * std::log10(sum);
    };
    const double guitar = loudness({});
    CHECK_THAT(loudness({.compressor = {.on = true}}), WithinAbs(guitar, 3.5));
    CHECK_THAT(loudness({.overdrive = {.on = true}}), WithinAbs(guitar, 3.5));
    CHECK_THAT(loudness({.fuzz = {.on = true}}), WithinAbs(guitar, 3.5));
    CHECK_THAT(loudness({.chorus = {.on = true}}), WithinAbs(guitar, 3.5));
}

// The voicing of the pedals (docs/adr/0008-pedales.md), as that of the amplifier: it waits for a
// verdict in docs/listening/journal.md. If this fails, a component has changed.
TEST_CASE("the voicing of the pedals has not moved") {
    struct Reference {
        const char* name;
        PedalControls controls;
        std::array<double, 3> gains;     // at 100 Hz, 800 Hz and 5 kHz, very softly, in dB
        std::array<double, 4> harmonics; // of 150 mV at 220 Hz, in dB above 1 V
    };
    const std::array<Reference, 5> references{{
        {"compressor",
         compressor(5.0f, 5.0f),
         {14.96, 15.80, 14.00},
         {-16.81, -68.74, -54.24, -87.33}},
        {"overdrive",
         overdrive({.drive = 5.0f, .level = 5.0f}),
         {9.82, 23.20, 11.35},
         {-4.25, -32.47, -16.32, -35.09}},
        {"jazz",
         overdrive({.drive = 9.0f, .accent = 9.0f, .tone = 8.0f, .rock = false}),
         {12.42, 30.26, 5.98},
         {-17.63, -41.85, -28.98, -43.36}},
        {"fuzz", fuzz(8.0f, 6.0f), {17.22, 11.84, -3.82}, {-17.72, -34.34, -28.13, -35.03}},
        {"chorus", chorus(0.0f, 0.0f), {-12.76, 5.99, -17.15}, {-16.84, -99.00, -87.40, -99.00}},
    }};
    for (const auto& [name, controls, gains, harmonics] : references) {
        CAPTURE(name);
        constexpr std::array<double, 3> places{100.0, 800.0, 5000.0};
        for (std::size_t i = 0; i < gains.size(); ++i) {
            CAPTURE(places[i]);
            CHECK_THAT(gainAt(controls, places[i]), WithinAbs(gains[i], 0.1));
        }
        const auto sound = through(controls, sine(220.0, 0.15, 1.0));
        for (std::size_t i = 0; i < harmonics.size(); ++i) {
            CAPTURE(i + 1);
            const double level = decibels(levelAt(sound, 220.0 * static_cast<double>(i + 1)));
            if (harmonics[i] > -70)
                CHECK_THAT(level, WithinAbs(harmonics[i], 0.2));
            else
                CHECK(level < -65);
        }
    }
}
