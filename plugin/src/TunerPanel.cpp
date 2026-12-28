#include "TunerPanel.h"

#include "SceneLayout.h"
#include "Theme.h"

#include <algorithm>
#include <cmath>

using silverland::Note;
using silverland::noteOf;

namespace {

/// Closer than this, nobody hears the difference.
constexpr float inTune = 3.0f;
/// Most of a second: a string that fades does not make the needle jump.
constexpr int patience = 25;
/// In cents, past the half way: how far a string goes before the dial takes another note.
constexpr double hesitation = 12.0;

const juce::Colour paper(0xffe6d8b4);
const juce::Colour ink(0xff1d1a14);
const juce::Colour hot(0xffb3261b);
const juce::Colour green(0xff3f9a55);
const juce::Colour lampGreen(0xff63e07f);
const juce::Colour lampAmber(0xffffb347);

/// The name that French players use, and the string it is likely to be.
const char* frenchName(const Note& note) {
    constexpr std::array<const char*, 12> names{"Do",        "Do dièse", "Ré",       "Ré dièse",
                                                "Mi",        "Fa",       "Fa dièse", "Sol",
                                                "Sol dièse", "La",       "La dièse", "Si"};
    return names[static_cast<std::size_t>(((note.number % 12) + 12) % 12)];
}
const char* stringOf(const Note& note) {
    switch (note.number) {
    case 40:
        return "6e corde, la plus grave";
    case 45:
        return "5e corde";
    case 50:
        return "4e corde";
    case 55:
        return "3e corde";
    case 59:
        return "2e corde";
    case 64:
        return "1re corde, la plus aiguë";
    default:
        return "";
    }
}

} // namespace

TunerPanel::TunerPanel(PluginProcessor& processor) : m_processor(processor) {
    setSize(scene::width, scene::height);
    setWantsKeyboardFocus(true);
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);
    m_box = getLocalBounds().withSizeKeepingCentre(620, 470);
    m_dial = juce::Rectangle<int>(m_box.getX() + 40, m_box.getY() + 64, m_box.getWidth() - 80, 236)
                 .toFloat();

    m_silence.setClickingTogglesState(true);
    m_silence.setToggleState(true, juce::dontSendNotification);
    m_silence.setTooltip(juce::String::fromUTF8(
        "Clique pour entendre, ou non, la guitare pendant que tu l'accordes."));
    m_silence.setBounds(m_box.getX() + 40, m_box.getBottom() - 56, 170, 32);
    m_silence.onClick = [this] { visibilityChanged(); };
    addAndMakeVisible(m_silence);

    m_lower.setButtonText("-");
    m_higher.setButtonText("+");
    m_lower.setTitle("Diapason plus grave");
    m_higher.setTitle(juce::String::fromUTF8("Diapason plus aigu"));
    for (auto* button : {&m_lower, &m_higher})
        button->setTooltip(juce::String::fromUTF8(
            "Le la de référence. 440 Hz presque toujours : change-le pour jouer avec un "
            "instrument accordé autrement."));
    m_lower.setBounds(m_box.getX() + 248, m_box.getBottom() - 56, 32, 32);
    m_higher.setBounds(m_box.getX() + 366, m_box.getBottom() - 56, 32, 32);
    m_lower.onClick = [this] { moveFork(-1); };
    m_higher.onClick = [this] { moveFork(1); };
    addAndMakeVisible(m_lower);
    addAndMakeVisible(m_higher);

    m_close.setButtonText("Fermer");
    m_close.setTooltip(juce::String::fromUTF8("Ferme l'accordeur et rend le son. Échap aussi."));
    m_close.setBounds(m_box.getRight() - 160, m_box.getBottom() - 56, 120, 32);
    m_close.onClick = [this] { setVisible(false); };
    addAndMakeVisible(m_close);
}

TunerPanel::~TunerPanel() {
    // A window that closes must give the sound back.
    m_processor.setTuner(false, false);
}

void TunerPanel::visibilityChanged() {
    const bool isSilent = m_silence.getToggleState();
    m_silence.setButtonText(
        juce::String::fromUTF8(isSilent ? "Couper le son : oui" : "Couper le son : non"));
    m_processor.setTuner(isVisible(), isSilent);
    if (!isVisible()) {
        m_heardCount = 0;
        m_hertz = 0.0;
        m_hasNote = false;
        m_needle = 0.0f;
    }
}

void TunerPanel::moveFork(int steps) {
    const float hertz = std::round(m_processor.tuningFork.load()) + static_cast<float>(steps);
    m_processor.tuningFork =
        std::clamp(hertz, PluginProcessor::lowestFork, PluginProcessor::highestFork);
    // The host does not know that the project has changed.
    m_processor.updateHostDisplay(
        juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
    repaint(m_box);
}

void TunerPanel::listen() {
    const double rate = m_processor.copyGuitar(m_guitar, silverland::PitchDetector::windowSeconds);
    const double hertz = rate > 0 ? m_detector.detect(m_guitar, rate) : 0.0;
    if (hertz <= 0.0) {
        if (++m_ticksWithoutNote > patience) {
            m_heardCount = 0;
            m_hertz = 0.0;
        }
        return;
    }
    m_ticksWithoutNote = 0;
    m_heard[m_heardCount++ % m_heard.size()] = hertz;
    if (m_heardCount < m_heard.size())
        return;
    auto sorted = m_heard;
    std::ranges::sort(sorted);
    m_hertz = sorted[1];
}

void TunerPanel::refresh() {
    listen();
    if (m_hertz <= 0) {
        m_hasNote = false;
        m_needle += 0.3f * (0.0f - m_needle);
        repaint(m_box);
        return;
    }
    const Note heard = noteOf(m_hertz, static_cast<double>(m_processor.tuningFork));
    const double fromShown = heard.cents + 100.0 * (heard.number - m_note.number);
    if (m_hasNote && std::abs(fromShown) < 50 + hesitation) {
        m_note.cents = fromShown;
        m_needle += 0.3f * (static_cast<float>(fromShown) - m_needle);
    } else {
        // Another note: the needle does not cross the whole dial, through "Juste", to get there.
        m_note = heard;
        m_needle = static_cast<float>(heard.cents);
        m_hasNote = true;
    }
    repaint(m_box);
}

void TunerPanel::mouseDown(const juce::MouseEvent& event) {
    if (!m_box.contains(event.getPosition()))
        setVisible(false);
}

bool TunerPanel::keyPressed(const juce::KeyPress& key) {
    if (key != juce::KeyPress::escapeKey && key != juce::KeyPress::returnKey)
        return false;
    setVisible(false);
    return true;
}

void TunerPanel::paint(juce::Graphics& graphics) {
    graphics.fillAll(juce::Colours::black.withAlpha(0.62f));
    const auto box = m_box.toFloat();
    graphics.setGradientFill({juce::Colour(0xff2a2018), box.getX(), box.getY(),
                              juce::Colour(0xff171210), box.getX(), box.getBottom(), false});
    graphics.fillRoundedRectangle(box, 12.0f);
    graphics.setColour(juce::Colour(0xff8a7a5c).withAlpha(0.55f));
    graphics.drawRoundedRectangle(box.reduced(6), 8.0f, 1.2f);

    graphics.setColour(Theme::white);
    graphics.setFont(Theme::label(18));
    graphics.drawText("ACCORDEUR", m_box.withHeight(64), juce::Justification::centred);

    paintDial(graphics);
    paintVerdict(graphics);

    graphics.setColour(Theme::white);
    graphics.setFont(Theme::text(15, true));
    graphics.drawText("La " + juce::String(juce::roundToInt(m_processor.tuningFork.load())) + " Hz",
                      m_lower.getBounds().getUnion(m_higher.getBounds()),
                      juce::Justification::centred);
}

void TunerPanel::paintDial(juce::Graphics& graphics) const {
    const juce::Graphics::ScopedSaveState scope(graphics);
    graphics.setColour(juce::Colours::black);
    graphics.fillRoundedRectangle(m_dial.expanded(5), 9.0f);
    juce::Path window;
    window.addRoundedRectangle(m_dial, 6.0f);
    graphics.reduceClipRegion(window);
    graphics.setGradientFill({paper.brighter(0.15f), m_dial.getCentreX(), m_dial.getBottom(),
                              paper.darker(0.35f), m_dial.getX(), m_dial.getY(), true});
    graphics.fillRect(m_dial);

    const auto pivot = juce::Point<float>(m_dial.getCentreX(), m_dial.getBottom() + 196);
    constexpr float radius = 372;
    const auto angleOf = [](float cents) { return cents / 50 * 0.60f; };
    const auto arc = [&](float from, float to, juce::Colour colour, float thickness, float r) {
        juce::Path path;
        path.addCentredArc(pivot.x, pivot.y, r, r, 0, angleOf(from), angleOf(to), true);
        graphics.setColour(colour);
        graphics.strokePath(path, juce::PathStrokeType(thickness));
    };
    arc(-50, 50, ink, 1.4f, radius);
    arc(-inTune, inTune, green, 9.0f, radius + 5);
    graphics.setFont(Theme::label(12));
    for (int cents = -50; cents <= 50; cents += 5) {
        const bool isLong = cents % 10 == 0;
        const float angle = angleOf(static_cast<float>(cents));
        graphics.setColour(std::abs(cents) >= 30 ? hot : ink);
        graphics.drawLine({pivot.getPointOnCircumference(radius, angle),
                           pivot.getPointOnCircumference(radius + (isLong ? 12.0f : 7.0f), angle)},
                          isLong ? 1.6f : 1.0f);
        if (isLong && cents != 0)
            graphics.drawText((cents > 0 ? "+" : "") + juce::String(cents),
                              juce::Rectangle<float>(36, 14).withCentre(
                                  pivot.getPointOnCircumference(radius + 22, angle)),
                              juce::Justification::centred, false);
    }

    const bool hasNote = m_hasNote;
    if (hasNote) {
        const Note& note = m_note;
        graphics.setColour(ink);
        graphics.setFont(Theme::label(72));
        graphics.drawText(note.name(), m_dial.withTrimmedTop(100).withTrimmedBottom(48),
                          juce::Justification::centred);
        graphics.setFont(Theme::text(15, true));
        const juce::String string = juce::String::fromUTF8(stringOf(note));
        graphics.drawText(juce::String::fromUTF8(frenchName(note)) +
                              (string.isEmpty() ? juce::String() : "  -  " + string),
                          m_dial.withTrimmedTop(m_dial.getHeight() - 46).withHeight(20),
                          juce::Justification::centred);
        graphics.setFont(Theme::text(12.5f));
        graphics.setColour(ink.withAlpha(0.7f));
        graphics.drawText(juce::String(m_hertz, 1) + " Hz",
                          m_dial.withTrimmedTop(m_dial.getHeight() - 26).withHeight(16),
                          juce::Justification::centred);
    } else {
        graphics.setColour(ink.withAlpha(0.65f));
        graphics.setFont(Theme::text(18, true));
        graphics.drawText("Joue une seule corde...", m_dial.withTrimmedTop(110),
                          juce::Justification::centred);
    }

    // The needle, only the end of it: the note must stay readable.
    const float angle = angleOf(std::clamp(m_needle, -50.0f, 50.0f));
    const juce::Line<float> needle(pivot.getPointOnCircumference(radius - 66, angle),
                                   pivot.getPointOnCircumference(radius + 9, angle));
    graphics.setColour(juce::Colours::black.withAlpha(hasNote ? 0.22f : 0.08f));
    graphics.drawLine({needle.getStart().translated(3, 4), needle.getEnd().translated(3, 4)}, 3.0f);
    graphics.setColour(hot.withAlpha(hasNote ? 1.0f : 0.25f));
    graphics.drawLine(needle, 2.6f);
}

void TunerPanel::paintVerdict(juce::Graphics& graphics) const {
    struct Lamp {
        const char* text;
        juce::Colour colour;
        bool isOn;
    };
    const bool hasNote = m_hasNote;
    const std::array<Lamp, 3> lamps{{
        {"Trop bas : tends la corde", lampAmber, hasNote && m_needle < -inTune},
        {"Juste", lampGreen, hasNote && std::abs(m_needle) <= inTune},
        {"Trop haut : détends-la", lampAmber, hasNote && m_needle > inTune},
    }};
    auto row =
        juce::Rectangle<float>(m_dial.getX(), m_dial.getBottom() + 22, m_dial.getWidth(), 56);
    const float width = row.getWidth() / 3;
    for (const Lamp& lamp : lamps) {
        auto cell = row.removeFromLeft(width);
        const auto light = cell.removeFromTop(26).withSizeKeepingCentre(16, 16);
        if (lamp.isOn)
            for (int halo = 4; halo > 0; --halo) {
                graphics.setColour(lamp.colour.withAlpha(0.12f));
                graphics.fillEllipse(light.expanded(3.0f * static_cast<float>(halo)));
            }
        graphics.setColour(lamp.isOn ? lamp.colour : lamp.colour.withMultipliedBrightness(0.22f));
        graphics.fillEllipse(light);
        graphics.setColour(juce::Colour(0xffb9b2a4).withAlpha(0.8f));
        graphics.drawEllipse(light.expanded(2), 1.6f);
        graphics.setColour(Theme::white.withAlpha(lamp.isOn ? 1.0f : 0.55f));
        graphics.setFont(Theme::text(14, lamp.isOn));
        graphics.drawText(juce::String::fromUTF8(lamp.text), cell, juce::Justification::centred);
    }
}
