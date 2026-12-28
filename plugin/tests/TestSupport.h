#pragma once

#include "PluginProcessor.h"

#include <juce_events/juce_events.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

namespace test {

constexpr double sampleRate = 48000.0;
constexpr int blockSize = 512;

/// A folder for the presets of the test, removed with the object, and so is what lies beside it.
class TemporaryFolder {
public:
    TemporaryFolder()
        // Several tests run at the same time, each in its own process.
        : m_root(juce::File::getSpecialLocation(juce::File::tempDirectory)
                     .getChildFile("silverland-test-" + juce::Uuid().toString())),
          m_folder(m_root.getChildFile("Presets")) {}
    ~TemporaryFolder() { m_root.deleteRecursively(); }

    TemporaryFolder(const TemporaryFolder&) = delete;
    TemporaryFolder& operator=(const TemporaryFolder&) = delete;

    [[nodiscard]] const juce::File& folder() const { return m_folder; }

private:
    juce::File m_root;
    juce::File m_folder;
};

/// A plugin ready to play, with the JUCE message loop that its parameters need.
struct Fixture {
    explicit Fixture(double rate = sampleRate) {
        plugin.setRateAndBufferSizeDetails(rate, blockSize); // as a host does
        plugin.prepareToPlay(rate, blockSize);
    }

    juce::ScopedJuceInitialiser_GUI juce;
    TemporaryFolder presetFolder;

private:
    // On the heap, as in a host: it is too large for the stack.
    std::unique_ptr<PluginProcessor> m_owner =
        std::make_unique<PluginProcessor>(presetFolder.folder());

public:
    PluginProcessor& plugin = *m_owner;
};

/// A decaying two-note signal, close enough to a plucked string for these tests.
inline std::vector<float> pluck(int length, float level = 0.05f) {
    std::vector<float> samples(static_cast<std::size_t>(length));
    for (int i = 0; i < length; ++i) {
        const double time = i / sampleRate;
        samples[static_cast<std::size_t>(i)] =
            static_cast<float>(static_cast<double>(level) * std::exp(-3.0 * time) *
                               (std::sin(690.0 * time) + std::sin(2070.0 * time)) / 2);
    }
    return samples;
}

struct Stereo {
    std::vector<float> left;
    std::vector<float> right;
};

/// Runs a mono signal through the plugin. `nextLength` gives the length of each block.
template <typename NextLength>
Stereo renderStereo(PluginProcessor& plugin, const std::vector<float>& input,
                    NextLength nextLength) {
    Stereo output;
    juce::MidiBuffer midi;
    for (std::size_t start = 0; start < input.size();) {
        const auto length = std::min(static_cast<std::size_t>(nextLength()), input.size() - start);
        juce::AudioBuffer<float> buffer(2, static_cast<int>(length));
        buffer.clear();
        buffer.copyFrom(0, 0, input.data() + start, static_cast<int>(length));
        plugin.processBlock(buffer, midi);
        output.left.insert(output.left.end(), buffer.getReadPointer(0),
                           buffer.getReadPointer(0) + length);
        output.right.insert(output.right.end(), buffer.getReadPointer(1),
                            buffer.getReadPointer(1) + length);
        start += length;
    }
    return output;
}

inline std::vector<float> render(PluginProcessor& plugin, const std::vector<float>& input) {
    return renderStereo(plugin, input, [] { return blockSize; }).left;
}

inline void set(PluginProcessor& plugin, silverland::Parameter parameter, float value) {
    auto* target = plugin.parameters().getParameter(spec(parameter).id);
    target->setValueNotifyingHost(target->convertTo0to1(value));
}

inline float get(PluginProcessor& plugin, silverland::Parameter parameter) {
    return plugin.parameters().getRawParameterValue(spec(parameter).id)->load();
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

inline std::vector<float> silence(int length) {
    return std::vector<float>(static_cast<std::size_t>(length), 0.0f);
}

} // namespace test
