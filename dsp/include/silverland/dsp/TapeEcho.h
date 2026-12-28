#pragma once

#include "silverland/dsp/DelayLine.h"
#include "silverland/dsp/Realtime.h"
#include "silverland/dsp/SmoothedGain.h"

#include <array>
#include <span>

namespace silverland {

enum class EchoMode { single, twoHeads, pingPong };

/// The panel of the echo. Everything but the time goes from 0 to 10.
struct EchoControls {
    bool on = false;
    EchoMode mode = EchoMode::single;
    float milliseconds = 400.0f;
    float feedback = 3.5f;
    float modulation = 2.0f;
    float drive = 3.0f;
    float bass = 5.0f;
    float treble = 5.0f;
    float width = 5.0f;
    float mix = 3.0f;
};

/// A stereo tape echo. The sound goes round a loop that wears it out: each repeat is a little more
/// saturated, and loses some lows and highs. When the time changes the tape speeds up or slows
/// down, so the pitch bends instead of clicking.
class TapeEcho {
public:
    static constexpr float shortest = 40.0f;
    static constexpr float longest = 1500.0f;

    /// Allocates. Not for the audio thread.
    void prepare(double sampleRate);
    void reset() noexcept SILVERLAND_NONBLOCKING;
    void setControls(const EchoControls& controls) noexcept SILVERLAND_NONBLOCKING;

    /// Both spans have the same length.
    void process(std::span<float> left, std::span<float> right) noexcept SILVERLAND_NONBLOCKING;

private:
    /// What one pass on the tape does to the sound.
    struct Wear {
        OnePole lows, highs, moreHighs;
    };
    void setTone(float bass, float treble) noexcept SILVERLAND_NONBLOCKING;
    float wearOut(Wear& wear, float sample) const noexcept SILVERLAND_NONBLOCKING;

    double m_sampleRate = 48000.0;
    EchoControls m_controls;
    EchoMode m_mode = EchoMode::single;
    std::array<DelayLine, 2> m_tape;
    std::array<Wear, 2> m_wear;

    double m_delay = 0.0;
    double m_followedDelay = 0.0;
    double m_delayCoefficient = 1.0;
    double m_wowPhase = 0.0;
    double m_flutterPhase = 0.0;

    // Each knob slides, so that nothing clicks.
    SmoothedGain m_power, m_dry, m_wet, m_feedback, m_width, m_drive, m_modulation, m_bass,
        m_treble;
    float m_heardBass = 5.0f;
    float m_heardTreble = 5.0f;
    int m_samplesToNextControl = 0;
    /// Falls to zero to change modes: the heads move, on the tape as well, without a click.
    SmoothedGain m_door;
    bool m_isEmpty = true;
};

} // namespace silverland
