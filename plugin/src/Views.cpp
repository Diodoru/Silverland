#include "Views.h"

#include "silverland/dsp/Panel.h"

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

using silverland::Parameter;
using silverland::spec;

namespace {

juce::Rectangle<float> rectangleOf(const std::array<float, 4>& edges) {
    return juce::Rectangle<float>::leftTopRightBottom(edges[0], edges[1], edges[2], edges[3]);
}

juce::Rectangle<float> square(scene::Point centre, float half) {
    return juce::Rectangle<float>(2 * half, 2 * half).withCentre({centre.x, centre.y});
}

} // namespace

View::View(const juce::Image& background) : m_background(background) {
    setOpaque(true);
    setSize(scene::width, scene::height);
}

void View::paint(juce::Graphics& graphics) {
    Pictures::drawPart(graphics, m_background, getLocalBounds().toFloat());
}

void View::showValue(juce::Slider& slider) {
    slider.setPopupDisplayEnabled(true, true, this);
}

// ------------------------------------------------------------------------------------------------

PedalView::PedalView(PluginProcessor& processor, Pictures& pictures) : View(pictures.pedalsOff()) {
    using namespace scene::pedals;
    using Body = SceneKnob::Body;
    auto& state = processor.parameters();
    const auto knob = [&](Parameter parameter, scene::Point place, float radius, Body body,
                          const char* help) {
        showValue(make<SceneKnob>(state, parameter, help, place.x, place.y, radius, body));
    };
    const auto foot = [&](Parameter parameter, scene::Point led, juce::Rectangle<float> press,
                          const char* help) {
        make<SceneSwitch>(state, parameter, help, pictures.pedalsOn(), square(led, 7), 16.0f,
                          press);
    };

    foot(Parameter::compressorOn, compressorLed, square(compressorFoot, 26),
         "Égalise les notes et les fait durer. Pour un clean qui claque ou un solo qui tient.");
    knob(Parameter::compressorOutput, compressorKnobs[0], compressorKnobRadius, Body::plastic,
         "Volume de la pédale. Vers 3, à peu près aussi fort que sans elle.");
    knob(Parameter::compressorSensitivity, compressorKnobs[1], compressorKnobRadius, Body::plastic,
         "Force de l'effet. À droite, les notes douces remontent et tout dure plus longtemps.");

    foot(Parameter::driveOn, overdriveLed, square(overdriveFoot, 26),
         "Saturation chaude, d'à peine sale à très chantante. Circuit de la Dumbloid, ancêtre "
         "probable "
         "de la Bigger Bloom.");
    constexpr std::array<std::pair<Parameter, const char*>, 4> drive{{
        {Parameter::driveDrive,
         "Saturation. Tout à gauche, il faut monter LEVEL pour garder le volume."},
        {Parameter::driveAccent,
         "Mordant. À droite, l'attaque ressort et le son se durcit un peu."},
        {Parameter::driveTone, "Aigus. À gauche, rond ; à droite, brillant."},
        {Parameter::driveLevel, "Volume. Pousse-le pour faire saturer l'ampli à son tour."},
    }};
    for (std::size_t i = 0; i < drive.size(); ++i)
        knob(drive[i].first, overdriveKnobs[i], overdriveKnobRadius, Body::turned, drive[i].second);
    make<SceneSwitch>(
        state, Parameter::driveRock,
        "Jazz, à gauche : plus doux et plus sombre. Rock, à droite : plus franc.",
        pictures.pedalsOn(),
        juce::Rectangle<float>(42, 28).withCentre({overdriveSwitch.x, overdriveSwitch.y}));

    foot(Parameter::fuzzOn, fuzzLed, square(fuzzFoot, 28),
         "La fuzz ronde des années 60. Joue doucement, ou baisse ta guitare : elle s'amincit.");
    knob(Parameter::fuzzVolume, fuzzKnobs[0], fuzzKnobRadius, Body::plastic,
         "Volume. Vers 6, à peu près aussi fort que sans elle.");
    knob(Parameter::fuzzFuzz, fuzzKnobs[1], fuzzKnobRadius, Body::plastic,
         "Épaisseur. À droite, le son devient carré et dure sans fin.");

    foot(Parameter::chorusOn, chorusLed, rectangleOf(chorusFoot),
         "Double la guitare avec une copie qui ondule : large et liquide. Appuie sur le "
         "caoutchouc.");
    knob(Parameter::chorusRate, chorusKnobs[0], chorusKnobRadius, Body::plastic,
         "Vitesse de l'ondulation.");
    knob(Parameter::chorusDepth, chorusKnobs[1], chorusKnobRadius, Body::plastic,
         "Profondeur de l'ondulation. À fond, le son tangue.");
}

void PedalView::paint(juce::Graphics& graphics) {
    View::paint(graphics);
    // Where the two loose ends go.
    graphics.setFont(Theme::label(9.5f));
    graphics.setColour(Theme::white.withAlpha(0.8f));
    graphics.drawText("GUITARE", juce::Rectangle<int>(3, 384, 50, 14),
                      juce::Justification::centred);
    graphics.drawText("AMPLI", juce::Rectangle<int>(1072, 356, 46, 14),
                      juce::Justification::centred);
}

// ------------------------------------------------------------------------------------------------

AmpView::AmpView(PluginProcessor& processor, Pictures& pictures) : View(pictures.ampOff()) {
    using namespace scene::amp;
    auto& state = processor.parameters();
    struct Entry {
        Parameter parameter;
        const char* help;
    };
    constexpr std::array<Entry, 6> knobs{{
        {Parameter::treble, "Aigus. Au-dessus de 7 les graves reculent : c'est le circuit."},
        {Parameter::middle, "Médiums. À zéro, le son se creuse. Monte-les pour percer."},
        {Parameter::bass, "Graves. Baisse-les quand tu montes le Gain, pour rester ferme."},
        {Parameter::contour, "Neutre à 5. À gauche, moins d'aigus. À droite, moins de graves."},
        {Parameter::gain, "Saturation du préampli. Clean vers 3, du grain vers 5, crunch au-delà."},
        {Parameter::master, "Volume de l'ampli. Haut, les lampes de puissance saturent aussi."},
    }};
    for (std::size_t i = 0; i < knobs.size(); ++i)
        showValue(
            make<SceneKnob>(state, knobs[i].parameter, knobs[i].help, knobX[i], knobY, knobRadius));

    constexpr std::array<Entry, 3> switches{{
        {Parameter::bright, "Plus de brillance, surtout quand le Gain est bas."},
        {Parameter::mid, "Pousse les médiums, et un peu la saturation avec eux."},
        {Parameter::deep, "Des graves plus profonds et des aigus plus doux."},
    }};
    for (std::size_t i = 0; i < switches.size(); ++i)
        make<SceneSwitch>(state, switches[i].parameter, switches[i].help, pictures.ampOn(),
                          square({switchX[i], switchY}, 17));
    make<SceneSwitch>(
        state, Parameter::dirty,
        "Sature bien plus tôt et plus fort : crunch dès Gain 2, lead vers 5. Baisse OUTPUT avant.",
        pictures.ampOn(), square(dirty, 25));
    constexpr const char* standbyHelp =
        "En bas, l'ampli est en veille : il se tait. L'écho et la reverb finissent de sonner.";
    make<SceneSwitch>(state, Parameter::play, standbyHelp, pictures.ampOn(), square(standby, 25));
    make<SceneSwitch>(state, Parameter::play, standbyHelp, pictures.ampOn(), square(lamp, 14),
                      34.0f);
}

// ------------------------------------------------------------------------------------------------

namespace {

/// The microphone is dragged from side to side over the whole speaker.
class MicrophoneTravel final : public Knob {
public:
    MicrophoneTravel(State& state, const char* help)
        : Knob(state, Parameter::microphonePosition, help) {
        setSliderStyle(LinearHorizontal);
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        constexpr float reach = 10;
        setBounds(juce::Rectangle<float>(scene::cab::speaker.x - reach, scene::cab::speaker.y - 60,
                                         scene::cab::coneRadius + 2 * reach + 90, 170)
                      .toNearestInt());
    }
    void paint(juce::Graphics&) override {}

    void mouseDown(const juce::MouseEvent& event) override {
        // Held where it was taken: it follows the mouse, without jumping to it first.
        m_grip = placeOf(event) - static_cast<float>(getValue()) / 10;
        m_gesture = std::make_unique<ScopedDragNotification>(*this);
    }
    void mouseDrag(const juce::MouseEvent& event) override {
        setValue(static_cast<double>(std::clamp(placeOf(event) - m_grip, 0.0f, 1.0f) * 10),
                 juce::sendNotificationSync);
    }
    void mouseUp(const juce::MouseEvent&) override { m_gesture.reset(); }

private:
    /// 0 at the centre of the speaker, 1 at the edge of its cone.
    [[nodiscard]] float placeOf(const juce::MouseEvent& event) const {
        return (event.position.x + static_cast<float>(getX()) - scene::cab::speaker.x) /
               scene::cab::coneRadius;
    }

    float m_grip = 0.0f;
    std::unique_ptr<ScopedDragNotification> m_gesture;
};

} // namespace

CabView::CabView(PluginProcessor& processor, Pictures& pictures)
    : View(pictures.cabinet()), m_microphone(pictures.microphone()) {
    constexpr const char* help =
        "Fais glisser le micro. Au centre du haut-parleur : brillant. Au bord : doux et rond.";
    auto& travel = make<MicrophoneTravel>(processor.parameters(), help);
    auto& knob = make<Knob>(processor.parameters(), Parameter::microphonePosition, help);
    knob.setBounds(925, 402, 76, 76);
    showValue(knob);
    m_position = &travel;
    m_position->addListener(this);
}

CabView::~CabView() {
    m_position->removeListener(this);
}

void CabView::paint(juce::Graphics& graphics) {
    View::paint(graphics);

    // The wall is bright in places: the text needs a darker ground.
    graphics.setColour(Theme::night.withAlpha(0.62f));
    graphics.fillRoundedRectangle(36, 358, 250, 122, 8.0f);
    graphics.fillRoundedRectangle(838, 358, 250, 162, 8.0f);
    const auto write = [&](const juce::String& text, const juce::Font& font, float x, float y,
                           float width, juce::Colour colour, juce::Justification place) {
        graphics.setFont(font);
        graphics.setColour(juce::Colours::black.withAlpha(0.6f));
        graphics.drawFittedText(text, juce::Rectangle<float>(x, y + 1, width, 90).toNearestInt(),
                                place, 4);
        graphics.setColour(colour);
        graphics.drawFittedText(text, juce::Rectangle<float>(x, y, width, 90).toNearestInt(), place,
                                4);
    };
    const auto left = juce::Justification::topLeft;
    const auto middle = juce::Justification::centredTop;
    write(juce::String::fromUTF8("LE BAFFLE"), Theme::label(16), 52, 372, 220, Theme::white, left);
    write(juce::String::fromUTF8(
              "L'enceinte de l'ampli : un haut-parleur de 12 pouces dans une caisse ouverte à "
              "l'arrière. C'est lui qui donne le son rond et boisé."),
          Theme::text(14.5f), 52, 398, 218, Theme::white.withAlpha(0.92f), left);

    write("PLACE DU MICRO", Theme::label(14), 853, 372, 220, Theme::white, middle);
    const double position = m_position->getValue();
    write(juce::String::fromUTF8(position < 2    ? "Au centre : très brillant"
                                 : position < 4  ? "Près du centre : clair"
                                 : position <= 6 ? "Entre les deux : équilibré"
                                 : position <= 8 ? "Vers le bord : doux"
                                                 : "Au bord : rond et sombre"),
          Theme::text(14.5f), 853, 486, 220, Theme::white.withAlpha(0.92f), middle);
}

void CabView::paintOverChildren(juce::Graphics& graphics) {
    // The capsule of the microphone is at the point (70, 80) of its picture.
    const float x = scene::cab::speaker.x +
                    static_cast<float>(m_position->getValue()) / 10 * scene::cab::coneRadius;
    const float y = scene::cab::speaker.y + 6;

    // Its shadow on the cone, softer as it gets away from it.
    juce::Path shadow;
    shadow.addRoundedRectangle(-17.0f, -8.0f, 34.0f, 190.0f, 15.0f);
    shadow.applyTransform(juce::AffineTransform::rotation(-0.62f).translated(x + 22, y + 26));
    juce::DropShadow(juce::Colours::black.withAlpha(0.55f), 22, {0, 0})
        .drawForPath(graphics, shadow);

    graphics.setOpacity(1.0f);
    graphics.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    graphics.drawImage(m_microphone, {x - 70, y - 80, 240, 300});
}

// ------------------------------------------------------------------------------------------------

RackView::RackView(PluginProcessor& processor, Pictures& pictures)
    : View(pictures.rackOff()), m_processor(processor), m_on(pictures.rackOn()),
      m_tapLight(Pictures::glowFrom(pictures.rackOn(),
                                    square(scene::rack::echoTap, scene::rack::buttonHalf + 22))) {
    using namespace scene::rack;
    auto& state = processor.parameters();
    struct Entry {
        Parameter parameter;
        const char* help;
    };
    constexpr std::array<Entry, 8> echo{{
        {Parameter::echoTime,
         "Temps entre deux répétitions. Sur Tempo, il se cale sur le morceau."},
        {Parameter::echoFeedback, "Nombre de répétitions. À fond, l'écho ne s'arrête plus."},
        {Parameter::echoModulation,
         "Flottement de la bande : léger, il épaissit ; fort, il tangue."},
        {Parameter::echoMix, "Dose d'écho. Ta guitare garde son niveau jusqu'à 5."},
        {Parameter::echoDrive,
         "Saturation de la bande : des répétitions plus chaudes et plus sales."},
        {Parameter::echoBass, "Graves des répétitions."},
        {Parameter::echoTreble, "Aigus des répétitions. Baisse-les pour les placer derrière toi."},
        {Parameter::echoWidth, "Largeur en stéréo. À zéro si tu écoutes sur un seul haut-parleur."},
    }};
    for (std::size_t i = 0; i < echo.size(); ++i)
        showValue(make<SceneKnob>(state, echo[i].parameter, echo[i].help, echoKnobX[i % 4],
                                  echoKnobY[i / 4], smallKnobRadius));
    showValue(make<Selector>(state, Parameter::echoMode,
                             "Simple. Deux têtes : un rythme pointé. Ping-pong : gauche, droite.",
                             echoMode, -50.0f, 50.0f));
    make<SceneSwitch>(state, Parameter::echoSync,
                      "Libre : en millisecondes. Tempo : calé sur les notes du projet.",
                      pictures.rackOn(),
                      juce::Rectangle<float>(50, 26).withCentre({echoSync.x, echoSync.y}));
    make<SceneSwitch>(state, Parameter::echoOn, "Allume l'écho.", pictures.rackOn(),
                      square(echoPower, buttonHalf + 2), 20.0f);

    auto& tapButton = make<juce::ToggleButton>();
    tapButton.setBounds(square(echoTap, buttonHalf + 2).toNearestInt());
    tapButton.setAlpha(0.0f);
    tapButton.setTitle("Tap");
    tapButton.setTooltip(
        juce::String::fromUTF8("TAP  -  Tape le rythme ici : l'écho prend ton tempo."));
    tapButton.onStateChange = [this, &tapButton, wasDown = false]() mutable {
        if (tapButton.isDown() && !wasDown)
            tap();
        wasDown = tapButton.isDown();
    };

    showValue(make<Selector>(
        state, Parameter::spaceMode,
        "Room : petite pièce. Plate : dense. Hall : vaste. Shimmer : une octave flotte. "
        "Spring : les ressorts de l'ampli d'origine.",
        reverbMode, -reverbModeSpread, reverbModeSpread));
    constexpr std::array<Entry, 5> faders{{
        {Parameter::spacePreDelay, "Silence avant la reverb. Plus long, l'attaque reste nette."},
        {Parameter::spaceDecay, "Durée de la reverb."},
        {Parameter::spaceLowCut,
         "Coupe les graves de la reverb. Monte-le si ça devient brouillon."},
        {Parameter::spaceHighCut,
         "Coupe ses aigus. Bas, elle est sombre et discrète. Les ressorts n'en ont presque pas."},
        {Parameter::spaceMix, "Dose de reverb. Ta guitare garde son niveau jusqu'à 5."},
    }};
    for (std::size_t i = 0; i < faders.size(); ++i)
        showValue(
            make<Fader>(state, faders[i].parameter, faders[i].help, faderX[i], pictures.fader()));
    make<SceneSwitch>(state, Parameter::spaceOn,
                      "Allume la reverb. Éteinte, il n'y en a plus du tout.", pictures.rackOn(),
                      square(reverbPower, buttonHalf + 2), 20.0f);
}

float RackView::value(Parameter parameter) const {
    return m_processor.parameters().getRawParameterValue(spec(parameter).id)->load();
}

float RackView::echoMilliseconds() const {
    silverland::Panel panel;
    panel[Parameter::echoTime] = value(Parameter::echoTime);
    panel[Parameter::echoSync] = value(Parameter::echoSync);
    return panel.echo(m_processor.tempo()).milliseconds;
}

void RackView::tap() {
    const auto now = juce::Time::getMillisecondCounter();
    const auto gap = static_cast<float>(now - m_lastTap);
    m_lastTap = now;
    if (gap > silverland::TapeEcho::longest) {
        m_tapCount = 0; // a new rhythm begins
        return;
    }
    m_taps[static_cast<std::size_t>(m_tapCount++) % m_taps.size()] = gap;
    const auto count = std::min(static_cast<std::size_t>(m_tapCount), m_taps.size());
    float sum = 0.0f;
    for (std::size_t i = 0; i < count; ++i)
        sum += m_taps[i];

    const auto set = [this](Parameter parameter, float target) {
        auto* control = m_processor.parameters().getParameter(spec(parameter).id);
        control->beginChangeGesture();
        control->setValueNotifyingHost(control->convertTo0to1(target));
        control->endChangeGesture();
    };
    set(Parameter::echoSync, 0.0f);
    set(Parameter::echoTime, sum / static_cast<float>(count));
}

void RackView::refresh(const PluginProcessor::Levels& levels) {
    // A needle has weight: it needs a third of a second to get there.
    const float decibels = juce::Decibels::gainToDecibels(levels.echo, -60.0f) + 14; // 0 VU
    const float target =
        value(Parameter::echoOn) < 0.5f ? 0.0f : std::clamp((decibels + 20) / 23, 0.0f, 1.06f);
    const float next = m_needle + 0.22f * (target - m_needle);
    if (std::abs(next - m_needle) > 0.0004f) {
        m_needle = next;
        repaint(rectangleOf(scene::rack::vuMeter).toNearestInt());
    }

    juce::String shown;
    for (auto i = static_cast<std::size_t>(Parameter::echoOn);
         i <= static_cast<std::size_t>(Parameter::spaceMix); ++i)
        shown << value(static_cast<Parameter>(i)) << ' ';
    shown << m_processor.tempo();
    // The tap button beats with the echo.
    const bool isBeating = value(Parameter::echoOn) >= 0.5f;
    if (isBeating)
        repaint(square(scene::rack::echoTap, scene::rack::buttonHalf + 22).toNearestInt());
    if (shown != m_shown) {
        m_shown = shown;
        repaint(rectangleOf(scene::rack::vuMeter).toNearestInt());
        repaint(rectangleOf(scene::rack::echoDisplay).toNearestInt());
        repaint(rectangleOf(scene::rack::reverbDisplay).toNearestInt());
        repaint(square(scene::rack::echoTap, scene::rack::buttonHalf + 22).toNearestInt());
    }
}

void RackView::paint(juce::Graphics& graphics) {
    View::paint(graphics);
    const bool isEchoOn = value(Parameter::echoOn) >= 0.5f;
    if (isEchoOn) {
        Pictures::drawPart(graphics, m_on, rectangleOf(scene::rack::vuMeter).expanded(6));
        const float period = std::max(echoMilliseconds(), 1.0f);
        const auto phase = static_cast<float>(
            std::fmod(juce::Time::getMillisecondCounterHiRes(), static_cast<double>(period)) /
            static_cast<double>(period));
        graphics.setOpacity(std::max(0.0f, 1 - 1.6f * phase));
        graphics.drawImage(m_tapLight, square(scene::rack::echoTap, scene::rack::buttonHalf + 22));
    }
    paintMeter(graphics);
    paintEchoDisplay(graphics);
    paintReverbDisplay(graphics);
}

void RackView::paintMeter(juce::Graphics& graphics) const {
    const juce::Graphics::ScopedSaveState scope(graphics);
    const auto area = rectangleOf(scene::rack::vuMeter).reduced(5);
    graphics.reduceClipRegion(area.toNearestInt());
    const auto pivot = juce::Point<float>(area.getCentreX(), area.getBottom() + 34);
    const float radius = 118;
    const juce::Colour ink(0xff1d1a14);
    const juce::Colour hot(0xffb3261b);
    const auto angleOf = [](float share) { return (share - 0.5f) * 1.42f; };

    const auto arc = [&](float from, float to, juce::Colour colour, float thickness) {
        juce::Path path;
        path.addCentredArc(pivot.x, pivot.y, radius, radius, 0, angleOf(from), angleOf(to), true);
        graphics.setColour(colour);
        graphics.strokePath(path, juce::PathStrokeType(thickness));
    };
    constexpr float zero = 20.0f / 23;
    arc(0, zero, ink, 1.4f);
    arc(zero, 1, hot, 5.0f);
    graphics.setFont(Theme::label(10.5f));
    for (const int decibels : {-20, -10, -7, -5, -3, -1, 0, 1, 2, 3}) {
        const float share = (static_cast<float>(decibels) + 20) / 23;
        const float angle = angleOf(share);
        graphics.setColour(decibels >= 0 ? hot : ink);
        graphics.drawLine({pivot.getPointOnCircumference(radius, angle),
                           pivot.getPointOnCircumference(radius + 7, angle)},
                          1.4f);
        if (decibels == -1 || decibels == 1 || decibels == 2)
            continue;
        graphics.drawText(juce::String(std::abs(decibels)),
                          juce::Rectangle<float>(24, 12).withCentre(
                              pivot.getPointOnCircumference(radius + 14, angle)),
                          juce::Justification::centred, false);
    }
    graphics.setColour(ink.withAlpha(0.8f));
    graphics.setFont(Theme::label(17));
    graphics.drawText("VU", area.withTrimmedTop(62).withHeight(20), juce::Justification::centred);

    const float angle = angleOf(m_needle);
    const juce::Line<float> needle(pivot, pivot.getPointOnCircumference(radius + 3, angle));
    graphics.setColour(juce::Colours::black.withAlpha(0.22f));
    graphics.drawLine({needle.getStart().translated(3, 4), needle.getEnd().translated(3, 4)}, 2.4f);
    graphics.setColour(juce::Colour(0xff15120d));
    graphics.drawLine(needle, 1.8f);
}

void RackView::paintEchoDisplay(juce::Graphics& graphics) const {
    const auto area = rectangleOf(scene::rack::echoDisplay).reduced(16, 11);
    const bool isOn = value(Parameter::echoOn) >= 0.5f;
    const auto colour = Theme::ice.withAlpha(isOn ? 1.0f : 0.32f);
    const double tempo = m_processor.tempo();
    const float milliseconds = echoMilliseconds();

    auto upper = area;
    const auto lower = upper.removeFromBottom(area.getHeight() / 2 - 2);
    graphics.setColour(colour.withMultipliedAlpha(0.75f));
    graphics.setFont(Theme::label(11));
    graphics.drawText("TEMPS", upper, juce::Justification::centredLeft);
    graphics.drawText("NOTE", lower, juce::Justification::centredLeft);
    graphics.setColour(colour);
    graphics.setFont(Theme::label(25));
    graphics.drawText(juce::String(juce::roundToInt(milliseconds)) + " ms", upper,
                      juce::Justification::centredRight);
    graphics.setFont(Theme::label(16));
    graphics.drawText(tempo > 0 ? juce::String(silverland::closestNote(milliseconds, tempo).name) +
                                      juce::String::fromUTF8("  à  ") +
                                      juce::String(juce::roundToInt(tempo))
                                : juce::String("-"),
                      lower, juce::Justification::centredRight);
}

void RackView::paintReverbDisplay(juce::Graphics& graphics) const {
    auto area = rectangleOf(scene::rack::reverbDisplay).reduced(16, 11);
    const bool isOn = value(Parameter::spaceOn) >= 0.5f;
    const auto colour = Theme::ice.withAlpha(isOn ? 1.0f : 0.32f);

    const auto mode = static_cast<std::size_t>(
        std::clamp(juce::roundToInt(value(Parameter::spaceMode)), 0,
                   static_cast<int>(silverland::spaceModeNames.size()) - 1));
    graphics.setColour(colour);
    graphics.setFont(Theme::label(23));
    graphics.drawText(juce::String(silverland::spaceModeNames[mode]).toUpperCase(),
                      area.removeFromTop(29), juce::Justification::centredLeft);
    area.removeFromTop(4);

    const float decay = value(Parameter::spaceDecay);
    const std::array<std::tuple<const char*, Parameter, juce::String>, 5> rows{{
        {"Pré-délai", Parameter::spacePreDelay,
         juce::String(juce::roundToInt(value(Parameter::spacePreDelay))) + " ms"},
        {"Durée", Parameter::spaceDecay, juce::String(decay, 1) + " s"},
        {"Graves", Parameter::spaceLowCut,
         juce::String(juce::roundToInt(value(Parameter::spaceLowCut))) + " Hz"},
        {"Aigus", Parameter::spaceHighCut,
         juce::String(value(Parameter::spaceHighCut) / 1000, 1) + " kHz"},
        {"Mix", Parameter::spaceMix, juce::String(value(Parameter::spaceMix), 1)},
    }};
    const float height = area.getHeight() / static_cast<float>(rows.size());
    graphics.setFont(Theme::text(12.5f, true));
    for (const auto& [name, parameter, text] : rows) {
        auto line = area.removeFromTop(height);
        graphics.setColour(colour.withMultipliedAlpha(0.75f));
        graphics.drawText(juce::String::fromUTF8(name), line.removeFromLeft(56),
                          juce::Justification::centredLeft);
        graphics.setColour(colour);
        graphics.drawText(text, line.removeFromRight(52), juce::Justification::centredRight);
        const auto bar = line.reduced(4, height / 2 - 2.5f);
        graphics.setColour(colour.withMultipliedAlpha(0.22f));
        graphics.fillRect(bar);
        graphics.setColour(colour);
        const float share = m_processor.parameters().getParameter(spec(parameter).id)->getValue();
        graphics.fillRect(bar.withWidth(bar.getWidth() * share));
    }
}
