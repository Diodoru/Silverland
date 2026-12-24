#include "AmpLookAndFeel.h"

#include <numbers>

const juce::Identifier AmpLookAndFeel::scaleProperty{"scale"};

AmpLookAndFeel::AmpLookAndFeel() {
    setColour(juce::Label::textColourId, silver);
    setColour(juce::ToggleButton::textColourId, silver);
    setColour(juce::Slider::textBoxTextColourId, silver);
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xff2a2d32));
    setColour(juce::TextButton::textColourOffId, silver);
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff2a2d32));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff4a4f57));
    setColour(juce::ComboBox::textColourId, silver);
    setColour(juce::ComboBox::arrowColourId, silver);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff2a2d32));
    setColour(juce::PopupMenu::textColourId, silver);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff44607a));
}

void AmpLookAndFeel::drawRotarySlider(juce::Graphics& graphics, int x, int y, int width, int height,
                                      float position, float startAngle, float endAngle,
                                      juce::Slider& slider) {
    const auto area = juce::Rectangle<int>(x, y, width, height).toFloat();
    const auto centre = area.getCentre();
    const bool hasScale = slider.getProperties()[scaleProperty];
    const float outer = std::min(area.getWidth(), area.getHeight()) / 2;
    const float skirt = hasScale ? outer - 15.0f : outer - 2.0f;

    if (hasScale) {
        graphics.setColour(silver);
        graphics.setFont(juce::FontOptions(11.0f));
        for (int number = 0; number <= 10; ++number) {
            const float angle =
                startAngle + (endAngle - startAngle) * static_cast<float>(number) / 10;
            const auto place = centre.getPointOnCircumference(outer - 6.0f, angle);
            graphics.drawText(juce::String(number),
                              juce::Rectangle<float>(20.0f, 12.0f).withCentre(place),
                              juce::Justification::centred, false);
        }
    }

    const auto disc = [&](float radius) {
        return juce::Rectangle<float>(2 * radius, 2 * radius).withCentre(centre);
    };
    // Skirt, then body, then brushed aluminium cap.
    graphics.setGradientFill({juce::Colour(0xff3c4046), centre.x, centre.y - skirt,
                              juce::Colour(0xff121316), centre.x, centre.y + skirt, false});
    graphics.fillEllipse(disc(skirt));
    graphics.setColour(juce::Colours::black.withAlpha(0.7f));
    graphics.drawEllipse(disc(skirt), 1.0f);

    const float body = skirt * 0.74f;
    graphics.setGradientFill({juce::Colour(0xff26282c), centre.x, centre.y - body,
                              juce::Colour(0xff060607), centre.x, centre.y + body, false});
    graphics.fillEllipse(disc(body));

    const float cap = skirt * 0.5f;
    graphics.setGradientFill({silver.brighter(0.2f), centre.x - cap, centre.y - cap,
                              juce::Colour(0xff7b8189), centre.x + cap, centre.y + cap, false});
    graphics.fillEllipse(disc(cap));

    const float angle = startAngle + position * (endAngle - startAngle);
    const juce::Line<float> pointer(centre.getPointOnCircumference(cap, angle),
                                    centre.getPointOnCircumference(skirt - 1.5f, angle));
    graphics.setColour(juce::Colours::white);
    graphics.drawLine(pointer, 2.5f);
}

void AmpLookAndFeel::drawToggleButton(juce::Graphics& graphics, juce::ToggleButton& button,
                                      bool isHighlighted, bool) {
    auto area = button.getLocalBounds().toFloat();
    const bool isOn = button.getToggleState();

    // The bat of the switch goes up when it is on.
    const auto plate = area.removeFromLeft(26.0f).withSizeKeepingCentre(18.0f, 30.0f);
    graphics.setColour(juce::Colour(0xff34383e).brighter(isHighlighted ? 0.15f : 0.0f));
    graphics.fillRoundedRectangle(plate, 5.0f);
    graphics.setColour(juce::Colours::black);
    graphics.fillEllipse(plate.withSizeKeepingCentre(10.0f, 10.0f));

    const auto centre = plate.getCentre();
    const juce::Point<float> tip(centre.x, isOn ? plate.getY() + 5.0f : plate.getBottom() - 5.0f);
    graphics.setColour(silver);
    graphics.drawLine({centre, tip}, 4.0f);
    graphics.fillEllipse(juce::Rectangle<float>(8.0f, 8.0f).withCentre(tip));

    graphics.setColour(isOn ? lamp : silver.withAlpha(0.75f));
    graphics.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    graphics.drawFittedText(button.getButtonText(), area.withTrimmedLeft(6.0f).toNearestInt(),
                            juce::Justification::centredLeft, 2);
}
