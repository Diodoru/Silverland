#pragma once

#include "silverland/dsp/Oversampler.h"
#include "silverland/dsp/PassiveNetwork.h"
#include "silverland/dsp/PowerStage.h"
#include "silverland/dsp/Realtime.h"
#include "silverland/dsp/SpringTank.h"
#include "silverland/dsp/TriodeStage.h"

#include <array>
#include <span>

namespace silverland {

/// The front panel, in the order of the Dirty Wonderland. Knobs go from 0 to 10.
struct AmplifierControls {
    float treble = 5.0f;
    float middle = 5.0f;
    float bass = 5.0f;
    bool bright = false;
    bool mid = false;
    bool deep = false;
    float reverbSend = 5.0f;
    float reverbReturn = 0.0f;
    float contour = 5.0f; // flat half way, darker below, brighter above
    bool dirty = false;   // both switches of the back of the amplifier
    float gain = 5.0f;
    float master = 8.0f;
    bool play = true; // off: standby
};

/// The whole amplifier head, from the guitar jack to the loudspeaker terminals
/// (docs/adr/0002-chaine-dsp.md). Samples are in dBFS on both sides, volts in between.
class Amplifier {
public:
    /// 0 dBFS on a Scarlett 2i2 at its minimum gain: 12 dBu.
    static constexpr double inputVolts = 4.36;
    /// Loudspeaker voltage for 0 dBFS. 50 W into 8 ohms peak at 28 V, but the loudspeaker kicks
    /// back higher than that, and the cabinet adds its own resonances.
    static constexpr double outputVolts = 100.0;

    /// Voltages of the last sample, for the measurements.
    struct Nodes {
        double grid1, plate1, grid2, plate2, grid3, plate3, inverterGrid, speaker;
    };

    Amplifier();

    // The stages refer to the tube curve held here.
    Amplifier(const Amplifier&) = delete;
    Amplifier& operator=(const Amplifier&) = delete;

    /// Allocates. Not for the audio thread.
    void prepare(double sampleRate);

    /// Silence everywhere, and the knobs where they should be.
    void reset() noexcept SILVERLAND_NONBLOCKING;

    /// The knobs get there gradually, whatever the block size.
    void setControls(const AmplifierControls& controls) noexcept SILVERLAND_NONBLOCKING;

    void process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING;

    [[nodiscard]] const Nodes& nodes() const noexcept { return m_nodes; }
    [[nodiscard]] const PowerStage& powerStage() const noexcept { return m_power; }

private:
    /// Position of every control, from 0 to 1.
    struct Positions {
        double treble, middle, bass, bright, mid, deep;
        double reverbSend, reverbReturn, contour, dirty, gain, master, play;
    };
    static constexpr std::size_t controlCount = 13;
    static_assert(sizeof(Positions) == controlCount * sizeof(double));

    void moveControls() noexcept SILVERLAND_NONBLOCKING;
    void configure() noexcept SILVERLAND_NONBLOCKING;
    double processVolts(double guitar) noexcept SILVERLAND_NONBLOCKING;
    double reverbReturn(double plate) noexcept SILVERLAND_NONBLOCKING;

    double m_sampleRate = 48000.0;
    Oversampler m_oversampler;

    TriodeCurve m_curve;
    PassiveNetwork<1, 1> m_input;
    TriodeStage m_first;
    PassiveNetwork<8, 5> m_toneStack;
    TriodeStage m_second;
    PassiveNetwork<3, 3> m_mixer;
    TriodeStage m_third;
    PassiveNetwork<8, 6> m_masterNetwork;
    PowerStage m_power;

    // The reverb runs at the rate of the host: nothing above 4 kHz ever comes out of the springs.
    SpringTank m_tank;
    double m_sendGain = 0.0;
    double m_returnGain = 0.0;
    bool m_reverbIsOn = false;
    double m_sendCoefficient = 0.0;
    double m_sendLows = 0.0;
    double m_fadeCoefficient = 0.0;
    double m_sendFade = 1.0;
    double m_returnCoefficient = 0.0;
    double m_returnLows = 0.0;
    double m_sendSum = 0.0;
    double m_returnVolts = 0.0;
    double m_returnStep = 0.0;

    std::array<double, controlCount> m_targets{};
    std::array<double, controlCount> m_positions{};
    double m_controlCoefficient = 1.0;
    double m_playGain = 1.0;
    int m_samplesToNextControl = 0;

    Nodes m_nodes{};
};

} // namespace silverland
