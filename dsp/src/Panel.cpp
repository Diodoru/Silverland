#include "silverland/dsp/Panel.h"

#include <algorithm>
#include <cmath>

namespace silverland {

namespace {

constexpr std::array<NoteLength, 8> noteLengths{{{"1/32", 0.125},
                                                 {"1/16", 0.25},
                                                 {"1/8 T", 1.0 / 3},
                                                 {"1/8", 0.5},
                                                 {"1/8 .", 0.75},
                                                 {"1/4", 1.0},
                                                 {"1/4 .", 1.5},
                                                 {"1/2", 2.0}}};

} // namespace

const NoteLength& closestNote(float milliseconds,
                              double beatsPerMinute) noexcept SILVERLAND_NONBLOCKING {
    const double quarters = static_cast<double>(milliseconds) * beatsPerMinute / 60000;
    return *std::ranges::min_element(noteLengths, {}, [&](const NoteLength& note) {
        // A note that the tape cannot hold is only chosen if none can.
        const double length = note.quarters * 60000 / beatsPerMinute;
        const bool fits = length >= static_cast<double>(TapeEcho::shortest) &&
                          length <= static_cast<double>(TapeEcho::longest);
        return std::abs(std::log(note.quarters / quarters)) + (fits ? 0.0 : 100.0);
    });
}

void Panel::moveSpringsToTheRack(float formerSend, float formerReturn) noexcept {
    Panel& panel = *this;
    if (!(formerReturn > 0.0f) || isOn(Parameter::spaceOn))
        return;
    const float send = spec(Parameter::spaceMix).sanitise(formerSend);
    const float volume = spec(Parameter::spaceMix).sanitise(formerReturn);
    for (const Parameter parameter : {Parameter::spaceLowCut, Parameter::spaceHighCut})
        panel[parameter] = spec(parameter).defaultValue;
    panel[Parameter::spaceOn] = 1.0f;
    panel[Parameter::spaceMode] = static_cast<float>(ReverbMode::spring);
    panel[Parameter::spacePreDelay] = 0.0f;
    panel[Parameter::spaceDecay] = 3.5f;
    // The taper of the former knob, and the share of the send that was heard. Above half way the
    // mix would take the guitar away, which the former reverb never did.
    const float taper = (std::pow(16.0f, volume / 10) - 1) / 15;
    panel[Parameter::spaceMix] = std::min(5.0f, 12.3f * taper * std::exp2(send / 5 - 1));
}

float Panel::gateThreshold() const noexcept SILVERLAND_NONBLOCKING {
    const float decibels = (*this)[Parameter::gate];
    return decibels > spec(Parameter::gate).minimum ? decibelsToGain(decibels) : 0.0f;
}

PedalControls Panel::pedals() const noexcept SILVERLAND_NONBLOCKING {
    const Panel& panel = *this;
    return {.compressor = {.on = isOn(Parameter::compressorOn),
                           .output = panel[Parameter::compressorOutput],
                           .sensitivity = panel[Parameter::compressorSensitivity]},
            .overdrive = {.on = isOn(Parameter::driveOn),
                          .drive = panel[Parameter::driveDrive],
                          .accent = panel[Parameter::driveAccent],
                          .tone = panel[Parameter::driveTone],
                          .level = panel[Parameter::driveLevel],
                          .rock = isOn(Parameter::driveRock)},
            .fuzz = {.on = isOn(Parameter::fuzzOn),
                     .volume = panel[Parameter::fuzzVolume],
                     .fuzz = panel[Parameter::fuzzFuzz]},
            .chorus = {.on = isOn(Parameter::chorusOn),
                       .rate = panel[Parameter::chorusRate],
                       .depth = panel[Parameter::chorusDepth]}};
}

AmplifierControls Panel::amplifier() const noexcept SILVERLAND_NONBLOCKING {
    const Panel& panel = *this;
    return {.treble = panel[Parameter::treble],
            .middle = panel[Parameter::middle],
            .bass = panel[Parameter::bass],
            .bright = isOn(Parameter::bright),
            .mid = isOn(Parameter::mid),
            .deep = isOn(Parameter::deep),
            .contour = panel[Parameter::contour],
            .dirty = isOn(Parameter::dirty),
            .gain = panel[Parameter::gain],
            .master = panel[Parameter::master],
            .play = isOn(Parameter::play)};
}

EchoControls Panel::echo(double beatsPerMinute) const noexcept SILVERLAND_NONBLOCKING {
    const Panel& panel = *this;
    float milliseconds = panel[Parameter::echoTime];
    if (isOn(Parameter::echoSync) && beatsPerMinute > 0.0)
        milliseconds =
            std::clamp(static_cast<float>(closestNote(milliseconds, beatsPerMinute).quarters *
                                          60000 / beatsPerMinute),
                       TapeEcho::shortest, TapeEcho::longest);
    return {.on = isOn(Parameter::echoOn),
            .mode = static_cast<EchoMode>(choice(Parameter::echoMode)),
            .milliseconds = milliseconds,
            .feedback = panel[Parameter::echoFeedback],
            .modulation = panel[Parameter::echoModulation],
            .drive = panel[Parameter::echoDrive],
            .bass = panel[Parameter::echoBass],
            .treble = panel[Parameter::echoTreble],
            .width = panel[Parameter::echoWidth],
            .mix = panel[Parameter::echoMix]};
}

ReverbControls Panel::reverb() const noexcept SILVERLAND_NONBLOCKING {
    const Panel& panel = *this;
    return {.on = isOn(Parameter::spaceOn),
            .mode = static_cast<ReverbMode>(choice(Parameter::spaceMode)),
            .preDelayMilliseconds = panel[Parameter::spacePreDelay],
            .decaySeconds = panel[Parameter::spaceDecay],
            .lowCutHertz = panel[Parameter::spaceLowCut],
            .highCutHertz = panel[Parameter::spaceHighCut],
            .mix = panel[Parameter::spaceMix]};
}

} // namespace silverland
