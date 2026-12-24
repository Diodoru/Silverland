#pragma once

#include "silverland/dsp/Parameters.h"

#include <array>
#include <cstddef>

namespace silverland {

/// A starting point on the front panel. Trim, output and cabinet are left alone: they depend on the
/// guitar and on the room, not on the sound of the amplifier.
struct Preset {
    static constexpr auto firstParameter = static_cast<std::size_t>(Parameter::volume);

    const char* name;
    /// In the order of the parameters, from the volume on.
    std::array<float, parameterSpecs.size() - firstParameter> values;
};

// Volume, treble, middle, bass, presence, master, then the switches: bright, mid, deep, dirty
// preamplifier, dirty power stage.
inline constexpr std::array<Preset, 5> presets{{
    {"Clean", {3.0f, 5.5f, 5.0f, 5.0f, 3.0f, 7.0f, 0, 0, 0, 0, 0}},
    {"Edge of breakup", {5.0f, 5.0f, 5.5f, 4.5f, 3.0f, 6.0f, 0, 0, 0, 0, 0}},
    {"Crunch", {6.5f, 5.0f, 6.5f, 4.0f, 3.5f, 6.5f, 0, 0, 0, 1, 0}},
    {"Cranked", {8.0f, 5.0f, 6.0f, 3.5f, 3.0f, 9.0f, 0, 0, 0, 0, 0}},
    {"Lead", {7.0f, 4.5f, 6.0f, 3.5f, 3.0f, 5.5f, 0, 1, 0, 1, 1}},
}};

} // namespace silverland
