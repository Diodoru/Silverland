#pragma once

#include "silverland/dsp/Realtime.h"

#include <array>
#include <cstddef>
#include <vector>

namespace silverland {

/// The reverb tank of a guitar amplifier: four springs, heard by two pairs of ears.
///
/// Along a spring the lows travel fast and the highs slowly, up to a frequency that never arrives.
/// That is what turns a pick attack into its "drip". Each spring is a delay line there and back,
/// and each way holds a long chain of all-pass filters that spreads the frequencies in time (Abel
/// and Berners 2006, Valimaki, Parker and Abel 2010). At the far end they are joined, and each one
/// goes on into the others.
class SpringTank {
public:
    SpringTank();

    /// Allocates. Not for the audio thread.
    void prepare(double sampleRate);
    void reset() noexcept SILVERLAND_NONBLOCKING;

    /// Time to lose 60 dB, in the low mids. The highs always die first.
    void setDecay(double seconds) noexcept SILVERLAND_NONBLOCKING;

    /// Left, then right.
    [[nodiscard]] std::array<float, 2> process(float input) noexcept SILVERLAND_NONBLOCKING;

private:
    static constexpr std::size_t springCount = 4;
    static constexpr std::size_t stagesPerWay = 40;
    static constexpr std::size_t longestStretch = 32; // a power of two; enough for 200 kHz

    /// One value for each spring. They are computed side by side.
    using Lanes = std::array<float, springCount>;

    using Stages = std::array<Lanes, stagesPerWay>;

    /// One way along the springs: dispersion, then travel time.
    struct Way {
        std::vector<Stages> past; // a ring of `longestStretch` moments
        Stages lastIn;
        Stages lastOut;
        std::vector<Lanes> travel;
        std::array<std::size_t, springCount> travelSamples{};
        std::size_t position = 0;
    };

    void disperse(Way& way, Lanes& lanes) noexcept SILVERLAND_NONBLOCKING;
    Lanes travel(Way& way, const Lanes& lanes) noexcept SILVERLAND_NONBLOCKING;

    Way m_there;
    Way m_back;
    std::size_t m_time = 0;

    std::size_t m_stretch = 1;
    float m_fraction = 0.0f;

    // Second-order filters in series at the output, then the loss of each round trip.
    struct Filter {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float state1 = 0.0f, state2 = 0.0f;
        float process(float input) noexcept SILVERLAND_NONBLOCKING;
    };
    std::array<std::array<Filter, 3>, 2> m_output{};
    float m_damping = 0.0f;
    Lanes m_kept{};
    double m_sampleRate = 48000.0;
    double m_decay = 3.5;
    Lanes m_dampingState{};
    Lanes m_returning{};
};

} // namespace silverland
