#include "Header.h"

#include "SceneLayout.h"

#include <map>

using silverland::Parameter;

/// A page, drawn as what it shows.
class Header::PageButton final : public juce::Button {
public:
    PageButton(int page, const char* name) : Button(juce::String::fromUTF8(name)), m_page(page) {
        setTooltip(juce::String::fromUTF8(name));
        setClickingTogglesState(false);
    }

    void paintButton(juce::Graphics& graphics, bool isHighlighted, bool) override {
        const auto area = getLocalBounds().toFloat();
        if (getToggleState() || isHighlighted) {
            graphics.setColour(Theme::white.withAlpha(getToggleState() ? 0.16f : 0.08f));
            graphics.fillRoundedRectangle(area, 9.0f);
        }
        graphics.setColour(Theme::white.withAlpha(getToggleState() ? 1.0f : 0.65f));
        const auto icon = area.withSizeKeepingCentre(30, 24);
        const juce::PathStrokeType stroke(2.0f);
        juce::Path path;
        switch (m_page) {
        case 0: // the head of the amplifier
            path.addRoundedRectangle(icon.withSizeKeepingCentre(30, 18), 2.5f);
            path.startNewSubPath(icon.getX() + 1, icon.getCentreY() - 1.5f);
            path.lineTo(icon.getRight() - 1, icon.getCentreY() - 1.5f);
            for (int i = 0; i < 4; ++i)
                graphics.fillEllipse(icon.getX() + 6 + 5.2f * static_cast<float>(i),
                                     icon.getCentreY() - 6.7f, 2.6f, 2.6f);
            break;
        case 1: // the speaker
            path.addEllipse(icon.withSizeKeepingCentre(23, 23));
            path.addEllipse(icon.withSizeKeepingCentre(7, 7));
            break;
        default: // the rack
            path.addRoundedRectangle(icon.withHeight(10.5f), 2.0f);
            path.addRoundedRectangle(icon.withTrimmedTop(13.5f), 2.0f);
            for (const float y : {5.2f, 18.7f})
                for (int i = 0; i < 3; ++i)
                    graphics.fillEllipse(icon.getRight() - 7 - 5 * static_cast<float>(i),
                                         icon.getY() + y - 1.3f, 2.6f, 2.6f);
            break;
        }
        graphics.strokePath(path, stroke);
        if (getToggleState())
            graphics.fillEllipse(
                juce::Rectangle<float>(4, 4).withCentre({area.getCentreX(), area.getBottom() - 4}));
    }

private:
    int m_page;
};

/// An arrow.
class Header::IconButton final : public juce::Button {
public:
    IconButton(const char* name, bool pointsRight)
        : Button(juce::String::fromUTF8(name)), m_pointsRight(pointsRight) {
        setTooltip(juce::String::fromUTF8(name));
    }
    void paintButton(juce::Graphics& graphics, bool isHighlighted, bool) override {
        const auto area = getLocalBounds().toFloat().withSizeKeepingCentre(14, 10);
        juce::Path path;
        path.startNewSubPath(area.getX(), area.getCentreY());
        path.lineTo(area.getRight(), area.getCentreY());
        path.startNewSubPath(area.getX() + 5, area.getY());
        path.lineTo(area.getX(), area.getCentreY());
        path.lineTo(area.getX() + 5, area.getBottom());
        if (m_pointsRight)
            path.applyTransform(juce::AffineTransform::scale(-1, 1, area.getCentreX(), 0));
        graphics.setColour(Theme::white.withAlpha(isHighlighted ? 1.0f : 0.75f));
        graphics.strokePath(path, juce::PathStrokeType(1.8f));
    }

private:
    bool m_pointsRight;
};

Header::Header(PluginProcessor& processor)
    : m_processor(processor),
      m_input(
          processor.parameters(), Parameter::inputTrim,
          "Niveau de la guitare. À 0 si la carte son est au gain minimal. Baisse-le si ça sature "
          "trop."),
      m_output(processor.parameters(), Parameter::output,
               "Volume de ce son. Chacun a le sien : pour ton volume d'écoute, tourne celui du "
               "casque.") {
    setInterceptsMouseClicks(false, true);
    setSize(scene::width, height);

    constexpr std::array<const char*, pageCount> names{"Ampli", "Baffle", "Écho et reverb"};
    for (int page = 0; page < pageCount; ++page) {
        auto& button = m_pages[static_cast<std::size_t>(page)];
        button = std::make_unique<PageButton>(page, names[static_cast<std::size_t>(page)]);
        button->setBounds(scene::width / 2 - 96 + 66 * page, 8, 60, 46);
        button->onClick = [this, page] {
            if (onPage)
                onPage(page);
        };
        addAndMakeVisible(*button);
    }

    m_input.setBounds(62, 58, 62, 62);
    m_output.setBounds(scene::width - 124, 58, 62, 62);
    for (Knob* knob : {&m_input, &m_output}) {
        knob->onValueChange = [this] { repaint(); }; // the number is written here, below the knob
        addAndMakeVisible(*knob);
    }
    m_inputMeter.setBounds(38, 44, 9, 96);
    m_outputMeter.setBounds(scene::width - 47, 44, 9, 96);
    addAndMakeVisible(m_inputMeter);
    addAndMakeVisible(m_outputMeter);

    m_guideButton.setButtonText(juce::String::fromUTF8("Régler ma carte son"));
    m_guideButton.setTooltip(
        juce::String::fromUTF8("Le bon niveau d'entrée, étape par étape. À faire une fois."));
    m_guideButton.setBounds(150, 76, 150, 26);
    m_guideButton.onClick = [this] {
        if (onGuide)
            onGuide();
    };
    addAndMakeVisible(m_guideButton);

    m_previous = std::make_unique<IconButton>("Son précédent", false);
    m_next = std::make_unique<IconButton>("Son suivant", true);
    m_previous->setBounds(368, 66, 30, 26);
    m_next->setBounds(400, 66, 30, 26);
    m_previous->onClick = [this] { m_processor.presets().step(-1); };
    m_next->onClick = [this] { m_processor.presets().step(1); };
    addAndMakeVisible(*m_previous);
    addAndMakeVisible(*m_next);

    m_name.setBounds(368, 96, 384, 38);
    m_name.setTooltip(juce::String::fromUTF8("Tous les sons. Une étoile : tu l'as modifié."));
    m_name.onClick = [this] { openPresetMenu(); };
    addAndMakeVisible(m_name);

    const auto addAction = [this](juce::TextButton& button, const char* text, const char* help,
                                  int x, int width) {
        button.setButtonText(juce::String::fromUTF8(text));
        button.setTooltip(juce::String::fromUTF8(help));
        button.setBounds(x, 67, width, 24);
        addAndMakeVisible(button);
    };
    addAction(m_remove, "Supprimer", "Met ce son à la corbeille.", 474, 82);
    addAction(m_save, "Enregistrer", "Remplace ce son par ce que tu entends.", 560, 88);
    addAction(m_saveAs, "Enregistrer sous", "Garde ce que tu entends sous un nouveau nom.", 652,
              100);
    m_remove.onClick = [this] {
        if (onRemove)
            onRemove();
    };
    m_save.onClick = [this] { save(); };
    m_saveAs.onClick = [this] {
        if (onSaveAs)
            onSaveAs();
    };
}

Header::~Header() = default;

void Header::save() {
    // A sound that comes with the plugin is never replaced: it asks for a new name instead.
    if (!m_processor.presets().canChangeCurrent()) {
        if (onSaveAs)
            onSaveAs();
        return;
    }
    if (const auto result = m_processor.presets().save(); result.failed() && onError)
        onError(result.getErrorMessage());
}

void Header::openPresetMenu() {
    m_processor.presets().refresh();
    const auto presets = m_processor.presets().presets();
    const int current = m_processor.presets().currentIndex();
    juce::PopupMenu menu;
    juce::String category;
    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
        const auto& preset = presets[static_cast<std::size_t>(i)];
        if (preset.category != category) {
            category = preset.category;
            menu.addSectionHeader(category.toUpperCase());
        }
        menu.addItem(i + 1, preset.name, true, i == current);
    }
    menu.addSeparator();
    menu.addItem(-1, juce::String::fromUTF8("Ouvrir le dossier de mes sons"));
    menu.setLookAndFeel(&getLookAndFeel()); // outlives the menu: the editor owns both
    menu.showMenuAsync(juce::PopupMenu::Options()
                           .withTargetComponent(m_name)
                           .withMinimumWidth(m_name.getWidth())
                           .withMaximumNumColumns(1),
                       [this, self = juce::Component::SafePointer<Header>(this)](int chosen) {
                           if (self == nullptr)
                               return;
                           if (chosen > 0)
                               m_processor.presets().load(chosen - 1);
                           else if (chosen < 0) {
                               const auto& folder = m_processor.presets().folder();
                               if (folder.createDirectory().wasOk())
                                   folder.startAsProcess();
                           }
                       });
}

void Header::showPage(int page) {
    for (int i = 0; i < pageCount; ++i)
        m_pages[static_cast<std::size_t>(i)]->setToggleState(i == page, juce::dontSendNotification);
}

void Header::refresh(const PluginProcessor::Levels& levels) {
    m_inputMeter.show(levels.input, levels.interfaceClipped);
    m_outputMeter.show(levels.output, levels.outputClipped);
    auto& presets = m_processor.presets();
    m_name.setButtonText((presets.isModified() ? "* " : "") + presets.currentName());
    const bool isMine = presets.canChangeCurrent();
    m_remove.setEnabled(isMine);
    m_remove.setAlpha(isMine ? 1.0f : 0.35f);
}

void Header::paint(juce::Graphics& graphics) {
    // Darkens the wall, so that the text stays readable whatever is behind.
    graphics.setGradientFill({Theme::night.withAlpha(0.88f), 0, 0, Theme::night.withAlpha(0.0f), 0,
                              static_cast<float>(getHeight()), false});
    graphics.fillAll();
    graphics.setColour(Theme::night.withAlpha(0.72f));
    graphics.fillRoundedRectangle(m_name.getBounds().toFloat(), 5.0f);
    graphics.setColour(Theme::white);
    graphics.setFont(Theme::label(13));
    const auto write = [&](const juce::String& text, const juce::Component& below, int y) {
        graphics.drawText(text, below.getBounds().withSizeKeepingCentre(100, 16).withY(y),
                          juce::Justification::centred);
    };
    write("INPUT", m_input, 41);
    write("OUTPUT", m_output, 41);
    graphics.setFont(Theme::text(14, true));
    const auto decibels = [](const Knob& knob) {
        const double value = knob.getValue();
        return (value > 0 ? "+" : "") + juce::String(value, 1) + " dB";
    };
    write(decibels(m_input), m_input, 122);
    write(decibels(m_output), m_output, 122);

    graphics.setColour(Theme::white.withAlpha(0.65f));
    juce::Path chevron;
    chevron.startNewSubPath(730, 112);
    chevron.lineTo(736, 118);
    chevron.lineTo(742, 112);
    graphics.strokePath(chevron, juce::PathStrokeType(1.8f));
}
