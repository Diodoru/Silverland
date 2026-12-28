#pragma once

#include "Header.h"
#include "Overlays.h"
#include "Pictures.h"
#include "PluginProcessor.h"
#include "Theme.h"
#include "TunerPanel.h"
#include "Views.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>

/// The window: one page at a time, under a header that never changes and above a line of help.
/// Everything is laid out in points of a 1120 by 720 stage, which is scaled as a whole.
class PluginEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit PluginEditor(PluginProcessor& processor);
    ~PluginEditor() override;

    void resized() override;
    void paint(juce::Graphics& graphics) override;
    /// 0: pedals, 1: amplifier, 2: cabinet, 3: echo and reverb.
    void showPage(int page);
    void showGuide();
    void showTuner();

private:
    /// The line at the bottom, which explains whatever is under the mouse.
    class HelpLine;

    void timerCallback() override;
    void askWhereToSave();
    void askToRemove();
    void saveAs(const juce::String& name);

    PluginProcessor& m_processor;
    juce::SharedResourcePointer<Pictures> m_pictures;
    Theme m_theme;

    juce::Component m_stage;
    std::array<std::unique_ptr<View>, Header::pageCount> m_views;
    int m_page = 0;
    Header m_header;
    std::unique_ptr<HelpLine> m_help;
    InputGuide m_guide;
    TunerPanel m_tuner;
    Question m_question;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};
