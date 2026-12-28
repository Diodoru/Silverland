#pragma once

#include "silverland/dsp/Cabinet.h"

#include <juce_dsp/juce_dsp.h>

#include <span>

/// The cabinet, recorded again without a click each time the microphone moves.
///
/// Its response is computed on the calling thread, never on the audio thread. It waits in a mailbox
/// that the audio thread empties without ever blocking, because juce::dsp::Convolution wants its
/// load and process calls on the same thread.
class CabinetSlot {
public:
    CabinetSlot();

    // Any thread but the audio thread.

    /// Does nothing if the microphone is already there.
    void placeMicrophone(float position);

    // While the audio thread is stopped.

    void prepare(double sampleRate, int maximumBlockSize);

    // Audio thread.

    /// Forgets the past signal, for a stream that starts again.
    void reset() noexcept;

    /// `offline` lets a render wait for a new response instead of starting with the old one.
    void process(std::span<float> samples, bool offline) noexcept;

private:
    struct Mailbox {
        juce::AudioBuffer<float> samples;
        bool isFull = false;
    };

    void deliver(); // with m_settingsLock held
    void collect(); // with m_mailboxLock held

    juce::CriticalSection m_settingsLock; // never taken by the audio thread
    float m_position = 5.0f;
    double m_deliveredRate = 48000.0;

    juce::SpinLock m_mailboxLock;
    Mailbox m_mailbox;

    juce::dsp::ProcessSpec m_spec{48000.0, 512, 1};
    juce::dsp::Convolution m_convolution;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CabinetSlot)
};
