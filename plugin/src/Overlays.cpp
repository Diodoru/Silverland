#include "Overlays.h"

#include "SceneLayout.h"

#include <algorithm>
#include <array>
#include <cmath>

using silverland::SoundCard;

namespace {

void paintBox(juce::Graphics& graphics, juce::Rectangle<int> box) {
    graphics.fillAll(juce::Colours::black.withAlpha(0.62f));
    graphics.setColour(Theme::ink);
    graphics.fillRoundedRectangle(box.toFloat(), 10.0f);
    graphics.setColour(Theme::white.withAlpha(0.18f));
    graphics.drawRoundedRectangle(box.toFloat(), 10.0f, 1.0f);
}

} // namespace

Question::Question() {
    setSize(scene::width, scene::height);
    setWantsKeyboardFocus(true);
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
    m_box = getLocalBounds().withSizeKeepingCentre(440, 208);

    m_name.setFont(Theme::text(17));
    m_name.setJustification(juce::Justification::centredLeft);
    m_name.setInputRestrictions(60);
    m_name.setBounds(m_box.getX() + 26, m_box.getY() + 74, m_box.getWidth() - 52, 38);
    m_name.onReturnKey = [this] { accept(); };
    m_name.onEscapeKey = [this] { setVisible(false); };
    addChildComponent(m_name);

    m_no.setButtonText("Annuler");
    m_no.onClick = [this] { setVisible(false); };
    addAndMakeVisible(m_no);
    m_yes.onClick = [this] { accept(); };
    addAndMakeVisible(m_yes);
}

void Question::open(const juce::String& title, const juce::String& text, const juce::String& action,
                    bool hasName, bool canCancel) {
    m_title = title;
    m_text = text;
    m_yes.setButtonText(action);
    m_name.setVisible(hasName);
    m_no.setVisible(canCancel);
    m_yes.setBounds(m_box.getRight() - 176, m_box.getBottom() - 56, 150, 32);
    m_no.setBounds(m_box.getRight() - 296, m_box.getBottom() - 56, 110, 32);
    setVisible(true);
    toFront(true);
    if (hasName) {
        m_name.grabKeyboardFocus();
        m_name.selectAll();
    }
    repaint();
}

void Question::askName(const juce::String& title, const juce::String& proposal,
                       std::function<void(const juce::String&)> onAnswer) {
    m_name.setText(proposal, juce::dontSendNotification);
    m_onYes = [this, onAnswer = std::move(onAnswer)] { onAnswer(m_name.getText().trim()); };
    open(title, {}, "Enregistrer", true, true);
}

void Question::confirm(const juce::String& title, const juce::String& text,
                       const juce::String& action, std::function<void()> onYes) {
    m_onYes = std::move(onYes);
    open(title, text, action, false, true);
}

void Question::tell(const juce::String& title, const juce::String& text) {
    m_onYes = {};
    open(title, text, "D'accord", false, false);
}

void Question::accept() {
    if (m_name.isVisible() && m_name.getText().trim().isEmpty())
        return;
    // The answer may open another question: this one must be over first.
    const auto action = std::exchange(m_onYes, {});
    setVisible(false);
    if (action)
        action();
}

void Question::mouseDown(const juce::MouseEvent& event) {
    if (!m_box.contains(event.getPosition()))
        setVisible(false);
}

bool Question::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::escapeKey) {
        setVisible(false);
        return true;
    }
    if (key == juce::KeyPress::returnKey) {
        accept();
        return true;
    }
    return false;
}

void Question::paint(juce::Graphics& graphics) {
    paintBox(graphics, m_box);
    const auto inside = m_box.reduced(26, 22);
    graphics.setColour(Theme::white);
    graphics.setFont(Theme::label(18));
    graphics.drawText(m_title, inside.withHeight(26), juce::Justification::centredLeft);
    graphics.setColour(Theme::white.withAlpha(0.8f));
    graphics.setFont(Theme::text(15.5f));
    graphics.drawFittedText(m_text, inside.withTrimmedTop(40).withHeight(76),
                            juce::Justification::topLeft, 4);
}

// ------------------------------------------------------------------------------------------------

InputGuide::InputGuide(PluginProcessor& processor)
    : m_processor(processor), m_input(processor.parameters(), silverland::Parameter::inputTrim,
                                      "Le même que celui du haut de la fenêtre.") {
    setSize(scene::width, scene::height);
    setWantsKeyboardFocus(true);
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
    m_box = getLocalBounds().withSizeKeepingCentre(700, 514);
    const auto offer = [this](juce::TextButton& button, SoundCard card, const char* name,
                              const char* help, int x) {
        button.setButtonText(name);
        button.setTooltip(juce::String::fromUTF8(help));
        button.setRadioGroupId(1, juce::dontSendNotification);
        button.setBounds(m_box.getX() + x, m_box.getY() + 82, 160, 32);
        button.onClick = [this, card] {
            m_processor.chooseSoundCard(card);
            show(card);
            if (onSoundCard)
                onSoundCard();
        };
        addAndMakeVisible(button);
    };
    offer(m_focusrite, SoundCard::focusrite, "Focusrite",
          "Scarlett 2i2 ou 4i4. Met INPUT à 0 dB, ici et sur tes prochaines pistes.", 30);
    offer(m_steinberg, SoundCard::steinbergUr12, "Steinberg UR12",
          "Elle sature un peu plus tôt. Met INPUT à -1.3 dB, ici et sur tes prochaines pistes.",
          200);
    m_close.setButtonText(juce::String::fromUTF8("C'est réglé"));
    m_close.setBounds(m_box.getRight() - 176, m_box.getBottom() - 54, 150, 32);
    m_close.onClick = [this] { setVisible(false); };
    addAndMakeVisible(m_close);
    m_input.setBounds(m_box.getRight() - 124, m_box.getY() + 238, 74, 74);
    m_input.onValueChange = [this] { repaint(m_box); };
    addAndMakeVisible(m_input);
}

void InputGuide::visibilityChanged() {
    if (!isVisible())
        return;
    show(m_processor.soundCard()); // another window may have chosen since
    m_peak = -100.0f;
    m_hasClipped = false;
}

void InputGuide::show(SoundCard card) {
    m_card = card;
    m_focusrite.setToggleState(card == SoundCard::focusrite, juce::dontSendNotification);
    m_steinberg.setToggleState(card == SoundCard::steinbergUr12, juce::dontSendNotification);
    m_input.setDoubleClickReturnValue(true, static_cast<double>(silverland::inputTrimFor(card)));
    repaint(m_box);
}

bool InputGuide::keyPressed(const juce::KeyPress& key) {
    if (key != juce::KeyPress::escapeKey && key != juce::KeyPress::returnKey)
        return false;
    setVisible(false);
    return true;
}

void InputGuide::mouseDown(const juce::MouseEvent& event) {
    if (!m_box.contains(event.getPosition()))
        setVisible(false);
}

void InputGuide::refresh(const PluginProcessor::Levels& levels) {
    const float peak = juce::Decibels::gainToDecibels(levels.input, -100.0f);
    if (levels.interfaceClipped)
        m_hasClipped = true;
    // Keeps the loudest note for four seconds: time to look up from the guitar.
    if (peak >= m_peak || ++m_ticksSincePeak > 120) {
        m_hasClipped = levels.interfaceClipped || (m_hasClipped && peak >= m_peak);
        m_peak = peak;
        m_ticksSincePeak = 0;
    }
    repaint(m_box);
}

bool InputGuide::isInputRight() const {
    return std::abs(static_cast<float>(m_input.getValue()) - silverland::inputTrimFor(m_card)) <
           0.05f;
}

InputGuide::Verdict InputGuide::verdict() const {
    const bool isSteinberg = m_card == SoundCard::steinbergUr12;
    if (m_hasClipped)
        return {"La carte son sature : son gain n'est pas au minimum.", Theme::red};
    if (m_peak <= -60)
        return {isSteinberg && !PluginProcessor::isStandalone()
                    ? "Joue un accord fort. Rien ? Choisis l'entrée 2."
                    : "Joue un accord fort...",
                Theme::white};
    // Before the level, which it changes.
    if (!isInputRight())
        return {"INPUT n'est pas à sa place : clique sur ta carte.", Theme::white};
    if (m_peak > -14)
        return {"Fort. Le gain de la carte est-il au minimum ?", Theme::white};
    if (m_peak > -28)
        return {"C'est bon, ne touche plus à rien.", Theme::ice};
    return {isSteinberg ? "Un peu faible. Entrée HI-Z ? Alors c'est ta guitare."
                        : "Un peu faible. INST allumé ? Alors c'est ta guitare.",
            Theme::white};
}

void InputGuide::paint(juce::Graphics& graphics) {
    paintBox(graphics, m_box);
    auto inside = m_box.reduced(30, 24);
    graphics.setColour(Theme::white);
    graphics.setFont(Theme::label(19));
    graphics.drawText(juce::String::fromUTF8("RÉGLER MA CARTE SON"), inside.removeFromTop(26),
                      juce::Justification::centredLeft);
    graphics.setColour(Theme::white.withAlpha(0.65f));
    graphics.setFont(Theme::text(14.5f));
    graphics.drawText(
        juce::String::fromUTF8(
            "Choisis ta carte, puis suis les étapes. Tes prochaines pistes s'en souviendront."),
        inside.removeFromTop(24), juce::Justification::centredLeft);
    inside.removeFromTop(56); // the two buttons

    struct Step {
        const char* title;
        const char* text;
    };
    const bool isSteinberg = m_card == SoundCard::steinbergUr12;
    const bool isAlone = PluginProcessor::isStandalone();
    const float right = silverland::inputTrimFor(m_card);
    const juce::String inputTitle =
        juce::String::fromUTF8("INPUT doit être à ") + juce::String(right, 1) + " dB";
    const std::array<Step, 4> steps{{
        isSteinberg
            ? Step{"Branche la guitare dans l'entrée 2, marquée HI-Z",
                   isAlone ? "Éteins DIRECT MONITOR sur la carte."
                           : "Choisis aussi l'entrée 2 dans REAPER. Éteins DIRECT MONITOR sur la "
                             "carte."}
            : Step{isAlone ? "Branche la guitare dans l'entrée 1 et allume INST"
                           : "Allume INST sur l'entrée de la guitare",
                   "Sur la carte ou dans Focusrite Control. Éteins Air, Safe, Pad et Direct "
                   "Monitor, s'ils y sont."},
        {isSteinberg ? "Mets le gain de l'entrée 2 au minimum"
                     : "Mets le gain de cette entrée au minimum",
         "Baisse-le autant qu'il peut, vers la gauche. L'ampli est calé sur ce niveau."},
        {inputTitle.toRawUTF8(),
         isInputRight()
             ? "Il y est : l'ampli reçoit la vraie tension de ta guitare, comme avec un câble."
             : "Il n'y est pas. Un clic sur ta carte, en haut, l'y met."},
        {"Monte le volume de la guitare et joue le plus fort possible",
         "Le niveau doit finir dans la zone bleue. Autour de -20, c'est normal."},
    }};
    for (std::size_t i = 0; i < steps.size(); ++i) {
        auto row = inside.removeFromTop(56);
        const auto badge = row.removeFromLeft(44).withSizeKeepingCentre(28, 28).toFloat();
        graphics.setColour(Theme::ice.withAlpha(0.2f));
        graphics.fillEllipse(badge);
        graphics.setColour(Theme::ice);
        graphics.setFont(Theme::label(15));
        graphics.drawText(juce::String(static_cast<int>(i) + 1), badge,
                          juce::Justification::centred);
        graphics.setColour(Theme::white);
        graphics.setFont(Theme::text(16, true));
        graphics.drawText(juce::String::fromUTF8(steps[i].title), row.removeFromTop(29),
                          juce::Justification::bottomLeft);
        graphics.setColour(Theme::white.withAlpha(0.7f));
        graphics.setFont(Theme::text(14.5f));
        graphics.drawText(juce::String::fromUTF8(steps[i].text), row, juce::Justification::topLeft);
    }

    graphics.setColour(Theme::white);
    graphics.setFont(Theme::label(13));
    graphics.drawText("INPUT", m_input.getBounds().translated(0, -46),
                      juce::Justification::centred);
    graphics.setFont(Theme::text(14, true));
    graphics.drawText((m_input.getValue() > 0 ? "+" : "") + juce::String(m_input.getValue(), 1) +
                          " dB",
                      m_input.getBounds().translated(0, 46), juce::Justification::centred);

    inside.removeFromTop(16);
    const auto bar = inside.removeFromTop(20).toFloat();
    const auto place = [&](float decibels) {
        return bar.getX() + bar.getWidth() * std::clamp((decibels + 60) / 60, 0.0f, 1.0f);
    };
    graphics.setColour(Theme::white.withAlpha(0.10f));
    graphics.fillRoundedRectangle(bar, 4.0f);
    graphics.setColour(Theme::ice.withAlpha(0.28f));
    graphics.fillRect(bar.withLeft(place(-28)).withRight(place(-14)));
    graphics.setColour(m_hasClipped ? Theme::red : Theme::white);
    if (m_peak > -60)
        graphics.fillRoundedRectangle(bar.withRight(place(m_peak)).reduced(0, 6), 3.0f);
    graphics.setFont(Theme::text(12.5f));
    graphics.setColour(Theme::white.withAlpha(0.6f));
    for (const int mark : {-60, -48, -36, -28, -20, -14, 0})
        graphics.drawText(juce::String(mark),
                          juce::Rectangle<float>(40, 16).withCentre(
                              {place(static_cast<float>(mark)), bar.getBottom() + 11}),
                          juce::Justification::centred);

    const auto [words, colour] = verdict();
    graphics.setColour(colour);
    graphics.setFont(Theme::text(16.5f, true));
    graphics.drawText(juce::String::fromUTF8(words),
                      juce::Rectangle<int>(m_box.getX() + 30, m_box.getBottom() - 54, 470, 32),
                      juce::Justification::centredLeft);
}
