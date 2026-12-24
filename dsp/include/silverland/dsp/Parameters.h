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

enum class Parameter : std::size_t { inputTrim, output, cabinet };

inline constexpr std::array<ParameterSpec, 3> parameterSpecs{{
    {"input_trim", "Input Trim", "dB", -12.0f, 12.0f, 0.0f, false},
    {"output", "Output", "dB", -36.0f, 12.0f, 0.0f, false},
    {"cabinet", "Cabinet", "", 0.0f, 1.0f, 1.0f, true},
}};

[[nodiscard]] constexpr const ParameterSpec& spec(Parameter parameter) noexcept {
    return parameterSpecs[static_cast<std::size_t>(parameter)];
}

[[nodiscard]] inline float decibelsToGain(float decibels) noexcept SILVERLAND_NONBLOCKING {
    return std::pow(10.0f, decibels * 0.05f);
}

} // namespace silverland
