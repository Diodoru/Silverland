#pragma once

#include "silverland/dsp/Panel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

/// The sounds of the plugin: those that come with it, and those of the player, one file each.
/// Everything that changes them is for the message thread, except recall(): hosts open projects
/// from any thread.
class PresetLibrary {
public:
    struct Preset {
        juce::String category;
        juce::String name;
        juce::File file; // empty for a factory preset
        silverland::Panel panel;

        [[nodiscard]] bool isFactory() const { return file == juce::File(); }
    };

    static inline const juce::String userCategory = juce::String::fromUTF8("Mes sons");

    PresetLibrary(juce::AudioProcessorValueTreeState& parameters, juce::File folder);

    [[nodiscard]] static juce::File defaultFolder();

    /// Factory presets first, then those of the player by name.
    [[nodiscard]] std::vector<Preset> presets() const;
    [[nodiscard]] int currentIndex() const;
    [[nodiscard]] juce::String currentName() const;
    /// True if a control has moved since the preset was loaded or saved.
    [[nodiscard]] bool isModified() const;

    void load(int index);
    /// The previous or the next one, going round at the ends.
    void step(int offset);

    /// Writes the present sound over the current preset, or fails if it belongs to the factory.
    juce::Result save();
    /// Creates a preset, or replaces the one of the same name.
    juce::Result saveAs(const juce::String& name);
    /// Sends the current preset to the recycle bin.
    juce::Result remove();
    [[nodiscard]] bool canChangeCurrent() const;
    [[nodiscard]] bool exists(const juce::String& name) const;
    [[nodiscard]] const juce::File& folder() const { return m_folder; }

    /// After a project was opened: finds the preset it was made with. The controls do not move.
    void recall(const juce::String& name);

private:
    void scan();
    [[nodiscard]] silverland::Panel present() const;
    [[nodiscard]] int find(const juce::String& name) const;

    juce::AudioProcessorValueTreeState& m_parameters;
    const juce::File m_folder;
    /// Never held while the host is called.
    juce::CriticalSection m_lock;
    std::vector<Preset> m_presets;
    juce::String m_currentName;
    silverland::Panel m_reference;
};
