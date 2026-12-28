#include "silverland/dsp/Parameters.h"
#include "silverland/dsp/SoundCard.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <limits>
#include <set>
#include <string>

using namespace silverland;

TEST_CASE("parameter identifiers are the ones saved in projects") {
    // Changing one of them loses that setting in every project and preset already saved.
    // "dwell" and "reverb" left with the springs of the amplifier, in version 0.5: their value goes
    // to the reverb of the rack when an older project is opened (ADR 0007).
    constexpr std::array<const char*, parameterCount> expected{
        "input_trim",  "output",        "treble",           "middle",
        "bass",        "bright",        "mid_boost",        "deep",
        "contour",     "dirty",         "volume",           "master",
        "play",        "mic_position",  "echo_on",          "echo_mode",
        "echo_time",   "echo_sync",     "echo_feedback",    "echo_mod",
        "echo_drive",  "echo_bass",     "echo_treble",      "echo_width",
        "echo_mix",    "space_on",      "space_mode",       "space_predelay",
        "space_decay", "space_low_cut", "space_high_cut",   "space_mix",
        "comp_on",     "comp_output",   "comp_sensitivity", "drive_on",
        "drive_drive", "drive_accent",  "drive_tone",       "drive_level",
        "drive_rock",  "fuzz_on",       "fuzz_volume",      "fuzz_fuzz",
        "chorus_on",   "chorus_rate",   "chorus_depth",     "gate"};
    for (std::size_t i = 0; i < parameterCount; ++i)
        CHECK(std::string(parameterSpecs[i].id) == expected[i]);
}

TEST_CASE("a guitar gives the amplifier the same voltage through every audio interface") {
    const auto& input = spec(Parameter::inputTrim);
    CHECK(inputTrimFor(SoundCard::focusrite) == input.defaultValue);
    // 8.5 dBV against 12 dBu.
    CHECK_THAT(inputTrimFor(SoundCard::steinbergUr12), Catch::Matchers::WithinAbs(-1.28, 0.02));
    constexpr double pickup = 0.2;
    for (const auto card : {SoundCard::focusrite, SoundCard::steinbergUr12}) {
        const double sample = pickup / fullScaleVolts(card);
        const double volts = sample * static_cast<double>(decibelsToGain(inputTrimFor(card))) *
                             Amplifier::inputVolts;
        CHECK_THAT(volts, Catch::Matchers::WithinRel(pickup, 1.0e-5));
    }
}

TEST_CASE("the parameter table is consistent") {
    std::set<std::string> ids;
    for (const auto& parameter : parameterSpecs) {
        CHECK(ids.insert(parameter.id).second);
        CHECK(parameter.minimum < parameter.maximum);
        CHECK(parameter.sanitise(parameter.defaultValue) == parameter.defaultValue);
        if (parameter.kind == ParameterSpec::Kind::choice)
            CHECK(static_cast<float>(parameter.choices.size()) == parameter.maximum + 1);
        if (parameter.centre != 0.0f)
            CHECK(parameter.sanitise(parameter.centre) == parameter.centre);
    }
}

TEST_CASE("a parameter never leaves its range") {
    const auto& output = spec(Parameter::output);
    CHECK(output.sanitise(1000.0f) == output.maximum);
    CHECK(output.sanitise(-1000.0f) == output.minimum);
    CHECK(output.sanitise(std::numeric_limits<float>::quiet_NaN()) == output.defaultValue);
    CHECK(output.sanitise(std::numeric_limits<float>::infinity()) == output.defaultValue);
}

TEST_CASE("decibels convert to gain") {
    CHECK_THAT(decibelsToGain(0.0f), Catch::Matchers::WithinAbs(1.0, 1.0e-6));
    CHECK_THAT(decibelsToGain(-20.0f), Catch::Matchers::WithinAbs(0.1, 1.0e-6));
}
