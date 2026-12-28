// Renders and measures the amplifier. Every command takes the front panel as key=value pairs:
//   silverland_lab levels gain=5 master=10
#include "WavFile.h"

#include "silverland/dsp/Amplifier.h"
#include "silverland/dsp/Cabinet.h"
#include "silverland/dsp/Presets.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <exception>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using silverland::Amplifier;
using silverland::AmplifierControls;

namespace {

constexpr double sampleRate = 48000.0;

using Settings = std::map<std::string, std::string>;

float number(const Settings& settings, const char* key, float fallback) {
    const auto found = settings.find(key);
    return found == settings.end() ? fallback : std::stof(found->second);
}

AmplifierControls controlsFrom(const Settings& settings) {
    const AmplifierControls defaults;
    const auto toggle = [&](const char* key) { return number(settings, key, 0.0f) != 0.0f; };
    return {.treble = number(settings, "treble", defaults.treble),
            .middle = number(settings, "middle", defaults.middle),
            .bass = number(settings, "bass", defaults.bass),
            .bright = toggle("bright"),
            .mid = toggle("mid"),
            .deep = toggle("deep"),
            .contour = number(settings, "contour", defaults.contour),
            .dirty = toggle("dirty"),
            .gain = number(settings, "gain", defaults.gain),
            .master = number(settings, "master", defaults.master)};
}

std::vector<float> through(const silverland::ImpulseResponse& cabinet,
                           const std::vector<float>& samples) {
    std::vector<float> result(samples.size());
    for (std::size_t i = 0; i < result.size(); ++i) {
        const std::size_t length = std::min(i + 1, cabinet.samples.size());
        float sum = 0.0f;
        for (std::size_t j = 0; j < length; ++j)
            sum += cabinet.samples[j] * samples[i - j];
        result[i] = sum;
    }
    return result;
}

double decibels(double ratio) {
    return 20 * std::log10(std::max(ratio, 1.0e-12));
}

/// A steady sine through the amplifier.
struct Tone {
    Tone(Amplifier& amplifier, double frequency, double peakVolts, double seconds = 0.5) {
        // A whole number of periods in the analysed part, which starts once the bias has settled.
        const auto length = static_cast<std::size_t>(sampleRate / 10);
        const double exact = std::round(frequency / 10) * 10;
        amplifier.reset();
        std::vector<float> samples(static_cast<std::size_t>(seconds * sampleRate) + length);
        for (std::size_t i = 0; i < samples.size(); ++i)
            samples[i] = static_cast<float>(
                peakVolts / Amplifier::inputVolts *
                std::sin(2 * std::numbers::pi * exact * static_cast<double>(i) / sampleRate));

        for (std::size_t i = 0; i < samples.size(); ++i) {
            amplifier.process({&samples[i], 1});
            if (i + length < samples.size())
                continue;
            const auto& n = amplifier.nodes();
            const std::array<double, 8> nodes{n.grid1, n.plate1, n.grid2,        n.plate2,
                                              n.grid3, n.plate3, n.inverterGrid, n.speaker};
            for (std::size_t k = 0; k < nodes.size(); ++k)
                nodeRms[k] += nodes[k] * nodes[k] / static_cast<double>(length);
        }
        for (double& value : nodeRms)
            value = std::sqrt(value);

        for (std::size_t h = 1; h < harmonics.size(); ++h) {
            const std::complex<double> rotation = std::polar(
                1.0, -2 * std::numbers::pi * exact * static_cast<double>(h) / sampleRate);
            std::complex<double> phase = 1.0;
            std::complex<double> sum;
            for (std::size_t i = samples.size() - length; i < samples.size(); ++i) {
                sum += static_cast<double>(samples[i]) * Amplifier::outputVolts * phase;
                phase *= rotation;
            }
            harmonics[h] = 2 * std::abs(sum) / static_cast<double>(length);
        }
    }

    [[nodiscard]] double distortion() const {
        double sum = 0.0;
        for (std::size_t h = 2; h < harmonics.size(); ++h)
            sum += harmonics[h] * harmonics[h];
        return std::sqrt(sum) / harmonics[1];
    }

    std::array<double, 8> nodeRms{};
    std::array<double, 10> harmonics{}; // peak volts at the loudspeaker, from index 1
};

void printLevels(Amplifier& amplifier) {
    const Tone tone(amplifier, 1000.0, 0.037 * std::numbers::sqrt2);
    const std::array names{"grid 1", "plate 1", "grid 2",        "plate 2",
                           "grid 3", "plate 3", "inverter grid", "loudspeaker"};
    std::puts("37 mV rms at 1 kHz");
    for (std::size_t i = 0; i < names.size(); ++i)
        std::printf("  %-14s %10.4f V rms\n", names[i], tone.nodeRms[i]);
    std::printf("  output tubes at rest: %.1f mA each\n",
                1000 * amplifier.powerStage().restingCurrent());
}

void printResponse(Amplifier& amplifier) {
    std::puts("Loudspeaker gain for 1 mV, relative to 1 kHz");
    const double reference = Tone(amplifier, 1000.0, 0.001).harmonics[1];
    std::printf("  1 kHz: %.1f dB\n ", decibels(reference / 0.001));
    for (const double frequency : {40.0, 80.0, 120.0, 200.0, 300.0, 400.0, 500.0, 700.0, 1000.0,
                                   1500.0, 2000.0, 3000.0, 4000.0, 5000.0, 7000.0, 10000.0})
        std::printf(" %.0f:%+.1f", frequency,
                    decibels(Tone(amplifier, frequency, 0.001).harmonics[1] / reference));
    std::puts("");
}

void printDrive(Amplifier& amplifier, double frequency) {
    std::printf("%.0f Hz\n  input mV peak | loudspeaker V rms | distortion | H2 to H5, dB\n",
                frequency);
    for (const double millivolts :
         {5.0, 10.0, 20.0, 40.0, 70.0, 100.0, 150.0, 200.0, 300.0, 500.0, 700.0, 1000.0}) {
        const Tone tone(amplifier, frequency, millivolts / 1000);
        std::printf("  %8.0f | %6.2f | %5.1f %% |", millivolts, tone.nodeRms[7],
                    100 * tone.distortion());
        for (std::size_t h = 2; h <= 5; ++h)
            std::printf(" %6.1f", decibels(tone.harmonics[h] / tone.harmonics[1]));
        std::puts("");
    }
}

/// Where the amplifier is clean and where it breaks up, over the whole course of the gain.
void printMap(Amplifier& amplifier, AmplifierControls controls, double frequency) {
    constexpr std::array millivolts{20.0, 50.0, 100.0, 200.0, 400.0, 800.0};
    std::printf("Distortion in %% and loudspeaker V rms at %.0f Hz\n    gain", frequency);
    for (const double level : millivolts)
        std::printf(" | %5.0f mV peak", level);
    std::puts("");
    for (int gain = 1; gain <= 10; ++gain) {
        controls.gain = static_cast<float>(gain);
        amplifier.setControls(controls);
        std::printf("  %6d", gain);
        for (const double level : millivolts) {
            const Tone tone(amplifier, frequency, level / 1000);
            std::printf(" | %5.1f %% %4.1f", 100 * tone.distortion(), tone.nodeRms[7]);
        }
        std::puts("");
    }
}

/// Everything that is not a harmonic is a folded one.
void printAliasing(Amplifier& amplifier) {
    std::puts("  frequency | input mV | folded energy below 20 kHz, dB from the fundamental");
    for (const double frequency : {1230.0, 2470.0, 4190.0}) {
        for (const double millivolts : {50.0, 200.0, 1000.0}) {
            amplifier.reset();
            constexpr std::size_t length = 4800;
            std::vector<float> samples(5 * length);
            for (std::size_t i = 0; i < samples.size(); ++i)
                samples[i] = static_cast<float>(millivolts / 1000 / Amplifier::inputVolts *
                                                std::sin(2 * std::numbers::pi * frequency *
                                                         static_cast<double>(i) / sampleRate));
            amplifier.process(samples);

            double fundamental = 0.0;
            double folded = 0.0;
            for (std::size_t bin = 2; bin < 2000; ++bin) { // 10 Hz apart
                std::complex<double> sum;
                for (std::size_t i = 0; i < length; ++i)
                    sum += static_cast<double>(samples[4 * length + i]) *
                           std::polar(1.0, -2 * std::numbers::pi *
                                               static_cast<double>(bin * i % length) / length);
                const auto harmonic = static_cast<std::size_t>(frequency / 10);
                if (bin == harmonic)
                    fundamental = std::norm(sum);
                else if (bin % harmonic != 0)
                    folded += std::norm(sum);
            }
            std::printf("  %9.0f | %8.0f | %6.1f\n", frequency, millivolts,
                        10 * std::log10(folded / fundamental));
        }
    }
}

/// Each reverb of the rack alone: noise, then silence.
void printReverb(const Settings& settings) {
    constexpr auto second = static_cast<std::size_t>(sampleRate);
    std::vector<float> input(6 * second, 0.0f);
    std::minstd_rand random(1);
    for (std::size_t i = 0; i < 2 * second; ++i)
        input[i] = 0.1f * (static_cast<float>(random()) / 1073741823.5f - 1.0f);

    const auto level = [](const std::vector<double>& samples, std::size_t from,
                          std::size_t length) {
        double sum = 0.0;
        for (std::size_t i = from; i < from + length; ++i)
            sum += samples[i] * samples[i];
        return 10 * std::log10(std::max(sum / static_cast<double>(length), 1.0e-30));
    };
    const auto band = [](std::vector<double> samples, double frequency) {
        const double angle = 2 * std::numbers::pi * frequency / sampleRate;
        const double alpha = std::sin(angle) / 4;
        for (int pass = 0; pass < 3; ++pass) {
            double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
            for (double& sample : samples) {
                const double y =
                    (alpha * (sample - x2) + 2 * std::cos(angle) * y1 - (1 - alpha) * y2) /
                    (1 + alpha);
                x2 = std::exchange(x1, sample);
                y2 = std::exchange(y1, y);
                sample = y;
            }
        }
        return samples;
    };

    constexpr std::array<double, 5> bands{250.0, 500.0, 1000.0, 2000.0, 4000.0};
    const std::vector<double> dry(input.begin(), input.end());
    std::puts("  by band: level against the dry sound in dB / decay time in s");
    for (std::size_t mode = 0; mode < silverland::spaceModeNames.size(); ++mode) {
        silverland::ReverbControls controls;
        controls.on = true;
        controls.mode = static_cast<silverland::ReverbMode>(mode);
        controls.decaySeconds = number(settings, "decay", controls.decaySeconds);
        controls.mix = 5.0f; // as loud as it gets, with the dry sound untouched
        const auto reverb = std::make_unique<silverland::StudioReverb>();
        reverb->setControls(controls);
        reverb->prepare(sampleRate);
        auto left = input;
        auto right = input;
        reverb->process(left, right);
        std::vector<double> wet(left.size());
        for (std::size_t i = 0; i < wet.size(); ++i)
            wet[i] = static_cast<double>(left[i]) - dry[i];

        std::printf("  %-8s", silverland::spaceModeNames[mode]);
        for (const double frequency : bands) {
            const auto filtered = band(wet, frequency);
            const double start = level(filtered, 2 * second + second / 10, second / 5);
            const double end = level(filtered, 2 * second + 6 * second / 10, second / 5);
            std::printf(" | %4.0f: %6.1f / %4.1f", frequency,
                        level(filtered, second, second) -
                            level(band(dry, frequency), second, second),
                        30 / (start - end));
        }
        std::puts("");
    }
}

void printSpeed(Amplifier& amplifier, AmplifierControls controls, bool isMoving) {
    constexpr std::size_t blockLength = 64;
    constexpr int blockCount = 20000;
    std::vector<double> microseconds;
    int worstIterations = 0;
    amplifier.reset();
    for (int block = 0; block < blockCount; ++block) {
        std::array<float, blockLength> samples;
        for (std::size_t i = 0; i < blockLength; ++i) {
            const double time =
                (block * static_cast<double>(blockLength) + static_cast<double>(i)) / sampleRate;
            samples[i] = static_cast<float>(
                0.15 * std::exp(-3 * std::fmod(time, 0.5)) *
                (std::sin(690 * time) + std::sin(1034 * time) + std::sin(2070 * time)) / 2);
        }
        const auto start = std::chrono::steady_clock::now();
        if (isMoving) {
            controls.gain = block % 100 < 50 ? 4.0f : 7.0f;
            amplifier.setControls(controls);
        }
        amplifier.process(samples);
        const std::chrono::duration<double, std::micro> elapsed =
            std::chrono::steady_clock::now() - start;
        microseconds.push_back(elapsed.count());
        worstIterations = std::max(worstIterations, amplifier.powerStage().iterations());
    }
    std::ranges::sort(microseconds);
    const double budget = 1.0e6 * blockLength / sampleRate;
    std::printf("Blocks of 64 at 48 kHz, share of real time: median %.1f %%, 99th %.1f %%, worst "
                "%.1f %%\n  solver steps, last sample of the worst block: %d\n",
                100 * microseconds[blockCount / 2] / budget,
                100 * microseconds[blockCount * 99 / 100] / budget,
                100 * microseconds.back() / budget, worstIterations);
}

void printCabinet(const Settings& settings) {
    const auto cabinet = silverland::makeCabinet(number(settings, "position", 5.0f));
    std::puts("Built-in cabinet, dB");
    for (double frequency = 50.0; frequency < 13000.0; frequency *= std::pow(2.0, 1.0 / 3)) {
        std::complex<double> sum;
        for (std::size_t i = 0; i < cabinet.samples.size(); ++i)
            sum += static_cast<double>(cabinet.samples[i]) *
                   std::polar(1.0, -2 * std::numbers::pi * frequency * static_cast<double>(i) /
                                       cabinet.sampleRate);
        std::printf(" %.0f:%+.1f", frequency, decibels(std::abs(sum)));
    }
    std::puts("");
}

/// Level of a file in each half octave, to compare a render with a reference.
void printSpectrum(const Settings& settings) {
    const auto audio = readWav(settings.at("in"));
    const auto from = static_cast<std::size_t>(static_cast<double>(number(settings, "from", 0.0f)) *
                                               audio.sampleRate);
    const auto to =
        std::min(audio.samples.size(),
                 static_cast<std::size_t>(static_cast<double>(number(settings, "to", 1.0e6f)) *
                                          audio.sampleRate));
    double peak = 0.0;
    double energy = 0.0;
    for (std::size_t i = from; i < to; ++i) {
        const auto sample = static_cast<double>(audio.samples[i]);
        peak = std::max(peak, std::abs(sample));
        energy += sample * sample;
    }
    const auto length = static_cast<double>(std::max<std::size_t>(to - from, 1));
    std::printf("  peak %.1f dBFS, rms %.1f dBFS\n ", decibels(peak),
                decibels(std::sqrt(energy / length)));

    for (double frequency = 80.0; frequency < 11000.0; frequency *= std::numbers::sqrt2) {
        const double angle = 2 * std::numbers::pi * frequency / audio.sampleRate;
        const double alpha = std::sin(angle) / (2 * 2.87); // half an octave wide
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0, sum = 0.0;
        for (std::size_t i = from; i < to; ++i) {
            const auto x = static_cast<double>(audio.samples[i]);
            const double y =
                (alpha * (x - x2) + 2 * std::cos(angle) * y1 - (1 - alpha) * y2) / (1 + alpha);
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            sum += y * y;
        }
        std::printf(" %.0f:%.0f", frequency, decibels(std::sqrt(sum / length)));
    }
    std::puts("");
}

/// Integrated loudness of a stereo sound, in LUFS (ITU-R BS.1770, with both gates).
double loudness(const std::vector<float>& left, const std::vector<float>& right, double rate) {
    const auto weighted = [&](const std::vector<float>& side) {
        // The two filters of the standard: a shelf for the head, then a cut of the lowest octaves.
        const double k1 = std::tan(std::numbers::pi * 1681.97 / rate);
        const double high = std::pow(10.0, 3.99984 / 20);
        const double band = std::pow(high, 0.499667);
        const double scale1 = 1 + k1 / 0.707175 + k1 * k1;
        const double k2 = std::tan(std::numbers::pi * 38.1355 / rate);
        const double scale2 = 1 + k2 / 0.500327 + k2 * k2;
        struct Filter {
            double b0, b1, b2, a1, a2;
            double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            double process(double x) {
                const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
                x2 = std::exchange(x1, x);
                y2 = std::exchange(y1, y);
                return y;
            }
        };
        Filter shelf{(high + band * k1 / 0.707175 + k1 * k1) / scale1,
                     2 * (k1 * k1 - high) / scale1,
                     (high - band * k1 / 0.707175 + k1 * k1) / scale1, 2 * (k1 * k1 - 1) / scale1,
                     (1 - k1 / 0.707175 + k1 * k1) / scale1};
        Filter cut{1, -2, 1, 2 * (k2 * k2 - 1) / scale2, (1 - k2 / 0.500327 + k2 * k2) / scale2};
        std::vector<double> power(side.size());
        for (std::size_t i = 0; i < side.size(); ++i) {
            const double value = cut.process(shelf.process(static_cast<double>(side[i])));
            power[i] = value * value;
        }
        return power;
    };
    const auto leftPower = weighted(left);
    const auto rightPower = weighted(right);
    const auto length = static_cast<std::size_t>(0.4 * rate);
    std::vector<double> blocks;
    for (std::size_t start = 0; start + length <= left.size(); start += length / 4) {
        double sum = 0.0;
        for (std::size_t i = start; i < start + length; ++i)
            sum += leftPower[i] + rightPower[i];
        blocks.push_back(sum / static_cast<double>(length));
    }
    const auto level = [](double power) {
        return -0.691 + 10 * std::log10(std::max(power, 1e-12));
    };
    const auto average = [&](double gate) {
        double sum = 0.0;
        int count = 0;
        for (const double block : blocks)
            if (level(block) > gate) {
                sum += block;
                ++count;
            }
        return count == 0 ? 0.0 : sum / count;
    };
    return level(average(level(average(-70)) - 10));
}

/// Plays every factory preset on a guitar take, to bring them to the same loudness.
void printPresets(const Settings& settings) {
    const auto take = readWav(settings.at("in"));
    // Every sound takes a while: they are played side by side, and printed in order.
    const auto play = [&take](const silverland::FactoryPreset& preset) {
        const silverland::Panel panel = preset.panel();
        const auto amplifier = std::make_unique<Amplifier>();
        amplifier->setControls(panel.amplifier());
        amplifier->prepare(take.sampleRate);
        auto left = take.samples;
        const auto pedals = std::make_unique<silverland::PedalBoard>();
        pedals->setControls(panel.pedals());
        pedals->prepare(take.sampleRate);
        pedals->process(left);
        amplifier->process(left);
        left = through(silverland::resampled(silverland::makeCabinet(
                                                 panel[silverland::Parameter::microphonePosition]),
                                             take.sampleRate),
                       left);
        auto right = left;
        const auto echo = std::make_unique<silverland::TapeEcho>();
        echo->setControls(panel.echo(0.0));
        echo->prepare(take.sampleRate);
        echo->process(left, right);
        const auto reverb = std::make_unique<silverland::StudioReverb>();
        reverb->setControls(panel.reverb());
        reverb->prepare(take.sampleRate);
        reverb->process(left, right);

        const auto gain =
            static_cast<double>(silverland::decibelsToGain(panel[silverland::Parameter::output]));
        double peak = 0.0;
        for (auto* side : {&left, &right})
            for (float& sample : *side) {
                sample = static_cast<float>(gain * static_cast<double>(sample));
                peak = std::max(peak, std::abs(static_cast<double>(sample)));
            }
        return std::pair{decibels(peak), loudness(left, right, take.sampleRate)};
    };
    std::vector<std::future<std::pair<double, double>>> results;
    for (const auto& preset : silverland::factoryPresets())
        results.push_back(std::async(std::launch::async, play, std::cref(preset)));
    for (std::size_t i = 0; i < results.size(); ++i) {
        const auto& preset = silverland::factoryPresets()[i];
        const auto [peak, loud] = results[i].get();
        std::printf("  %-8s %-24s peak %6.1f dBFS, loudness %6.1f LUFS\n", preset.category,
                    preset.name, peak, loud);
    }
}

void render(Amplifier& amplifier, const Settings& settings) {
    auto audio = readWav(settings.at("in"));
    amplifier.prepare(audio.sampleRate);

    const auto trim = static_cast<float>(
        std::pow(10.0, static_cast<double>(number(settings, "trim", 0.0f)) / 20));
    for (float& sample : audio.samples)
        sample *= trim;
    amplifier.process(audio.samples);

    if (number(settings, "cabinet", 1.0f) != 0.0f) {
        const auto cabinet = silverland::resampled(
            silverland::makeCabinet(number(settings, "position", 5.0f)), audio.sampleRate);

        audio.samples = through(cabinet, audio.samples);
    }
    writeWav(settings.at("out"), audio);
}

constexpr std::array<std::string_view, 20> knownSettings{
    "treble", "middle", "bass",   "bright",    "mid",    "deep",   "contour",
    "dirty",  "gain",   "master", "position",  "moving", "in",     "out",
    "from",   "to",     "trim",   "frequency", "decay",  "cabinet"};

} // namespace

int main(int argc, char** argv) {
    try {
        const std::string command = argc > 1 ? argv[1] : "";
        Settings settings;
        for (int i = 2; i < argc; ++i) {
            const std::string argument = argv[i];
            const auto equals = argument.find('=');
            if (equals == std::string::npos)
                throw std::runtime_error("expected key=value, got " + argument);
            const std::string key = argument.substr(0, equals);
            // A name typed wrong would measure the default settings, and nobody would know.
            if (std::ranges::find(knownSettings, key) == knownSettings.end())
                throw std::runtime_error("unknown setting: " + key);
            settings[key] = argument.substr(equals + 1);
        }

        Amplifier amplifier;
        amplifier.prepare(sampleRate);
        amplifier.setControls(controlsFrom(settings));
        amplifier.reset();

        if (command == "levels") {
            printLevels(amplifier);
        } else if (command == "response") {
            printResponse(amplifier);
        } else if (command == "drive") {
            printDrive(amplifier, static_cast<double>(number(settings, "frequency", 220.0f)));
        } else if (command == "map") {
            printMap(amplifier, controlsFrom(settings),
                     static_cast<double>(number(settings, "frequency", 220.0f)));
        } else if (command == "aliasing") {
            printAliasing(amplifier);
        } else if (command == "reverb") {
            printReverb(settings);
        } else if (command == "presets" && settings.contains("in")) {
            printPresets(settings);
        } else if (command == "cabinet") {
            printCabinet(settings);
        } else if (command == "spectrum" && settings.contains("in")) {
            printSpectrum(settings);
        } else if (command == "speed") {
            printSpeed(amplifier, controlsFrom(settings), number(settings, "moving", 0) != 0);
        } else if (command == "render" && settings.contains("in") && settings.contains("out")) {
            render(amplifier, settings);
        } else {
            std::puts("silverland_lab <command> [key=value]...\n"
                      "  levels | response | drive [frequency=] | map [frequency=] | aliasing | "
                      "speed [moving=1] | cabinet\n"
                      "  reverb\n"
                      "  presets in=di.wav\n"
                      "  spectrum in=file.wav [from=seconds] [to=seconds]\n"
                      "  render in=di.wav out=amp.wav [trim=dB] [cabinet=0]\n"
                      "Front panel, 0 to 10: treble middle bass contour gain master\n"
                      "Switches, 0 or 1: bright mid deep dirty\n"
                      "Microphone, 0 to 10: position");
            return 1;
        }
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
