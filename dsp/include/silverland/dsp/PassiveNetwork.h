#pragma once

#include "silverland/dsp/Realtime.h"

#include <array>
#include <cassert>
#include <cstddef>

namespace silverland {

/// A network of resistors, capacitors and inductors, solved as one circuit: every element loads all
/// the others, as in the amplifier. It is driven by one voltage source behind a resistor and gives
/// the voltage of one node, from which a load may draw a current.
///
/// Discretised with the trapezoidal rule. What each capacitor or inductor remembers does not depend
/// on the resistors, so potentiometers can move while the sound plays: describe the network again,
/// with the same capacitors and inductors, and carry on.
template <std::size_t nodeCount, std::size_t reactiveCount>
class PassiveNetwork {
public:
    using Node = std::size_t;
    static constexpr Node ground = nodeCount;

    /// Starts a new description. The memory of the capacitors and inductors is kept.
    void begin(double sampleRate) noexcept SILVERLAND_NONBLOCKING {
        m_sampleRate = sampleRate;
        m_conductance = {};
        m_reactiveCount = 0;
        m_sourceNode = ground;
        m_sourceConductance = 0.0;
    }

    void source(Node node, double ohms) noexcept SILVERLAND_NONBLOCKING {
        m_sourceNode = node;
        m_sourceConductance = 1 / ohms;
        connect(node, ground, m_sourceConductance);
    }

    void resistor(Node a, Node b, double ohms) noexcept SILVERLAND_NONBLOCKING {
        connect(a, b, 1 / ohms);
    }

    void capacitor(Node a, Node b, double farads) noexcept SILVERLAND_NONBLOCKING {
        reactive(a, b, 2 * farads * m_sampleRate, 1.0);
    }

    void inductor(Node a, Node b, double henries) noexcept SILVERLAND_NONBLOCKING {
        reactive(a, b, 1 / (2 * henries * m_sampleRate), -1.0);
    }

    /// Ends the description. Every node must have a path to the ground.
    void finish(Node output) noexcept SILVERLAND_NONBLOCKING {
        assert(m_reactiveCount == reactiveCount);
        const Matrix resistance = inverseOf(m_conductance);

        const auto between = [&](Node a, Node b, Node to) {
            return (a == ground ? 0.0 : resistance[a][to]) -
                   (b == ground ? 0.0 : resistance[b][to]);
        };
        for (std::size_t k = 0; k < reactiveCount; ++k) {
            const Reactive& element = m_reactive[k];
            for (std::size_t j = 0; j < reactiveCount; ++j) {
                const Reactive& other = m_reactive[j];
                m_transfer[k][j] =
                    (other.a == ground ? 0.0 : between(element.a, element.b, other.a)) -
                    (other.b == ground ? 0.0 : between(element.a, element.b, other.b));
            }
            m_fromSource[k] = m_sourceNode == ground ? 0.0
                                                     : between(element.a, element.b, m_sourceNode) *
                                                           m_sourceConductance;
            m_toOutput[k] = between(element.a, element.b, output);
        }
        m_direct =
            m_sourceNode == ground ? 0.0 : resistance[output][m_sourceNode] * m_sourceConductance;
        m_resistance = resistance[output][output];
    }

    void reset() noexcept SILVERLAND_NONBLOCKING { m_memory = {}; }

    /// The output is memory() + direct() * source - resistance() * load.
    [[nodiscard]] double memory() const noexcept SILVERLAND_NONBLOCKING {
        double sum = 0.0;
        for (std::size_t k = 0; k < reactiveCount; ++k)
            sum += m_toOutput[k] * m_memory[k];
        return sum;
    }
    [[nodiscard]] double direct() const noexcept SILVERLAND_NONBLOCKING { return m_direct; }
    [[nodiscard]] double resistance() const noexcept SILVERLAND_NONBLOCKING { return m_resistance; }

    /// Moves on by one sample, given the source voltage and the current drawn by the load.
    void advance(double sourceVolts, double loadAmperes = 0.0) noexcept SILVERLAND_NONBLOCKING {
        std::array<double, reactiveCount> next;
        for (std::size_t k = 0; k < reactiveCount; ++k) {
            double volts = m_fromSource[k] * sourceVolts - m_toOutput[k] * loadAmperes;
            for (std::size_t j = 0; j < reactiveCount; ++j)
                volts += m_transfer[k][j] * m_memory[j];
            next[k] = m_reactive[k].sign * (2 * m_reactive[k].conductance * volts - m_memory[k]);
        }
        m_memory = next;
    }

private:
    using Matrix = std::array<std::array<double, nodeCount>, nodeCount>;

    /// Seen from outside, a capacitor or an inductor is a resistor next to a current source. That
    /// current is all it remembers.
    struct Reactive {
        Node a = ground;
        Node b = ground;
        double conductance = 0.0;
        double sign = 1.0;
    };

    void connect(Node a, Node b, double conductance) noexcept SILVERLAND_NONBLOCKING {
        if (a != ground)
            m_conductance[a][a] += conductance;
        if (b != ground)
            m_conductance[b][b] += conductance;
        if (a != ground && b != ground) {
            m_conductance[a][b] -= conductance;
            m_conductance[b][a] -= conductance;
        }
    }

    void reactive(Node a, Node b, double conductance, double sign) noexcept SILVERLAND_NONBLOCKING {
        assert(m_reactiveCount < reactiveCount);
        connect(a, b, conductance);
        m_reactive[m_reactiveCount++] = {a, b, conductance, sign};
    }

    /// Gauss-Jordan. No pivoting: the matrix of a grounded passive network is positive definite.
    static Matrix inverseOf(Matrix matrix) noexcept SILVERLAND_NONBLOCKING {
        Matrix inverse{};
        for (std::size_t i = 0; i < nodeCount; ++i)
            inverse[i][i] = 1.0;

        for (std::size_t i = 0; i < nodeCount; ++i) {
            const double scale = 1 / matrix[i][i];
            for (std::size_t j = 0; j < nodeCount; ++j) {
                matrix[i][j] *= scale;
                inverse[i][j] *= scale;
            }
            for (std::size_t row = 0; row < nodeCount; ++row) {
                if (row == i)
                    continue;
                const double factor = matrix[row][i];
                for (std::size_t j = 0; j < nodeCount; ++j) {
                    matrix[row][j] -= factor * matrix[i][j];
                    inverse[row][j] -= factor * inverse[i][j];
                }
            }
        }
        return inverse;
    }

    double m_sampleRate = 48000.0;
    Matrix m_conductance{};
    std::array<Reactive, reactiveCount> m_reactive{};
    std::size_t m_reactiveCount = 0;
    Node m_sourceNode = ground;
    double m_sourceConductance = 0.0;

    std::array<std::array<double, reactiveCount>, reactiveCount> m_transfer{};
    std::array<double, reactiveCount> m_fromSource{};
    std::array<double, reactiveCount> m_toOutput{};
    double m_direct = 0.0;
    double m_resistance = 0.0;

    std::array<double, reactiveCount> m_memory{};
};

} // namespace silverland
