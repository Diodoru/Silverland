#pragma once

#include "silverland/dsp/Parameters.h"

#include <array>
#include <cstddef>

namespace silverland {

/// A starting point: the whole front panel, and the output level that makes all of them about as
/// loud as each other. Without it the louder ones would always seem better, and hurt the ears.
/// Trim and cabinet are left alone: they depend on the guitar and on the player.
struct Preset {
    static constexpr auto firstParameter = static_cast<std::size_t>(Parameter::volume);
    static constexpr auto lastParameter = static_cast<std::size_t>(Parameter::sag);

    const char* name;
    float output; // dB
    /// In the order of the parameters, from the volume on.
    std::array<float, lastParameter - firstParameter + 1> values;
};

// Volume, treble, middle, bass, presence, master, then the switches: bright, mid, deep, dirty
// preamplifier, dirty power stage. Then reverb, dwell and sag. The first five were approved by ear
// (docs/listening/journal.md).
inline constexpr std::array<Preset, 7> presets{{
    {"Clean", 4.0f, {3.0f, 5.5f, 5.0f, 5.0f, 3.0f, 8.0f, 0, 0, 1, 0, 0, 0, 5.0f, 0}},
    {"Edge of breakup", -1.0f, {5.5f, 5.0f, 5.5f, 5.0f, 3.0f, 8.0f, 0, 0, 0, 0, 0, 0, 5.0f, 0}},
    {"Crunch", -6.0f, {6.5f, 5.0f, 6.5f, 4.5f, 3.5f, 7.0f, 0, 0, 0, 1, 0, 0, 5.0f, 0}},
    {"Cranked", -6.0f, {8.5f, 5.0f, 6.0f, 5.0f, 3.0f, 10.0f, 0, 0, 0, 0, 0, 0, 5.0f, 0}},
    {"Lead", -7.0f, {7.0f, 4.5f, 6.0f, 4.0f, 3.0f, 5.5f, 0, 1, 0, 1, 1, 0, 5.0f, 0}},
    {"Clean + reverb", 4.0f, {3.0f, 5.5f, 5.0f, 5.0f, 3.0f, 8.0f, 0, 0, 1, 0, 0, 4.0f, 5.0f, 0}},
    {"Blues souple", -0.5f, {6.0f, 5.0f, 6.0f, 5.0f, 3.0f, 8.0f, 0, 0, 0, 0, 0, 3.0f, 5.0f, 5.0f}},
}};

} // namespace silverland
