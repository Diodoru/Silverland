#include "silverland/dsp/PassiveNetwork.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <array>
#include <cmath>
#include <complex>
#include <numbers>
#include <utility>

using namespace silverland;
using Catch::Matchers::WithinAbs;

namespace {

constexpr double rate = 192000.0;
using Complex = std::complex<double>;

/// Steady gain of a network at a frequency, measured with a sine.
template <typename Network>
double gainOf(Network network, double frequency) {
    network.reset();
    const int settle = static_cast<int>(rate / 2);
    const int measured = static_cast<int>(rate / 10); // whole periods for multiples of 10 Hz
    Complex sum;
    for (int i = 0; i < settle + measured; ++i) {
        const double angle = 2 * std::numbers::pi * frequency * i / rate;
        const double source = std::sin(angle);
        const double output = network.memory() + network.direct() * source;
        network.advance(source);
        if (i >= settle)
            sum += output * std::polar(1.0, -angle);
    }
    return 2 * std::abs(sum) / measured;
}

double decibels(double gain) {
    return 20 * std::log10(gain);
}

} // namespace

TEST_CASE("a capacitor after a resistor is the low-pass filter of the textbooks") {
    PassiveNetwork<1, 1> network;
    network.begin(rate);
    network.source(0, 10.0e3);
    network.capacitor(0, decltype(network)::ground, 10.0e-9); // 1592 Hz
    network.finish(0);

    for (const double frequency : {100.0, 1000.0, 1590.0, 5000.0, 10000.0}) {
        const double ratio = frequency / 1591.55;
        CHECK_THAT(decibels(gainOf(network, frequency)),
                   WithinAbs(-10 * std::log10(1 + ratio * ratio), 0.1));
    }
}

TEST_CASE("an inductor and a capacitor resonate where they should") {
    // 10 mH and 1 uF: 1592 Hz. In parallel after a resistor, they let only that frequency through.
    PassiveNetwork<1, 2> network;
    network.begin(rate);
    network.source(0, 1000.0);
    network.inductor(0, decltype(network)::ground, 10.0e-3);
    network.capacitor(0, decltype(network)::ground, 1.0e-6);
    network.finish(0);

    CHECK(gainOf(network, 1590.0) > 0.98);
    for (const double frequency : {200.0, 1000.0, 3000.0, 8000.0}) {
        const double omega = 2 * std::numbers::pi * frequency;
        const double susceptance = omega * 1.0e-6 - 1 / (omega * 10.0e-3);
        CHECK_THAT(decibels(gainOf(network, frequency)),
                   WithinAbs(-decibels(std::hypot(1.0, 1000.0 * susceptance)), 0.15));
    }
}

// The tone stack of the amplifier, computed independently as a ladder of complex impedances. The
// treble and bass at zero make it simple enough to be solved by hand.
TEST_CASE("a tone stack matches its complex impedances") {
    const double middle = GENERATE(1.0e3, 6.8e3, 25.0e3);
    enum : std::size_t { plate, slope, bottom };
    PassiveNetwork<3, 2> network;
    network.begin(rate);
    network.source(plate, 38.0e3);
    network.resistor(plate, slope, 100.0e3);
    network.capacitor(slope, bottom, 0.1e-6);
    network.capacitor(slope, bottom, 0.047e-6);
    network.resistor(bottom, decltype(network)::ground, middle);
    network.finish(bottom);

    for (const double frequency : {40.0, 100.0, 400.0, 1000.0, 5000.0}) {
        const Complex capacitors(0.0, -1 / (2 * std::numbers::pi * frequency * 0.147e-6));
        const double expected = std::abs(middle / (138.0e3 + capacitors + middle));
        CHECK_THAT(decibels(gainOf(network, frequency)), WithinAbs(decibels(expected), 0.05));
    }
}

TEST_CASE("a load lowers the output by the current times the resistance") {
    PassiveNetwork<1, 1> network;
    network.begin(rate);
    network.source(0, 1000.0);
    network.resistor(0, decltype(network)::ground, 1000.0);
    network.capacitor(0, decltype(network)::ground, 1.0e-6);
    network.finish(0);
    for (int i = 0; i < 20000; ++i)
        network.advance(1.0, 0.0005);
    CHECK_THAT(network.memory() + network.direct() * 1.0 - network.resistance() * 0.0005,
               WithinAbs(0.25, 1.0e-6));
}

TEST_CASE("turning a potentiometer keeps the charge of the capacitors") {
    // A capacitor charged to 1 V, then left with nothing but a resistor to the ground.
    PassiveNetwork<1, 1> network;
    const auto describe = [&](double ohms) {
        network.begin(rate);
        network.resistor(0, decltype(network)::ground, ohms);
        network.source(0, ohms);
        network.capacitor(0, decltype(network)::ground, 1.0e-6);
        network.finish(0);
    };
    describe(1.0e3);
    for (int i = 0; i < 20000; ++i)
        network.advance(2.0);
    CHECK_THAT(network.memory() + network.direct() * 2.0, WithinAbs(1.0, 1.0e-6));

    // The resistors change and the voltage does not jump: it starts from where it was.
    describe(1.0e6);
    CHECK_THAT(network.memory() + network.direct() * 2.0, WithinAbs(1.0, 0.01));
}
