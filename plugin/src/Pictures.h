#pragma once

#include <juce_graphics/juce_graphics.h>

#include <array>
#include <cstddef>

/// The pictures of the interface, rendered by the tool in art/ and shared by every window. Each one
/// is decoded the first time it is asked for: together they would slow the opening of the window
/// down. Message thread only. One point of the interface is about two pixels.
class Pictures {
public:
    const juce::Image& ampOff() { return get(0); }
    const juce::Image& ampOn() { return get(1); }
    const juce::Image& cabinet() { return get(2); }
    const juce::Image& rackOff() { return get(3); }
    const juce::Image& rackOn() { return get(4); }
    const juce::Image& microphone() { return get(5); }
    const juce::Image& fader() { return get(6); }
    const juce::Image& pedalsOff() { return get(7); }
    const juce::Image& pedalsOn() { return get(8); }

    /// Draws the part of a picture that belongs at `area`, where it belongs.
    static void drawPart(juce::Graphics& graphics, const juce::Image& picture,
                         juce::Rectangle<float> area, float opacity = 1.0f);

    /// The same part, faded towards its edges: for a light that also colours its surroundings.
    [[nodiscard]] static juce::Image glowFrom(const juce::Image& picture,
                                              juce::Rectangle<float> area);

private:
    static constexpr std::size_t count = 9;
    const juce::Image& get(std::size_t index);

    std::array<juce::Image, count> m_images;
};
