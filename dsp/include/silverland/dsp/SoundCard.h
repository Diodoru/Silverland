#pragma once

#include "silverland/dsp/Amplifier.h"

#include <cmath>
#include <numbers>

namespace silverland {

/// The audio interfaces that the guide knows (docs/adr/0004-calibration-et-tests.md). The Scarlett
/// 2i2 of the 4th generation and the 4i4 of the 3rd are one choice: half a decibel apart.
enum class SoundCard { focusrite, steinbergUr12 };

/// The peak voltage that makes 0 dBFS on the guitar input, at the minimum gain.
[[nodiscard]] inline double fullScaleVolts(SoundCard card) noexcept {
    // The manual of the UR12 gives 8.5 dBV on HI-Z.
    return card == SoundCard::steinbergUr12 ? std::numbers::sqrt2 * std::pow(10.0, 8.5 / 20)
                                            : Amplifier::inputVolts;
}

/// Where the Input must be, in decibels, for the amplifier to receive the voltage of the guitar.
[[nodiscard]] inline float inputTrimFor(SoundCard card) noexcept {
    return static_cast<float>(20 * std::log10(fullScaleVolts(card) / Amplifier::inputVolts));
}

} // namespace silverland
