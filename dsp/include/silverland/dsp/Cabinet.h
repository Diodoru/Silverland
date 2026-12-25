#pragma once

#include "silverland/dsp/ImpulseResponse.h"

namespace silverland {

enum class CabinetModel { open1x12, open2x12, open4x10, closed4x12 };
enum class Microphone { dynamic, ribbon, condenser };

/// The built-in cabinet: which one, and how it is recorded.
struct CabinetSettings {
    CabinetModel model = CabinetModel::open1x12;
    Microphone microphone = Microphone::dynamic;
    /// From 0, in front of the centre of the cone, to 10, at its edge.
    float position = 5.0f;

    [[nodiscard]] bool operator==(const CabinetSettings&) const = default;
};

/// Cabinets made of filters and not of recordings: playable without any file, and free of anyone's
/// rights. Not for the audio thread.
[[nodiscard]] ImpulseResponse makeCabinet(const CabinetSettings& settings = {});

} // namespace silverland
