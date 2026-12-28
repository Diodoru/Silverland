#pragma once

#include <juce_graphics/juce_graphics.h>

/// The pictures of the interface, rendered by the tool in art/ and shared by every window.
/// One point of the interface is `sharpness` pixels.
class Pictures {
public:
    Pictures();

    juce::Image ampOff, ampOn, cabinet, rackOff, rackOn, microphone, fader;

    /// Draws the part of a picture that belongs at `area`, where it belongs.
    static void drawPart(juce::Graphics& graphics, const juce::Image& picture,
                         juce::Rectangle<float> area, float opacity = 1.0f);

    /// The same part, faded towards its edges: for a light that also colours its surroundings.
    [[nodiscard]] static juce::Image glowFrom(const juce::Image& picture,
                                              juce::Rectangle<float> area);
};
