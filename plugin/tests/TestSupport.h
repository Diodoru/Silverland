#pragma once

#include "PluginProcessor.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace test {

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

/// A decaying two-note signal, close enough to a plucked string for these tests.
inline std::vector<float> pluck(int length, float level = 0.3f) {
    std::vector<float> samples(static_cast<std::size_t>(length));
    for (int i = 0; i < length; ++i) {
        const double time = i / sampleRate;
        samples[static_cast<std::size_t>(i)] = static_cast<float>(
            level * std::exp(-3.0 * time) * (std::sin(690.0 * time) + std::sin(2070.0 * time)) / 2);
    }
    return samples;
}

/// Runs a mono signal through the plugin and returns the left output.
/// `nextLength` gives the length of each block.
template <typename NextLength>
std::vector<float> render(PluginProcessor& plugin, const std::vector<float>& input,
                          NextLength nextLength) {
    std::vector<float> output;
    output.reserve(input.size());
    juce::MidiBuffer midi;

    for (std::size_t start = 0; start < input.size();) {
        const auto length = std::min(static_cast<std::size_t>(nextLength()), input.size() - start);
        juce::AudioBuffer<float> buffer(2, static_cast<int>(length));
        buffer.clear();
        buffer.copyFrom(0, 0, input.data() + start, static_cast<int>(length));
        plugin.processBlock(buffer, midi);
        output.insert(output.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + length);
        start += length;
    }
    return output;
}

inline std::vector<float> render(PluginProcessor& plugin, const std::vector<float>& input) {
    return render(plugin, input, [] { return blockSize; });
}

inline void set(PluginProcessor& plugin, silverland::Parameter parameter, float value) {
    auto* target = plugin.parameters().getParameter(spec(parameter).id);
    target->setValueNotifyingHost(target->convertTo0to1(value));
}

inline float largestDifference(const std::vector<float>& a, const std::vector<float>& b) {
    float largest = a.size() == b.size() ? 0.0f : 1.0e9f;
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        largest = std::max(largest, std::abs(a[i] - b[i]));
    return largest;
}

inline float peak(const std::vector<float>& samples) {
    float largest = 0.0f;
    for (const float sample : samples)
        largest = std::max(largest, std::abs(sample));
    return largest;
}

inline bool allFinite(const std::vector<float>& samples) {
    return std::ranges::all_of(samples, [](float sample) { return std::isfinite(sample); });
}

/// A temporary 32-bit float WAV file, removed with the object.
class WavFile {
public:
    explicit WavFile(const std::vector<float>& samples, double rate = sampleRate)
        : m_file(juce::File::createTempFile(".wav")) {
        juce::AudioBuffer<float> buffer(1, static_cast<int>(samples.size()));
        buffer.copyFrom(0, 0, samples.data(), buffer.getNumSamples());

        std::unique_ptr<juce::OutputStream> stream = m_file.createOutputStream();
        const auto writer = juce::WavAudioFormat().createWriterFor(
            stream,
            juce::AudioFormatWriterOptions()
                .withSampleRate(rate)
                .withNumChannels(1)
                .withBitsPerSample(32)
                .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        writer->writeFromAudioSampleBuffer(buffer, 0, buffer.getNumSamples());
    }
    ~WavFile() { m_file.deleteFile(); }

    WavFile(const WavFile&) = delete;
    WavFile& operator=(const WavFile&) = delete;

    [[nodiscard]] const juce::File& file() const { return m_file; }

private:
    juce::File m_file;
};

/// A response that only changes the level: through it, the chain is transparent.
inline std::vector<float> impulse(int delay = 0) {
    std::vector<float> samples(static_cast<std::size_t>(delay) + 64, 0.0f);
    samples[static_cast<std::size_t>(delay)] = 1.0f;
    return samples;
}

/// The gain given to a one-sample response at `rate` by the level matching of the core.
inline float impulseGain(double rate = sampleRate) {
    return static_cast<float>(std::sqrt(10000.0 / rate));
}

} // namespace test
