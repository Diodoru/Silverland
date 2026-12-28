#include "Header.h"

#include "SceneLayout.h"

#include <map>
#include <utility>

using silverland::Parameter;

/// A page: the silhouette of what stands there, and its name. The one that is open has its lamp on.
class Header::PageButton final : public juce::Button {
public:
    PageButton(int page, const char* name) : Button(juce::String::fromUTF8(name)), m_page(page) {
        setTooltip(juce::String::fromUTF8(name));
        setClickingTogglesState(false);
    }

    void paintButton(juce::Graphics& graphics, bool isHighlighted, bool) override {
        auto area = getLocalBounds().toFloat();
        const bool isOpen = getToggleState();
        const float alpha = isOpen ? 1.0f : isHighlighted ? 0.88f : 0.66f;

        const auto lamp = area.removeFromBottom(4).withSizeKeepingCentre(22, 2.4f);
        if (isOpen) {
            for (int halo = 3; halo > 0; --halo) {
                graphics.setColour(Theme::ice.withAlpha(0.13f));
                graphics.fillRoundedRectangle(lamp.expanded(2.0f * static_cast<float>(halo)), 5.0f);
            }
            graphics.setColour(Theme::ice);
            graphics.fillRoundedRectangle(lamp, 1.2f);
        }
        graphics.setColour(Theme::white.withAlpha(alpha));
        graphics.setFont(Theme::label(9.5f));
        graphics.drawText(getName(), area.removeFromBottom(13), juce::Justification::centred);
        graphics.fillPath(silhouette(area.withSizeKeepingCentre(34, 25)));
    }

private:
    /// What is drawn twice is a hole.
    [[nodiscard]] juce::Path silhouette(juce::Rectangle<float> box) const {
        juce::Path path;
        path.setUsingNonZeroWinding(false);
        const float x = box.getCentreX();
        const float y = box.getCentreY();
        const auto hole = [&](float centreX, float centreY, float radius) {
            path.addEllipse(centreX - radius, centreY - radius, 2 * radius, 2 * radius);
        };
        switch (m_page) {
        case 0: // a pedal between its two cables
            path.addRoundedRectangle(x - 8, y - 12, 16.0f, 24.0f, 2.5f);
            hole(x - 3.6f, y - 7, 1.9f);
            hole(x + 3.6f, y - 7, 1.9f);
            path.addRectangle(x - 5, y - 2.2f, 10.0f, 1.4f);
            hole(x, y + 6, 2.6f);
            path.addRoundedRectangle(x - 16, y - 1.4f, 7.0f, 2.8f, 1.2f);
            path.addRoundedRectangle(x + 9, y - 1.4f, 7.0f, 2.8f, 1.2f);
            break;
        case 1: // the head, its handle, its panel and its cloth
            path.addRoundedRectangle(x - 16, y - 7.5f, 32.0f, 19.0f, 2.2f);
            path.addRectangle(x - 13.5f, y - 0.2f, 27.0f, 1.3f);
            for (int i = 0; i < 5; ++i)
                hole(x - 11 + 5.5f * static_cast<float>(i), y - 3.8f, 1.35f);
            path.addRoundedRectangle(x - 6, y - 11.5f, 12.0f, 2.0f, 1.0f);
            path.addRectangle(x - 6, y - 10, 1.8f, 2.5f);
            path.addRectangle(x + 4.2f, y - 10, 1.8f, 2.5f);
            break;
        case 2: // the cabinet, its speaker and the dome in the middle
            path.addRoundedRectangle(x - 12, y - 12, 24.0f, 24.0f, 2.5f);
            hole(x, y, 9.2f);
            hole(x, y, 7.4f);
            hole(x, y, 3.0f);
            break;
        default: // the rack: a dial above, faders below
            path.addRoundedRectangle(x - 16, y - 12, 32.0f, 11.2f, 1.8f);
            path.addRoundedRectangle(x - 12.5f, y - 9.4f, 10.0f, 6.0f, 1.0f);
            hole(x + 4, y - 6.4f, 2.2f);
            hole(x + 10.5f, y - 6.4f, 2.2f);
            path.addRoundedRectangle(x - 16, y + 0.8f, 32.0f, 11.2f, 1.8f);
            for (int i = 0; i < 4; ++i)
                path.addRectangle(x - 11 + 6.8f * static_cast<float>(i), y + 3, 1.6f, 6.8f);
            break;
        }
        return path;
    }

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
      m_input(processor.parameters(), Parameter::inputTrim,
              "Niveau de la guitare. « Régler ma carte son » le met à sa place. Baisse-le si ça "
              "sature trop."),
      m_gate(
          processor.parameters(), Parameter::gate,
          "Fait taire le bruit quand tu ne joues pas : la lampe s'allume. Trop haut, il mange la "
          "fin des notes. À fond à gauche : éteint."),
      m_output(processor.parameters(), Parameter::output,
               "Volume de ce son. Chacun a le sien : pour ton volume d'écoute, tourne celui du "
               "casque.") {
    setInterceptsMouseClicks(false, true);
    setSize(scene::width, height);

    constexpr std::array<const char*, pageCount> names{"PÉDALES", "AMPLI", "BAFFLE", "RACK"};
    for (int page = 0; page < pageCount; ++page) {
        auto& button = m_pages[static_cast<std::size_t>(page)];
        button = std::make_unique<PageButton>(page, names[static_cast<std::size_t>(page)]);
        button->setBounds(scene::width / 2 - 129 + 66 * page, 8, 60, 48);
        button->onClick = [this, page] {
            if (onPage)
                onPage(page);
        };
        addAndMakeVisible(*button);
    }

    m_input.setBounds(62, 58, 62, 62);
    m_gate.setBounds(scene::width - 208, 58, 62, 62);
    m_output.setBounds(scene::width - 124, 58, 62, 62);
    for (Knob* knob : {&m_input, &m_gate, &m_output}) {
        knob->onValueChange = [this] { repaint(); }; // the number is written here, below the knob
        addAndMakeVisible(*knob);
    }
    followSoundCard();
    m_inputMeter.setBounds(38, 44, 9, 96);
    m_outputMeter.setBounds(scene::width - 47, 44, 9, 96);
    addAndMakeVisible(m_inputMeter);
    addAndMakeVisible(m_outputMeter);

    m_guideButton.setButtonText(juce::String::fromUTF8("Régler ma carte son"));
    m_guideButton.setTooltip(juce::String::fromUTF8("Le bon niveau d'entrée, étape par étape."));
    m_guideButton.setBounds(150, 76, 150, 26);
    m_guideButton.onClick = [this] {
        if (onGuide)
            onGuide();
    };
    addAndMakeVisible(m_guideButton);

    m_tunerButton.setButtonText("Tuner");
    m_tunerButton.setTooltip(juce::String::fromUTF8("Ouvre l'accordeur."));
    m_tunerButton.setBounds(scene::width - 344, 76, 112, 26);
    m_tunerButton.onClick = [this] {
        if (onTuner)
            onTuner();
    };
    addAndMakeVisible(m_tunerButton);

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
    // As for the switches of the pictures: Return belongs to the host.
    for (auto* child : getChildren())
        child->setMouseClickGrabsKeyboardFocus(false);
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

void Header::followSoundCard() {
    m_input.setDoubleClickReturnValue(
        true, static_cast<double>(silverland::inputTrimFor(m_processor.soundCard())));
}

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
    bool isSecondColumn = false;
    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
        const auto& preset = presets[static_cast<std::size_t>(i)];
        if (preset.category != category) {
            category = preset.category;
            // Two columns, cut between two categories.
            if (!isSecondColumn && i >= static_cast<int>(presets.size()) / 2) {
                menu.addColumnBreak();
                isSecondColumn = true;
            }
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
                           .withMaximumNumColumns(2),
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
    if (std::exchange(m_gateIsClosed, levels.gateIsClosed) != levels.gateIsClosed)
        repaint();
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
    write("GATE", m_gate, 41);
    write("OUTPUT", m_output, 41);
    graphics.setFont(Theme::text(14, true));
    const auto decibels = [](const Knob& knob) {
        const double value = knob.getValue();
        return (value > 0 ? "+" : "") + juce::String(value, 1) + " dB";
    };
    write(decibels(m_input), m_input, 122);
    write(decibels(m_output), m_output, 122);
    const bool gateIsOn = m_gate.getValue() > m_gate.getMinimum();
    write(gateIsOn ? decibels(m_gate) : juce::String::fromUTF8("éteint"), m_gate, 122);

    // Its lamp: lit while it silences the guitar.
    const auto lamp = juce::Rectangle<float>(7, 7).withCentre(
        {static_cast<float>(m_gate.getBounds().getCentreX()) + 28, 49});
    const bool isLit = gateIsOn && m_gateIsClosed;
    if (isLit) {
        graphics.setColour(Theme::ice.withAlpha(0.25f));
        graphics.fillEllipse(lamp.expanded(2.5f));
    }
    graphics.setColour(isLit ? Theme::ice : Theme::white.withAlpha(0.22f));
    graphics.fillEllipse(lamp);

    graphics.setColour(Theme::white.withAlpha(0.65f));
    juce::Path chevron;
    chevron.startNewSubPath(730, 112);
    chevron.lineTo(736, 118);
    chevron.lineTo(742, 112);
    graphics.strokePath(chevron, juce::PathStrokeType(1.8f));
}
