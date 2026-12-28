#pragma once

#include "Controls.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <memory>
#include <vector>

/// One page of the interface: a picture that fills the window, and the controls on it.
class View : public juce::Component {
public:
    explicit View(const juce::Image& background);
    void paint(juce::Graphics& graphics) override;

    /// Called many times per second while the page is shown.
    virtual void refresh(const PluginProcessor::Levels&) {}

protected:
    template <typename Control, typename... Arguments>
    Control& make(Arguments&&... arguments) {
        auto control = std::make_unique<Control>(std::forward<Arguments>(arguments)...);
        auto& result = *control;
        addAndMakeVisible(result);
        m_controls.push_back(std::move(control));
        // The Tab key follows the signal, and not the height of things.
        result.setExplicitFocusOrder(static_cast<int>(m_controls.size()));
        return result;
    }
    /// Shows the value of a slider in a bubble next to it.
    void showValue(juce::Slider& slider);

private:
    const juce::Image m_background;
    std::vector<std::unique_ptr<juce::Component>> m_controls;
};

/// The pedals on the floor, and their cables.
class PedalView final : public View {
public:
    PedalView(PluginProcessor& processor, Pictures& pictures);
    void paint(juce::Graphics& graphics) override;
};

class AmpView final : public View {
public:
    AmpView(PluginProcessor& processor, Pictures& pictures);
};

/// The cabinet, with a microphone to drag in front of the speaker.
class CabView final : public View, private juce::Slider::Listener {
public:
    CabView(PluginProcessor& processor, Pictures& pictures);
    ~CabView() override;
    void paint(juce::Graphics& graphics) override;
    void paintOverChildren(juce::Graphics& graphics) override;

private:
    void sliderValueChanged(juce::Slider*) override { repaint(); }

    const juce::Image m_microphone;
    juce::Slider* m_position = nullptr;
};

/// The echo and the reverb.
class RackView final : public View {
public:
    RackView(PluginProcessor& processor, Pictures& pictures);
    void paint(juce::Graphics& graphics) override;
    void refresh(const PluginProcessor::Levels& levels) override;

private:
    void paintMeter(juce::Graphics& graphics) const;
    void paintEchoDisplay(juce::Graphics& graphics) const;
    void paintReverbDisplay(juce::Graphics& graphics) const;
    float value(silverland::Parameter parameter) const;
    float echoMilliseconds() const;
    void tap();

    PluginProcessor& m_processor;
    const juce::Image m_on;
    const juce::Image m_tapLight;
    float m_needle = 0.0f;
    juce::uint32 m_lastTap = 0;
    std::array<float, 3> m_taps{};
    int m_tapCount = 0;
    /// What the displays showed last: they are only drawn again when it changes.
    juce::String m_shown;
};
