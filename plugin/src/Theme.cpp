#include "Theme.h"

Theme::Theme() {
    setColour(juce::PopupMenu::backgroundColourId, ink);
    setColour(juce::PopupMenu::textColourId, white);
    setColour(juce::PopupMenu::headerTextColourId, ice);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff27415c));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour(juce::TextButton::textColourOffId, white);
    setColour(juce::TextButton::textColourOnId, juce::Colours::white);
    setColour(juce::Slider::textBoxTextColourId, white);
    setColour(juce::BubbleComponent::backgroundColourId, ink.withAlpha(0.95f));
    setColour(juce::BubbleComponent::outlineColourId, white.withAlpha(0.2f));
    setColour(juce::TooltipWindow::textColourId, white);
    setColour(juce::TextEditor::backgroundColourId, night);
    setColour(juce::TextEditor::textColourId, white);
    setColour(juce::TextEditor::outlineColourId, white.withAlpha(0.25f));
    setColour(juce::TextEditor::focusedOutlineColourId, ice);
    setColour(juce::TextEditor::highlightColourId, ice.withAlpha(0.4f));
    setColour(juce::CaretComponent::caretColourId, ice);
}

juce::Font Theme::text(float size, bool isBold) {
    return juce::Font(
        juce::FontOptions("Segoe UI", size, isBold ? juce::Font::bold : juce::Font::plain));
}

juce::Font Theme::label(float size) {
    return juce::Font(juce::FontOptions("Bahnschrift", size, juce::Font::bold))
        .withExtraKerningFactor(0.06f);
}

/// The knobs of the header: a dark disc, a white hand, and an arc for the way made from zero.
void Theme::drawRotarySlider(juce::Graphics& graphics, int x, int y, int width, int height,
                             float position, float startAngle, float endAngle,
                             juce::Slider& slider) {
    const auto area = juce::Rectangle<int>(x, y, width, height).toFloat();
    const auto centre = area.getCentre();
    const float outer = std::min(area.getWidth(), area.getHeight()) / 2 - 2;
    const float radius = outer - 5;
    const float opacity = slider.isEnabled() ? 1.0f : 0.35f;

    const auto arc = [&](float from, float to, juce::Colour colour) {
        juce::Path path;
        path.addCentredArc(centre.x, centre.y, outer, outer, 0, from, to, true);
        graphics.setColour(colour.withMultipliedAlpha(opacity));
        graphics.strokePath(path, juce::PathStrokeType(2.5f, juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
    };
    const float angle = startAngle + position * (endAngle - startAngle);
    const auto neutral =
        static_cast<float>(slider.valueToProportionOfLength(slider.getDoubleClickReturnValue()));
    const float neutralAngle = startAngle + neutral * (endAngle - startAngle);
    arc(startAngle, endAngle, white.withAlpha(0.28f));
    arc(std::min(angle, neutralAngle), std::max(angle, neutralAngle), white);

    const auto disc = juce::Rectangle<float>(2 * radius, 2 * radius).withCentre(centre);
    graphics.setGradientFill({juce::Colour(0xff3a4048), centre.x, disc.getY(),
                              juce::Colour(0xff15181c), centre.x, disc.getBottom(), false});
    graphics.setOpacity(opacity);
    graphics.fillEllipse(disc);
    graphics.setColour(white.withAlpha(0.18f * opacity));
    graphics.drawEllipse(disc, 1.0f);
    graphics.setColour(white.withAlpha(opacity));
    graphics.drawLine({centre.getPointOnCircumference(radius * 0.25f, angle),
                       centre.getPointOnCircumference(radius * 0.88f, angle)},
                      2.4f);
}

void Theme::drawBubble(juce::Graphics& graphics, juce::BubbleComponent&, const juce::Point<float>&,
                       const juce::Rectangle<float>& body) {
    graphics.setColour(ink.withAlpha(0.95f));
    graphics.fillRoundedRectangle(body, 5.0f);
    graphics.setColour(white.withAlpha(0.2f));
    graphics.drawRoundedRectangle(body, 5.0f, 1.0f);
}

juce::Font Theme::getSliderPopupFont(juce::Slider&) {
    return text(14.0f, true);
}

juce::Font Theme::getPopupMenuFont() {
    return text(15.0f);
}

void Theme::drawPopupMenuBackground(juce::Graphics& graphics, int width, int height) {
    graphics.fillAll(ink);
    graphics.setColour(white.withAlpha(0.15f));
    graphics.drawRect(0, 0, width, height, 1);
}

void Theme::drawButtonBackground(juce::Graphics& graphics, juce::Button& button,
                                 const juce::Colour&, bool isHighlighted, bool isDown) {
    const auto area = button.getLocalBounds().toFloat().reduced(0.5f);
    // One choice among several: the present one is lit.
    const bool isChosen = button.getRadioGroupId() != 0 && button.getToggleState();
    graphics.setColour(isChosen ? ice.withAlpha(0.28f)
                                : white.withAlpha(isDown          ? 0.24f
                                                  : isHighlighted ? 0.16f
                                                                  : 0.08f));
    graphics.fillRoundedRectangle(area, 5.0f);
    graphics.setColour(isChosen ? ice : white.withAlpha(0.22f));
    graphics.drawRoundedRectangle(area, 5.0f, 1.0f);
}

juce::Font Theme::getTextButtonFont(juce::TextButton&, int) {
    return text(14.0f, true);
}
