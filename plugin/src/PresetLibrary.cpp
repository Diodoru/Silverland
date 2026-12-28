#include "PresetLibrary.h"

#include "silverland/dsp/Presets.h"

#include <algorithm>
#include <cmath>
#include <optional>

using silverland::Panel;
using silverland::Parameter;

namespace {

const juce::Identifier presetType{"SilverlandPreset"};
const juce::Identifier valueType{"Value"};
const juce::Identifier idProperty{"id"};
const juce::Identifier valueProperty{"value"};

/// The file that a name gives, whatever the player typed.
juce::String legal(const juce::String& name) {
    return juce::File::createLegalFileName(name.trim()).trim();
}

/// The input belongs to the guitar and to the audio interface: no preset touches it.
bool belongsToPresets(std::size_t index) {
    return index != static_cast<std::size_t>(Parameter::inputTrim);
}

std::optional<Panel> readPanel(const juce::File& file) {
    const auto xml = juce::parseXML(file);
    if (xml == nullptr || !xml->hasTagName(presetType))
        return std::nullopt;
    Panel panel;
    float formerSend = 5.0f;
    float formerReturn = 0.0f;
    for (const auto* child : xml->getChildWithTagNameIterator(valueType)) {
        const auto id = child->getStringAttribute(idProperty);
        // Written by version 0.4.
        if (id == "dwell")
            formerSend = static_cast<float>(child->getDoubleAttribute(valueProperty));
        if (id == "reverb")
            formerReturn = static_cast<float>(child->getDoubleAttribute(valueProperty));
        for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
            const auto& spec = silverland::parameterSpecs[i];
            if (id == spec.id)
                panel.values[i] = spec.sanitise(static_cast<float>(child->getDoubleAttribute(
                    valueProperty, static_cast<double>(spec.defaultValue))));
        }
    }
    panel.moveSpringsToTheRack(formerSend, formerReturn);
    return panel;
}

bool writePanel(const Panel& panel, const juce::File& file) {
    juce::XmlElement xml(presetType);
    for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
        if (!belongsToPresets(i))
            continue;
        auto* value = xml.createNewChildElement(valueType);
        value->setAttribute(idProperty, silverland::parameterSpecs[i].id);
        value->setAttribute(valueProperty, static_cast<double>(panel.values[i]));
    }
    return xml.writeTo(file); // through a temporary file: a crash never leaves half a preset
}

} // namespace

PresetLibrary::PresetLibrary(juce::AudioProcessorValueTreeState& parameters, juce::File folder)
    : m_parameters(parameters), m_folder(std::move(folder)) {
    refresh();
    m_current = {m_presets.front().name, {}, m_presets.front().panel};
}

juce::File PresetLibrary::defaultFolder() {
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Silverland")
        .getChildFile("Presets");
}

std::vector<PresetLibrary::Preset> PresetLibrary::presets() const {
    const juce::ScopedLock lock(m_lock);
    return m_presets;
}

juce::String PresetLibrary::currentName() const {
    const juce::ScopedLock lock(m_lock);
    return m_current.name;
}

void PresetLibrary::refresh() {
    std::vector<Preset> found;
    for (const auto& preset : silverland::factoryPresets())
        found.push_back({juce::String::fromUTF8(preset.category),
                         juce::String::fromUTF8(preset.name),
                         {},
                         preset.panel()});

    auto files = m_folder.findChildFiles(juce::File::findFiles, false, "*.xml");
    std::ranges::sort(files, [](const juce::File& a, const juce::File& b) {
        return a.getFileName().compareNatural(b.getFileName()) < 0;
    });
    for (const auto& file : files)
        if (const auto panel = readPanel(file))
            found.push_back({userCategory, file.getFileNameWithoutExtension(), file, *panel});

    const juce::ScopedLock lock(m_lock);
    m_presets = std::move(found);
}

Panel PresetLibrary::present() const {
    Panel panel;
    for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
        const auto& spec = silverland::parameterSpecs[i];
        panel.values[i] = spec.sanitise(m_parameters.getRawParameterValue(spec.id)->load());
    }
    return panel;
}

int PresetLibrary::currentIndex() const {
    const juce::ScopedLock lock(m_lock);
    for (std::size_t i = 0; i < m_presets.size(); ++i)
        if (m_presets[i].file == m_current.file && m_presets[i].name == m_current.name)
            return static_cast<int>(i);
    return -1;
}

bool PresetLibrary::isFactoryName(const juce::String& name) {
    return std::ranges::any_of(silverland::factoryPresets(), [&](const auto& preset) {
        return legal(name).equalsIgnoreCase(juce::String::fromUTF8(preset.name));
    });
}

bool PresetLibrary::exists(const juce::String& name) const {
    // Windows finds the file whatever the case, which is what replacing it would do as well.
    return m_folder.getChildFile(legal(name) + ".xml").existsAsFile();
}

bool PresetLibrary::isModified() const {
    const Panel panel = present();
    const juce::ScopedLock lock(m_lock);
    for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
        const auto& spec = silverland::parameterSpecs[i];
        // A host gives values back with the precision of its own scale.
        if (belongsToPresets(i) && std::abs(panel.values[i] - m_current.panel.values[i]) >
                                       0.0005f * (spec.maximum - spec.minimum))
            return true;
    }
    return false;
}

void PresetLibrary::load(int index) {
    Preset preset;
    {
        const juce::ScopedLock lock(m_lock);
        if (index < 0 || index >= static_cast<int>(m_presets.size()))
            return;
        preset = m_presets[static_cast<std::size_t>(index)];
        m_current = {preset.name, preset.file, preset.panel};
    }
    // Said twice: before the values start to move, and when they are all there. The sound may play
    // in between.
    m_soundHasChanged = true;
    for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
        if (!belongsToPresets(i))
            continue;
        auto* parameter = m_parameters.getParameter(silverland::parameterSpecs[i].id);
        const float value = parameter->convertTo0to1(preset.panel.values[i]);
        if (std::abs(value - parameter->getValue()) < 1.0e-6f)
            continue; // the host has nothing to learn, nor to undo
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(value);
        parameter->endChangeGesture();
    }
    m_soundHasChanged = true;
}

void PresetLibrary::step(int offset) {
    const auto count = static_cast<int>(presets().size());
    const int current = std::max(currentIndex(), 0);
    load(((current + offset) % count + count) % count);
}

bool PresetLibrary::canChangeCurrent() const {
    return currentIndex() >= static_cast<int>(silverland::factoryPresets().size());
}

juce::Result PresetLibrary::save() {
    if (!canChangeCurrent())
        return juce::Result::fail(juce::String::fromUTF8(
            "Ce son est fourni avec le plugin. Enregistre-le sous un autre nom."));
    return saveAs(currentName());
}

juce::Result PresetLibrary::saveAs(const juce::String& name) {
    const auto legalName = legal(name);
    if (legalName.isEmpty())
        return juce::Result::fail(juce::String::fromUTF8("Il faut un nom."));
    if (isFactoryName(legalName))
        return juce::Result::fail(juce::String::fromUTF8(
            "Ce nom est celui d'un son fourni avec le plugin. Choisis-en un autre."));
    if (const auto result = m_folder.createDirectory(); result.failed())
        return result;
    const Panel panel = present();
    const auto file = m_folder.getChildFile(legalName + ".xml");
    if (!writePanel(panel, file))
        return juce::Result::fail(juce::String::fromUTF8("Impossible d'écrire ") +
                                  file.getFullPathName());
    refresh();

    // The file keeps the case of its first name: the one on disk is the right one.
    const juce::ScopedLock lock(m_lock);
    m_current = {legalName, file, panel};
    for (const Preset& preset : m_presets)
        if (!preset.isFactory() && preset.name.equalsIgnoreCase(legalName))
            m_current = {preset.name, preset.file, panel};
    return juce::Result::ok();
}

juce::Result PresetLibrary::remove() {
    if (!canChangeCurrent())
        return juce::Result::fail(
            juce::String::fromUTF8("Un son fourni avec le plugin ne se supprime pas."));
    const int index = currentIndex();
    if (!presets()[static_cast<std::size_t>(index)].file.moveToTrash())
        return juce::Result::fail(juce::String::fromUTF8("Impossible de supprimer ce fichier."));
    refresh();
    load(std::min(index, static_cast<int>(presets().size()) - 1));
    return juce::Result::ok();
}

void PresetLibrary::recall(const juce::String& name) {
    const Panel now = present();
    const juce::ScopedLock lock(m_lock);
    // Its file may have been deleted since, or the project may come from before the presets. What
    // is heard is then the only reference.
    m_current = {name.isNotEmpty() ? name : juce::String("Sans nom"), {}, now};
    for (const Preset& preset : m_presets)
        if (preset.name == name) {
            m_current = {preset.name, preset.file, preset.panel};
            return;
        }
}
