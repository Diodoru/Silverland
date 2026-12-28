#pragma once

#include "silverland/dsp/DelayLine.h"
#include "silverland/dsp/Realtime.h"
#include "silverland/dsp/SmoothedGain.h"
#include "silverland/dsp/SpringTank.h"

#include <array>
#include <cstddef>
#include <span>

namespace silverland {

enum class ReverbMode { room, plate, hall, shimmer, spring };

struct ReverbControls {
    bool on = false;
    ReverbMode mode = ReverbMode::plate;
    float preDelayMilliseconds = 20.0f;
    float decaySeconds = 2.5f;
    float lowCutHertz = 150.0f;
    float highCutHertz = 6000.0f;
    float mix = 3.0f; // 0 to 10
};

/// The studio reverb, after the cabinet and in stereo. Eight delay lines feed one another through
/// an orthogonal matrix, each losing what its length must lose (Jot and Chaigne 1991).
///
/// The first four rooms share this engine but nothing else: size, first reflections, density,
/// brightness and movement are their own. The shimmer also sends the tail back one octave higher.
/// The spring is the reverb of the original amplifier, with a tank of its own.
class StudioReverb {
public:
    static constexpr float longestPreDelay = 250.0f;

    /// Allocates. Not for the audio thread.
    void prepare(double sampleRate);
    void reset() noexcept SILVERLAND_NONBLOCKING;
    void setControls(const ReverbControls& controls) noexcept SILVERLAND_NONBLOCKING;

    /// Both spans have the same length.
    void process(std::span<float> left, std::span<float> right) noexcept SILVERLAND_NONBLOCKING;

private:
    static constexpr std::size_t lineCount = 8;
    static constexpr std::size_t diffuserCount = 4;
    using Lines = std::array<float, lineCount>;

    struct Line {
        DelayLine delay;
        double length = 0.0;
        float gain = 0.0f;
        float damping = 0.0f;
        float state = 0.0f;
    };
    struct Diffuser {
        DelayLine delay;
        std::size_t length = 1;
        float process(float input, float gain) noexcept SILVERLAND_NONBLOCKING;
    };
    /// Second-order filters for the cuts of the wet sound. They remember what went in and out,
    /// which stays true when their frequency moves. In double precision, for the lowest ones.
    struct Cut {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        double process(double input) noexcept SILVERLAND_NONBLOCKING;
    };

    void enter(ReverbMode mode) noexcept SILVERLAND_NONBLOCKING;
    void empty() noexcept SILVERLAND_NONBLOCKING;
    void settle() noexcept SILVERLAND_NONBLOCKING;
    void glide() noexcept SILVERLAND_NONBLOCKING;
    void setDecay(double seconds) noexcept SILVERLAND_NONBLOCKING;
    void setCuts(double low, double high) noexcept SILVERLAND_NONBLOCKING;
    std::array<float, 2> ring(std::array<float, 2> entering) noexcept SILVERLAND_NONBLOCKING;
    std::array<float, 2> shake(std::array<float, 2> entering) noexcept SILVERLAND_NONBLOCKING;
    float octaveUp(float input) noexcept SILVERLAND_NONBLOCKING;
    double bestOffset(double from, double reference) const noexcept SILVERLAND_NONBLOCKING;

    double m_sampleRate = 48000.0;
    ReverbControls m_controls;
    ReverbMode m_mode = ReverbMode::plate;

    std::array<DelayLine, 2> m_preDelay;
    double m_preDelaySamples = 0.0;
    double m_preDelayCoefficient = 1.0;
    std::array<std::array<Diffuser, diffuserCount>, 2> m_diffusers;
    std::array<Line, lineCount> m_lines;
    std::array<double, lineCount> m_phases{};
    double m_decay = 2.5;
    double m_lowCut = 150.0;
    double m_highCut = 6000.0;
    double m_glideCoefficient = 1.0;
    float m_level = 1.0f;
    int m_samplesToNextControl = 0;

    DelayLine m_octave;
    struct OctaveHead {
        double phase = 0.0;
        double offset = 0.0;
    };
    std::array<OctaveHead, 2> m_octaveHeads{};
    OnePole m_octaveTone;
    OnePole m_octaveLows;
    float m_octaveGain = 0.0f;
    float m_octaveSample = 0.0f;

    SpringTank m_springs;
    OnePole m_springLows;

    std::array<std::array<Cut, 2>, 2> m_cuts;

    SmoothedGain m_dry, m_wet;
    /// Falls to zero to change rooms or to switch off, so that nobody hears the walls move.
    SmoothedGain m_door;
    bool m_isEmpty = true;
};

} // namespace silverland
