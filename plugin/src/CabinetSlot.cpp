#include "CabinetSlot.h"

#include <algorithm>
#include <utility>

CabinetSlot::CabinetSlot() {
    const juce::ScopedLock lock(m_settingsLock);
    deliver();
}

void CabinetSlot::placeMicrophone(float position) {
    const juce::ScopedLock lock(m_settingsLock);
    if (position == m_position)
        return;
    m_position = position;
    deliver();
}

void CabinetSlot::deliver() {
    // Resampled here and not by JUCE, whose linear interpolation loses more than 1 dB at 10 kHz.
    const auto response =
        silverland::resampled(silverland::makeCabinet(m_position), m_deliveredRate);
    const auto length = static_cast<int>(response.samples.size());
    juce::AudioBuffer<float> samples(1, length);
    samples.copyFrom(0, 0, response.samples.data(), length);

    // Only pointers change hands under the spin lock. A response that was never collected leaves
    // with `samples`, and is freed here.
    const juce::SpinLock::ScopedLockType lock(m_mailboxLock);
    std::swap(m_mailbox.samples, samples);
    m_mailbox.isFull = true;
}

void CabinetSlot::collect() {
    m_convolution.loadImpulseResponse(
        std::move(m_mailbox.samples), m_spec.sampleRate, juce::dsp::Convolution::Stereo::no,
        juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    m_mailbox.isFull = false;
}

void CabinetSlot::prepare(double sampleRate, int maximumBlockSize) {
    const juce::ScopedLock settingsLock(m_settingsLock);
    if (m_deliveredRate != sampleRate) {
        m_deliveredRate = sampleRate;
        deliver();
    }

    const juce::SpinLock::ScopedLockType lock(m_mailboxLock);
    m_spec = {sampleRate, static_cast<juce::uint32>(std::max(maximumBlockSize, 1)), 1};
    if (m_mailbox.isFull)
        collect();
    m_convolution.prepare(m_spec);
    reset();
}

void CabinetSlot::reset() noexcept {
    m_convolution.reset();
}

void CabinetSlot::process(std::span<float> samples, bool offline) noexcept {
    {
        const juce::SpinLock::ScopedTryLockType lock(m_mailboxLock);
        if (lock.isLocked() && m_mailbox.isFull) {
            collect();
            if (offline)
                m_convolution.prepare(m_spec);
        }
    }
    float* channel = samples.data();
    juce::dsp::AudioBlock<float> block(&channel, 1, samples.size());
    m_convolution.process(juce::dsp::ProcessContextReplacing<float>(block));
}
