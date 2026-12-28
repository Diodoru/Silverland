#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/// The colours, the lettering and the menus of the interface.
class Theme final : public juce::LookAndFeel_V4 {
public:
    static inline const juce::Colour night{0xff0b0d11};
    static inline const juce::Colour ink{0xff14171c};
    static inline const juce::Colour white{0xfff2f4f7};
    static inline const juce::Colour grey{0xff9aa3b0};
    static inline const juce::Colour ice{0xff6fc3ff};
    static inline const juce::Colour red{0xffff5a4a};

    Theme();

    /// Plain text.
    static juce::Font text(float size, bool isBold = false);
    /// Titles and labels, in the lettering of the panels.
    static juce::Font label(float size);

    void drawRotarySlider(juce::Graphics& graphics, int x, int y, int width, int height,
                          float position, float startAngle, float endAngle,
                          juce::Slider& slider) override;
    void drawBubble(juce::Graphics& graphics, juce::BubbleComponent& bubble,
                    const juce::Point<float>& tip, const juce::Rectangle<float>& body) override;
    juce::Font getSliderPopupFont(juce::Slider& slider) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground(juce::Graphics& graphics, int width, int height) override;
    void drawButtonBackground(juce::Graphics& graphics, juce::Button& button,
                              const juce::Colour& background, bool isHighlighted,
                              bool isDown) override;
    juce::Font getTextButtonFont(juce::TextButton& button, int height) override;
};
