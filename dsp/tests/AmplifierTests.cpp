#include "silverland/dsp/Amplifier.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <limits>
#include <memory>
#include <numbers>
#include <random>
#include <span>
#include <utility>
#include <vector>

using namespace silverland;
using Catch::Matchers::WithinAbs;

namespace {

std::vector<float> sine(double frequency, double peakVolts, double seconds, double rate) {
    std::vector<float> samples(static_cast<std::size_t>(seconds * rate));
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] = static_cast<float>(
            peakVolts / Amplifier::inputVolts *
            std::sin(2 * std::numbers::pi * frequency * static_cast<double>(i) / rate));
    return samples;
}

/// Peak volts of the first harmonics at the loudspeaker, from index 1, once the bias has settled.
std::vector<double> harmonics(const AmplifierControls& controls, double frequency, double peakVolts,
                              double rate = 48000.0) {
    Amplifier amplifier;
    amplifier.setControls(controls);
    amplifier.prepare(rate);
    auto samples = sine(frequency, peakVolts, 0.6, rate);
    amplifier.process(samples);

    const auto length = static_cast<std::size_t>(rate / 10);
    std::vector<double> result(8);
    for (std::size_t h = 1; h < result.size(); ++h) {
        std::complex<double> sum;
        for (std::size_t i = samples.size() - length; i < samples.size(); ++i)
            sum += static_cast<double>(samples[i]) *
                   std::polar(1.0, -2 * std::numbers::pi * frequency * static_cast<double>(h * i) /
                                       rate);
        result[h] = 2 * std::abs(sum) / static_cast<double>(length) * Amplifier::outputVolts;
    }
    return result;
}

double gain(const AmplifierControls& controls, double frequency, double rate = 48000.0) {
    return 20 * std::log10(harmonics(controls, frequency, 0.001, rate)[1] / 0.001);
}

double distortion(const AmplifierControls& controls, double peakVolts) {
    const auto h = harmonics(controls, 220.0, peakVolts);
    double sum = 0.0;
    for (std::size_t i = 2; i < h.size(); ++i)
        sum += h[i] * h[i];
    return std::sqrt(sum) / h[1];
}

float largestStep(std::span<const float> samples) {
    float largest = 0.0f;
    for (std::size_t i = 1; i < samples.size(); ++i)
        largest = std::max(largest, std::abs(samples[i] - samples[i - 1]));
    return largest;
}

} // namespace

// Levels announced for a Deluxe Reverb with its knobs half way (docs/adr/0002-chaine-dsp.md). Our
// triode 3 is not loaded by a tremolo, so only the nodes before it are compared.
TEST_CASE("the preamplifier has the levels of an AB763") {
    Amplifier amplifier;
    amplifier.setControls({.master = 10.0f});
    amplifier.reset();
    auto samples = sine(1000.0, 0.037 * std::numbers::sqrt2, 0.5, 48000.0);

    double grid2 = 0.0;
    double plate2 = 0.0;
    double grid3 = 0.0;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        amplifier.process({&samples[i], 1});
        if (i < samples.size() - 4800)
            continue;
        const auto& nodes = amplifier.nodes();
        grid2 += nodes.grid2 * nodes.grid2 / 4800;
        plate2 += nodes.plate2 * nodes.plate2 / 4800;
        grid3 += nodes.grid3 * nodes.grid3 / 4800;
    }
    const auto decibels = [](double meanSquare, double volts) {
        return 10 * std::log10(meanSquare / (volts * volts));
    };
    CHECK_THAT(decibels(grid2, 0.047), WithinAbs(0.0, 3.0));
    CHECK_THAT(decibels(plate2, 2.7), WithinAbs(0.0, 3.0));
    CHECK_THAT(decibels(grid3, 0.115), WithinAbs(0.0, 3.0));
}

// The promise of docs/brief.md, for a firm attack of 200 mV and a light touch of 40 mV.
TEST_CASE("the volume goes from clean to crunch, and the touch decides in between") {
    const auto at = [](float volume, double peakVolts) {
        return distortion({.volume = volume}, peakVolts);
    };
    CHECK(at(3.0f, 0.2) < 0.02);
    CHECK(at(5.0f, 0.04) < 0.02);
    CHECK(at(5.0f, 0.2) > 0.05);
    CHECK(at(7.0f, 0.2) > 0.15);
    // Rolling the guitar back cleans the crunch: 30 mV is what is left of 200 with its volume
    // near 4.
    CHECK(at(7.0f, 0.03) < 0.02);
}

TEST_CASE("the dirty switches bring the crunch at a lower volume") {
    // The first one saturates the preamplifier, whatever the master.
    const AmplifierControls quiet{.volume = 4.0f, .master = 3.0f};
    auto preamp = quiet;
    preamp.dirtyPreamp = true;
    CHECK(distortion(quiet, 0.15) < 0.02);
    CHECK(distortion(preamp, 0.15) > 0.08);

    // The second one is about the power stage, so the master must let the signal reach it.
    const AmplifierControls loud{.volume = 4.0f, .master = 8.0f};
    auto power = loud;
    power.dirtyPower = true;
    CHECK(distortion(loud, 0.15) < 0.02);
    CHECK(distortion(power, 0.15) > 0.05);
}

TEST_CASE("every tone control moves the part of the sound that it names") {
    const AmplifierControls half;
    const auto change = [&](AmplifierControls controls, double frequency) {
        return gain(controls, frequency) - gain(half, frequency);
    };
    CHECK(change({.treble = 10.0f}, 4000.0) > 6.0);
    CHECK(change({.treble = 0.0f}, 4000.0) < -6.0);
    CHECK(change({.bass = 10.0f}, 80.0) > 2.0);
    CHECK(change({.bass = 0.0f}, 80.0) < -8.0);
    CHECK(change({.middle = 10.0f}, 500.0) > 2.0);
    CHECK(change({.middle = 0.0f}, 500.0) < -4.0);
    CHECK(change({.presence = 10.0f}, 4000.0) > 3.0);
    CHECK(change({.bright = true}, 4000.0) > 3.0);
    CHECK(change({.midBoost = true}, 500.0) > 3.0);
    CHECK(change({.deep = true}, 82.4) > 4.0); // the lowest note of a guitar
    CHECK(change({.volume = 0.0f}, 1000.0) < -60.0);
    CHECK(change({.master = 0.0f}, 1000.0) < -60.0);
}

TEST_CASE("the amplifier sounds the same at every sample rate") {
    const double rate = GENERATE(44100.0, 96000.0);
    for (const double frequency : {100.0, 1000.0, 4000.0, 10000.0}) {
        CAPTURE(rate, frequency);
        CHECK_THAT(gain({}, frequency, rate), WithinAbs(gain({}, frequency), 0.3));
    }
    CHECK_THAT(20 * std::log10(harmonics({.volume = 7.0f}, 220.0, 0.2, rate)[3] /
                               harmonics({.volume = 7.0f}, 220.0, 0.2)[3]),
               WithinAbs(0.0, 0.5));
}

TEST_CASE("silence stays silent, and the amplifier falls silent after the last note") {
    Amplifier amplifier;
    std::vector<float> samples(9600, 0.0f);
    amplifier.process(samples);
    CHECK(std::ranges::all_of(samples, [](float x) { return std::abs(x) < 1.0e-9f; }));

    amplifier.setControls({.volume = 10.0f, .master = 10.0f, .dirtyPreamp = true});
    auto note = sine(110.0, 1.0, 0.5, 48000.0);
    amplifier.process(note);
    std::vector<float> rest(96000, 0.0f);
    amplifier.process(rest);
    CHECK(std::abs(rest.back()) < 1.0e-6f); // -120 dBFS
}

TEST_CASE("moving a knob or a switch does not click") {
    // A click is a step much larger than the wave has with either setting: twice to four times for
    // those that were found. A volume that falls while the wave is at its top adds up to 0.4 by
    // itself.
    const AmplifierControls after = GENERATE(
        AmplifierControls{.volume = 9.0f}, AmplifierControls{.treble = 10.0f},
        AmplifierControls{.bass = 0.0f}, AmplifierControls{.master = 1.0f},
        AmplifierControls{.bright = true}, AmplifierControls{.midBoost = true},
        AmplifierControls{.deep = true}, AmplifierControls{.dirtyPreamp = true},
        AmplifierControls{.dirtyPower = true}, AmplifierControls{.reverb = 10.0f},
        AmplifierControls{.reverb = 5.0f, .dwell = 10.0f}, AmplifierControls{.sag = 10.0f});

    const auto settled = [](const AmplifierControls& controls) {
        Amplifier amplifier;
        amplifier.setControls(controls);
        amplifier.reset();
        auto samples = sine(110.0, 0.05, 0.4, 48000.0);
        amplifier.process(samples);
        return largestStep(std::span(samples).last(9600));
    };
    // The input crosses zero at the first of these moments, and is at its highest at the second.
    const std::size_t moment = GENERATE(14400, 14509);
    Amplifier amplifier;
    auto samples = sine(110.0, 0.05, 0.6, 48000.0);
    const std::span all(samples);
    amplifier.process(all.first(moment));
    amplifier.setControls(after);
    amplifier.process(all.subspan(moment));
    CHECK(largestStep(all.subspan(14000)) < 1.5f * std::max(settled({}), settled(after)));
}

TEST_CASE("a switch does not thump in the silence after a loud note") {
    // The grids have drawn current during the note, and charged every capacitor in their way.
    const AmplifierControls cranked{.volume = 8.5f, .master = 10.0f};
    auto after = cranked;
    const int changed = GENERATE(0, 1, 2, 3, 4);
    CAPTURE(changed);
    switch (changed) {
    case 0:
        after.bright = true;
        break;
    case 1:
        after.midBoost = true;
        break;
    case 2:
        after.deep = true;
        break;
    case 3:
        after.dirtyPreamp = true;
        break;
    default:
        after.dirtyPower = true;
    }
    Amplifier amplifier;
    amplifier.setControls(cranked);
    amplifier.reset();
    auto note = sine(110.0, 0.3, 1.0, 48000.0);
    amplifier.process(note);
    std::vector<float> silence(24000, 0.0f);
    amplifier.process(silence);

    amplifier.setControls(after);
    std::ranges::fill(silence, 0.0f);
    amplifier.process(silence);
    float peak = 0.0f;
    for (const float sample : silence)
        peak = std::max(peak, std::abs(sample));
    CHECK(peak < 0.003f); // -50 dBFS, when the note itself was at -8
}

TEST_CASE("the reverb adds to the sound and takes nothing from it") {
    const auto play = [](float reverb) {
        Amplifier amplifier;
        amplifier.setControls({.reverb = reverb});
        amplifier.reset();
        auto samples = sine(330.0, 0.05, 0.1, 48000.0);
        samples.resize(96000, 0.0f);
        amplifier.process(samples);
        return samples;
    };
    const auto dry = play(0.0f);
    const auto wet = play(6.0f);
    // Until the springs answer, not one bit differs.
    CHECK(std::equal(dry.begin(), dry.begin() + 1500, wet.begin()));

    const auto loudest = [](const std::vector<float>& samples, std::size_t from) {
        float peak = 0.0f;
        for (std::size_t i = from; i < samples.size(); ++i)
            peak = std::max(peak, std::abs(samples[i]));
        return peak;
    };
    CHECK(loudest(dry, 24000) < 1.0e-4f);
    CHECK(loudest(wet, 24000) > 1.0e-3f);
}

TEST_CASE("a reverb closed then opened again does not play what it held") {
    Amplifier amplifier;
    amplifier.setControls({.reverb = 8.0f});
    amplifier.reset();
    auto note = sine(330.0, 0.2, 0.5, 48000.0);
    amplifier.process(note);
    amplifier.setControls({.reverb = 0.0f});
    std::vector<float> rest(48000, 0.0f);
    amplifier.process(rest);
    amplifier.setControls({.reverb = 8.0f});
    std::ranges::fill(rest, 0.0f);
    amplifier.process(rest);
    CHECK(std::ranges::all_of(rest, [](float x) { return std::abs(x) < 1.0e-5f; }));
}

TEST_CASE("the amplifier does not care about the length of the blocks") {
    const auto input = sine(330.0, 0.3, 0.3, 48000.0);
    const auto play = [&](std::size_t length) {
        Amplifier amplifier;
        auto samples = input;
        amplifier.setControls({.volume = 7.0f, .reverb = 5.0f, .sag = 5.0f});
        for (std::size_t start = 0; start < samples.size(); start += length)
            amplifier.process(
                std::span(samples).subspan(start, std::min(length, samples.size() - start)));
        return samples;
    };
    const auto reference = play(input.size());
    CHECK(play(1) == reference);
    CHECK(play(64) == reference);
    CHECK(play(441) == reference);
}

TEST_CASE("nothing the player does makes the amplifier fail") {
    std::mt19937 random(7);
    std::uniform_real_distribution<float> knob(0.0f, 10.0f);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    const auto owner = std::make_unique<Amplifier>(); // two of them would be too much for the stack
    Amplifier& amplifier = *owner;
    const double rate = GENERATE(44100.0, 96000.0);
    amplifier.prepare(rate);

    std::vector<float> samples(256);
    for (int block = 0; block < 400; ++block) {
        const auto toggle = [&] { return knob(random) > 5.0f; };
        amplifier.setControls({.volume = knob(random),
                               .treble = knob(random),
                               .middle = knob(random),
                               .bass = knob(random),
                               .presence = knob(random),
                               .master = knob(random),
                               .bright = toggle(),
                               .midBoost = toggle(),
                               .deep = toggle(),
                               .dirtyPreamp = toggle(),
                               .dirtyPower = toggle(),
                               .reverb = knob(random),
                               .dwell = knob(random),
                               .sag = knob(random)});
        const float level =
            block % 3 == 0 ? 4.0f : 0.1f; // up to 17 V, with the trim at its highest
        for (float& sample : samples)
            sample = level * noise(random);
        amplifier.process(samples);
        REQUIRE(std::ranges::all_of(samples, [](float x) { return std::abs(x) < 4.0f; }));
    }

    // It must still be an amplifier afterwards, and not something finite but dead.
    amplifier.setControls({});
    std::vector<float> rest(480000, 0.0f); // the springs take their time
    amplifier.process(rest);
    Amplifier fresh;
    fresh.prepare(rate);
    auto survivor = sine(220.0, 0.1, 0.5, rate);
    auto reference = survivor;
    amplifier.process(survivor);
    fresh.process(reference);
    for (std::size_t i = survivor.size() / 2; i < survivor.size(); ++i)
        REQUIRE(std::abs(survivor[i] - reference[i]) < 0.001f);
}

TEST_CASE("a value that is not a number shows at the output, where the guard waits for it") {
    Amplifier amplifier;
    amplifier.setControls({.reverb = 7.0f, .sag = 8.0f});
    amplifier.reset();
    std::vector<float> samples(64, 0.0f);
    samples[10] = std::numeric_limits<float>::quiet_NaN();
    amplifier.process(samples);
    CHECK(std::isnan(samples.back()));

    // Long enough for whatever would be left in the springs to come out.
    amplifier.reset();
    samples.assign(9600, 0.0f);
    amplifier.process(samples);
    CHECK(std::ranges::all_of(samples, [](float x) { return std::abs(x) < 1.0e-9f; }));
}

TEST_CASE("after a reset the amplifier starts again exactly as new") {
    const AmplifierControls controls{.reverb = 7.0f, .sag = 10.0f};
    const auto owner = std::make_unique<Amplifier>();
    Amplifier& used = *owner;
    used.setControls(controls);
    used.reset();
    auto loud = sine(400.0, 2.0, 0.4, 48000.0);
    used.process(loud);
    CHECK(used.powerStage().supply() < 380.0);
    used.reset();

    Amplifier fresh;
    fresh.setControls(controls);
    fresh.reset();
    auto a = sine(220.0, 0.1, 0.3, 48000.0);
    auto b = a;
    used.process(a);
    fresh.process(b);
    CHECK(a == b);
}

// The sound that the user approved on 2026-12-25 (docs/listening/journal.md). If this fails, the
// voicing has moved: put it back, or have the change listened to, and write both down.
TEST_CASE("the approved sound has not moved") {
    // Small-signal gain from the jack to the loudspeaker, in dB.
    for (const auto& [frequency, expected] : {std::pair{90.0, 51.20},
                                              {400.0, 45.58},
                                              {1000.0, 47.53},
                                              {4000.0, 57.24},
                                              {9000.0, 56.78}}) {
        CAPTURE(frequency);
        CHECK_THAT(gain({}, frequency), WithinAbs(expected, 0.05));
    }
    // First harmonics of a firm note, in dB above 1 V: the shape of the saturation.
    const auto shape = [](const AmplifierControls& controls, std::array<double, 4> expected) {
        const auto h = harmonics(controls, 220.0, 0.2);
        for (std::size_t i = 0; i < expected.size(); ++i) {
            CAPTURE(i + 1);
            CHECK_THAT(20 * std::log10(h[i + 1]), WithinAbs(expected[i], 0.1));
        }
    };
    shape({}, {30.22, -0.21, 9.60, -0.47});
    shape({.volume = 6.5f,
           .middle = 6.5f,
           .bass = 4.5f,
           .presence = 3.5f,
           .master = 7.0f,
           .dirtyPreamp = true},
          {29.83, 5.30, 14.75, -4.25});
}
