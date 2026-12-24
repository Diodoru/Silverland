#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/// The front panel of a 1960s amplifier, drawn with vectors: no image file, sharp at any scale.
class AmpLookAndFeel final : public juce::LookAndFeel_V4 {
public:
    static inline const juce::Colour tolex{0xff17181b};
    static inline const juce::Colour lacquer{0xff0b0c0e};
    static inline const juce::Colour cloth{0xff8f959d};
    static inline const juce::Colour silver{0xffd3d7dc};
    static inline const juce::Colour lamp{0xff63b4ff};
    static inline const juce::Colour warning{0xffe0604c};

    AmpLookAndFeel();

    /// A knob with a "scale" property set has its numbers printed around it.
    static const juce::Identifier scaleProperty;

    void drawRotarySlider(juce::Graphics& graphics, int x, int y, int width, int height,
                          float position, float startAngle, float endAngle,
                          juce::Slider& slider) override;
    void drawToggleButton(juce::Graphics& graphics, juce::ToggleButton& button, bool isHighlighted,
                          bool isDown) override;
};
