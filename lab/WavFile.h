#pragma once

#include <string>
#include <vector>

struct MonoAudio {
    std::vector<float> samples;
    double sampleRate = 48000.0;
};

/// Reads the first channel of a WAV file: 16, 24 or 32 bits, integer or floating point.
/// Throws std::runtime_error if it cannot.
[[nodiscard]] MonoAudio readWav(const std::string& path);

/// Writes a mono WAV file in 32-bit floating point.
void writeWav(const std::string& path, const MonoAudio& audio);
