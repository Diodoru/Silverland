#pragma once

#include "silverland/dsp/Realtime.h"

#include <cstddef>
#include <vector>

namespace silverland {

/// A smooth curve sampled once, then read on the audio thread without any transcendental function.
/// Between two samples it is a cubic, so that its slope is continuous too: a kink in a tube curve
/// is heard as a buzz. Beyond its ends the curve stays flat, and so always bounded.
class CurveTable {
public:
    struct Point {
        double value = 0.0;
        double slope = 0.0;
    };

    template <typename Curve>
    CurveTable(double lowest, double highest, Curve curve)
        : m_lowest(lowest), m_step((highest - lowest) / intervals), m_points(intervals + 1) {
        for (std::size_t i = 0; i < m_points.size(); ++i)
            m_points[i].value = curve(lowest + m_step * static_cast<double>(i));
        computeSlopes();
    }

    [[nodiscard]] Point at(double x) const noexcept SILVERLAND_NONBLOCKING;

private:
    static constexpr int intervals = 512;

    void computeSlopes() noexcept;

    double m_lowest;
    double m_step;
    std::vector<Point> m_points; // slopes per step, not per unit
};

} // namespace silverland
