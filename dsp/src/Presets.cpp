#include "silverland/dsp/Presets.h"

#include <array>

namespace silverland {

namespace {

using enum Parameter;
using Setting = FactoryPreset::Setting;

constexpr float on = 1.0f;
constexpr float off = 0.0f;
constexpr float single = 0.0f;
constexpr float twoHeads = 1.0f;
constexpr float pingPong = 2.0f;
constexpr float room = 0.0f;
constexpr float plate = 1.0f;
constexpr float hall = 2.0f;
constexpr float shimmer = 3.0f;
constexpr float spring = 4.0f;

// Every sound sets the amplifier, the microphone and both effects. An effect that is off is set all
// the same: switched on, it suits the sound.

// One line each for the amplifier, the microphone, the echo and the reverb.
// clang-format off

// Clean.
constexpr Setting silverlandClean[]{
    {output, 0}, {gain, 3.5f}, {treble, 5.5f}, {middle, 5}, {bass, 5}, {deep, on}, {master, 8},
    {microphonePosition, 5},
    {echoOn, off}, {echoMode, single}, {echoTime, 380}, {echoFeedback, 3}, {echoMix, 2.5f},
    {spaceOn, on}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 2.5f},
     {spaceLowCut, 200}, {spaceHighCut, 5000}, {spaceMix, 1.8f}};
constexpr Setting glass[]{
    {output, -3}, {gain, 2.5f}, {treble, 6.5f}, {middle, 4}, {bass, 4}, {bright, on},
     {contour, 6.5f}, {master, 7},
    {microphonePosition, 2},
    {echoOn, on}, {echoMode, single}, {echoTime, 45}, {echoFeedback, 0}, {echoModulation, 7},
     {echoDrive, 0}, {echoTreble, 8}, {echoWidth, 10}, {echoMix, 2.5f},
    {spaceOn, on}, {spaceMode, plate}, {spacePreDelay, 10}, {spaceDecay, 1.6f},
     {spaceLowCut, 300}, {spaceHighCut, 14000}, {spaceMix, 2.2f}};
constexpr Setting velvet[]{
    {output, 4.5f}, {gain, 4}, {treble, 2}, {middle, 7}, {bass, 6}, {contour, 2.5f}, {master, 8},
    {microphonePosition, 9},
    {echoOn, off}, {echoMode, single}, {echoTime, 300}, {echoFeedback, 2}, {echoTreble, 3},
     {echoMix, 2},
    {spaceOn, on}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 0.6f}, {spaceLowCut, 120},
     {spaceHighCut, 3000}, {spaceMix, 2.2f}};
// Vintage.
constexpr Setting surf[]{
    {output, -10.5f}, {gain, 5}, {treble, 7.5f}, {middle, 3}, {bass, 4.5f}, {bright, on},
     {master, 8},
    {microphonePosition, 3.5f},
    {echoOn, off}, {echoMode, single}, {echoTime, 140}, {echoFeedback, 1}, {echoMix, 2.5f},
    {spaceOn, on}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 4}, {spaceLowCut, 200},
     {spaceHighCut, 6500}, {spaceMix, 5}};
constexpr Setting slapback[]{
    {output, -8.5f}, {gain, 5}, {treble, 6.5f}, {middle, 5}, {bass, 4}, {bright, on}, {master, 8},
    {microphonePosition, 4},
    {echoOn, on}, {echoMode, single}, {echoTime, 115}, {echoFeedback, 1}, {echoModulation, 3},
     {echoDrive, 7}, {echoTreble, 3.5f}, {echoWidth, 0}, {echoMix, 4},
    {spaceOn, off}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 1.8f}, {spaceMix, 2}};
// Crunch.
constexpr Setting edge[]{
    {output, -3}, {gain, 5.5f}, {treble, 5}, {middle, 6}, {bass, 6}, {contour, 4}, {master, 8},
    {microphonePosition, 6},
    {echoOn, off}, {echoMode, single}, {echoTime, 330}, {echoFeedback, 2.5f}, {echoMix, 2},
    {spaceOn, off}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 0.5f}, {spaceLowCut, 200},
     {spaceHighCut, 6000}, {spaceMix, 1.5f}};
constexpr Setting sundayBlues[]{
    {output, -8}, {gain, 6.5f}, {treble, 4.5f}, {middle, 7}, {bass, 5}, {mid, on},
     {contour, 4.5f}, {master, 8},
    {microphonePosition, 5.5f},
    {echoOn, off}, {echoMode, single}, {echoTime, 360}, {echoFeedback, 2.5f}, {echoTreble, 4},
     {echoMix, 2},
    {spaceOn, on}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 2.2f},
     {spaceLowCut, 250}, {spaceHighCut, 4000}, {spaceMix, 2.5f}};
constexpr Setting tight[]{
    {output, -11}, {gain, 4.5f}, {treble, 6.5f}, {middle, 5.5f}, {bass, 2.5f}, {dirty, on},
     {contour, 7.5f}, {master, 6},
    {microphonePosition, 3},
    {echoOn, off}, {echoMode, single}, {echoTime, 90}, {echoFeedback, 0}, {echoMix, 2},
    {spaceOn, off}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 0.4f}, {spaceMix, 1.5f}};
constexpr Setting wideOpen[]{
    {output, -10.5f}, {gain, 10}, {treble, 4.5f}, {middle, 2}, {bass, 7}, {deep, on},
     {contour, 5}, {master, 10},
    {microphonePosition, 5},
    {echoOn, off}, {echoMode, single}, {echoTime, 400}, {echoFeedback, 3}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, room}, {spacePreDelay, 15}, {spaceDecay, 1.2f}, {spaceLowCut, 150},
     {spaceHighCut, 7000}, {spaceMix, 3}};
// Lead.
constexpr Setting singing[]{
    {output, -12}, {gain, 6.5f}, {treble, 6}, {middle, 8}, {bass, 3}, {mid, on}, {dirty, on},
     {contour, 6.5f}, {master, 5.5f},
    {microphonePosition, 3},
    {echoOn, on}, {echoMode, single}, {echoTime, 430}, {echoFeedback, 3}, {echoTreble, 4.5f},
     {echoWidth, 4}, {echoMix, 2.5f},
    {spaceOn, on}, {spaceMode, plate}, {spacePreDelay, 30}, {spaceDecay, 2}, {spaceLowCut, 300},
     {spaceHighCut, 8000}, {spaceMix, 1.2f}};
constexpr Setting violin[]{
    {output, -11.5f}, {gain, 10}, {treble, 1}, {middle, 10}, {bass, 6}, {mid, on}, {dirty, on},
     {contour, 0.5f}, {master, 5},
    {microphonePosition, 10},
    {echoOn, on}, {echoMode, twoHeads}, {echoTime, 560}, {echoFeedback, 3}, {echoTreble, 3},
     {echoWidth, 7}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 40}, {spaceDecay, 4.5f}, {spaceLowCut, 250},
     {spaceHighCut, 4500}, {spaceMix, 3.5f}};
// Ambient.
constexpr Setting rain[]{
    {output, -3.5f}, {gain, 4}, {treble, 6}, {middle, 4.5f}, {bass, 4}, {contour, 6}, {master, 8},
    {microphonePosition, 3.5f},
    {echoOn, on}, {echoMode, twoHeads}, {echoTime, 480}, {echoFeedback, 5}, {echoModulation, 3},
     {echoDrive, 2}, {echoTreble, 6.5f}, {echoWidth, 8}, {echoMix, 4},
    {spaceOn, on}, {spaceMode, plate}, {spacePreDelay, 20}, {spaceDecay, 3}, {spaceLowCut, 300},
     {spaceHighCut, 9000}, {spaceMix, 2}};
constexpr Setting midnight[]{
    {output, 0}, {gain, 4.5f}, {treble, 3}, {middle, 6}, {bass, 5.5f}, {deep, on},
     {contour, 3.5f}, {master, 8},
    {microphonePosition, 7.5f},
    {echoOn, on}, {echoMode, pingPong}, {echoTime, 520}, {echoFeedback, 6.5f},
     {echoModulation, 6}, {echoDrive, 5}, {echoTreble, 2.5f}, {echoWidth, 10}, {echoMix, 5},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 30}, {spaceDecay, 4}, {spaceLowCut, 200},
     {spaceHighCut, 4000}, {spaceMix, 1.5f}};
constexpr Setting octaves[]{
    {output, 2}, {gain, 2.5f}, {treble, 5}, {middle, 5}, {bass, 4.5f}, {deep, on}, {master, 8},
    {microphonePosition, 5},
    {echoOn, off}, {echoMode, pingPong}, {echoTime, 600}, {echoFeedback, 4}, {echoWidth, 8},
     {echoMix, 2.5f},
    {spaceOn, on}, {spaceMode, shimmer}, {spacePreDelay, 30}, {spaceDecay, 10},
     {spaceLowCut, 200}, {spaceHighCut, 14000}, {spaceMix, 6}};
constexpr Setting cathedral[]{
    {output, 8.5f}, {gain, 2.5f}, {treble, 3}, {middle, 5.5f}, {bass, 4}, {contour, 3.5f},
     {master, 8},
    {microphonePosition, 8},
    {echoOn, off}, {echoMode, single}, {echoTime, 700}, {echoFeedback, 3}, {echoTreble, 3},
     {echoMix, 2},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 90}, {spaceDecay, 9}, {spaceLowCut, 250},
     {spaceHighCut, 3200}, {spaceMix, 5.5f}};

// clang-format on

constexpr std::array<FactoryPreset, 15> presets{{
    {"Clean", "Silverland", silverlandClean},
    {"Clean", "Glass Clean", glass},
    {"Clean", "Velvet Jazz", velvet},
    {"Vintage", "Surf Drip", surf},
    {"Vintage", "Slapback 58", slapback},
    {"Crunch", "Edge of Breakup", edge},
    {"Crunch", "Sunday Blues", sundayBlues},
    {"Crunch", "Tight Rhythm", tight},
    {"Crunch", "Wide Open", wideOpen},
    {"Lead", "Singing Lead", singing},
    {"Lead", "Violin Sustain", violin},
    {"Ambient", "Rain on Glass", rain},
    {"Ambient", "Midnight Ping-Pong", midnight},
    {"Ambient", "Octave Cloud", octaves},
    {"Ambient", "Cathedral", cathedral},
}};

} // namespace

Panel FactoryPreset::panel() const {
    Panel panel;
    for (const Setting& setting : settings)
        panel[setting.parameter] = setting.value;
    return panel;
}

std::span<const FactoryPreset> factoryPresets() noexcept {
    return presets;
}

} // namespace silverland
