#include "PluginEditor.h"

#include <algorithm>

using silverland::Parameter;

namespace {

constexpr int width = 1160;
constexpr int height = 400;
constexpr int refreshRate = 30;
constexpr float meterFloor = -60.0f;

/// Just under full scale: a converter that clips stays at its highest code, a hair below 1.
constexpr float clippingLevel = 0.999f;

const juce::Rectangle<int> frontPanel{20, 18, 1120, 186};
const juce::Rectangle<int> grille{20, 218, 1120, 164};
const juce::Rectangle<int> utilityPanel{36, 262, 1088, 106};
const juce::Point<float> lampCentre{1116.0f, 111.0f};

void drawCloth(juce::Graphics& graphics, juce::Rectangle<int> area) {
    const juce::Graphics::ScopedSaveState state(graphics);
    graphics.reduceClipRegion(area);
    graphics.fillAll(AmpLookAndFeel::cloth.darker(0.55f));
    const auto bottom = static_cast<float>(area.getBottom());
    const auto top = static_cast<float>(area.getY());
    for (int x = area.getX() - area.getHeight(); x < area.getRight(); x += 5) {
        const auto start = static_cast<float>(x);
        const float run = bottom - top;
        graphics.setColour(AmpLookAndFeel::silver.withAlpha(0.20f));
        graphics.drawLine(start, bottom, start + run, top, 1.0f);
        graphics.setColour(juce::Colours::black.withAlpha(0.22f));
        graphics.drawLine(start, top, start + run, bottom, 1.0f);
    }
}

} // namespace

PluginEditor::PluginEditor(PluginProcessor& processor)
    : AudioProcessorEditor(processor), m_processor(processor) {
    setLookAndFeel(&m_lookAndFeel);

    add(m_ampKnobs[0], Parameter::volume,
        "Gain du préampli. Clean vers 3, grain vers 5, crunch au-delà.");
    add(m_ampKnobs[1], Parameter::treble,
        "Aigus. Au-dessus de 7, les graves reculent : c'est le circuit.");
    add(m_ampKnobs[2], Parameter::middle,
        "Médiums. Monte-les pour percer et pour saturer un peu plus.");
    add(m_ampKnobs[3], Parameter::bass,
        "Graves. Baisse-les quand tu montes le Volume, pour rester ferme.");
    add(m_ampKnobs[4], Parameter::reverb,
        "Reverb à ressorts, coupée à zéro. Discrète vers 3, immense vers 8. Avec Dirty Pre, monte "
        "de 3 de plus.");
    add(m_ampKnobs[5], Parameter::dwell,
        "Force envoyée dans les ressorts. Bas : reverb claire. Haut : plus forte, dense, un peu "
        "saturée.");
    add(m_ampKnobs[6], Parameter::presence, "Présence : mordant de l'étage de puissance.");
    add(m_ampKnobs[7], Parameter::master,
        "Niveau envoyé aux lampes de puissance. Haut : elles saturent aussi.");
    add(m_ampKnobs[8], Parameter::sag,
        "Souplesse : l'attaque reste, le corps de la note recule un peu. Agit quand l'ampli "
        "travaille.");
    for (Knob& knob : m_ampKnobs)
        knob.slider.getProperties().set(AmpLookAndFeel::scaleProperty, true);

    add(m_boosts[0], Parameter::bright, "Plus de brillance, surtout quand le Volume est bas.");
    add(m_boosts[1], Parameter::midBoost,
        "Son plus plein et plus fort : pousse l'ampli vers la saturation.");
    add(m_boosts[2], Parameter::deep, "Graves plus profonds.");
    add(m_dirt[0], Parameter::dirtyPreamp, "Crunch du préampli, même avec le Master bas.");
    add(m_dirt[1], Parameter::dirtyPower,
        "Les lampes de puissance saturent plus tôt. À essayer avec le Master au-dessus de 5.");

    add(m_inputTrim, Parameter::inputTrim,
        "Niveau de la guitare avant l'ampli. À 0 dB si la Scarlett est au gain minimal.");
    add(m_output, Parameter::output, "Volume d'écoute. Ne change pas le son.");
    add(m_cabinet, Parameter::cabinet,
        "L'enceinte de l'ampli. À couper seulement si tu utilises un autre baffle.");
    m_cabinet.button.setButtonText("BAFFLE");
    add(m_cabinetModel, Parameter::cabinetModel,
        "Nombre et taille des haut-parleurs. Ouvert à l'arrière : aéré. Fermé : plus compact.");
    add(m_microphone, Parameter::microphone,
        "Dynamique : direct et mordant. Ruban : rond et sombre. Statique : ouvert et détaillé.");
    add(m_microphonePosition, Parameter::microphonePosition,
        "0 : au centre du haut-parleur, brillant. 10 : au bord, doux.");
    m_microphonePosition.label.setText("PLACE MICRO", juce::dontSendNotification);

    m_presets.setTextWhenNothingSelected(juce::String::fromUTF8("Réglages de départ..."));
    for (const auto& preset : silverland::presets)
        m_presets.addItem(preset.name, m_presets.getNumItems() + 1);
    m_presets.onChange = [this] { choosePreset(); };
    addAndMakeVisible(m_presets);

    m_loadButton.setButtonText("Charger une IR...");
    m_loadButton.setTooltip(juce::String::fromUTF8(
        "L'empreinte d'un vrai baffle, un fichier très court. Pas un enregistrement de guitare."));
    m_loadButton.onClick = [this] { chooseCabinet(); };
    addAndMakeVisible(m_loadButton);

    m_builtInButton.setButtonText(juce::String::fromUTF8("Baffle intégré"));
    m_builtInButton.onClick = [this] { m_processor.useBuiltInCabinet(); };
    addAndMakeVisible(m_builtInButton);

    m_cabinetName.setJustificationType(juce::Justification::centredLeft);
    m_cabinetName.setMinimumHorizontalScale(0.6f);
    addAndMakeVisible(m_cabinetName);

    setSize(width, height);
    startTimerHz(refreshRate);
}

PluginEditor::~PluginEditor() {
    setLookAndFeel(nullptr);
}

void PluginEditor::add(Knob& knob, Parameter parameter, const char* help) {
    const auto& description = spec(parameter);
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 18);
    knob.slider.setTooltip(juce::String::fromUTF8(help));
    addAndMakeVisible(knob.slider);

    knob.label.setText(juce::String(description.name).toUpperCase(), juce::dontSendNotification);
    knob.label.setFont(juce::FontOptions(13.0f, juce::Font::bold));
    knob.label.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(knob.label);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        m_processor.parameters(), description.id, knob.slider);
    knob.slider.setDoubleClickReturnValue(true, static_cast<double>(description.defaultValue));
}

void PluginEditor::add(Switch& toggle, Parameter parameter, const char* help) {
    const auto& description = spec(parameter);
    toggle.button.setButtonText(juce::String(description.name).toUpperCase());
    toggle.button.setTooltip(juce::String::fromUTF8(help));
    addAndMakeVisible(toggle.button);
    toggle.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        m_processor.parameters(), description.id, toggle.button);
}

void PluginEditor::add(Choice& choice, Parameter parameter, const char* help) {
    const auto& description = spec(parameter);
    for (const char* name : description.choices)
        choice.box.addItem(juce::String::fromUTF8(name), choice.box.getNumItems() + 1);
    choice.box.setTooltip(juce::String::fromUTF8(help));
    addAndMakeVisible(choice.box);
    choice.attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        m_processor.parameters(), description.id, choice.box);
}

void PluginEditor::choosePreset() {
    const int index = m_presets.getSelectedItemIndex();
    if (index < 0)
        return;
    m_processor.apply(silverland::presets[static_cast<std::size_t>(index)]);
    // A starting point and not a state: the first knob moved would make the name a lie.
    m_presets.setSelectedId(0, juce::dontSendNotification);
}

void PluginEditor::chooseCabinet() {
    const auto current = m_processor.cabinet().file();
    m_fileChooser = std::make_unique<juce::FileChooser>(
        juce::String::fromUTF8("Choisir une réponse impulsionnelle"),
        current.existsAsFile() ? current : juce::File(), "*.wav");

    // The host may close the editor while the dialog is open.
    m_fileChooser->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [editor =
             juce::Component::SafePointer<PluginEditor>(this)](const juce::FileChooser& chooser) {
            const auto file = chooser.getResult();
            if (editor == nullptr || file == juce::File())
                return;

            if (const auto result = editor->m_processor.loadCabinet(file); result.failed())
                juce::NativeMessageBox::showMessageBoxAsync(
                    juce::MessageBoxIconType::WarningIcon, "Silverland",
                    file.getFileName() + " : " + result.getErrorMessage(), editor);
        });
}

void PluginEditor::timerCallback() {
    const float peak = m_processor.takeInputPeak();
    m_inputClipped = m_inputClipped || peak >= clippingLevel;
    m_outputClipped = m_processor.takeOutputClipped() || m_outputClipped;

    const float level = std::clamp(
        1.0f - juce::Decibels::gainToDecibels(peak, meterFloor) / meterFloor, 0.0f, 1.0f);
    m_inputLevel = std::max(level, m_inputLevel - 0.03f);
    repaint(m_meterArea);

    m_cabinetName.setText(m_processor.cabinet().description(), juce::dontSendNotification);
    // A file already holds its own speaker and microphone.
    const bool isHeard = m_cabinet.button.getToggleState() && m_processor.cabinet().isBuiltIn();
    m_cabinetModel.box.setEnabled(isHeard);
    m_microphone.box.setEnabled(isHeard);
    m_microphonePosition.slider.setEnabled(isHeard);
}

void PluginEditor::mouseDown(const juce::MouseEvent& event) {
    if (m_meterArea.contains(event.getPosition())) {
        m_inputClipped = false;
        m_outputClipped = false;
        repaint(m_meterArea);
    }
}

void PluginEditor::paint(juce::Graphics& graphics) {
    graphics.fillAll(AmpLookAndFeel::tolex);

    const auto panel = frontPanel.toFloat();
    graphics.setGradientFill({juce::Colour(0xff1d1f23), panel.getX(), panel.getY(),
                              AmpLookAndFeel::lacquer, panel.getX(), panel.getBottom(), false});
    graphics.fillRoundedRectangle(panel, 5.0f);
    graphics.setColour(AmpLookAndFeel::silver.withAlpha(0.8f));
    graphics.drawRoundedRectangle(panel, 5.0f, 1.5f);

    drawCloth(graphics, grille);
    graphics.setColour(AmpLookAndFeel::silver.withAlpha(0.8f));
    graphics.drawRect(grille, 2);
    graphics.setColour(juce::Colours::white);
    graphics.setFont(juce::FontOptions("Georgia", 26.0f, juce::Font::bold | juce::Font::italic));
    graphics.drawText("Silverland", grille.withHeight(42).reduced(16, 0),
                      juce::Justification::centredLeft);
    graphics.setColour(AmpLookAndFeel::tolex.withAlpha(0.94f));
    graphics.fillRoundedRectangle(utilityPanel.toFloat(), 5.0f);

    // The pilot lamp.
    const auto jewel = juce::Rectangle<float>(18.0f, 18.0f).withCentre(lampCentre);
    graphics.setGradientFill({juce::Colours::white, lampCentre.x, lampCentre.y - 3.0f,
                              AmpLookAndFeel::lamp, lampCentre.x, lampCentre.y + 9.0f, true});
    graphics.fillEllipse(jewel);
    graphics.setColour(AmpLookAndFeel::silver);
    graphics.drawEllipse(jewel, 2.0f);

    auto meter = m_meterArea.toFloat();
    const auto outputLight = meter.removeFromRight(56.0f);
    meter.removeFromRight(6.0f);
    const auto inputLight = meter.removeFromRight(56.0f);
    meter.removeFromRight(6.0f);

    const auto unlit = juce::Colour(0xff2a2d32);
    graphics.setColour(unlit);
    graphics.fillRoundedRectangle(meter, 3.0f);
    graphics.setColour(AmpLookAndFeel::lamp);
    graphics.fillRoundedRectangle(meter.withWidth(meter.getWidth() * m_inputLevel), 3.0f);

    graphics.setFont(juce::FontOptions(11.0f));
    const auto drawLight = [&](juce::Rectangle<float> area, const char* text, bool isLit) {
        graphics.setColour(isLit ? AmpLookAndFeel::warning : unlit);
        graphics.fillRoundedRectangle(area, 3.0f);
        graphics.setColour(isLit ? juce::Colours::white : AmpLookAndFeel::silver.withAlpha(0.6f));
        graphics.drawText(text, area, juce::Justification::centred);
    };
    drawLight(inputLight, "CLIP IN", m_inputClipped);
    drawLight(outputLight, "CLIP OUT", m_outputClipped);
}

void PluginEditor::resized() {
    const auto place = [](Knob& knob, juce::Rectangle<int> area) {
        knob.label.setBounds(area.removeFromTop(20));
        knob.slider.setBounds(area);
    };

    auto panel = frontPanel.reduced(14, 10);
    auto boosts = panel.removeFromLeft(100);
    for (Switch& boost : m_boosts)
        boost.button.setBounds(boosts.removeFromTop(166 / 3).reduced(0, 8));
    panel.removeFromLeft(4);
    for (Knob& knob : m_ampKnobs)
        place(knob, panel.removeFromLeft(94));
    panel.removeFromLeft(8);
    auto dirt = panel.removeFromLeft(82).reduced(0, 28);
    for (Switch& toggle : m_dirt)
        toggle.button.setBounds(dirt.removeFromTop(55).reduced(0, 7));

    auto utility = utilityPanel.reduced(10, 8);
    place(m_inputTrim, utility.removeFromLeft(96));
    place(m_output, utility.removeFromRight(96));
    utility.reduce(12, 4);

    auto left = utility.removeFromLeft(280);
    m_meterArea = left.removeFromTop(18);
    left.removeFromTop(20);
    m_presets.setBounds(left.removeFromTop(30));

    utility.removeFromLeft(20);
    place(m_microphonePosition, utility.removeFromRight(92).expanded(0, 4));
    utility.removeFromRight(10);
    auto recording = utility.removeFromTop(28);
    m_cabinet.button.setBounds(recording.removeFromLeft(94));
    m_cabinetModel.box.setBounds(recording.removeFromLeft(recording.getWidth() / 2 - 4));
    recording.removeFromLeft(8);
    m_microphone.box.setBounds(recording);
    utility.removeFromTop(4);
    m_cabinetName.setBounds(utility.removeFromTop(20));
    utility.removeFromTop(4);
    auto buttons = utility.removeFromTop(26);
    m_loadButton.setBounds(buttons.removeFromLeft((buttons.getWidth() - 8) / 2));
    buttons.removeFromLeft(8);
    m_builtInButton.setBounds(buttons);
}
