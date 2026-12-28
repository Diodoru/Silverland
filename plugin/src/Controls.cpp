#include "Controls.h"

#include <algorithm>
#include <cmath>

using silverland::Parameter;
using silverland::spec;

namespace {

constexpr float halfTurn = juce::MathConstants<float>::pi;
/// Two seconds: the time to look up from the guitar.
constexpr int redTicks = 60;

juce::Rectangle<int> around(float x, float y, float radius) {
    return juce::Rectangle<float>(2 * radius, 2 * radius).withCentre({x, y}).toNearestInt();
}

} // namespace

Knob::Knob(State& state, Parameter parameter, const char* help)
    : m_attachment(state, spec(parameter).id, *this) {
    const auto& description = spec(parameter);
    setSliderStyle(RotaryHorizontalVerticalDrag);
    setTextBoxStyle(NoTextBox, true, 0, 0);
    setRotaryParameters(halfTurn * 1.25f, halfTurn * 2.75f, true);
    setMouseDragSensitivity(220);
    setScrollWheelEnabled(true);
    setDoubleClickReturnValue(true, static_cast<double>(description.defaultValue));
    if (*description.unit != 0)
        setTextValueSuffix(juce::String(" ") + description.unit);
    setTitle(description.name);
    setTooltip(juce::String(description.name).toUpperCase() + "  -  " +
               juce::String::fromUTF8(help));
}

SceneKnob::SceneKnob(State& state, Parameter parameter, const char* help, float centreX,
                     float centreY, float radius, Body body)
    : Knob(state, parameter, help), m_radius(radius), m_body(body) {
    setBounds(around(centreX, centreY, radius + 4));
}

bool SceneKnob::hitTest(int x, int y) {
    const auto centre = getLocalBounds().toFloat().getCentre();
    return centre.getDistanceFrom(juce::Point<int>(x, y).toFloat()) <= m_radius + 3;
}

void SceneKnob::paint(juce::Graphics& graphics) {
    const auto centre = getLocalBounds().toFloat().getCentre();
    const auto range = getRotaryParameters();
    const float angle =
        range.startAngleRadians + static_cast<float>(valueToProportionOfLength(getValue())) *
                                      (range.endAngleRadians - range.startAngleRadians);
    const auto mark = [&](float from, float to, float thickness, juce::Colour colour) {
        graphics.setColour(colour);
        graphics.drawLine({centre.getPointOnCircumference(from * m_radius, angle),
                           centre.getPointOnCircumference(to * m_radius, angle)},
                          thickness);
    };
    if (m_body == Body::plastic) {
        mark(0.28f, 0.90f, m_radius * 0.13f, juce::Colour(0xfff1efe6));
    } else {
        // A groove filled with black paint across the skirt and the cap, white across the black
        // ring.
        const float width = m_radius * 0.10f;
        mark(0.73f, 0.97f, width, juce::Colour(0xff0c0e12));
        mark(0.16f, 0.52f, width, juce::Colour(0xff0c0e12));
        mark(0.57f, 0.70f, width, juce::Colours::white);
    }
    if (isMouseOverOrDragging() && isEnabled()) {
        graphics.setColour(juce::Colours::white.withAlpha(0.16f));
        graphics.drawEllipse(
            juce::Rectangle<float>(2 * m_radius + 5, 2 * m_radius + 5).withCentre(centre), 2.0f);
    }
}

Selector::Selector(State& state, Parameter parameter, const char* help, scene::Point centre,
                   float from, float to)
    : SceneKnob(state, parameter, help, centre.x, centre.y, scene::rack::selectorRadius) {
    setRotaryParameters(2 * halfTurn + juce::degreesToRadians(from),
                        2 * halfTurn + juce::degreesToRadians(to), true);
    setMouseDragSensitivity(120);
}

Fader::Fader(State& state, Parameter parameter, const char* help, float centreX,
             const juce::Image& cap)
    : Knob(state, parameter, help), m_cap(cap) {
    setSliderStyle(LinearVertical);
    setSliderSnapsToMousePosition(false); // touching the cap must not move it
    setMouseDragSensitivity(juce::roundToInt(scene::rack::faderBottom - scene::rack::faderTop));
    setBounds(juce::Rectangle<float>(centreX - 24, scene::rack::faderTop - 16, 48,
                                     scene::rack::faderBottom - scene::rack::faderTop + 32)
                  .toNearestInt());
}

void Fader::paint(juce::Graphics& graphics) {
    const float travel = scene::rack::faderBottom - scene::rack::faderTop;
    const float y = 16 + travel * (1 - static_cast<float>(valueToProportionOfLength(getValue())));
    const juce::Rectangle<float> cap(0, y - 16, 48, 32);
    // Its shadow falls down and to the right, like all the others of the picture.
    for (int i = 4; i > 0; --i) {
        graphics.setColour(juce::Colours::black.withAlpha(0.13f));
        graphics.fillRoundedRectangle(
            cap.reduced(8, 7).translated(2, 4).expanded(static_cast<float>(i)), 4.0f);
    }
    graphics.setOpacity(1.0f);
    graphics.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    graphics.drawImage(m_cap, cap);
}

SceneSwitch::SceneSwitch(State& state, Parameter parameter, const char* help,
                         const juce::Image& pictureWhenOn, juce::Rectangle<float> area, float glow,
                         juce::Rectangle<float> press)
    : Button(spec(parameter).name), m_on(pictureWhenOn), m_area(area),
      m_press(press.isEmpty() ? area : press), m_glow(glow),
      m_attachment(state, spec(parameter).id, *this) {
    setClickingTogglesState(true);
    // Otherwise the next press of Return, meant for the host, would flip it back.
    setMouseClickGrabsKeyboardFocus(false);
    setTooltip(juce::String(spec(parameter).name).toUpperCase() + "  -  " +
               juce::String::fromUTF8(help));
    if (glow > 0)
        m_light = Pictures::glowFrom(pictureWhenOn, area.expanded(glow));
    setBounds(area.expanded(glow).getUnion(m_press).toNearestInt());
}

bool SceneSwitch::hitTest(int x, int y) {
    return m_press.contains(juce::Point<int>(x + getX(), y + getY()).toFloat());
}

void SceneSwitch::paintButton(juce::Graphics& graphics, bool isHighlighted, bool) {
    // In the points of the picture.
    graphics.addTransform(juce::AffineTransform::translation(-static_cast<float>(getX()),
                                                             -static_cast<float>(getY())));
    if (getToggleState()) {
        if (m_light.isValid()) {
            graphics.setOpacity(1.0f);
            graphics.drawImage(m_light, m_area.expanded(m_glow));
        } else {
            Pictures::drawPart(graphics, m_on, m_area);
        }
    }
    if (isHighlighted) {
        graphics.setColour(juce::Colours::white.withAlpha(0.10f));
        graphics.fillRoundedRectangle(m_press, 5.0f);
    }
}

void LevelMeter::show(float peak, bool hasClipped) {
    constexpr float floor = -60.0f;
    const float level =
        std::clamp(1 - juce::Decibels::gainToDecibels(peak, floor) / floor, 0.0f, 1.0f);
    const float next = std::max(level, m_level - 0.02f);
    const bool wasRed = m_redTicks > 0;
    m_redTicks = hasClipped ? redTicks : std::max(m_redTicks - 1, 0);
    if (std::abs(next - m_level) < 0.0005f && wasRed == (m_redTicks > 0))
        return;
    m_level = next;
    repaint();
}

void LevelMeter::paint(juce::Graphics& graphics) {
    auto area = getLocalBounds().toFloat();
    const auto light = area.removeFromTop(5);
    area.removeFromTop(3);
    graphics.setColour(m_redTicks > 0 ? Theme::red : Theme::white.withAlpha(0.18f));
    graphics.fillRoundedRectangle(light, 1.5f);
    graphics.setColour(Theme::white.withAlpha(0.14f));
    graphics.fillRoundedRectangle(area, 2.0f);
    graphics.setColour(Theme::white.withAlpha(0.92f));
    graphics.fillRoundedRectangle(area.removeFromBottom(area.getHeight() * m_level), 2.0f);
}
