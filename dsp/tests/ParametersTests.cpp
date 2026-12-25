#include "silverland/dsp/Parameters.h"
#include "silverland/dsp/Presets.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <limits>
#include <set>
#include <string>

using namespace silverland;

TEST_CASE("parameter identifiers are the ones saved in projects") {
    // Changing this list breaks existing REAPER projects. Only ever append to it.
    CHECK(std::string(spec(Parameter::inputTrim).id) == "input_trim");
    CHECK(std::string(spec(Parameter::output).id) == "output");
    CHECK(std::string(spec(Parameter::cabinet).id) == "cabinet");
    CHECK(std::string(spec(Parameter::volume).id) == "volume");
    CHECK(std::string(spec(Parameter::treble).id) == "treble");
    CHECK(std::string(spec(Parameter::middle).id) == "middle");
    CHECK(std::string(spec(Parameter::bass).id) == "bass");
    CHECK(std::string(spec(Parameter::presence).id) == "presence");
    CHECK(std::string(spec(Parameter::master).id) == "master");
    CHECK(std::string(spec(Parameter::bright).id) == "bright");
    CHECK(std::string(spec(Parameter::midBoost).id) == "mid_boost");
    CHECK(std::string(spec(Parameter::deep).id) == "deep");
    CHECK(std::string(spec(Parameter::dirtyPreamp).id) == "dirty_preamp");
    CHECK(std::string(spec(Parameter::dirtyPower).id) == "dirty_power");
    CHECK(std::string(spec(Parameter::reverb).id) == "reverb");
    CHECK(std::string(spec(Parameter::dwell).id) == "dwell");
    CHECK(std::string(spec(Parameter::sag).id) == "sag");
    CHECK(std::string(spec(Parameter::cabinetModel).id) == "cabinet_model");
    CHECK(std::string(spec(Parameter::microphone).id) == "microphone");
    CHECK(std::string(spec(Parameter::microphonePosition).id) == "mic_position");
}

TEST_CASE("the parameter table is consistent") {
    std::set<std::string> ids;
    for (const auto& parameter : parameterSpecs) {
        CHECK(ids.insert(parameter.id).second);
        CHECK(parameter.minimum < parameter.maximum);
        CHECK(parameter.sanitise(parameter.defaultValue) == parameter.defaultValue);
        if (parameter.kind == ParameterSpec::Kind::choice)
            CHECK(static_cast<float>(parameter.choices.size()) == parameter.maximum + 1);
    }
}

TEST_CASE("the presets stay within the front panel") {
    for (const auto& preset : presets) {
        CHECK(spec(Parameter::output).sanitise(preset.output) == preset.output);
        for (std::size_t i = 0; i < preset.values.size(); ++i) {
            CAPTURE(preset.name, i);
            const auto& parameter = parameterSpecs[Preset::firstParameter + i];
            CHECK(parameter.sanitise(preset.values[i]) == preset.values[i]);
            CHECK((parameter.kind != ParameterSpec::Kind::toggle || preset.values[i] == 0.0f ||
                   preset.values[i] == 1.0f));
        }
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
