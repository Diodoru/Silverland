#include "WavFile.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

// WAV files are little endian, and so are the machines this tool runs on.
static_assert(std::endian::native == std::endian::little);

namespace {

constexpr std::uint16_t integerFormat = 1;
constexpr std::uint16_t floatFormat = 3;
constexpr std::uint16_t extensibleFormat = 0xfffe;

template <typename T>
T valueAt(const std::vector<char>& bytes, std::size_t offset) {
    if (offset + sizeof(T) > bytes.size())
        throw std::runtime_error("truncated WAV file");
    T value{};
    std::memcpy(&value, bytes.data() + offset, sizeof(T));
    return value;
}

float sampleAt(const std::vector<char>& bytes, std::size_t offset, int bits, bool isFloat) {
    if (isFloat)
        return valueAt<float>(bytes, offset);
    if (bits == 16)
        return static_cast<float>(valueAt<std::int16_t>(bytes, offset)) / 32768.0f;
    if (bits == 24) {
        // The three bytes go to the top of a 32-bit integer, which gives them their sign.
        std::int32_t value = 0;
        if (offset + 3 > bytes.size())
            throw std::runtime_error("truncated WAV file");
        std::memcpy(reinterpret_cast<char*>(&value) + 1, bytes.data() + offset, 3);
        return static_cast<float>(value) / 2147483648.0f;
    }
    return static_cast<float>(valueAt<std::int32_t>(bytes, offset)) / 2147483648.0f;
}

} // namespace

MonoAudio readWav(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("cannot open " + path);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(file), {}};
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
        throw std::runtime_error(path + " is not a WAV file");

    MonoAudio audio;
    std::uint16_t format = 0;
    std::uint16_t channels = 0;
    std::uint16_t bits = 0;
    for (std::size_t chunk = 12; chunk + 8 <= bytes.size();) {
        const std::size_t size = valueAt<std::uint32_t>(bytes, chunk + 4);
        const std::size_t data = chunk + 8;
        if (std::memcmp(bytes.data() + chunk, "fmt ", 4) == 0) {
            format = valueAt<std::uint16_t>(bytes, data);
            channels = valueAt<std::uint16_t>(bytes, data + 2);
            audio.sampleRate = valueAt<std::uint32_t>(bytes, data + 4);
            bits = valueAt<std::uint16_t>(bytes, data + 14);
            if (format == extensibleFormat)
                format = valueAt<std::uint16_t>(bytes, data + 24);
        } else if (std::memcmp(bytes.data() + chunk, "data", 4) == 0) {
            const bool isFloat = format == floatFormat && bits == 32;
            const bool isInteger =
                format == integerFormat && (bits == 16 || bits == 24 || bits == 32);
            if (channels == 0 || !(isFloat || isInteger))
                throw std::runtime_error(path + ": unsupported WAV format");
            const std::size_t frame = static_cast<std::size_t>(channels) * bits / 8;
            const std::size_t length = std::min(size, bytes.size() - data) / frame;
            audio.samples.resize(length);
            for (std::size_t i = 0; i < length; ++i)
                audio.samples[i] = sampleAt(bytes, data + i * frame, bits, isFloat);
            return audio;
        }
        chunk = data + size + size % 2;
    }
    throw std::runtime_error(path + " holds no audio");
}

void writeWav(const std::string& path, const MonoAudio& audio) {
    std::ofstream file(path, std::ios::binary);
    const auto write = [&file](auto value) {
        file.write(reinterpret_cast<const char*>(&value), sizeof(value));
    };
    const auto dataSize = static_cast<std::uint32_t>(audio.samples.size() * sizeof(float));
    const auto rate = static_cast<std::uint32_t>(audio.sampleRate);

    file.write("RIFF", 4);
    write(std::uint32_t{36} + dataSize);
    file.write("WAVEfmt ", 8);
    write(std::uint32_t{16});
    write(floatFormat);
    write(std::uint16_t{1});
    write(rate);
    write(static_cast<std::uint32_t>(rate * sizeof(float)));
    write(static_cast<std::uint16_t>(sizeof(float)));
    write(std::uint16_t{32});
    file.write("data", 4);
    write(dataSize);
    file.write(reinterpret_cast<const char*>(audio.samples.data()),
               static_cast<std::streamsize>(dataSize));
    if (!file)
        throw std::runtime_error("cannot write " + path);
}
