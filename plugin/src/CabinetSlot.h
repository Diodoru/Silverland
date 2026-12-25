#pragma once

#include "silverland/dsp/Cabinet.h"
#include "silverland/dsp/SmoothedGain.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

#include <optional>
#include <span>
#include <vector>

/// The loudspeaker: one impulse response, replaced or switched off while playing without a click.
///
/// Files are read on the calling thread, never on the audio thread. The result waits in a mailbox
/// that the audio thread empties without ever blocking, because juce::dsp::Convolution wants its
/// load and process calls on the same thread.
class CabinetSlot {
public:
    CabinetSlot();

    // Any thread but the audio thread.

    /// On failure the current cabinet keeps playing.
    juce::Result load(const juce::File& file);

    /// For a saved project: a missing file falls back to the built-in cabinet, but stays
    /// remembered, so that saving the project again does not lose it. Does nothing if the file is
    /// already in use and unchanged: hosts restore the state on every undo.
    void restore(const juce::File& file, const silverland::CabinetSettings& settings);

    void useBuiltIn(const silverland::CabinetSettings& settings);

    /// Records the built-in cabinet again if its settings have changed. Does nothing while a file
    /// is in use.
    void follow(const silverland::CabinetSettings& settings);

    [[nodiscard]] bool isBuiltIn() const;

    /// The chosen file, or an empty path for the built-in cabinet.
    [[nodiscard]] juce::File file() const;

    /// What to show to the user.
    [[nodiscard]] juce::String description() const;

    // While the audio thread is stopped.

    void prepare(double sampleRate, int maximumBlockSize, bool enabled);

    // Audio thread.

    /// Forgets the past signal, for a stream that starts again.
    void reset(bool enabled) noexcept;

    /// `offline` lets a render wait for a new response instead of starting with the old one.
    void process(std::span<float> samples, bool enabled, bool offline) noexcept;

private:
    struct Selection {
        juce::File file;
        juce::Time modified;
        juce::String description;
        silverland::ImpulseResponse response;
        std::optional<silverland::CabinetSettings> builtIn; // empty when the file plays
    };

    struct Mailbox {
        juce::AudioBuffer<float> samples;
        bool isFull = false;
    };

    static juce::Result read(const juce::File& file, silverland::ImpulseResponse& response);

    void select(Selection selection);
    void keep(Selection selection); // with m_selectionLock held
    void deliver();                 // with m_selectionLock held
    void collect();                 // with m_mailboxLock held

    juce::CriticalSection m_selectionLock; // never taken by the audio thread
    Selection m_selection;
    double m_deliveredRate = 48000.0;

    juce::SpinLock m_mailboxLock;
    Mailbox m_mailbox;

    juce::dsp::ProcessSpec m_spec{48000.0, 512, 1};
    juce::dsp::Convolution m_convolution;
    silverland::SmoothedGain m_wet;
    std::vector<float> m_dry;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CabinetSlot)
};
