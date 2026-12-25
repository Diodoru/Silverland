#include "silverland/dsp/PowerStage.h"
#include "silverland/dsp/TriodeStage.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace silverland;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double rate = 192000.0;

/// A source of 34 kohm straight into a grid.
using Jack = PassiveNetwork<1, 1>;

Jack jack() {
    Jack network;
    network.begin(rate);
    network.source(0, 34.0e3);
    network.capacitor(0, Jack::ground, 1.0e-12);
    network.finish(0);
    return network;
}

template <typename Stage>
std::vector<double> play(Stage& stage, double volts, double frequency, double seconds) {
    auto network = jack();
    std::vector<double> output(static_cast<std::size_t>(seconds * rate));
    for (std::size_t i = 0; i < output.size(); ++i)
        output[i] = stage.process(network, volts * std::sin(2 * std::numbers::pi * frequency *
                                                            static_cast<double>(i) / rate));
    return output;
}

/// Over the last tenth of a second.
double rms(const std::vector<double>& samples) {
    const auto length = static_cast<std::size_t>(rate / 10);
    double sum = 0.0;
    for (std::size_t i = samples.size() - length; i < samples.size(); ++i)
        sum += samples[i] * samples[i];
    return std::sqrt(sum / static_cast<double>(length));
}

double mean(const std::vector<double>& samples) {
    const auto length = static_cast<std::size_t>(rate / 10);
    double sum = 0.0;
    for (std::size_t i = samples.size() - length; i < samples.size(); ++i)
        sum += samples[i];
    return sum / static_cast<double>(length);
}

} // namespace

TEST_CASE("a 12AX7 stage rests and amplifies like the one of a Blackface") {
    const TriodeCurve curve(tube12AX7, 280.0, 100.0e3);
    TriodeStage stage(curve, 1500.0, 25.0e-6);
    stage.prepare(rate);

    // Schematics of the AB763 show about 1.5 V on the cathode; the tube alone gives a gain near 60.
    CHECK_THAT(stage.restingBias(), WithinAbs(1.5, 0.4));
    CHECK_THAT(stage.outputOhms(), WithinRel(38.0e3, 0.15));
    CHECK_THAT(rms(play(stage, 0.01, 1000.0, 0.4)) / (0.01 / std::numbers::sqrt2),
               WithinRel(60.0, 0.1));
}

TEST_CASE("a strong attack moves the bias of a triode, which then comes back") {
    const TriodeCurve curve(tube12AX7, 280.0, 100.0e3);
    TriodeStage stage(curve, 1500.0, 25.0e-6);
    stage.prepare(rate);

    play(stage, 5.0, 200.0, 0.3);
    const auto after = play(stage, 0.0, 200.0, 0.5);
    CHECK(std::abs(after.front()) > 1.0);
    CHECK(std::abs(after.back()) < 0.01);
}

TEST_CASE("the power stage is silent at rest and delivers some 50 W") {
    PowerStage stage;
    stage.prepare(rate);
    CHECK_THAT(stage.restingCurrent(), WithinRel(35.0e-3, 0.15));

    const auto silence = play(stage, 0.0, 1000.0, 0.2);
    CHECK(std::ranges::all_of(silence, [](double volts) { return std::abs(volts) < 1.0e-9; }));

    // Just before it clips, at 400 Hz where the loudspeaker is close to its nominal 8 ohms.
    double cleanPower = 0.0;
    for (double volts = 1.0; volts < 8.0; volts += 0.25) {
        stage.reset();
        const double output = rms(play(stage, volts, 400.0, 0.2));
        stage.reset();
        const double gain = rms(play(stage, 0.1, 400.0, 0.2)) / 0.1;
        if (output / volts > 0.95 * gain)
            cleanPower = std::max(cleanPower, output * output / 8);
    }
    CHECK(cleanPower > 35.0);
    CHECK(cleanPower < 75.0);
}

TEST_CASE("no direct current reaches the loudspeaker, even when clipping unevenly") {
    PowerStage stage;
    stage.prepare(rate);
    CHECK(std::abs(mean(play(stage, 30.0, 200.0, 0.6))) < 0.2);
}

TEST_CASE("feedback lowers the gain, and presence gives some back in the highs") {
    const auto gain = [](double feedbackOhms, double presenceOhms, double frequency) {
        PowerStage stage;
        stage.prepare(rate);
        stage.configure(feedbackOhms, presenceOhms);
        return 20 * std::log10(rms(play(stage, 0.05, frequency, 0.3)));
    };
    const double withFeedback = gain(820.0, 3000.0, 1000.0);
    CHECK(gain(1.0e6, 3000.0, 1000.0) > withFeedback + 3.0);
    CHECK(gain(820.0, 10.0, 5000.0) > gain(820.0, 3000.0, 5000.0) + 3.0);
    CHECK_THAT(gain(820.0, 10.0, 100.0), WithinAbs(gain(820.0, 3000.0, 100.0), 1.5));
}

TEST_CASE("the output tubes shift their bias when pushed hard, and recover") {
    PowerStage stage;
    stage.prepare(rate);
    play(stage, 0.5, 110.0, 0.2);
    CHECK(std::abs(stage.biasShift()) < 0.1);
    play(stage, 25.0, 110.0, 0.3);
    CHECK(stage.biasShift() > 3.0);
    play(stage, 0.0, 110.0, 0.3);
    CHECK(std::abs(stage.biasShift()) < 0.1);
}

TEST_CASE("a soft supply lets the attack through, gives way, then comes back") {
    const auto levels = [](double ohms) {
        PowerStage stage;
        stage.prepare(rate);
        stage.setSupplyResistance(ohms);
        const auto loud = play(stage, 6.0, 400.0, 0.4);
        const double lowest = stage.supply();
        play(stage, 0.0, 400.0, 0.5);
        const auto rmsOver = [&](double from, double to) {
            double sum = 0.0;
            const auto first = static_cast<std::size_t>(from * rate);
            const auto last = static_cast<std::size_t>(to * rate);
            for (std::size_t i = first; i < last; ++i)
                sum += loud[i] * loud[i];
            return 10 * std::log10(sum / static_cast<double>(last - first));
        };
        struct {
            double attack, later, lowest, restored;
        } const result{rmsOver(0.0, 0.01), rmsOver(0.3, 0.4), lowest, stage.supply()};
        return result;
    };
    const auto firm = levels(0.0);
    const auto soft = levels(750.0);
    CHECK(firm.lowest == firm.restored);
    CHECK_THAT(soft.attack, WithinAbs(firm.attack, 1.0));
    CHECK(soft.later < firm.later - 1.5);
    CHECK(soft.lowest < firm.lowest - 30.0);
    CHECK_THAT(soft.restored, WithinAbs(firm.restored, 1.0));
}

TEST_CASE("the solver always arrives, however violent the signal") {
    PowerStage stage;
    stage.prepare(
        GENERATE(88200.0, rate)); // the lower rate, for a host at 22 kHz, is the harder one
    stage.configure(GENERATE(820.0, 4700.0), GENERATE(10.0, 3000.0));
    stage.setSupplyResistance(GENERATE(0.0, 1500.0));
    auto network = jack();
    int most = 0;
    double volts = 1.0;
    for (int i = 0; i < 200000; ++i) {
        // Full-scale jumps, from one sample to the next, at irregular moments.
        if (i * 7919 % 104729 < 3000)
            volts = volts > 0.0 ? -150.0 : 150.0;
        const double output = stage.process(network, volts);
        REQUIRE(std::isfinite(output));
        REQUIRE(std::abs(output) < 400.0);
        most = std::max(most, stage.iterations());
    }
    CAPTURE(most);
    CHECK(most < PowerStage::maximumIterations);
}
