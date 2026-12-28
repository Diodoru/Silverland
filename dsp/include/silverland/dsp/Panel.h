#pragma once

#include "silverland/dsp/Amplifier.h"
#include "silverland/dsp/Parameters.h"
#include "silverland/dsp/Realtime.h"
#include "silverland/dsp/StudioReverb.h"
#include "silverland/dsp/TapeEcho.h"

#include <array>
#include <cstddef>

namespace silverland {

/// A musical length, in quarter notes.
struct NoteLength {
    const char* name;
    double quarters;
};

/// The one closest to a time, at a given tempo, among those that the tape of the echo can hold.
[[nodiscard]] const NoteLength& closestNote(float milliseconds,
                                            double beatsPerMinute) noexcept SILVERLAND_NONBLOCKING;

/// The value of every parameter at one moment, and what it means for each part of the chain.
struct Panel {
    std::array<float, parameterCount> values = [] {
        std::array<float, parameterCount> defaults{};
        for (std::size_t i = 0; i < parameterCount; ++i)
            defaults[i] = parameterSpecs[i].defaultValue;
        return defaults;
    }();

    [[nodiscard]] float operator[](Parameter parameter) const noexcept SILVERLAND_NONBLOCKING {
        return values[static_cast<std::size_t>(parameter)];
    }
    [[nodiscard]] float& operator[](Parameter parameter) noexcept SILVERLAND_NONBLOCKING {
        return values[static_cast<std::size_t>(parameter)];
    }
    [[nodiscard]] bool isOn(Parameter parameter) const noexcept SILVERLAND_NONBLOCKING {
        return (*this)[parameter] >= 0.5f;
    }
    [[nodiscard]] int choice(Parameter parameter) const noexcept SILVERLAND_NONBLOCKING {
        return static_cast<int>((*this)[parameter] + 0.5f);
    }

    [[nodiscard]] AmplifierControls amplifier() const noexcept SILVERLAND_NONBLOCKING;
    /// Without a tempo, a synchronised echo keeps the time of its knob.
    [[nodiscard]] EchoControls echo(double beatsPerMinute) const noexcept SILVERLAND_NONBLOCKING;
    [[nodiscard]] ReverbControls reverb() const noexcept SILVERLAND_NONBLOCKING;
};

} // namespace silverland
