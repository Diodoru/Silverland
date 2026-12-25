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
    useBuiltIn({});
}

juce::Result CabinetSlot::read(const juce::File& file, silverland::ImpulseResponse& response) {
    if (!file.existsAsFile())
        return juce::Result::fail("fichier introuvable");

    juce::WavAudioFormat format;
    const std::unique_ptr<juce::AudioFormatReader> reader(
        format.createReaderFor(file.createInputStream().release(), true));
    if (reader == nullptr)
        return juce::Result::fail("ce n'est pas un fichier WAV lisible");

    // The usual mistake: a song or a guitar take instead of an impulse response. Convolved, its
    // first half second gives a blur that nobody would trace back to the file.
    constexpr double longestPlausibleSeconds = 3.0;
    if (static_cast<double>(reader->lengthInSamples) > longestPlausibleSeconds * reader->sampleRate)
        return juce::Result::fail(juce::String::fromUTF8(
            "trop long pour une IR de baffle. Pour écouter un enregistrement à travers l'ampli, "
            "place-le sur la piste"));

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
    Selection selection{
        file, file.getLastModificationTime(), file.getFileNameWithoutExtension(), {}, {}};
    const auto result = read(file, selection.response);
    if (result.wasOk())
        select(std::move(selection));
    return result;
}

void CabinetSlot::restore(const juce::File& file, const silverland::CabinetSettings& settings) {
    if (file == juce::File()) {
        useBuiltIn(settings);
        return;
    }
    {
        const juce::ScopedLock lock(m_selectionLock);
        if (file == m_selection.file && file.getLastModificationTime() == m_selection.modified) {
            follow(settings);
            return;
        }
    }

    if (const auto result = load(file); result.failed())
        select({file, file.getLastModificationTime(),
                file.getFileName() + " : " + result.getErrorMessage() +
                    juce::String::fromUTF8(" (baffle intégré utilisé)"),
                silverland::makeCabinet(settings), settings});
}

void CabinetSlot::useBuiltIn(const silverland::CabinetSettings& settings) {
    const juce::ScopedLock lock(m_selectionLock);
    if (m_selection.file == juce::File() && m_selection.builtIn == settings)
        return;
    keep({{},
          juce::File().getLastModificationTime(),
          juce::String::fromUTF8("Baffle intégré"),
          silverland::makeCabinet(settings),
          settings});
}

void CabinetSlot::follow(const silverland::CabinetSettings& settings) {
    const juce::ScopedLock lock(m_selectionLock);
    if (!m_selection.builtIn || *m_selection.builtIn == settings)
        return;
    m_selection.builtIn = settings;
    m_selection.response = silverland::makeCabinet(settings);
    deliver();
}

bool CabinetSlot::isBuiltIn() const {
    const juce::ScopedLock lock(m_selectionLock);
    return m_selection.builtIn.has_value();
}

juce::File CabinetSlot::file() const {
    const juce::ScopedLock lock(m_selectionLock);
    return m_selection.file;
}

juce::String CabinetSlot::description() const {
    const juce::ScopedLock lock(m_selectionLock);
    return m_selection.description;
}

void CabinetSlot::select(Selection selection) {
    const juce::ScopedLock lock(m_selectionLock);
    keep(std::move(selection));
}

void CabinetSlot::keep(Selection selection) {
    m_selection = std::move(selection);
    deliver();
}

void CabinetSlot::deliver() {
    // Resampled here and not by JUCE, whose linear interpolation loses more than 1 dB at 10 kHz.
    const auto response = silverland::resampled(m_selection.response, m_deliveredRate);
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

void CabinetSlot::prepare(double sampleRate, int maximumBlockSize, bool enabled) {
    const juce::ScopedLock selectionLock(m_selectionLock);
    if (m_deliveredRate != sampleRate) {
        m_deliveredRate = sampleRate;
        deliver();
    }

    const juce::SpinLock::ScopedLockType lock(m_mailboxLock);
    m_spec = {sampleRate, static_cast<juce::uint32>(std::max(maximumBlockSize, 1)), 1};
    if (m_mailbox.isFull)
        collect();
    m_convolution.prepare(m_spec);

    m_dry.assign(m_spec.maximumBlockSize, 0.0f);
    m_wet.prepare(sampleRate);
    reset(enabled);
}

void CabinetSlot::reset(bool enabled) noexcept {
    m_convolution.reset();
    m_wet.setTarget(enabled ? 1.0f : 0.0f);
    m_wet.reset();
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

    // The convolution runs even when the cabinet is off. Left without input it would keep the last
    // notes, and play them when switched on again.
    jassert(samples.size() <= m_dry.size());
    std::ranges::copy(samples, m_dry.begin());

    float* channel = samples.data();
    juce::dsp::AudioBlock<float> block(&channel, 1, samples.size());
    m_convolution.process(juce::dsp::ProcessContextReplacing<float>(block));

    m_wet.setTarget(enabled ? 1.0f : 0.0f);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const float wet = m_wet.next();
        samples[i] = wet * samples[i] + (1.0f - wet) * m_dry[i];
    }
}
