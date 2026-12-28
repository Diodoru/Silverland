#pragma once

#include "silverland/dsp/Panel.h"
#include "silverland/dsp/Parameters.h"

#include <span>

namespace silverland {

/// A sound that comes with the plugin.
struct FactoryPreset {
    struct Setting {
        Parameter parameter;
        float value;
    };

    const char* category;
    const char* name; // UTF-8
    /// Only what differs from the defaults. The input is never there: it depends on the guitar and
    /// on the audio interface, not on the sound.
    std::span<const Setting> settings;

    [[nodiscard]] Panel panel() const;
};

/// All of them, by category. They are as loud as each other within about 1 LU (`lab presets`): a
/// louder one would always seem better.
[[nodiscard]] std::span<const FactoryPreset> factoryPresets() noexcept;

} // namespace silverland
