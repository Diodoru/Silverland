#include "silverland/dsp/CurveTable.h"

#include <cmath>

namespace silverland {

void CurveTable::computeSlopes() noexcept {
    const std::size_t last = m_points.size() - 1;
    for (std::size_t i = 1; i < last; ++i)
        m_points[i].slope = (m_points[i + 1].value - m_points[i - 1].value) / 2;
    m_points[0].slope = m_points[1].value - m_points[0].value;
    m_points[last].slope = m_points[last].value - m_points[last - 1].value;
}

CurveTable::Point CurveTable::at(double x) const noexcept SILVERLAND_NONBLOCKING {
    // Passed on and never hidden: the guard after the amplifier must see it and reset everything.
    if (std::isnan(x))
        return {x, x};
    const double position = (x - m_lowest) / m_step;
    if (position <= 0.0)
        return {m_points.front().value, 0.0};
    if (position >= intervals)
        return {m_points.back().value, 0.0};

    const auto index = static_cast<std::size_t>(position);
    const double t = position - static_cast<double>(index);
    const Point& a = m_points[index];
    const Point& b = m_points[index + 1];

    const double rise = b.value - a.value;
    const double c2 = 3 * rise - 2 * a.slope - b.slope;
    const double c3 = a.slope + b.slope - 2 * rise;
    return {a.value + t * (a.slope + t * (c2 + t * c3)),
            (a.slope + t * (2 * c2 + 3 * t * c3)) / m_step};
}

} // namespace silverland
