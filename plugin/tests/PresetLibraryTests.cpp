#include "TestSupport.h"
#include "silverland/dsp/Presets.h"

#include <catch2/catch_test_macros.hpp>

#include <set>

using namespace test;
using silverland::Parameter;

TEST_CASE("the plugin opens on its first sound, unmodified") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    CHECK(presets.currentIndex() == 0);
    CHECK_FALSE(presets.isModified());
    CHECK_FALSE(presets.canChangeCurrent());
}

TEST_CASE("every factory preset loads exactly, and leaves the input and the gate alone") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    set(fixture.plugin, Parameter::inputTrim, -4.0f);
    set(fixture.plugin, Parameter::gate, -55.0f);
    std::set<juce::String> names;
    for (int i = 0; i < static_cast<int>(presets.presets().size()); ++i) {
        presets.load(i);
        const auto preset = presets.presets()[static_cast<std::size_t>(i)];
        CAPTURE(preset.name.toStdString());
        CHECK(names.insert(preset.name).second);
        CHECK(presets.currentName() == preset.name);
        CHECK_FALSE(presets.isModified());
        CHECK(std::abs(get(fixture.plugin, Parameter::inputTrim) + 4.0f) < 0.001f);
        CHECK(std::abs(get(fixture.plugin, Parameter::gate) + 55.0f) < 0.001f);
        for (std::size_t p = 0; p < silverland::parameterCount; ++p) {
            const auto parameter = static_cast<Parameter>(p);
            if (!belongsToPresets(parameter))
                continue;
            CAPTURE(spec(parameter).id);
            CHECK(std::abs(get(fixture.plugin, parameter) - preset.panel[parameter]) <
                  0.001f * (spec(parameter).maximum - spec(parameter).minimum));
        }
    }
}

TEST_CASE("moving a control marks the sound as modified, putting it back unmarks it") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    const float gain = get(fixture.plugin, Parameter::gain);
    set(fixture.plugin, Parameter::gain, gain + 1);
    CHECK(presets.isModified());
    set(fixture.plugin, Parameter::gain, gain);
    CHECK_FALSE(presets.isModified());
    set(fixture.plugin, Parameter::inputTrim, 5.0f);
    set(fixture.plugin, Parameter::gate, -50.0f);
    CHECK_FALSE(presets.isModified());
}

TEST_CASE("the arrows go round the list") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    presets.step(-1);
    CHECK(presets.currentIndex() == static_cast<int>(presets.presets().size()) - 1);
    presets.step(1);
    CHECK(presets.currentIndex() == 0);
}

TEST_CASE("a sound is saved, found again by a new window, and changed") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    const auto factoryCount = presets.presets().size();
    set(fixture.plugin, Parameter::treble, 8.5f);
    CHECK(presets.save().failed()); // the current one belongs to the factory
    REQUIRE(presets.saveAs(juce::String::fromUTF8("  Mon crunch d'été ")).wasOk());
    CHECK(presets.currentName() == juce::String::fromUTF8("Mon crunch d'été"));
    CHECK(presets.canChangeCurrent());
    CHECK_FALSE(presets.isModified());
    CHECK(presets.presets().size() == factoryCount + 1);

    const auto other = std::make_unique<PluginProcessor>(fixture.presetFolder.folder());
    other->presets().load(static_cast<int>(factoryCount));
    CHECK(std::abs(get(*other, Parameter::treble) - 8.5f) < 0.001f);

    set(fixture.plugin, Parameter::treble, 2.0f);
    CHECK(presets.isModified());
    REQUIRE(presets.save().wasOk());
    presets.load(0);
    presets.load(static_cast<int>(factoryCount));
    CHECK(std::abs(get(fixture.plugin, Parameter::treble) - 2.0f) < 0.001f);

    CHECK(presets.exists(juce::String::fromUTF8("Mon crunch d'été")));
    CHECK(fixture.presetFolder.folder().getNumberOfChildFiles(juce::File::findFiles) == 1);
}

TEST_CASE("a sound of another window is seen, and never replaced without knowing") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    // Both are open before anything is saved.
    const auto other = std::make_unique<PluginProcessor>(fixture.presetFolder.folder());
    REQUIRE(other->presets().saveAs("Solo").wasOk());

    CHECK(presets.exists("Solo"));
    CHECK(presets.exists("solo") != juce::File::areFileNamesCaseSensitive());
    CHECK_FALSE(presets.exists("Sol"));
    const auto before = presets.presets().size();
    presets.refresh();
    CHECK(presets.presets().size() == before + 1);
}

TEST_CASE("saving again in another case changes the same sound") {
    if (juce::File::areFileNamesCaseSensitive())
        SKIP("two files on this disk");
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    REQUIRE(presets.saveAs("Son").wasOk());
    const auto count = presets.presets().size();
    set(fixture.plugin, Parameter::treble, 9.0f);
    REQUIRE(presets.saveAs("son").wasOk());
    CHECK(presets.presets().size() == count);
    CHECK(presets.currentIndex() >= 0);
    CHECK(presets.canChangeCurrent());
    CHECK_FALSE(presets.isModified());
}

TEST_CASE("only a sound of the player can be removed") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    const auto count = presets.presets().size();
    CHECK(presets.remove().failed());
    CHECK(presets.presets().size() == count);

    // Its file has already gone: nothing else is thrown away instead.
    REQUIRE(presets.saveAs("Premier").wasOk());
    REQUIRE(presets.saveAs("Second").wasOk());
    const auto folder = fixture.presetFolder.folder();
    REQUIRE(folder.getChildFile("Second.xml").deleteFile());
    CHECK(presets.remove().wasOk());
    CHECK(presets.currentName() == "Premier");
    CHECK(folder.getChildFile("Premier.xml").existsAsFile());
}

// Hidden: each run leaves a small file in the recycle bin.
//   silverland_plugin_tests "[trash]"
TEST_CASE("a removed sound goes to the recycle bin, and its neighbour is loaded", "[.][trash]") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    REQUIRE(presets.saveAs("Premier").wasOk());
    REQUIRE(presets.saveAs("Second").wasOk());
    const auto count = presets.presets().size();
    REQUIRE(presets.remove().wasOk());
    CHECK(presets.presets().size() == count - 1);
    CHECK(presets.currentName() == "Premier");
    CHECK_FALSE(fixture.presetFolder.folder().getChildFile("Second.xml").exists());
    CHECK(fixture.presetFolder.folder().getChildFile("Premier.xml").existsAsFile());
}

TEST_CASE("the names of the factory are taken") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    CHECK(presets.saveAs("Silverland").failed());
    CHECK(presets.saveAs("SILVERLAND ").failed());
    CHECK(presets.saveAs("cathedral").failed());

    // Even if the player puts such a file in the folder, each keeps to itself.
    REQUIRE(presets.saveAs("Autre").wasOk());
    REQUIRE(fixture.presetFolder.folder()
                .getChildFile("Autre.xml")
                .copyFileTo(fixture.presetFolder.folder().getChildFile("Silverland.xml")));
    presets.refresh();
    presets.load(0);
    CHECK_FALSE(presets.canChangeCurrent());
    CHECK(presets.save().failed());
    presets.step(1);
    CHECK(presets.currentIndex() == 1);
}

TEST_CASE("loading a sound only tells the host what changes") {
    struct Counter final : juce::AudioProcessorListener {
        int changes = 0;
        void audioProcessorParameterChanged(juce::AudioProcessor*, int, float) override {
            ++changes;
        }
        void audioProcessorChanged(juce::AudioProcessor*, const ChangeDetails&) override {}
    } counter;
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    fixture.plugin.addListener(&counter);
    presets.load(0);
    CHECK(counter.changes == 0);
    presets.load(1);
    CHECK(counter.changes > 0);
    CHECK(counter.changes < static_cast<int>(silverland::parameterCount) - 5);
    fixture.plugin.removeListener(&counter);
}

TEST_CASE("a name that no file can bear is made legal, an empty one is refused") {
    Fixture fixture;
    auto& presets = fixture.plugin.presets();
    CHECK(presets.saveAs("   ").failed());
    CHECK(presets.saveAs("///").failed());
    REQUIRE(presets.saveAs("a/b:c?").wasOk());
    CHECK(presets.currentName() == "abc");
}

TEST_CASE("a damaged or foreign preset file is ignored") {
    Fixture fixture;
    const auto& folder = fixture.presetFolder.folder();
    REQUIRE(folder.createDirectory().wasOk());
    folder.getChildFile("garbage.xml").replaceWithText("not xml at all <<<");
    folder.getChildFile("foreign.xml").replaceWithText("<Other><Value id='gain'/></Other>");
    folder.getChildFile("extreme.xml")
        .replaceWithText("<SilverlandPreset><Value id='volume' value='1e30'/>"
                         "<Value id='master' value='nan'/><Value id='unknown' value='3'/>"
                         "</SilverlandPreset>");
    const auto other = std::make_unique<PluginProcessor>(folder);
    const auto presets = other->presets().presets();
    REQUIRE(presets.size() == silverland::factoryPresets().size() + 1);
    CHECK(presets.back().name == "extreme");
    CHECK(presets.back().panel[Parameter::gain] == 10.0f);
    CHECK(std::isfinite(presets.back().panel[Parameter::master]));
}

TEST_CASE("a project remembers the name of its sound, even once the file is gone") {
    juce::MemoryBlock state;
    {
        Fixture fixture;
        set(fixture.plugin, Parameter::bass, 1.0f);
        REQUIRE(fixture.plugin.presets().saveAs("Perdu").wasOk());
        fixture.plugin.getStateInformation(state);
    }
    Fixture fixture;
    fixture.plugin.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(fixture.plugin.presets().currentName() == "Perdu");
    CHECK(fixture.plugin.presets().currentIndex() == -1);
    CHECK_FALSE(fixture.plugin.presets().isModified());
    CHECK_FALSE(fixture.plugin.presets().canChangeCurrent());
    CHECK(std::abs(get(fixture.plugin, Parameter::bass) - 1.0f) < 0.001f);
    fixture.plugin.presets().step(1); // and the arrows still work
    CHECK(fixture.plugin.presets().currentIndex() >= 0);
}

TEST_CASE("a project without a sound still has a name to show") {
    Fixture fixture;
    fixture.plugin.presets().recall({});
    CHECK(fixture.plugin.presets().currentName().isNotEmpty());
    CHECK_FALSE(fixture.plugin.presets().isModified());
}

TEST_CASE("a sound saved by version 0.4 keeps its springs") {
    TemporaryFolder folder;
    REQUIRE(folder.folder().createDirectory().wasOk());
    REQUIRE(
        folder.folder()
            .getChildFile("Ancien.xml")
            .replaceWithText("<SilverlandPreset><Value id=\"volume\" value=\"4\"/>"
                             "<Value id=\"dwell\" value=\"5\"/><Value id=\"reverb\" value=\"4\"/>"
                             "<Value id=\"space_on\" value=\"0\"/></SilverlandPreset>"));
    const juce::ScopedJuceInitialiser_GUI juce;
    PluginProcessor plugin(folder.folder());
    plugin.presets().load(static_cast<int>(silverland::factoryPresets().size()));
    CHECK(plugin.presets().currentName() == "Ancien");
    CHECK(get(plugin, Parameter::gain) == 4.0f);
    CHECK(get(plugin, Parameter::spaceOn) == 1.0f);
    CHECK(get(plugin, Parameter::spaceMode) == 4.0f);
    CHECK(std::abs(get(plugin, Parameter::spaceMix) - 1.67f) < 0.02f);
}
