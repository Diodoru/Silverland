#pragma once

#include "silverland/dsp/ImpulseResponse.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>

#include <span>

/// The loudspeaker: one impulse response, replaced while playing without a click.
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
    /// remembered, so that saving the project again does not lose it.
    void restore(const juce::File& file);

    void useFallback();

    /// The chosen file, or an empty path for the built-in cabinet.
    [[nodiscard]] juce::File file() const;

    /// What to show to the user.
    [[nodiscard]] juce::String description() const;

    // While the audio thread is stopped.

    void prepare(double sampleRate, int maximumBlockSize);

    // Audio thread.

    void reset() noexcept;

    /// `offline` lets a render wait for a new response instead of starting with the old one.
    void process(std::span<float> samples, bool enabled, bool offline) noexcept;

private:
    struct Mailbox {
        juce::AudioBuffer<float> samples;
        double sampleRate = 0.0;
        bool isFull = false;
    };

    static juce::Result read(const juce::File& file, silverland::ImpulseResponse& response);

    void post(const silverland::ImpulseResponse& response, const juce::File& file,
              const juce::String& description);
    void collect();

    juce::SpinLock m_mailboxLock;
    Mailbox m_mailbox;

    juce::CriticalSection m_infoLock; // never taken by the audio thread
    juce::File m_file;
    juce::String m_description;

    juce::dsp::ProcessSpec m_spec{48000.0, 512, 1};
    juce::dsp::Convolution m_convolution;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CabinetSlot)
};
