#include "silverland/dsp/Oversampler.h"

namespace silverland {

namespace {

// Elliptic half-band filters, designed for a 19 kHz pass band at 44.1 kHz and scaled with the rate.
// The first one rejects 95 dB; the second one, whose transition is much wider, 82 dB.
constexpr std::array<double, 8> sharp{
    0.043924759224110488, 0.16158919781497644, 0.3197187374492037,  0.48421895412454563,
    0.63298194075850833,  0.75816736986837197, 0.86242003874541695, 0.95457536320067626};
constexpr std::array<double, 4> gentle{0.062963263905209899, 0.23484769010004986,
                                       0.48342083066155617, 0.80076790774553763};

} // namespace

Oversampler::Oversampler()
    : m_firstUp(sharp), m_secondUp(gentle), m_secondDown(gentle), m_firstDown(sharp) {}

void Oversampler::reset() noexcept SILVERLAND_NONBLOCKING {
    m_firstUp.reset();
    m_secondUp.reset();
    m_secondDown.reset();
    m_firstDown.reset();
}

} // namespace silverland
