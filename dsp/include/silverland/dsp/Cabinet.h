#pragma once

#include "silverland/dsp/ImpulseResponse.h"

namespace silverland {

/// Nothing is left of the sound of the cabinet after this time.
inline constexpr double cabinetSeconds = 0.06;

/// The cabinet: one open-back 12-inch speaker, made of filters and not of a recording, so free of
/// anyone's rights. The microphone goes from 0, in front of the centre of the cone, to 10, at its
/// edge. Not for the audio thread.
[[nodiscard]] ImpulseResponse makeCabinet(float microphonePosition = 5.0f);

} // namespace silverland
