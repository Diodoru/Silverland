#pragma once

#include "silverland/dsp/Chorus.h"
#include "silverland/dsp/Compressor.h"
#include "silverland/dsp/Fuzz.h"
#include "silverland/dsp/Overdrive.h"
#include "silverland/dsp/Oversampler.h"
#include "silverland/dsp/Realtime.h"
#include "silverland/dsp/SmoothedGain.h"

#include <span>

namespace silverland {

struct PedalControls {
    CompressorControls compressor{};
    OverdriveControls overdrive{};
    FuzzControls fuzz{};
    ChorusControls chorus{};
};

/// The four pedals between the guitar and the amplifier, in the order of the signal: compressor,
/// overdrive, fuzz, chorus. Each one is out of the circuit when it is off, as with a true bypass:
/// with all of them off, the sound goes through to the bit and nothing is computed.
class PedalBoard {
public:
    /// Allocates. Not for the audio thread.
    void prepare(double sampleRate);
    void reset() noexcept SILVERLAND_NONBLOCKING;
    void setControls(const PedalControls& controls) noexcept SILVERLAND_NONBLOCKING;

    /// In dBFS, as at the input of the amplifier.
    void process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING;

private:
    /// A footswitch: the pedal fades in and out, and starts afresh each time.
    struct Switch {
        SmoothedGain gain;
        bool isOn = false;
        bool isRunning = false;
        float now = 0.0f;
        /// Moves by one sample. Returns whether the pedal must be computed.
        bool advance() noexcept SILVERLAND_NONBLOCKING;
        void reset() noexcept SILVERLAND_NONBLOCKING;
    };

    PedalControls m_controls;
    Switch m_compressorSwitch, m_overdriveSwitch, m_fuzzSwitch, m_chorusSwitch;
    Switch m_loop; // the oversampled part: any of the first three
    Oversampler m_oversampler;
    Compressor m_compressor;
    Overdrive m_overdrive;
    Fuzz m_fuzz;
    Chorus m_chorus;
};

} // namespace silverland
