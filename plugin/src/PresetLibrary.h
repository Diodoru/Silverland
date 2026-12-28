#pragma once

#include "silverland/dsp/Panel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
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
    /// Looks at the folder again: another window, or the player, may have added files.
    void refresh();
    [[nodiscard]] int currentIndex() const;
    [[nodiscard]] juce::String currentName() const;
    /// True if a control has moved since the preset was loaded or saved.
    [[nodiscard]] bool isModified() const;

    void load(int index);
    /// True once after each load. For the audio thread, which then lets the former sound go.
    [[nodiscard]] bool takeSoundChange() noexcept { return m_soundHasChanged.exchange(false); }
    /// To be called before the values of another sound start to move, and when they are all there:
    /// the sound may play in between.
    void announceSoundChange() noexcept { m_soundHasChanged = true; }
    /// The previous or the next one, going round at the ends.
    void step(int offset);

    /// Writes the present sound over the current preset, or fails if it belongs to the factory.
    juce::Result save();
    /// Creates a preset, or replaces the one of the same name. The names of the factory are taken.
    juce::Result saveAs(const juce::String& name);
    /// Sends the current preset to the recycle bin.
    juce::Result remove();
    [[nodiscard]] bool canChangeCurrent() const;
    /// Among the presets of the player, on disk at this moment.
    [[nodiscard]] bool exists(const juce::String& name) const;
    [[nodiscard]] static bool isFactoryName(const juce::String& name);
    [[nodiscard]] const juce::File& folder() const { return m_folder; }

    /// After a project was opened: finds the preset it was made with. The controls do not move.
    void recall(const juce::String& name);

private:
    /// Which preset is loaded: a factory one by its name, one of the player by its file.
    struct Reference {
        juce::String name;
        juce::File file;
        silverland::Panel panel;
    };

    [[nodiscard]] silverland::Panel present() const;

    juce::AudioProcessorValueTreeState& m_parameters;
    const juce::File m_folder;
    /// Never held while the host is called.
    std::atomic<bool> m_soundHasChanged{false};
    juce::CriticalSection m_lock;
    std::vector<Preset> m_presets;
    Reference m_current;
};
