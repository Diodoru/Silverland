#pragma once

#include <array>

/// Where everything is in the pictures, in points of a window of 1120 by 720. Shared by the
/// interface, which puts its controls there, and by the tool that renders the pictures (art/).
namespace scene {

inline constexpr int width = 1120;
inline constexpr int height = 720;

struct Point {
    float x;
    float y;
};

/// The pedals on the floor, seen from above, in the order of the signal. The cables go from one to
/// the next, from left to right.
namespace pedals {
/// Left, top, right, bottom.
inline constexpr std::array<float, 4> compressor{50, 300, 186, 554};
/// Output, sensitivity.
inline constexpr std::array<Point, 2> compressorKnobs{{{86, 354}, {150, 354}}};
inline constexpr float compressorKnobRadius = 18.0f;
inline constexpr Point compressorLed{118, 326};
inline constexpr Point compressorFoot{118, 500};

inline constexpr std::array<float, 4> overdrive{244, 318, 496, 524};
/// Drive, accent, tone, level.
inline constexpr std::array<Point, 4> overdriveKnobs{
    {{280, 368}, {340, 368}, {400, 368}, {460, 368}}};
inline constexpr float overdriveKnobRadius = 23.0f;
inline constexpr Point overdriveSwitch{302, 428};
inline constexpr Point overdriveLed{366, 474};
inline constexpr Point overdriveFoot{430, 488};

inline constexpr Point fuzz{694, 430};
inline constexpr float fuzzRadius = 152.0f;
/// Volume, fuzz.
inline constexpr std::array<Point, 2> fuzzKnobs{{{630, 380}, {758, 380}}};
inline constexpr float fuzzKnobRadius = 29.0f;
inline constexpr Point fuzzLed{694, 398};
inline constexpr Point fuzzFoot{694, 462};

inline constexpr std::array<float, 4> chorus{902, 286, 1068, 576};
/// Rate, depth.
inline constexpr std::array<Point, 2> chorusKnobs{{{940, 340}, {1030, 340}}};
inline constexpr float chorusKnobRadius = 20.0f;
inline constexpr Point chorusLed{985, 312};
/// The whole lower half is the switch.
inline constexpr std::array<float, 4> chorusFoot{912, 418, 1058, 566};
} // namespace pedals

/// The front panel of the amplifier.
namespace amp {
inline constexpr float knobRadius = 27.0f;
inline constexpr float knobY = 345.0f;
/// Treble, middle, bass, contour, then gain and master after the dirty switch.
inline constexpr std::array<float, 6> knobX{212, 308, 404, 500, 692, 788};
inline constexpr float switchY = 274.0f;
/// Bright, mid, deep: above treble, middle and bass.
inline constexpr std::array<float, 3> switchX{212, 308, 404};
inline constexpr Point dirty{596, 330};
inline constexpr Point standby{950, 330};
inline constexpr Point lamp{994, 330};
inline constexpr Point jack{140, 330};
} // namespace amp

/// The cabinet, seen from the front.
namespace cab {
inline constexpr Point speaker{560, 452};
/// Radius of the paper cone: where the microphone travels.
inline constexpr float coneRadius = 118.0f;
} // namespace cab

/// The rack: the echo above, the reverb below.
namespace rack {
inline constexpr float smallKnobRadius = 23.0f;
inline constexpr std::array<float, 4> echoKnobX{590, 680, 770, 860};
/// Time, feedback, mod, mix on the first row; drive, bass, treble, width on the second.
inline constexpr std::array<float, 2> echoKnobY{252, 372};
inline constexpr Point echoMode{448, 290};
inline constexpr float selectorRadius = 44.0f;
inline constexpr Point echoSync{448, 412};
inline constexpr Point echoTap{972, 252};
inline constexpr Point echoPower{972, 378};
inline constexpr float buttonHalf = 21.0f;
/// Left, top, right, bottom.
inline constexpr std::array<float, 4> vuMeter{136, 196, 336, 336};
inline constexpr std::array<float, 4> echoDisplay{136, 358, 336, 446};

inline constexpr Point reverbMode{448, 584};
/// Its five positions, in degrees from the top.
inline constexpr float reverbModeSpread = 110.0f;
/// Pre-delay, decay, low cut, high cut, mix.
inline constexpr std::array<float, 5> faderX{584, 664, 744, 824, 904};
inline constexpr float faderTop = 526.0f;
inline constexpr float faderBottom = 634.0f;
inline constexpr Point reverbPower{996, 594};
inline constexpr std::array<float, 4> reverbDisplay{136, 514, 336, 654};
} // namespace rack

} // namespace scene
