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

/// The input belongs to the guitar and to the audio interface: no preset touches it.
bool belongsToPresets(std::size_t index) {
    return index != static_cast<std::size_t>(Parameter::inputTrim);
}

std::optional<Panel> readPanel(const juce::File& file) {
    const auto xml = juce::parseXML(file);
    if (xml == nullptr || !xml->hasTagName(presetType))
        return std::nullopt;
    Panel panel;
    for (const auto* child : xml->getChildWithTagNameIterator(valueType)) {
        const auto id = child->getStringAttribute(idProperty);
        for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
            const auto& spec = silverland::parameterSpecs[i];
            if (id == spec.id)
                panel.values[i] = spec.sanitise(static_cast<float>(child->getDoubleAttribute(
                    valueProperty, static_cast<double>(spec.defaultValue))));
        }
    }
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
    scan();
    const juce::ScopedLock lock(m_lock);
    m_currentName = m_presets.front().name;
    m_reference = m_presets.front().panel;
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
    return m_currentName;
}

void PresetLibrary::scan() {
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

int PresetLibrary::find(const juce::String& name) const {
    const juce::ScopedLock lock(m_lock);
    // From the end: a preset of the player hides a factory one of the same name.
    for (auto i = static_cast<int>(m_presets.size()) - 1; i >= 0; --i)
        if (m_presets[static_cast<std::size_t>(i)].name == name)
            return i;
    return -1;
}

int PresetLibrary::currentIndex() const {
    return find(currentName());
}

bool PresetLibrary::exists(const juce::String& name) const {
    return find(juce::File::createLegalFileName(name.trim())) >= 0;
}

bool PresetLibrary::isModified() const {
    const Panel panel = present();
    const juce::ScopedLock lock(m_lock);
    for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
        const auto& spec = silverland::parameterSpecs[i];
        // A host gives values back with the precision of its own scale.
        if (belongsToPresets(i) && std::abs(panel.values[i] - m_reference.values[i]) >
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
        m_currentName = preset.name;
        m_reference = preset.panel;
    }
    for (std::size_t i = 0; i < silverland::parameterCount; ++i) {
        if (!belongsToPresets(i))
            continue;
        auto* parameter = m_parameters.getParameter(silverland::parameterSpecs[i].id);
        parameter->beginChangeGesture();
        parameter->setValueNotifyingHost(parameter->convertTo0to1(preset.panel.values[i]));
        parameter->endChangeGesture();
    }
}

void PresetLibrary::step(int offset) {
    const auto count = static_cast<int>(presets().size());
    const int current = std::max(currentIndex(), 0);
    load(((current + offset) % count + count) % count);
}

bool PresetLibrary::canChangeCurrent() const {
    const juce::ScopedLock lock(m_lock);
    const int index = find(m_currentName);
    return index >= 0 && !m_presets[static_cast<std::size_t>(index)].isFactory();
}

juce::Result PresetLibrary::save() {
    if (!canChangeCurrent())
        return juce::Result::fail(juce::String::fromUTF8(
            "Ce son est fourni avec le plugin. Enregistre-le sous un autre nom."));
    return saveAs(currentName());
}

juce::Result PresetLibrary::saveAs(const juce::String& name) {
    const auto legalName = juce::File::createLegalFileName(name.trim());
    if (legalName.isEmpty())
        return juce::Result::fail(juce::String::fromUTF8("Il faut un nom."));
    if (const auto result = m_folder.createDirectory(); result.failed())
        return result;
    const Panel panel = present();
    const auto file = m_folder.getChildFile(legalName + ".xml");
    if (!writePanel(panel, file))
        return juce::Result::fail(juce::String::fromUTF8("Impossible d'écrire ") +
                                  file.getFullPathName());
    scan();
    const juce::ScopedLock lock(m_lock);
    m_currentName = legalName;
    m_reference = panel;
    return juce::Result::ok();
}

juce::Result PresetLibrary::remove() {
    if (!canChangeCurrent())
        return juce::Result::fail(
            juce::String::fromUTF8("Un son fourni avec le plugin ne se supprime pas."));
    const int index = currentIndex();
    if (!presets()[static_cast<std::size_t>(index)].file.moveToTrash())
        return juce::Result::fail(juce::String::fromUTF8("Impossible de supprimer ce fichier."));
    scan();
    load(std::min(index, static_cast<int>(presets().size()) - 1));
    return juce::Result::ok();
}

void PresetLibrary::recall(const juce::String& name) {
    const Panel now = present();
    const juce::ScopedLock lock(m_lock);
    const int index = find(name);
    if (index < 0) {
        // The file was deleted since. Its name still says where the sound came from.
        m_currentName = name;
        m_reference = now;
        return;
    }
    m_currentName = name;
    m_reference = m_presets[static_cast<std::size_t>(index)].panel;
}
