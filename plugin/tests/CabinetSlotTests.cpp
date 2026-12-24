#include "AllocationProbe.h"
#include "TestSupport.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <atomic>
#include <limits>
#include <thread>

using namespace test;

namespace {

std::vector<float> run(CabinetSlot& cabinet, std::vector<float> samples, bool enabled = true,
                       bool offline = false) {
    for (std::size_t start = 0; start < samples.size(); start += blockSize)
        cabinet.process(std::span(samples).subspan(
                            start, std::min<std::size_t>(blockSize, samples.size() - start)),
                        enabled, offline);
    return samples;
}

float largestStep(const std::vector<float>& samples) {
    float largest = 0.0f;
    for (std::size_t i = 1; i < samples.size(); ++i)
        largest = std::max(largest, std::abs(samples[i] - samples[i - 1]));
    return largest;
}

} // namespace

TEST_CASE("a response loaded before playing is active from the first sample, without delay") {
    const WavFile wav(impulse());
    CabinetSlot cabinet;
    REQUIRE(cabinet.load(wav.file()).wasOk());
    cabinet.prepare(sampleRate, blockSize, true);

    const auto input = pluck(4800);
    CHECK(largestDifference(run(cabinet, input), input) < 1.0e-6f);
}

TEST_CASE("a response loaded during a render is active at once") {
    const WavFile wav(impulse());
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize, true);
    REQUIRE(cabinet.load(wav.file()).wasOk());

    const auto input = pluck(4800);
    CHECK(largestDifference(run(cabinet, input, true, true), input) < 1.0e-6f);
}

TEST_CASE("a response loaded while playing arrives without a click") {
    const WavFile wav(impulse());
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize, true);

    // A constant input: any jump in the output comes from the change of cabinet.
    const std::vector<float> steady(blockSize, 0.1f);
    std::vector<float> output;
    const auto play = [&](int blocks) {
        for (int i = 0; i < blocks; ++i) {
            const auto block = run(cabinet, steady);
            output.insert(output.end(), block.begin(), block.end());
            juce::Thread::sleep(1); // the new response is prepared on a background thread
        }
    };

    play(20);
    output.erase(output.begin(), output.end() - 1); // the last sample before the change
    REQUIRE(cabinet.load(wav.file()).wasOk());
    play(200);

    CHECK(largestStep(output) < 0.001f);
    CHECK(std::abs(output.back() - 0.1f) < 1.0e-5f);
}

TEST_CASE("switching the cabinet does not click") {
    const bool startsOn = GENERATE(true, false);
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize, startsOn);

    const std::vector<float> steady(9600, 0.1f);
    auto output = run(cabinet, steady, startsOn);
    const auto after = run(cabinet, steady, !startsOn);
    output.erase(output.begin(), output.begin() + 4800); // past the attack of the cabinet itself
    output.insert(output.end(), after.begin(), after.end());
    CHECK(largestStep(output) < 0.001f);
}

TEST_CASE("switched off from the start, the cabinet is transparent from the first sample") {
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize, false);
    const auto input = pluck(9600);
    CHECK(run(cabinet, input, false) == input);
}

TEST_CASE("switching the cabinet back on does not play old notes") {
    const WavFile wav(longDecay());
    CabinetSlot cabinet;
    REQUIRE(cabinet.load(wav.file()).wasOk());
    cabinet.prepare(sampleRate, blockSize, true);

    REQUIRE(peak(run(cabinet, pluck(9600))) > 0.01f);
    run(cabinet, silence(48000), false);
    CHECK(peak(run(cabinet, silence(48000), true)) < 1.0e-5f);
}

TEST_CASE("a cabinet sounds the same at every project sample rate") {
    // A 5 kHz tone through a cabinet recorded at 48 kHz.
    const WavFile wav(silverland::makeBuiltInCabinet().samples);
    const auto level = [&](double rate) {
        CabinetSlot cabinet;
        REQUIRE(cabinet.load(wav.file()).wasOk());
        cabinet.prepare(rate, blockSize, true);

        std::vector<float> tone(19200);
        for (std::size_t i = 0; i < tone.size(); ++i)
            tone[i] = static_cast<float>(std::sin(31415.9265 * static_cast<double>(i) / rate));
        const auto output = run(cabinet, tone);
        double sum = 0.0;
        for (std::size_t i = output.size() / 2; i < output.size(); ++i)
            sum += static_cast<double>(output[i]) * static_cast<double>(output[i]);
        return 10 * std::log10(sum / static_cast<double>(output.size() / 2));
    };

    const double reference = level(48000.0);
    CHECK(std::abs(level(44100.0) - reference) < 0.1);
    CHECK(std::abs(level(96000.0) - reference) < 0.1);
}

TEST_CASE("the sample rate of the project can change") {
    const WavFile wav(silverland::makeBuiltInCabinet().samples);
    CabinetSlot changed;
    REQUIRE(changed.load(wav.file()).wasOk());
    for (const double rate : {48000.0, 96000.0, 44100.0})
        changed.prepare(rate, blockSize, true);

    CabinetSlot fresh;
    REQUIRE(fresh.load(wav.file()).wasOk());
    fresh.prepare(44100.0, blockSize, true);

    const auto input = pluck(9600);
    CHECK(run(changed, input) == run(fresh, input));
}

TEST_CASE("the usual kinds of WAV files are read") {
    const int channels = GENERATE(1, 2);
    const int bits = GENERATE(16, 24, 32);
    const WavFile wav(impulse(), sampleRate, channels, bits);
    CabinetSlot cabinet;
    REQUIRE(cabinet.load(wav.file()).wasOk());
    cabinet.prepare(sampleRate, blockSize, true);

    const auto input = pluck(4800);
    CHECK(largestDifference(run(cabinet, input), input) < 1.0e-6f);
}

TEST_CASE("an unusable file is refused and the cabinet stays") {
    const WavFile good(impulse());
    const WavFile silent(silence(100));
    const WavFile broken({1.0f, std::numeric_limits<float>::quiet_NaN()});
    const juce::File missing = good.file().getSiblingFile("silverland-missing.wav");

    const juce::TemporaryFile notAudio(".wav");
    REQUIRE(notAudio.getFile().replaceWithText("not audio"));

    juce::MemoryBlock header;
    REQUIRE(good.file().loadFileAsData(header));
    header.setSize(30);
    const juce::TemporaryFile truncated(".wav");
    REQUIRE(truncated.getFile().replaceWithData(header.getData(), header.getSize()));

    CabinetSlot cabinet;
    REQUIRE(cabinet.load(good.file()).wasOk());
    for (const auto& file :
         {silent.file(), broken.file(), missing, notAudio.getFile(), truncated.getFile()}) {
        CHECK(cabinet.load(file).failed());
        CHECK(cabinet.file() == good.file());
    }
}

TEST_CASE("a missing file in a saved project is remembered, and used once it is back") {
    const juce::TemporaryFile place(".wav");
    CabinetSlot cabinet;
    cabinet.restore(place.getFile());
    cabinet.prepare(sampleRate, blockSize, true);

    CHECK(cabinet.file() == place.getFile());
    CHECK(cabinet.description().contains("introuvable"));
    CHECK(peak(run(cabinet, pluck(4800))) > 0.01f);

    const WavFile wav(impulse());
    REQUIRE(wav.file().copyFileTo(place.getFile()));
    cabinet.restore(place.getFile());
    CHECK_FALSE(cabinet.description().contains("introuvable"));
}

TEST_CASE("restoring the cabinet in use does not disturb the sound") {
    const WavFile wav(longDecay());
    const auto input = pluck(24000);

    CabinetSlot undisturbed;
    CabinetSlot restored;
    for (CabinetSlot* cabinet : {&undisturbed, &restored}) {
        REQUIRE(cabinet->load(wav.file()).wasOk());
        cabinet->prepare(sampleRate, blockSize, true);
        run(*cabinet, input);
    }

    restored.restore(wav.file());
    CHECK(run(restored, input, true, true) == run(undisturbed, input, true, true));
}

TEST_CASE("collecting a new response does not allocate on the audio thread") {
    const WavFile wav(impulse());
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize, true);
    std::vector<float> samples = pluck(blockSize);

    for (int round = 0; round < 5; ++round) {
        REQUIRE(cabinet.load(wav.file()).wasOk());
        for (int block = 0; block < 100; ++block) {
            std::size_t allocations = 0;
            {
                const AllocationProbe probe;
                cabinet.process(samples, true, false);
                allocations = probe.count();
            }
            REQUIRE(allocations == 0);
            juce::Thread::sleep(block < 20 ? 1 : 0);
        }
    }
}

// Proves the absence of data races only under ThreadSanitizer, in the Linux CI.
TEST_CASE("cabinets can be changed from another thread while playing") {
    const WavFile first(impulse());
    const WavFile second(impulse(20));
    CabinetSlot cabinet;
    cabinet.prepare(sampleRate, blockSize, true);

    std::atomic<bool> stop{false};
    std::thread loader([&] {
        for (int i = 0; i < 200; ++i)
            juce::ignoreUnused(cabinet.load(i % 2 == 0 ? first.file() : second.file()));
        stop = true;
    });

    bool healthy = true;
    while (!stop)
        healthy = allFinite(run(cabinet, pluck(blockSize))) && healthy;
    loader.join();
    CHECK(healthy);
}

TEST_CASE("a recording is refused as a cabinet, and the current cabinet keeps playing") {
    const WavFile recording(pluck(4 * static_cast<int>(sampleRate)));
    CabinetSlot cabinet;
    const auto before = cabinet.description();
    CHECK(cabinet.load(recording.file()).failed());
    CHECK(cabinet.description() == before);
    CHECK(cabinet.file() == juce::File());
}
