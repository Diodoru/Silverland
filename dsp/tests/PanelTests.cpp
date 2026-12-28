#include "silverland/dsp/Panel.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <limits>
#include <string>

using namespace silverland;
using Catch::Matchers::WithinAbs;

TEST_CASE("the panel gives each part of the chain its own controls") {
    Panel panel;
    for (std::size_t i = 0; i < parameterCount; ++i)
        CHECK(panel.values[i] == parameterSpecs[i].defaultValue);

    panel[Parameter::gain] = 7.5f;
    panel[Parameter::mid] = 1.0f;
    panel[Parameter::play] = 0.0f;
    const auto amplifier = panel.amplifier();
    CHECK(amplifier.gain == 7.5f);
    CHECK(amplifier.mid);
    CHECK_FALSE(amplifier.bright);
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

TEST_CASE("the springs of an older amplifier go to the rack, unless a reverb is there") {
    const auto moved = [](float send, float volume) {
        Panel panel;
        panel[Parameter::spaceLowCut] = 900.0f; // of a reverb that was off
        panel[Parameter::spaceHighCut] = 1200.0f;
        panel.moveSpringsToTheRack(send, volume);
        return panel;
    };
    CHECK_FALSE(moved(8.0f, 0.0f).reverb().on);
    CHECK_FALSE(moved(5.0f, std::numeric_limits<float>::quiet_NaN()).reverb().on);

    const auto reverb = moved(5.0f, 3.0f).reverb();
    CHECK(reverb.on);
    CHECK(reverb.mode == ReverbMode::spring);
    CHECK(reverb.preDelayMilliseconds == 0.0f);
    CHECK(reverb.lowCutHertz == spec(Parameter::spaceLowCut).defaultValue);
    CHECK(reverb.highCutHertz == spec(Parameter::spaceHighCut).defaultValue);

    // The level, against the tail measured in version 0.4: in dB from the one of Return 3, Send 5.
    const auto level = [&](float send, float volume) {
        return 20 * std::log10(static_cast<double>(moved(send, volume).reverb().mix / reverb.mix));
    };
    CHECK_THAT(level(5.0f, 1.0f), WithinAbs(-12.1, 1.0));
    CHECK_THAT(level(5.0f, 5.0f), WithinAbs(6.8, 1.0));
    CHECK_THAT(level(0.0f, 3.0f), WithinAbs(-6.1, 1.0));
    CHECK_THAT(level(10.0f, 3.0f), WithinAbs(6.5, 1.5));
    CHECK(moved(5.0f, 10.0f).reverb().mix == 5.0f); // more would take the guitar away
    CHECK(moved(1.0e30f, 1.0e30f).reverb().mix == 5.0f);

    Panel hall;
    hall[Parameter::spaceOn] = 1.0f;
    hall[Parameter::spaceMode] = 2.0f;
    const auto before = hall.values;
    hall.moveSpringsToTheRack(5.0f, 3.0f);
    CHECK(hall.values == before);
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
