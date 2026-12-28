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

// One line each for the pedals, the amplifier, the microphone, the echo and the reverb.
// clang-format off

// Clean.
constexpr Setting silverlandClean[]{
    {output, 0.5f}, {gain, 3.5f}, {treble, 5.5f}, {middle, 5}, {bass, 5}, {deep, on}, {master, 8},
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
constexpr Setting country[]{
    {compressorOn, on}, {compressorOutput, 5.5f}, {compressorSensitivity, 7},
    {output, -13}, {gain, 2.8f}, {treble, 7}, {middle, 4.5f}, {bass, 3.5f}, {bright, on},
     {contour, 6}, {master, 8},
    {microphonePosition, 2.5f},
    {echoOn, off}, {echoMode, single}, {echoTime, 120}, {echoFeedback, 1}, {echoMix, 2.5f},
    {spaceOn, on}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 1.2f},
     {spaceLowCut, 300}, {spaceHighCut, 6000}, {spaceMix, 1.2f}};
constexpr Setting funk[]{
    {compressorOn, on}, {compressorOutput, 6}, {compressorSensitivity, 3.5f},
    {output, -11.5f}, {gain, 2.5f}, {treble, 6}, {middle, 2.5f}, {bass, 3}, {bright, on},
     {contour, 8.5f}, {master, 8},
    {microphonePosition, 1},
    {echoOn, off}, {echoMode, single}, {echoTime, 80}, {echoFeedback, 0}, {echoMix, 2},
    {spaceOn, off}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 0.4f}, {spaceMix, 1.5f}};
constexpr Setting eighties[]{
    {compressorOn, on}, {compressorOutput, 5}, {compressorSensitivity, 5}, {chorusOn, on},
     {chorusRate, 2.5f}, {chorusDepth, 6},
    {output, -11}, {gain, 2.5f}, {treble, 7.5f}, {middle, 3.5f}, {bass, 4}, {contour, 8},
     {master, 8},
    {microphonePosition, 1.5f},
    {echoOn, on}, {echoMode, pingPong}, {echoTime, 370}, {echoFeedback, 3}, {echoDrive, 0},
     {echoTreble, 7}, {echoWidth, 9}, {echoMix, 1.8f},
    {spaceOn, on}, {spaceMode, plate}, {spacePreDelay, 25}, {spaceDecay, 2.2f},
     {spaceLowCut, 300}, {spaceHighCut, 12000}, {spaceMix, 2.5f}};
constexpr Setting jazzClub[]{
    {driveOn, on}, {driveDrive, 1.5f}, {driveAccent, 2}, {driveTone, 3}, {driveLevel, 6},
     {driveRock, off},
    {output, 1}, {gain, 3.5f}, {treble, 2.5f}, {middle, 7.5f}, {bass, 5}, {contour, 2.5f},
     {master, 8},
    {microphonePosition, 7.5f},
    {echoOn, off}, {echoMode, single}, {echoTime, 320}, {echoFeedback, 2}, {echoTreble, 3},
     {echoMix, 2},
    {spaceOn, on}, {spaceMode, plate}, {spacePreDelay, 10}, {spaceDecay, 1.4f},
     {spaceHighCut, 3000}, {spaceMix, 2.5f}};

// Vintage.
constexpr Setting surf[]{
    {output, -12}, {gain, 5}, {treble, 7.5f}, {middle, 3}, {bass, 4.5f}, {bright, on}, {master, 8},
    {microphonePosition, 3.5f},
    {echoOn, off}, {echoMode, single}, {echoTime, 140}, {echoFeedback, 1}, {echoMix, 2.5f},
    {spaceOn, on}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 4}, {spaceLowCut, 200},
     {spaceHighCut, 6500}, {spaceMix, 5}};
constexpr Setting slapback[]{
    {output, -10}, {gain, 5}, {treble, 6.5f}, {middle, 5}, {bass, 4}, {bright, on}, {master, 8},
    {microphonePosition, 4},
    {echoOn, on}, {echoMode, single}, {echoTime, 115}, {echoFeedback, 1}, {echoModulation, 3},
     {echoDrive, 7}, {echoTreble, 3.5f}, {echoWidth, 0}, {echoMix, 4},
    {spaceOn, off}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 1.8f}, {spaceMix, 2}};
constexpr Setting tapeSoul[]{
    {compressorOn, on}, {compressorOutput, 5}, {compressorSensitivity, 4},
    {output, -5}, {gain, 4.5f}, {treble, 3.5f}, {middle, 6.5f}, {bass, 6}, {contour, 3.5f},
     {master, 8},
    {microphonePosition, 7.5f},
    {echoOn, on}, {echoMode, twoHeads}, {echoTime, 260}, {echoFeedback, 3.5f},
     {echoModulation, 5}, {echoDrive, 8}, {echoTreble, 3}, {echoWidth, 5}, {echoMix, 3.5f},
    {spaceOn, on}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 1.5f},
     {spaceLowCut, 250}, {spaceHighCut, 3500}, {spaceMix, 1.5f}};

// Crunch.
constexpr Setting edge[]{
    {output, -3}, {gain, 5.5f}, {treble, 5}, {middle, 6}, {bass, 6}, {contour, 4}, {master, 8},
    {microphonePosition, 6},
    {echoOn, off}, {echoMode, single}, {echoTime, 330}, {echoFeedback, 2.5f}, {echoMix, 2},
    {spaceOn, off}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 0.5f}, {spaceLowCut, 200},
     {spaceHighCut, 6000}, {spaceMix, 1.5f}};
constexpr Setting sundayBlues[]{
    {output, -10}, {gain, 6.5f}, {treble, 4.5f}, {middle, 7}, {bass, 5}, {mid, on},
     {contour, 4.5f}, {master, 8},
    {microphonePosition, 5.5f},
    {echoOn, off}, {echoMode, single}, {echoTime, 360}, {echoFeedback, 2.5f}, {echoTreble, 4},
     {echoMix, 2},
    {spaceOn, on}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 2.2f},
     {spaceLowCut, 250}, {spaceHighCut, 4000}, {spaceMix, 2.5f}};
constexpr Setting tight[]{
    {output, -14.5f}, {gain, 4.5f}, {treble, 6.5f}, {middle, 5.5f}, {bass, 2.5f}, {dirty, on},
     {contour, 7.5f}, {master, 6},
    {microphonePosition, 3},
    {echoOn, off}, {echoMode, single}, {echoTime, 90}, {echoFeedback, 0}, {echoMix, 2},
    {spaceOn, off}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 0.4f}, {spaceMix, 1.5f}};
constexpr Setting wideOpen[]{
    {output, -14.5f}, {gain, 10}, {treble, 4.5f}, {middle, 2}, {bass, 7}, {deep, on},
     {contour, 5}, {master, 10},
    {microphonePosition, 5},
    {echoOn, off}, {echoMode, single}, {echoTime, 400}, {echoFeedback, 3}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, room}, {spacePreDelay, 15}, {spaceDecay, 1.2f}, {spaceLowCut, 150},
     {spaceHighCut, 7000}, {spaceMix, 3}};
constexpr Setting silverBloom[]{
    {driveOn, on}, {driveDrive, 4.5f}, {driveAccent, 5}, {driveTone, 5}, {driveLevel, 4},
     {driveRock, on},
    {output, -10.5f}, {gain, 3.5f}, {treble, 5}, {middle, 6}, {bass, 4.5f}, {master, 8},
    {microphonePosition, 5},
    {echoOn, off}, {echoMode, single}, {echoTime, 340}, {echoFeedback, 2.5f}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, room}, {spacePreDelay, 5}, {spaceDecay, 0.8f},
     {spaceHighCut, 6000}, {spaceMix, 1.8f}};
constexpr Setting texas[]{
    {driveOn, on}, {driveDrive, 1}, {driveAccent, 7}, {driveTone, 6}, {driveLevel, 8},
     {driveRock, on},
    {output, -13}, {gain, 6}, {treble, 5}, {middle, 5}, {bass, 8}, {deep, on}, {contour, 4},
     {master, 8},
    {microphonePosition, 6},
    {echoOn, off}, {echoMode, single}, {echoTime, 300}, {echoFeedback, 2}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 2}, {spaceLowCut, 250},
     {spaceHighCut, 4500}, {spaceMix, 2}};
constexpr Setting garage[]{
    {driveOn, on}, {driveDrive, 7}, {driveAccent, 8}, {driveTone, 8}, {driveLevel, 4},
     {driveRock, on},
    {output, -14.5f}, {gain, 4}, {treble, 6}, {middle, 3.5f}, {bass, 3}, {contour, 7}, {master, 8},
    {microphonePosition, 2},
    {echoOn, off}, {echoMode, single}, {echoTime, 100}, {echoFeedback, 0}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 1}, {spaceLowCut, 250},
     {spaceHighCut, 9000}, {spaceMix, 2.5f}};

// Lead.
constexpr Setting singing[]{
    {output, -15.5f}, {gain, 6.5f}, {treble, 6}, {middle, 8}, {bass, 3}, {mid, on}, {dirty, on},
     {contour, 6.5f}, {master, 5.5f},
    {microphonePosition, 3},
    {echoOn, on}, {echoMode, single}, {echoTime, 430}, {echoFeedback, 3}, {echoTreble, 4.5f},
     {echoWidth, 4}, {echoMix, 2.5f},
    {spaceOn, on}, {spaceMode, plate}, {spacePreDelay, 30}, {spaceDecay, 2}, {spaceLowCut, 300},
     {spaceHighCut, 8000}, {spaceMix, 1.2f}};
constexpr Setting violin[]{
    {output, -15.5f}, {gain, 10}, {treble, 1}, {middle, 10}, {bass, 6}, {mid, on}, {dirty, on},
     {contour, 0.5f}, {master, 5},
    {microphonePosition, 10},
    {echoOn, on}, {echoMode, twoHeads}, {echoTime, 560}, {echoFeedback, 3}, {echoTreble, 3},
     {echoWidth, 7}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 40}, {spaceDecay, 4.5f}, {spaceLowCut, 250},
     {spaceHighCut, 4500}, {spaceMix, 3.5f}};
constexpr Setting liquid[]{
    {compressorOn, on}, {compressorOutput, 5}, {compressorSensitivity, 3.5f}, {driveOn, on},
     {driveDrive, 6}, {driveAccent, 4}, {driveTone, 5}, {driveLevel, 4}, {driveRock, on},
    {output, -16}, {gain, 3}, {treble, 4}, {middle, 8}, {bass, 4}, {mid, on}, {contour, 4.5f},
     {master, 8},
    {microphonePosition, 5.5f},
    {echoOn, on}, {echoMode, single}, {echoTime, 460}, {echoFeedback, 3.5f}, {echoTreble, 4},
     {echoMix, 3.5f},
    {spaceOn, on}, {spaceMode, plate}, {spacePreDelay, 30}, {spaceDecay, 3.5f},
     {spaceLowCut, 300}, {spaceHighCut, 7000}, {spaceMix, 2.5f}};
constexpr Setting smooth[]{
    {driveOn, on}, {driveDrive, 7.5f}, {driveAccent, 1.5f}, {driveTone, 3.5f}, {driveLevel, 3.5f},
     {driveRock, off},
    {output, -5}, {gain, 3}, {treble, 4}, {middle, 9}, {bass, 5}, {contour, 3.5f}, {master, 8},
    {microphonePosition, 7},
    {echoOn, on}, {echoMode, single}, {echoTime, 380}, {echoFeedback, 3}, {echoTreble, 2.5f},
     {echoMix, 2},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 30}, {spaceDecay, 2.5f}, {spaceLowCut, 250},
     {spaceHighCut, 3500}, {spaceMix, 2}};
constexpr Setting arena[]{
    {driveOn, on}, {driveDrive, 5}, {driveAccent, 7}, {driveTone, 7}, {driveLevel, 4},
     {driveRock, on},
    {output, -17}, {gain, 5.5f}, {treble, 7}, {middle, 3.5f}, {bass, 3.5f}, {dirty, on},
     {contour, 8}, {master, 6},
    {microphonePosition, 1.5f},
    {echoOn, on}, {echoMode, pingPong}, {echoTime, 400}, {echoFeedback, 4}, {echoTreble, 5},
     {echoWidth, 8}, {echoMix, 3},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 40}, {spaceDecay, 3}, {spaceLowCut, 300},
     {spaceHighCut, 8000}, {spaceMix, 2.5f}};

// Fuzz.
constexpr Setting roundFuzz[]{
    {fuzzOn, on}, {fuzzVolume, 9}, {fuzzFuzz, 7.5f},
    {output, -10}, {gain, 4}, {treble, 5}, {middle, 6}, {bass, 4.5f}, {master, 8},
    {microphonePosition, 5},
    {echoOn, off}, {echoMode, single}, {echoTime, 350}, {echoFeedback, 3}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 0.7f}, {spaceMix, 1.5f}};
constexpr Setting cleanUp[]{
    {fuzzOn, on}, {fuzzVolume, 10}, {fuzzFuzz, 0.5f},
    {output, -8}, {gain, 3}, {treble, 7}, {middle, 5}, {bass, 4}, {bright, on}, {contour, 5.5f},
     {master, 8},
    {microphonePosition, 2.5f},
    {echoOn, off}, {echoMode, single}, {echoTime, 130}, {echoFeedback, 1}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, spring}, {spacePreDelay, 0}, {spaceDecay, 1.8f},
     {spaceLowCut, 300}, {spaceMix, 1.8f}};
constexpr Setting purple[]{
    {fuzzOn, on}, {fuzzVolume, 10}, {fuzzFuzz, 7},
    {output, -15}, {gain, 4.5f}, {treble, 6.5f}, {middle, 9}, {bass, 7}, {mid, on}, {contour, 6},
     {master, 10},
    {microphonePosition, 2},
    {echoOn, on}, {echoMode, single}, {echoTime, 330}, {echoFeedback, 3}, {echoDrive, 6},
     {echoMix, 2},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 10}, {spaceDecay, 3}, {spaceLowCut, 250},
     {spaceMix, 3.5f}};
constexpr Setting woolly[]{
    {fuzzOn, on}, {fuzzVolume, 10}, {fuzzFuzz, 6.5f},
    {output, -12.5f}, {gain, 5}, {treble, 4}, {middle, 3}, {bass, 7}, {deep, on}, {contour, 4},
     {master, 8},
    {microphonePosition, 6.5f},
    {echoOn, off}, {echoMode, twoHeads}, {echoTime, 420}, {echoFeedback, 3}, {echoMix, 2},
    {spaceOn, on}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 1.5f},
     {spaceHighCut, 4000}, {spaceMix, 2.5f}};
constexpr Setting burning[]{
    {fuzzOn, on}, {fuzzVolume, 9}, {fuzzFuzz, 6.5f},
    {output, -14.5f}, {gain, 3.5f}, {treble, 8}, {middle, 5}, {bass, 2}, {bright, on},
     {contour, 7.5f}, {master, 8},
    {microphonePosition, 1.5f},
    {echoOn, on}, {echoMode, pingPong}, {echoTime, 500}, {echoFeedback, 5.5f},
     {echoModulation, 5}, {echoTreble, 3.5f}, {echoWidth, 10}, {echoMix, 3.5f},
    {spaceOn, on}, {spaceMode, shimmer}, {spacePreDelay, 30}, {spaceDecay, 6}, {spaceLowCut, 300},
     {spaceHighCut, 8000}, {spaceMix, 3.5f}};
constexpr Setting radio[]{
    {driveOn, on}, {driveDrive, 2.5f}, {driveAccent, 10}, {driveTone, 9}, {driveLevel, 5},
     {driveRock, on}, {fuzzOn, on}, {fuzzVolume, 8}, {fuzzFuzz, 3},
    {output, -12.5f}, {gain, 4}, {treble, 9}, {middle, 1}, {bass, 0}, {contour, 10}, {master, 8},
    {microphonePosition, 0},
    {echoOn, on}, {echoMode, single}, {echoTime, 70}, {echoFeedback, 2}, {echoDrive, 10},
     {echoBass, 1}, {echoTreble, 6}, {echoWidth, 0}, {echoMix, 3},
    {spaceOn, off}, {spaceMode, room}, {spacePreDelay, 0}, {spaceDecay, 0.4f}, {spaceMix, 1.5f}};

// Ambient.
constexpr Setting rain[]{
    {output, -3}, {gain, 4}, {treble, 6}, {middle, 4.5f}, {bass, 4}, {contour, 6}, {master, 8},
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
    {output, 9}, {gain, 2.5f}, {treble, 3}, {middle, 5.5f}, {bass, 4}, {contour, 3.5f}, {master, 8},
    {microphonePosition, 8},
    {echoOn, off}, {echoMode, single}, {echoTime, 700}, {echoFeedback, 3}, {echoTreble, 3},
     {echoMix, 2},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 90}, {spaceDecay, 9}, {spaceLowCut, 250},
     {spaceHighCut, 3200}, {spaceMix, 5.5f}};
constexpr Setting lagoon[]{
    {chorusOn, on}, {chorusRate, 2}, {chorusDepth, 8},
    {output, 1.5f}, {gain, 3}, {treble, 4}, {middle, 6.5f}, {bass, 4.5f}, {contour, 4}, {master, 8},
    {microphonePosition, 7},
    {echoOn, on}, {echoMode, pingPong}, {echoTime, 440}, {echoFeedback, 4.5f},
     {echoModulation, 2}, {echoTreble, 6}, {echoWidth, 10}, {echoMix, 3},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 40}, {spaceDecay, 5}, {spaceLowCut, 250},
     {spaceHighCut, 7000}, {spaceMix, 3}};
constexpr Setting tide[]{
    {compressorOn, on}, {compressorOutput, 5}, {compressorSensitivity, 8}, {chorusOn, on},
     {chorusRate, 0}, {chorusDepth, 10},
    {output, -12.5f}, {gain, 3.5f}, {treble, 5.5f}, {middle, 6}, {bass, 5}, {contour, 5},
     {master, 8},
    {microphonePosition, 5},
    {echoOn, on}, {echoMode, twoHeads}, {echoTime, 800}, {echoFeedback, 5}, {echoModulation, 7},
     {echoTreble, 3}, {echoWidth, 7}, {echoMix, 3},
    {spaceOn, on}, {spaceMode, plate}, {spacePreDelay, 60}, {spaceDecay, 7}, {spaceLowCut, 250},
     {spaceHighCut, 4000}, {spaceMix, 4}};
constexpr Setting frozen[]{
    {compressorOn, on}, {compressorOutput, 6}, {compressorSensitivity, 10},
    {output, -15}, {gain, 2}, {treble, 7}, {middle, 3}, {bass, 2.5f}, {bright, on}, {contour, 8},
     {master, 8},
    {microphonePosition, 1.5f},
    {echoOn, off}, {echoMode, pingPong}, {echoTime, 650}, {echoFeedback, 4}, {echoMix, 2.5f},
    {spaceOn, on}, {spaceMode, shimmer}, {spacePreDelay, 120}, {spaceDecay, 12},
     {spaceLowCut, 400}, {spaceHighCut, 16000}, {spaceMix, 5.5f}};
constexpr Setting space[]{
    {chorusOn, on}, {chorusRate, 1}, {chorusDepth, 5},
    {output, -7}, {gain, 5.5f}, {treble, 3}, {middle, 8}, {bass, 3}, {contour, 4}, {master, 8},
    {microphonePosition, 8},
    {echoOn, on}, {echoMode, pingPong}, {echoTime, 680}, {echoFeedback, 7}, {echoModulation, 6},
     {echoDrive, 6}, {echoTreble, 3}, {echoWidth, 10}, {echoMix, 5},
    {spaceOn, on}, {spaceMode, hall}, {spacePreDelay, 50}, {spaceDecay, 10}, {spaceLowCut, 300},
     {spaceHighCut, 4500}, {spaceMix, 3.5f}};

// clang-format on

constexpr std::array<FactoryPreset, 36> presets{{
    {"Clean", "Silverland", silverlandClean},
    {"Clean", "Glass Clean", glass},
    {"Clean", "Velvet Jazz", velvet},
    {"Clean", "Country Squeeze", country},
    {"Clean", "Funk Snap", funk},
    {"Clean", "Eighties Shine", eighties},
    {"Clean", "Midnight Jazz Club", jazzClub},
    {"Vintage", "Surf Drip", surf},
    {"Vintage", "Slapback 58", slapback},
    {"Vintage", "Tape Soul", tapeSoul},
    {"Crunch", "Edge of Breakup", edge},
    {"Crunch", "Sunday Blues", sundayBlues},
    {"Crunch", "Tight Rhythm", tight},
    {"Crunch", "Wide Open", wideOpen},
    {"Crunch", "Silver Lake", silverBloom},
    {"Crunch", "Texas Push", texas},
    {"Crunch", "Garage Crunch", garage},
    {"Lead", "Singing Lead", singing},
    {"Lead", "Violin Sustain", violin},
    {"Lead", "Liquid Lead", liquid},
    {"Lead", "Smooth Glide", smooth},
    {"Lead", "Arena Lead", arena},
    {"Fuzz", "Round Fuzz", roundFuzz},
    {"Fuzz", "Fuzz Clean-Up", cleanUp},
    {"Fuzz", "Purple Storm", purple},
    {"Fuzz", "Woolly Wall", woolly},
    {"Fuzz", "Burning Sky", burning},
    {"Fuzz", "Broken Radio", radio},
    {"Ambient", "Rain on Glass", rain},
    {"Ambient", "Midnight Ping-Pong", midnight},
    {"Ambient", "Octave Cloud", octaves},
    {"Ambient", "Cathedral", cathedral},
    {"Ambient", "Blue Lagoon", lagoon},
    {"Ambient", "Slow Tide", tide},
    {"Ambient", "Frozen Lake", frozen},
    {"Ambient", "Deep Space", space},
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
