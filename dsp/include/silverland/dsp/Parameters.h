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
    enum class Kind { knob, toggle, choice };

    /// Written in saved projects: never change it once shipped, and keep it plain ASCII.
    const char* id;
    /// As printed on the panel.
    const char* name;
    const char* unit;
    float minimum;
    float maximum;
    float defaultValue;
    Kind kind = Kind::knob;
    /// The value half way, for a knob that is not linear. Zero if it is.
    float centre = 0.0f;
    /// The names of a choice, in UTF-8.
    std::span<const char* const> choices = {};

    /// Hosts have been seen sending NaN, and saved state can hold anything.
    [[nodiscard]] float sanitise(float value) const noexcept SILVERLAND_NONBLOCKING {
        return std::isfinite(value) ? std::clamp(value, minimum, maximum) : defaultValue;
    }
};

enum class Parameter : std::size_t {
    inputTrim,
    output,
    // The amplifier, from left to right.
    treble,
    middle,
    bass,
    bright,
    mid,
    deep,
    contour,
    dirty,
    gain,
    master,
    play,
    // The microphone in front of the cabinet.
    microphonePosition,
    // The echo.
    echoOn,
    echoMode,
    echoTime,
    echoSync,
    echoFeedback,
    echoModulation,
    echoDrive,
    echoBass,
    echoTreble,
    echoWidth,
    echoMix,
    // The studio reverb.
    spaceOn,
    spaceMode,
    spacePreDelay,
    spaceDecay,
    spaceLowCut,
    spaceHighCut,
    spaceMix,
    // The pedals, in the order of the signal. At the end, as anything that comes later: a host may
    // know a parameter by its rank.
    compressorOn,
    compressorOutput,
    compressorSensitivity,
    driveOn,
    driveDrive,
    driveAccent,
    driveTone,
    driveLevel,
    driveRock,
    fuzzOn,
    fuzzVolume,
    fuzzFuzz,
    chorusOn,
    chorusRate,
    chorusDepth,
    // The gate, at the entrance.
    gate,
    count
};

inline constexpr auto parameterCount = static_cast<std::size_t>(Parameter::count);

inline constexpr std::array<const char*, 3> echoModeNames{"Simple", "Deux têtes", "Ping-pong"};
inline constexpr std::array<const char*, 5> spaceModeNames{"Room", "Plate", "Hall", "Shimmer",
                                                           "Spring"};

// Some identifiers are older than the names: "volume" is the gain. They stay, or older projects
// would lose their settings. "dwell" and "reverb" belonged to the springs that were in the
// amplifier: never use them again for something else.
inline constexpr std::array<ParameterSpec, parameterCount> parameterSpecs = [] {
    using enum ParameterSpec::Kind;
    return std::array<ParameterSpec, parameterCount>{{
        {"input_trim", "Input", "dB", -12.0f, 12.0f, 0.0f},
        {"output", "Output", "dB", -36.0f, 12.0f, 0.0f},
        {"treble", "Treble", "", 0.0f, 10.0f, 5.0f},
        {"middle", "Middle", "", 0.0f, 10.0f, 5.0f},
        {"bass", "Bass", "", 0.0f, 10.0f, 5.0f},
        {"bright", "Bright", "", 0.0f, 1.0f, 0.0f, toggle},
        {"mid_boost", "Mid", "", 0.0f, 1.0f, 0.0f, toggle},
        {"deep", "Deep", "", 0.0f, 1.0f, 0.0f, toggle},
        {"contour", "Contour", "", 0.0f, 10.0f, 5.0f},
        {"dirty", "Dirty", "", 0.0f, 1.0f, 0.0f, toggle},
        {"volume", "Gain", "", 0.0f, 10.0f, 5.0f},
        {"master", "Master", "", 0.0f, 10.0f, 8.0f},
        {"play", "Play", "", 0.0f, 1.0f, 1.0f, toggle},
        {"mic_position", "Mic Position", "", 0.0f, 10.0f, 5.0f},
        {"echo_on", "Echo", "", 0.0f, 1.0f, 0.0f, toggle},
        {"echo_mode", "Echo Mode", "", 0.0f, 2.0f, 0.0f, choice, 0.0f, echoModeNames},
        {"echo_time", "Echo Time", "ms", 40.0f, 1500.0f, 400.0f, knob, 400.0f},
        {"echo_sync", "Echo Sync", "", 0.0f, 1.0f, 0.0f, toggle},
        {"echo_feedback", "Echo Feedback", "", 0.0f, 10.0f, 3.5f},
        {"echo_mod", "Echo Mod", "", 0.0f, 10.0f, 2.0f},
        {"echo_drive", "Echo Drive", "", 0.0f, 10.0f, 3.0f},
        {"echo_bass", "Echo Bass", "", 0.0f, 10.0f, 5.0f},
        {"echo_treble", "Echo Treble", "", 0.0f, 10.0f, 5.0f},
        {"echo_width", "Echo Width", "", 0.0f, 10.0f, 5.0f},
        {"echo_mix", "Echo Mix", "", 0.0f, 10.0f, 3.0f},
        {"space_on", "Reverb", "", 0.0f, 1.0f, 0.0f, toggle},
        {"space_mode", "Reverb Mode", "", 0.0f, 4.0f, 1.0f, choice, 0.0f, spaceModeNames},
        {"space_predelay", "Reverb Pre-Delay", "ms", 0.0f, 250.0f, 20.0f, knob, 60.0f},
        {"space_decay", "Reverb Decay", "s", 0.3f, 12.0f, 2.5f, knob, 2.5f},
        {"space_low_cut", "Reverb Low Cut", "Hz", 20.0f, 1000.0f, 150.0f, knob, 150.0f},
        {"space_high_cut", "Reverb High Cut", "Hz", 1000.0f, 16000.0f, 6000.0f, knob, 5000.0f},
        {"space_mix", "Reverb Mix", "", 0.0f, 10.0f, 3.0f},
        {"comp_on", "Compressor", "", 0.0f, 1.0f, 0.0f, toggle},
        {"comp_output", "Compressor Output", "", 0.0f, 10.0f, 3.0f},
        {"comp_sensitivity", "Compressor Sensitivity", "", 0.0f, 10.0f, 5.0f},
        {"drive_on", "Overdrive", "", 0.0f, 1.0f, 0.0f, toggle},
        {"drive_drive", "Overdrive Drive", "", 0.0f, 10.0f, 4.0f},
        {"drive_accent", "Overdrive Accent", "", 0.0f, 10.0f, 5.0f},
        {"drive_tone", "Overdrive Tone", "", 0.0f, 10.0f, 5.0f},
        {"drive_level", "Overdrive Level", "", 0.0f, 10.0f, 2.0f},
        {"drive_rock", "Overdrive Rock", "", 0.0f, 1.0f, 1.0f, toggle},
        {"fuzz_on", "Fuzz", "", 0.0f, 1.0f, 0.0f, toggle},
        {"fuzz_volume", "Fuzz Volume", "", 0.0f, 10.0f, 6.0f},
        {"fuzz_fuzz", "Fuzz Amount", "", 0.0f, 10.0f, 7.0f},
        {"chorus_on", "Chorus", "", 0.0f, 1.0f, 0.0f, toggle},
        {"chorus_rate", "Chorus Rate", "", 0.0f, 10.0f, 3.0f},
        {"chorus_depth", "Chorus Depth", "", 0.0f, 10.0f, 5.0f},
        {"gate", "Gate", "", -80.0f, -30.0f, -80.0f}, // in decibels, and off at the bottom
    }};
}();

[[nodiscard]] constexpr const ParameterSpec& spec(Parameter parameter) noexcept {
    return parameterSpecs[static_cast<std::size_t>(parameter)];
}

/// They follow the guitar and the audio interface, not the sound: no preset touches them.
[[nodiscard]] constexpr bool belongsToPresets(Parameter parameter) noexcept {
    return parameter != Parameter::inputTrim && parameter != Parameter::gate;
}

[[nodiscard]] inline float decibelsToGain(float decibels) noexcept SILVERLAND_NONBLOCKING {
    return std::pow(10.0f, decibels * 0.05f);
}

} // namespace silverland
