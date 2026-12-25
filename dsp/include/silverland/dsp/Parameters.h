#pragma once

#include "silverland/dsp/Realtime.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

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
    enum class Kind { knob, toggle, choice } kind;
    /// The names of a choice. In French and UTF-8, since they are only shown.
    std::span<const char* const> choices = {};
    /// The cabinet is computed outside the audio thread, too late for an automation.
    bool isAutomatable = true;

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
    dirtyPower,
    reverb,
    dwell,
    sag,
    // How the built-in cabinet is recorded.
    cabinetModel,
    microphone,
    microphonePosition
};

inline constexpr std::array<const char*, 4> cabinetNames{"1x12 ouvert", "2x12 ouvert",
                                                         "4x10 ouvert", "4x12 fermé"};
inline constexpr std::array<const char*, 3> microphoneNames{"Dynamique", "Ruban", "Statique"};

inline constexpr std::array<ParameterSpec, 20> parameterSpecs{{
    {"input_trim", "Input Trim", "dB", -12.0f, 12.0f, 0.0f, ParameterSpec::Kind::knob},
    {"output", "Output", "dB", -36.0f, 12.0f, 0.0f, ParameterSpec::Kind::knob},
    {"cabinet", "Cabinet", "", 0.0f, 1.0f, 1.0f, ParameterSpec::Kind::toggle},
    {"volume", "Volume", "", 0.0f, 10.0f, 6.0f, ParameterSpec::Kind::knob},
    {"treble", "Treble", "", 0.0f, 10.0f, 5.0f, ParameterSpec::Kind::knob},
    {"middle", "Middle", "", 0.0f, 10.0f, 5.0f, ParameterSpec::Kind::knob},
    {"bass", "Bass", "", 0.0f, 10.0f, 5.0f, ParameterSpec::Kind::knob},
    {"presence", "Presence", "", 0.0f, 10.0f, 3.0f, ParameterSpec::Kind::knob},
    {"master", "Master", "", 0.0f, 10.0f, 8.0f, ParameterSpec::Kind::knob},
    {"bright", "Bright", "", 0.0f, 1.0f, 0.0f, ParameterSpec::Kind::toggle},
    {"mid_boost", "Mid Boost", "", 0.0f, 1.0f, 0.0f, ParameterSpec::Kind::toggle},
    {"deep", "Deep", "", 0.0f, 1.0f, 0.0f, ParameterSpec::Kind::toggle},
    {"dirty_preamp", "Dirty Pre", "", 0.0f, 1.0f, 0.0f, ParameterSpec::Kind::toggle},
    {"dirty_power", "Dirty Power", "", 0.0f, 1.0f, 0.0f, ParameterSpec::Kind::toggle},
    {"reverb", "Reverb", "", 0.0f, 10.0f, 0.0f, ParameterSpec::Kind::knob},
    {"dwell", "Dwell", "", 0.0f, 10.0f, 5.0f, ParameterSpec::Kind::knob},
    {"sag", "Sag", "", 0.0f, 10.0f, 0.0f, ParameterSpec::Kind::knob},
    {"cabinet_model", "Cabinet Model", "", 0.0f, 3.0f, 0.0f, ParameterSpec::Kind::choice,
     cabinetNames, false},
    {"microphone", "Microphone", "", 0.0f, 2.0f, 0.0f, ParameterSpec::Kind::choice, microphoneNames,
     false},
    {"mic_position", "Mic Position", "", 0.0f, 10.0f, 5.0f, ParameterSpec::Kind::knob, {}, false},
}};

[[nodiscard]] constexpr const ParameterSpec& spec(Parameter parameter) noexcept {
    return parameterSpecs[static_cast<std::size_t>(parameter)];
}

[[nodiscard]] inline float decibelsToGain(float decibels) noexcept SILVERLAND_NONBLOCKING {
    return std::pow(10.0f, decibels * 0.05f);
}

} // namespace silverland
