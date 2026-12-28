#pragma once

#include "Controls.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

/// The top of the window, the same on every page: levels, pages and presets.
class Header final : public juce::Component {
public:
    static constexpr int height = 156;
    static constexpr int pageCount = 4;

    explicit Header(PluginProcessor& processor);
    ~Header() override;

    void paint(juce::Graphics& graphics) override;
    void refresh(const PluginProcessor::Levels& levels);
    /// A double click on the Input brings it where the audio interface wants it.
    void followSoundCard();
    void showPage(int page);

    std::function<void(int)> onPage;
    std::function<void()> onGuide;
    std::function<void()> onTuner;
    std::function<void()> onSaveAs;
    std::function<void()> onRemove;
    std::function<void(const juce::String&)> onError;

private:
    class PageButton;
    class IconButton;

    void openPresetMenu();
    void save();

    PluginProcessor& m_processor;
    std::array<std::unique_ptr<PageButton>, pageCount> m_pages;
    Knob m_input;
    Knob m_gate;
    Knob m_output;
    LevelMeter m_inputMeter;
    LevelMeter m_outputMeter;
    juce::TextButton m_guideButton;
    juce::TextButton m_tunerButton;
    bool m_gateIsClosed = false;

    std::unique_ptr<IconButton> m_previous;
    std::unique_ptr<IconButton> m_next;
    juce::TextButton m_name;
    juce::TextButton m_save;
    juce::TextButton m_saveAs;
    juce::TextButton m_remove;
};
