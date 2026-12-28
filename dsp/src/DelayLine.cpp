#include "silverland/dsp/DelayLine.h"

#include <cmath>
#include <numbers>

namespace silverland {

void OnePole::setFrequency(double hertz, double sampleRate) noexcept SILVERLAND_NONBLOCKING {
    m_coefficient = static_cast<float>(1 - std::exp(-2 * std::numbers::pi * hertz / sampleRate));
}

} // namespace silverland
