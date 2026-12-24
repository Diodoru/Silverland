#include "CabinetSlot.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace {

juce::String describe(silverland::ImpulseResponseError error) {
    using enum silverland::ImpulseResponseError;
    switch (error) {
    case badSampleRate:
        return juce::String::fromUTF8("fréquence d'échantillonnage non prise en charge");
    case empty:
        return juce::String::fromUTF8("fichier vide");
    case notFinite:
        return juce::String::fromUTF8("contenu invalide");
    case silent:
        return juce::String::fromUTF8("fichier silencieux");
    case none:
        break;
    }
    return {};
}

} // namespace

CabinetSlot::CabinetSlot() {
    useFallback();
}

juce::Result CabinetSlot::read(const juce::File& file, silverland::ImpulseResponse& response) {
    if (!file.existsAsFile())
        return juce::Result::fail("fichier introuvable");

    juce::WavAudioFormat format;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        format.createReaderFor(file.createInputStream().release(), true));
    if (reader == nullptr)
        return juce::Result::fail("ce n'est pas un fichier WAV lisible");

    // Read one sample past the limit, so that the core knows there was more and fades the cut.
    const double longest = silverland::maximumImpulseResponseSeconds * reader->sampleRate + 1.0;
    const auto length = static_cast<int>(
        std::min(static_cast<double>(reader->lengthInSamples), std::clamp(longest, 0.0, 1.0e6)));

    juce::AudioBuffer<float> buffer(1, std::max(length, 0));
    if (length > 0 && !reader->read(&buffer, 0, length, 0, true, false))
        return juce::Result::fail("lecture impossible");

    const float* samples = buffer.getReadPointer(0);
    response.samples.assign(samples, samples + buffer.getNumSamples());
    response.sampleRate = reader->sampleRate;

    const auto error = silverland::conditionImpulseResponse(response);
    return error == silverland::ImpulseResponseError::none ? juce::Result::ok()
                                                           : juce::Result::fail(describe(error));
}

juce::Result CabinetSlot::load(const juce::File& file) {
    silverland::ImpulseResponse response;
    const auto result = read(file, response);
    if (result.wasOk())
        post(response, file, file.getFileNameWithoutExtension());
    return result;
}

void CabinetSlot::restore(const juce::File& file) {
    if (file == juce::File()) {
        useFallback();
        return;
    }

    if (const auto result = load(file); result.failed())
        post(silverland::makeFallbackCabinet(48000.0), file,
             file.getFileName() + " : " + result.getErrorMessage() +
                 juce::String::fromUTF8(" (baffle intégré utilisé)"));
}

void CabinetSlot::useFallback() {
    post(silverland::makeFallbackCabinet(48000.0), {}, juce::String::fromUTF8("Baffle intégré"));
}

juce::File CabinetSlot::file() const {
    const juce::ScopedLock lock(m_infoLock);
    return m_file;
}

juce::String CabinetSlot::description() const {
    const juce::ScopedLock lock(m_infoLock);
    return m_description;
}

void CabinetSlot::post(const silverland::ImpulseResponse& response, const juce::File& file,
                       const juce::String& description) {
    const auto length = static_cast<int>(response.samples.size());
    juce::AudioBuffer<float> samples(1, length);
    samples.copyFrom(0, 0, response.samples.data(), length);

    const juce::ScopedLock infoLock(m_infoLock);
    m_file = file;
    m_description = description;

    // Only pointers change hands under the spin lock. A response that was never collected leaves
    // with `samples`, and is freed here.
    const juce::SpinLock::ScopedLockType lock(m_mailboxLock);
    std::swap(m_mailbox.samples, samples);
    m_mailbox.sampleRate = response.sampleRate;
    m_mailbox.isFull = true;
}

void CabinetSlot::collect() {
    m_convolution.loadImpulseResponse(
        std::move(m_mailbox.samples), m_mailbox.sampleRate, juce::dsp::Convolution::Stereo::no,
        juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::no);
    m_mailbox.isFull = false;
}

void CabinetSlot::prepare(double sampleRate, int maximumBlockSize) {
    m_spec = {sampleRate, static_cast<juce::uint32>(std::max(maximumBlockSize, 1)), 1};

    const juce::SpinLock::ScopedLockType lock(m_mailboxLock);
    if (m_mailbox.isFull)
        collect();
    m_convolution.prepare(m_spec);
    m_convolution.reset();
}

void CabinetSlot::reset() noexcept {
    m_convolution.reset();
}

void CabinetSlot::process(std::span<float> samples, bool enabled, bool offline) noexcept {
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
    juce::dsp::ProcessContextReplacing<float> context(block);
    context.isBypassed = !enabled;
    m_convolution.process(context);
}
