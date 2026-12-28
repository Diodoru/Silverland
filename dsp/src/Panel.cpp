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

AmplifierControls Panel::amplifier() const noexcept SILVERLAND_NONBLOCKING {
    const Panel& panel = *this;
    return {.treble = panel[Parameter::treble],
            .middle = panel[Parameter::middle],
            .bass = panel[Parameter::bass],
            .bright = isOn(Parameter::bright),
            .mid = isOn(Parameter::mid),
            .deep = isOn(Parameter::deep),
            .reverbSend = panel[Parameter::reverbSend],
            .reverbReturn = panel[Parameter::reverbReturn],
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
