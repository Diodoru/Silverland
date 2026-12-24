#pragma once

#include <vector>

namespace silverland {

/// A mono loudspeaker impulse response at its own sample rate.
struct ImpulseResponse {
    std::vector<float> samples;
    double sampleRate = 0.0;
};

enum class ImpulseResponseError { none, badSampleRate, empty, notFinite, silent };

/// Longer responses are cut: past this, it is the room and no longer the cabinet.
inline constexpr double maximumImpulseResponseSeconds = 0.5;

/// Checks a response read from a file and makes it usable: cut to the maximum length, then brought
/// to a common level so that switching cabinets does not change the loudness much.
/// Not for the audio thread. The response is left untouched when an error is returned.
[[nodiscard]] ImpulseResponseError conditionImpulseResponse(ImpulseResponse& response);

/// A plain guitar cabinet curve made of a few filters, so that the plugin is playable without any
/// file. It is a placeholder: the amp must not be judged through it.
[[nodiscard]] ImpulseResponse makeFallbackCabinet(double sampleRate);

} // namespace silverland
