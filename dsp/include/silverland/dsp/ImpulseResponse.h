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

// None of these functions is for the audio thread.

/// Checks a response read from a file and makes it usable: cut to the maximum length, then brought
/// to an average gain of 0 dB from 80 Hz to 5 kHz, on a logarithmic frequency scale. That is close
/// to equal loudness on a guitar, not equal to it (docs/adr/0004-calibration-et-tests.md).
/// The response is left untouched when an error is returned.
[[nodiscard]] ImpulseResponseError conditionImpulseResponse(ImpulseResponse& response);

/// Root mean square gain between two frequencies, evenly spaced on a logarithmic scale, as the
/// energy of a guitar roughly is.
[[nodiscard]] double averageGain(const ImpulseResponse& response, double lowest, double highest);

/// The same loudspeaker at another sample rate: same gain at every frequency both rates can carry.
[[nodiscard]] ImpulseResponse resampled(const ImpulseResponse& response, double sampleRate);

} // namespace silverland
