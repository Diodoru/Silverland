#pragma once

#include "Pictures.h"
#include "SceneLayout.h"
#include "Theme.h"
#include "silverland/dsp/Parameters.h"

#include <juce_audio_processors/juce_audio_processors.h>

using State = juce::AudioProcessorValueTreeState;

/// A slider bound to a parameter, that shows its value while the mouse is on it.
class Knob : public juce::Slider {
public:
    Knob(State& state, silverland::Parameter parameter, const char* help);

private:
    State::SliderAttachment m_attachment;
};

/// A knob of the pictures. The picture shows its body; only the pointer is drawn here.
class SceneKnob : public Knob {
public:
    /// What the pointer is painted on: turned aluminium, or black plastic.
    enum class Body { turned, plastic };

    SceneKnob(State& state, silverland::Parameter parameter, const char* help, float centreX,
              float centreY, float radius, Body body = Body::turned);

    void paint(juce::Graphics& graphics) override;
    bool hitTest(int x, int y) override;

private:
    float m_radius;
    Body m_body;
};

/// A knob with a few positions, spread between two angles in degrees.
class Selector final : public SceneKnob {
public:
    Selector(State& state, silverland::Parameter parameter, const char* help, scene::Point centre,
             float from, float to);
};

/// A cap that slides in its slot.
class Fader final : public Knob {
public:
    Fader(State& state, silverland::Parameter parameter, const char* help, float centreX,
          const juce::Image& cap);

    void paint(juce::Graphics& graphics) override;

private:
    juce::Image m_cap;
};

/// A part of the picture that has two states: a switch, a lamp or a lit button.
class SceneSwitch final : public juce::Button {
public:
    /// `glow` is how far its light reaches, in points; 0 for a plain switch. The part to press is
    /// the part that changes, unless `press` says otherwise: the lamp of a pedal is not its
    /// footswitch.
    SceneSwitch(State& state, silverland::Parameter parameter, const char* help,
                const juce::Image& pictureWhenOn, juce::Rectangle<float> area, float glow = 0,
                juce::Rectangle<float> press = {});

    void paintButton(juce::Graphics& graphics, bool isHighlighted, bool isDown) override;
    bool hitTest(int x, int y) override;

private:
    const juce::Image m_on;
    juce::Image m_light;
    juce::Rectangle<float> m_area;
    juce::Rectangle<float> m_press;
    float m_glow;
    State::ButtonAttachment m_attachment;
};

/// A vertical bar that rises fast and falls slowly, in dBFS. The light above turns red for a while
/// when something has clipped.
class LevelMeter final : public juce::Component {
public:
    void show(float peak, bool hasClipped);
    void paint(juce::Graphics& graphics) override;

private:
    float m_level = 0.0f;
    int m_redTicks = 0;
};
