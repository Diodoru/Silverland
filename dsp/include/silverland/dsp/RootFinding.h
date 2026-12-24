#pragma once

namespace silverland {

/// The zero of a function that decreases from `low` to `high`, by bisection. For the preparation of
/// the tables, never for the audio thread.
template <typename Function>
[[nodiscard]] double zeroOfDecreasing(Function function, double low, double high) {
    for (int i = 0; i < 48; ++i) {
        const double middle = (low + high) / 2;
        (function(middle) > 0.0 ? low : high) = middle;
    }
    return (low + high) / 2;
}

} // namespace silverland
