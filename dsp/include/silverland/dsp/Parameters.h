#pragma once

#include "silverland/dsp/Realtime.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace silverland {

/// Everything the host needs to know about a parameter. The shell only translates this table.
struct ParameterSpec {
    /// Written in saved projects: never change it once shipped, and keep it plain ASCII.
    const char* id;
    const char* name;
    const char* unit;
    float minimum;
    float maximum;
    float defaultValue;
    bool isSwitch;

    /// Hosts have been seen sending NaN, and saved state can hold anything.
    [[nodiscard]] float sanitise(float value) const noexcept SILVERLAND_NONBLOCKING {
        return std::isfinite(value) ? std::clamp(value, minimum, maximum) : defaultValue;
    }
};

enum class Parameter : std::size_t {
    inputTrim,
    output,
    cabinet,
    // The front panel of the amplifier.
    volume,
    treble,
    middle,
    bass,
    presence,
    master,
    bright,
    midBoost,
    deep,
    dirtyPreamp,
    dirtyPower
};

inline constexpr std::array<ParameterSpec, 14> parameterSpecs{{
    {"input_trim", "Input Trim", "dB", -12.0f, 12.0f, 0.0f, false},
    {"output", "Output", "dB", -36.0f, 12.0f, 0.0f, false},
    {"cabinet", "Cabinet", "", 0.0f, 1.0f, 1.0f, true},
    {"volume", "Volume", "", 0.0f, 10.0f, 6.0f, false},
    {"treble", "Treble", "", 0.0f, 10.0f, 5.0f, false},
    {"middle", "Middle", "", 0.0f, 10.0f, 5.0f, false},
    {"bass", "Bass", "", 0.0f, 10.0f, 5.0f, false},
    {"presence", "Presence", "", 0.0f, 10.0f, 3.0f, false},
    {"master", "Master", "", 0.0f, 10.0f, 8.0f, false},
    {"bright", "Bright", "", 0.0f, 1.0f, 0.0f, true},
    {"mid_boost", "Mid Boost", "", 0.0f, 1.0f, 0.0f, true},
    {"deep", "Deep", "", 0.0f, 1.0f, 0.0f, true},
    {"dirty_preamp", "Dirty Pre", "", 0.0f, 1.0f, 0.0f, true},
    {"dirty_power", "Dirty Power", "", 0.0f, 1.0f, 0.0f, true},
}};

[[nodiscard]] constexpr const ParameterSpec& spec(Parameter parameter) noexcept {
    return parameterSpecs[static_cast<std::size_t>(parameter)];
}

[[nodiscard]] inline float decibelsToGain(float decibels) noexcept SILVERLAND_NONBLOCKING {
    return std::pow(10.0f, decibels * 0.05f);
}

} // namespace silverland
