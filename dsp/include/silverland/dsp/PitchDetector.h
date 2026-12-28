#pragma once

#include <span>
#include <vector>

namespace silverland {

/// Finds the note of a single string, for the tuner. Compares the sound with itself, later and
/// later: where they agree again, a whole number of periods has gone by (McLeod and Wyvill 2005).
/// Too slow for the audio thread, and not meant for it.
class PitchDetector {
public:
    static constexpr double lowestHertz = 38.0;
    static constexpr double highestHertz = 1000.0;
    /// How much sound it needs.
    static constexpr double windowSeconds = 0.11;

    /// Returns the pitch in hertz, or 0 without a clear note.
    [[nodiscard]] double detect(std::span<const float> samples, double sampleRate);

private:
    std::vector<float> m_slow; // the same sound at a lower rate
    std::vector<double> m_likeness;
};

/// A note of the equal temperament.
struct Note {
    int number = 69;    // as in MIDI: 69 is the A of the tuning fork
    double cents = 0.0; // -50 to 50, from the exact pitch
    [[nodiscard]] const char* name() const noexcept;
    [[nodiscard]] int octave() const noexcept { return number / 12 - 1; }
};

[[nodiscard]] Note noteOf(double hertz, double tuningFork = 440.0) noexcept;

} // namespace silverland
