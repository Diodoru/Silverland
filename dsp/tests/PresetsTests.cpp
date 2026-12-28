#include "silverland/dsp/Cabinet.h"
#include "silverland/dsp/Presets.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <set>
#include <string>
#include <vector>

using namespace silverland;

namespace {

constexpr double rate = 48000.0;

double decibels(double power) {
    return 10 * std::log10(power + 1.0e-12);
}

struct Sound {
    std::vector<float> left, right;

    [[nodiscard]] double level(double from, double to) const {
        double sum = 0.0;
        for (auto i = static_cast<std::size_t>(from * rate);
             i < static_cast<std::size_t>(to * rate); ++i)
            sum += static_cast<double>(left[i]) * static_cast<double>(left[i]) +
                   static_cast<double>(right[i]) * static_cast<double>(right[i]);
        return decibels(sum / (to - from));
    }
};

/// Without the cabinet, whose tone is added by hand: a convolution would take too long here.
Sound play(const Panel& panel, std::vector<float> guitar, bool hasEffects = true) {
    const auto amplifier = std::make_unique<Amplifier>();
    amplifier->setControls(panel.amplifier());
    amplifier->prepare(rate);
    amplifier->process(guitar);
    Sound sound{guitar, guitar};
    if (hasEffects) {
        const auto echo = std::make_unique<TapeEcho>();
        echo->setControls(panel.echo(0.0));
        echo->prepare(rate);
        echo->process(sound.left, sound.right);
        const auto reverb = std::make_unique<StudioReverb>();
        reverb->setControls(panel.reverb());
        reverb->prepare(rate);
        reverb->process(sound.left, sound.right);
    }
    return sound;
}

std::vector<float> chord(double playing, double silence) {
    std::vector<float> samples(static_cast<std::size_t>((playing + silence) * rate));
    for (const double note : {82.4, 123.5, 164.8, 196.0, 246.9, 329.6})
        for (int h = 1; h <= 12; ++h)
            for (std::size_t i = 0; i < static_cast<std::size_t>(playing * rate); ++i) {
                const double time = static_cast<double>(i) / rate;
                const double end =
                    std::min(1.0, (playing - time) / 0.02); // the hand on the strings
                samples[i] += static_cast<float>(0.022 * std::sin(std::numbers::pi * h * 0.13) / h *
                                                 end * std::exp(-time * (1 + 0.35 * h)) *
                                                 std::sin(2 * std::numbers::pi * note * h * time));
            }
    return samples;
}

double levelAt(const std::vector<float>& samples, double hertz) {
    double real = 0.0;
    double imaginary = 0.0;
    for (std::size_t i = samples.size() / 2; i < samples.size(); ++i) {
        const double angle = 2 * std::numbers::pi * hertz * static_cast<double>(i) / rate;
        real += static_cast<double>(samples[i]) * std::cos(angle);
        imaginary += static_cast<double>(samples[i]) * std::sin(angle);
    }
    return std::hypot(real, imaginary);
}

/// What the ear tells first about a sound. One unit of each is a difference that is easy to hear.
std::array<double, 12> portrait(Panel panel, bool hasEffects = true) {
    if (!hasEffects) {
        panel[Parameter::echoOn] = 0.0f;
        panel[Parameter::spaceOn] = 0.0f;
    }
    std::array<double, 12> result{};
    const auto sound = play(panel, chord(1.0, 0.8));

    // Tone: eight bands, against their average. One unit is 3 dB everywhere.
    const auto cabinet = makeCabinet(panel[Parameter::microphonePosition]);
    double average = 0.0;
    for (std::size_t k = 0; k < 8; ++k) {
        const double centre = 100 * std::exp2(0.8 * static_cast<double>(k));
        const double angle = 2 * std::numbers::pi * centre / rate;
        const double alpha = std::sin(angle) / 2.8;
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0, sum = 0.0;
        for (std::size_t i = 0; i < static_cast<std::size_t>(rate); ++i) {
            const double x =
                static_cast<double>(sound.left[i]) + static_cast<double>(sound.right[i]);
            const double y =
                (alpha * (x - x2) + 2 * std::cos(angle) * y1 - (1 - alpha) * y2) / (1 + alpha);
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            sum += y * y;
        }
        result[k] =
            decibels(sum) + 20 * std::log10(averageGain(cabinet, centre / 1.3, centre * 1.3));
        average += result[k] / 8;
    }
    for (std::size_t k = 0; k < 8; ++k)
        result[k] = (result[k] - average) / (3 * std::sqrt(8.0));

    // Saturation. One unit is twice the distortion.
    std::vector<float> tone(14400);
    for (std::size_t i = 0; i < tone.size(); ++i)
        tone[i] = static_cast<float>(
            0.046 * std::sin(2 * std::numbers::pi * 220 * static_cast<double>(i) / rate));
    const auto saturated = play(panel, tone, false).left;
    double harmonics = 0.0;
    for (int h = 2; h < 9; ++h)
        harmonics += std::pow(levelAt(saturated, 220.0 * h), 2);
    result[8] = std::log2(std::sqrt(harmonics) / levelAt(saturated, 220.0));

    // Tail and first echoes. One unit is 8 dB.
    result[9] = std::max(sound.level(1.1, 1.8) - sound.level(0.0, 1.0), -60.0) / 8;
    std::vector<float> pick(14400, 0.0f);
    for (std::size_t i = 0; i < 960; ++i)
        pick[i] = static_cast<float>(
            0.03 * std::sin(2 * std::numbers::pi * 660 * static_cast<double>(i) / rate) *
            std::sin(std::numbers::pi * static_cast<double>(i) / 960));
    const auto answer = play(panel, pick);
    result[10] = std::max(answer.level(0.06, 0.25) - answer.level(0.0, 0.04), -40.0) / 8;

    // Width. One unit is 6 dB.
    double middle = 1.0e-12;
    double sides = 1.0e-12;
    for (std::size_t i = 0; i < static_cast<std::size_t>(rate); ++i) {
        const auto left = static_cast<double>(sound.left[i]);
        const auto right = static_cast<double>(sound.right[i]);
        middle += (left + right) * (left + right);
        sides += (left - right) * (left - right);
    }
    result[11] = std::max(10 * std::log10(sides / middle), -40.0) / 6;
    return result;
}

} // namespace

TEST_CASE("the factory presets stay within the panel, and never touch the input") {
    std::set<std::string> names;
    for (const auto& preset : factoryPresets()) {
        CAPTURE(preset.name);
        CHECK(names.insert(preset.name).second);
        CHECK(std::string(preset.category).size() > 0);
        std::set<Parameter> seen;
        bool setsOutput = false;
        for (const auto& [parameter, value] : preset.settings) {
            CAPTURE(spec(parameter).id);
            CHECK(seen.insert(parameter).second);
            CHECK(parameter != Parameter::inputTrim);
            CHECK(spec(parameter).sanitise(value) == value);
            if (spec(parameter).kind != ParameterSpec::Kind::knob)
                CHECK(value == static_cast<float>(static_cast<int>(value)));
            setsOutput = setsOutput || parameter == Parameter::output;
        }
        CHECK(setsOutput); // they are levelled by hand, with the lab tool
        CHECK(preset.panel().isOn(Parameter::play));
    }
}

TEST_CASE("each factory sound sets the amplifier, the microphone and both effects") {
    for (const auto& preset : factoryPresets()) {
        CAPTURE(preset.name);
        std::set<Parameter> set;
        for (const auto& setting : preset.settings)
            set.insert(setting.parameter);
        for (const Parameter parameter :
             {Parameter::gain, Parameter::treble, Parameter::middle, Parameter::bass,
              Parameter::master, Parameter::microphonePosition, Parameter::echoOn,
              Parameter::echoMode, Parameter::echoTime, Parameter::echoFeedback, Parameter::echoMix,
              Parameter::spaceOn, Parameter::spaceMode, Parameter::spacePreDelay,
              Parameter::spaceDecay, Parameter::spaceMix}) {
            CAPTURE(spec(parameter).id);
            CHECK(set.contains(parameter));
        }
    }
}

namespace {

double distance(const std::array<double, 12>& a, const std::array<double, 12>& b) {
    double sum = 0.0;
    for (std::size_t k = 0; k < a.size(); ++k)
        sum += std::pow(a[k] - b[k], 2);
    return std::sqrt(sum);
}

} // namespace

// Five pairs of the sounds of version 0.4 failed the first check, down to 0.6. The second one is
// there because the effects would hide two amplifiers set alike.
TEST_CASE("no two factory sounds are alike, nor their amplifiers") {
    std::vector<std::array<double, 12>> sounds;
    std::vector<std::array<double, 12>> amplifiers;
    for (const auto& preset : factoryPresets()) {
        sounds.push_back(portrait(preset.panel()));
        amplifiers.push_back(portrait(preset.panel(), false));
    }
    for (std::size_t a = 0; a < sounds.size(); ++a)
        for (std::size_t b = a + 1; b < sounds.size(); ++b) {
            CAPTURE(factoryPresets()[a].name, factoryPresets()[b].name);
            CHECK(distance(sounds[a], sounds[b]) > 1.2);
            CHECK(distance(amplifiers[a], amplifiers[b]) > 0.6);
        }
}
