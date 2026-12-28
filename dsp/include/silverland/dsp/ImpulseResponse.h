#pragma once

#include <vector>

namespace silverland {

/// A mono loudspeaker impulse response at its own sample rate.
struct ImpulseResponse {
    std::vector<float> samples;
    double sampleRate = 0.0;
};

// None of these functions is for the audio thread.

/// Root mean square gain between two frequencies, evenly spaced on a logarithmic scale, as the
/// energy of a guitar roughly is.
[[nodiscard]] double averageGain(const ImpulseResponse& response, double lowest, double highest);

/// The same loudspeaker at another sample rate: same gain at every frequency both rates can carry.
[[nodiscard]] ImpulseResponse resampled(const ImpulseResponse& response, double sampleRate);

} // namespace silverland
