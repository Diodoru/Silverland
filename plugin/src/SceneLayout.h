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
