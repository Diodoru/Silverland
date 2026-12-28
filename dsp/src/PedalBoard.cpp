#include "silverland/dsp/PedalBoard.h"

#include "silverland/dsp/Amplifier.h"

namespace silverland {

namespace {

/// Below this share of the sound, a pedal that was switched off is out.
constexpr float silent = 1.0e-4f;

} // namespace

bool PedalBoard::Switch::advance() noexcept SILVERLAND_NONBLOCKING {
    now = gain.next();
    if (!isOn && now < silent) {
        now = 0.0f;
        isRunning = false;
        return false;
    }
    return true;
}

void PedalBoard::Switch::reset() noexcept SILVERLAND_NONBLOCKING {
    gain.setTarget(isOn ? 1.0f : 0.0f);
    gain.reset();
    isRunning = false;
}

void PedalBoard::prepare(double sampleRate) {
    m_oversampler.prepare(sampleRate);
    const double fast = sampleRate * Oversampler::factorAt(sampleRate);
    m_compressor.prepare(fast);
    m_overdrive.prepare(fast);
    m_fuzz.prepare(fast);
    m_chorus.prepare(sampleRate);
    for (Switch* one :
         {&m_compressorSwitch, &m_overdriveSwitch, &m_fuzzSwitch, &m_chorusSwitch, &m_loop})
        one->gain.prepare(sampleRate);
    setControls(m_controls);
    reset();
}

void PedalBoard::reset() noexcept SILVERLAND_NONBLOCKING {
    for (Switch* one :
         {&m_compressorSwitch, &m_overdriveSwitch, &m_fuzzSwitch, &m_chorusSwitch, &m_loop})
        one->reset();
}

void PedalBoard::setControls(const PedalControls& controls) noexcept SILVERLAND_NONBLOCKING {
    m_controls = controls;
    m_compressor.setControls(controls.compressor);
    m_overdrive.setControls(controls.overdrive);
    m_fuzz.setControls(controls.fuzz, !controls.compressor.on && !controls.overdrive.on);
    m_chorus.setControls(controls.chorus);
    const auto set = [](Switch& one, bool isOn) {
        one.isOn = isOn;
        one.gain.setTarget(isOn ? 1.0f : 0.0f);
    };
    set(m_compressorSwitch, controls.compressor.on);
    set(m_overdriveSwitch, controls.overdrive.on);
    set(m_fuzzSwitch, controls.fuzz.on);
    set(m_chorusSwitch, controls.chorus.on);
    set(m_loop, controls.compressor.on || controls.overdrive.on || controls.fuzz.on);
}

void PedalBoard::process(std::span<float> samples) noexcept SILVERLAND_NONBLOCKING {
    /// A pedal that comes in starts from rest, whatever it was doing when it went out.
    const auto step = [](Switch& one, auto& pedal) {
        if (!one.advance())
            return false;
        if (!one.isRunning) {
            one.isRunning = true;
            pedal.reset();
        }
        return true;
    };
    const auto through = [](const Switch& one, auto& pedal, double volts) {
        return volts + static_cast<double>(one.now) * (pedal.process(volts) - volts);
    };

    for (float& sample : samples) {
        const bool hasCompressor = step(m_compressorSwitch, m_compressor);
        const bool hasOverdrive = step(m_overdriveSwitch, m_overdrive);
        const bool hasFuzz = step(m_fuzzSwitch, m_fuzz);
        if (step(m_loop, m_oversampler)) {
            const double clean = static_cast<double>(sample) * Amplifier::inputVolts;
            const double played = m_oversampler.process(clean, [&](double volts) {
                if (hasCompressor)
                    volts = through(m_compressorSwitch, m_compressor, volts);
                if (hasOverdrive)
                    volts = through(m_overdriveSwitch, m_overdrive, volts);
                if (hasFuzz)
                    volts = through(m_fuzzSwitch, m_fuzz, volts);
                return volts;
            });
            sample =
                static_cast<float>((clean + static_cast<double>(m_loop.now) * (played - clean)) /
                                   Amplifier::inputVolts);
        }
        if (step(m_chorusSwitch, m_chorus))
            sample =
                static_cast<float>(through(m_chorusSwitch, m_chorus,
                                           static_cast<double>(sample) * Amplifier::inputVolts) /
                                   Amplifier::inputVolts);
    }
}

} // namespace silverland
