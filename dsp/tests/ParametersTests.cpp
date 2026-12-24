#include "silverland/dsp/Parameters.h"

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
}

TEST_CASE("the parameter table is consistent") {
    std::set<std::string> ids;
    for (const auto& parameter : parameterSpecs) {
        CHECK(ids.insert(parameter.id).second);
        CHECK(parameter.minimum < parameter.maximum);
        CHECK(parameter.sanitise(parameter.defaultValue) == parameter.defaultValue);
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
