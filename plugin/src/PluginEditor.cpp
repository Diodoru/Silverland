#include "PluginEditor.h"

#include <algorithm>

using silverland::Parameter;

namespace {

constexpr int width = 520;
constexpr int height = 260;
constexpr int refreshRate = 30;
constexpr float meterFloor = -60.0f;

/// Just under full scale: a converter that clips stays at its highest code, a hair below 1.
constexpr float clippingLevel = 0.999f;

const juce::Colour background{0xff20242a};
const juce::Colour panel{0xff2b3037};
const juce::Colour silver{0xffc9ced6};
const juce::Colour accent{0xff7fb2d9};
const juce::Colour warning{0xffe0604c};

} // namespace

PluginEditor::PluginEditor(PluginProcessor& processor)
    : AudioProcessorEditor(processor), m_processor(processor),
      m_cabinetAttachment(processor.parameters(), spec(Parameter::cabinet).id, m_cabinetSwitch) {
    m_lookAndFeel.setColour(juce::Slider::rotarySliderFillColourId, accent);
    m_lookAndFeel.setColour(juce::Slider::thumbColourId, silver);
    m_lookAndFeel.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    m_lookAndFeel.setColour(juce::Label::textColourId, silver);
    m_lookAndFeel.setColour(juce::ToggleButton::textColourId, silver);
    m_lookAndFeel.setColour(juce::ToggleButton::tickColourId, accent);
    m_lookAndFeel.setColour(juce::TextButton::buttonColourId, panel.brighter(0.15f));
    setLookAndFeel(&m_lookAndFeel);

    addKnob(m_inputTrim, Parameter::inputTrim);
    addKnob(m_output, Parameter::output);

    m_cabinetSwitch.setButtonText("Baffle");
    addAndMakeVisible(m_cabinetSwitch);

    m_loadButton.setButtonText("Charger une IR...");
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

void PluginEditor::addKnob(Knob& knob, Parameter parameter) {
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 80, 20);
    knob.slider.setTextValueSuffix(juce::String(" ") + spec(parameter).unit);
    addAndMakeVisible(knob.slider);

    knob.label.setText(spec(parameter).name, juce::dontSendNotification);
    knob.label.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(knob.label);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        m_processor.parameters(), spec(parameter).id, knob.slider);
    knob.slider.setDoubleClickReturnValue(true, static_cast<double>(spec(parameter).defaultValue));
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
    m_hasClipped = m_hasClipped || peak >= clippingLevel;

    const float level = std::clamp(
        1.0f - juce::Decibels::gainToDecibels(peak, meterFloor) / meterFloor, 0.0f, 1.0f);
    m_inputLevel = std::max(level, m_inputLevel - 0.03f);
    repaint(m_meterArea);

    m_cabinetName.setText(m_processor.cabinet().description(), juce::dontSendNotification);
}

void PluginEditor::mouseDown(const juce::MouseEvent& event) {
    if (m_meterArea.contains(event.getPosition())) {
        m_hasClipped = false;
        repaint(m_meterArea);
    }
}

void PluginEditor::paint(juce::Graphics& graphics) {
    graphics.fillAll(background);
    graphics.setColour(silver);
    graphics.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    graphics.drawText("Silverland", 20, 12, 200, 24, juce::Justification::centredLeft);

    auto meter = m_meterArea.toFloat();
    const auto light = meter.removeFromRight(70.0f);
    meter.removeFromRight(8.0f);

    graphics.setColour(panel);
    graphics.fillRoundedRectangle(meter, 3.0f);
    graphics.setColour(accent);
    graphics.fillRoundedRectangle(meter.withWidth(meter.getWidth() * m_inputLevel), 3.0f);

    graphics.setColour(m_hasClipped ? warning : panel);
    graphics.fillRoundedRectangle(light, 3.0f);
    graphics.setColour(m_hasClipped ? juce::Colours::white : silver.withAlpha(0.5f));
    graphics.setFont(juce::FontOptions(12.0f));
    graphics.drawText("CLIP", light, juce::Justification::centred);
}

void PluginEditor::resized() {
    auto area = getLocalBounds().reduced(20, 12);
    auto header = area.removeFromTop(24);
    header.removeFromLeft(220);
    m_meterArea = header.reduced(0, 4);

    area.removeFromTop(12);
    auto knobs = area.removeFromLeft(240);
    for (Knob* knob : {&m_inputTrim, &m_output}) {
        auto column = knobs.removeFromLeft(120);
        knob->label.setBounds(column.removeFromTop(22));
        knob->slider.setBounds(column.reduced(4, 0));
    }

    area.removeFromLeft(20);
    m_cabinetSwitch.setBounds(area.removeFromTop(28));
    m_cabinetName.setBounds(area.removeFromTop(32));
    area.removeFromTop(8);
    m_loadButton.setBounds(area.removeFromTop(32));
    area.removeFromTop(8);
    m_builtInButton.setBounds(area.removeFromTop(32));
}
