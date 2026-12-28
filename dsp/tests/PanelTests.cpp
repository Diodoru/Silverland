#include "silverland/dsp/Panel.h"
#include "silverland/dsp/Presets.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <set>
#include <string>

using namespace silverland;
using Catch::Matchers::WithinAbs;

TEST_CASE("the panel gives each part of the chain its own controls") {
    Panel panel;
    for (std::size_t i = 0; i < parameterCount; ++i)
        CHECK(panel.values[i] == parameterSpecs[i].defaultValue);

    panel[Parameter::gain] = 7.5f;
    panel[Parameter::mid] = 1.0f;
    panel[Parameter::reverbReturn] = 2.5f;
    panel[Parameter::play] = 0.0f;
    const auto amplifier = panel.amplifier();
    CHECK(amplifier.gain == 7.5f);
    CHECK(amplifier.mid);
    CHECK_FALSE(amplifier.bright);
    CHECK(amplifier.reverbReturn == 2.5f);
    CHECK_FALSE(amplifier.play);

    panel[Parameter::echoMode] = 2.0f;
    panel[Parameter::echoWidth] = 9.0f;
    CHECK(panel.echo(0.0).mode == EchoMode::pingPong);
    CHECK(panel.echo(0.0).width == 9.0f);
    panel[Parameter::spaceMode] = 3.0f;
    panel[Parameter::spaceHighCut] = 3000.0f;
    CHECK(panel.reverb().mode == ReverbMode::shimmer);
    CHECK(panel.reverb().highCutHertz == 3000.0f);
}

TEST_CASE("a synchronised echo takes the nearest note, within the length of its tape") {
    CHECK(std::string(closestNote(500.0f, 120.0).name) == "1/4");
    CHECK(std::string(closestNote(370.0f, 120.0).name) == "1/8 .");
    CHECK(std::string(closestNote(240.0f, 120.0).name) == "1/8");

    Panel panel;
    panel[Parameter::echoSync] = 1.0f;
    panel[Parameter::echoTime] = 510.0f;
    CHECK_THAT(panel.echo(120.0).milliseconds, WithinAbs(500.0, 0.01));
    CHECK_THAT(panel.echo(100.0).milliseconds, WithinAbs(450.0, 0.01));
    CHECK(panel.echo(0.0).milliseconds == 510.0f);
    // At 70 the half note is too long for the tape: the next one is played, and shown.
    panel[Parameter::echoTime] = 1500.0f;
    CHECK_THAT(panel.echo(70.0).milliseconds, WithinAbs(60000.0 / 70 * 1.5, 0.1));
    CHECK(std::string(closestNote(1500.0f, 70.0).name) == "1/4 .");
    // At 20 beats per minute even the shortest note is long.
    panel[Parameter::echoTime] = 1500.0f;
    CHECK(panel.echo(20.0).milliseconds <= TapeEcho::longest);
    panel[Parameter::echoTime] = 40.0f;
    CHECK(panel.echo(300.0).milliseconds >= TapeEcho::shortest);
}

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
