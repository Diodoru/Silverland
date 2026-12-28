#include "PluginEditor.h"

#include "SceneLayout.h"

#include <algorithm>

namespace {

constexpr int refreshRate = 30;
constexpr int helpHeight = 26;
constexpr float smallestScale = 0.7f;
constexpr float largestScale = 1.75f;

int widthAt(float scale) {
    return juce::roundToInt(scale * static_cast<float>(scene::width));
}
int heightAt(float scale) {
    return juce::roundToInt(scale * static_cast<float>(scene::height));
}

} // namespace

class PluginEditor::HelpLine final : public juce::Component {
public:
    HelpLine() {
        setInterceptsMouseClicks(false, false);
        setBounds(0, scene::height - helpHeight, scene::width, helpHeight);
    }

    void refresh(const juce::Component& stage) {
        juce::String text;
        auto* component =
            juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
        if (component != nullptr && stage.isParentOf(component))
            for (; component != nullptr && text.isEmpty();
                 component = component->getParentComponent())
                if (auto* client = dynamic_cast<juce::TooltipClient*>(component))
                    text = client->getTooltip();
        if (text == m_text)
            return;
        m_text = text;
        repaint();
    }

    void paint(juce::Graphics& graphics) override {
        graphics.fillAll(juce::Colours::black.withAlpha(0.82f));
        const auto area = getLocalBounds().reduced(16, 0);
        graphics.setFont(Theme::text(13.5f));
        graphics.setColour(Theme::white.withAlpha(0.9f));
        graphics.drawText(m_text.isNotEmpty() ? m_text
                                              : juce::String::fromUTF8(
                                                    "Passe la souris sur une commande pour savoir "
                                                    "ce qu'elle fait."),
                          area.withTrimmedRight(130), juce::Justification::centredLeft);
        graphics.setColour(Theme::white.withAlpha(0.45f));
        graphics.drawText("Silverland " JucePlugin_VersionString, area.withTrimmedRight(14),
                          juce::Justification::centredRight);
    }

private:
    juce::String m_text;
};

PluginEditor::PluginEditor(PluginProcessor& processor)
    : AudioProcessorEditor(processor), m_processor(processor), m_header(processor),
      m_help(std::make_unique<HelpLine>()), m_guide(processor), m_tuner(processor) {
    setLookAndFeel(&m_theme);
    setOpaque(true);
    addAndMakeVisible(m_stage);
    m_stage.setBounds(0, 0, scene::width, scene::height);

    // Where the focus goes when a question closes. Otherwise it would go to the first switch of the
    // page, and the next press of Return would flip it.
    m_stage.setWantsKeyboardFocus(true);
    m_stage.addAndMakeVisible(m_header);
    m_stage.addAndMakeVisible(*m_help);
    m_stage.addChildComponent(m_guide);
    m_stage.addChildComponent(m_tuner);
    m_stage.addChildComponent(m_question);

    m_header.onPage = [this](int page) { showPage(page); };
    m_header.onGuide = [this] { showGuide(); };
    m_header.onTuner = [this] { showTuner(); };
    m_guide.onSoundCard = [this] { m_header.followSoundCard(); };
    m_header.onSaveAs = [this] { askWhereToSave(); };
    m_header.onRemove = [this] { askToRemove(); };
    m_header.onError = [this](const juce::String& text) {
        m_question.tell(juce::String::fromUTF8("Ça n'a pas marché"), text);
    };
    showPage(1);

    // Read first: setting the limits already resizes the window.
    const int saved = processor.editorWidth.load();
    setResizable(true, true);
    setResizeLimits(widthAt(smallestScale), heightAt(smallestScale), widthAt(largestScale),
                    heightAt(largestScale));
    getConstrainer()->setFixedAspectRatio(static_cast<double>(scene::width) / scene::height);
    const float scale = saved > 0 ? std::clamp(static_cast<float>(saved) / scene::width,
                                               smallestScale, largestScale)
                                  : 1.0f;
    setSize(widthAt(scale), heightAt(scale));
    startTimerHz(refreshRate);
}

PluginEditor::~PluginEditor() {
    setLookAndFeel(nullptr);
}

void PluginEditor::resized() {
    m_stage.setTransform(juce::AffineTransform::scale(static_cast<float>(getWidth()) /
                                                      static_cast<float>(scene::width)));
    m_processor.editorWidth = getWidth();
}

void PluginEditor::paint(juce::Graphics& graphics) {
    graphics.fillAll(Theme::night);
}

void PluginEditor::showPage(int page) {
    m_page = page;
    auto& view = m_views[static_cast<std::size_t>(page)];
    if (view == nullptr) {
        // Built at the first visit, with its pictures.
        if (page == 0)
            view = std::make_unique<PedalView>(m_processor, *m_pictures);
        else if (page == 1)
            view = std::make_unique<AmpView>(m_processor, *m_pictures);
        else if (page == 2)
            view = std::make_unique<CabView>(m_processor, *m_pictures);
        else
            view = std::make_unique<RackView>(m_processor, *m_pictures);
        m_stage.addChildComponent(*view, 0);
    }
    for (int i = 0; i < Header::pageCount; ++i)
        if (m_views[static_cast<std::size_t>(i)] != nullptr)
            m_views[static_cast<std::size_t>(i)]->setVisible(i == page);
    m_header.showPage(page);
}

void PluginEditor::showGuide() {
    m_guide.setVisible(true);
    m_guide.toFront(true);
    m_help->toFront(false); // over the veil, which would hide it
}

void PluginEditor::showTuner() {
    m_tuner.setVisible(true);
    m_tuner.toFront(true);
    m_help->toFront(false);
}

void PluginEditor::timerCallback() {
    const auto levels = m_processor.takeLevels();
    m_header.refresh(levels);
    m_views[static_cast<std::size_t>(m_page)]->refresh(levels);
    m_help->refresh(m_stage);
    if (m_guide.isVisible())
        m_guide.refresh(levels);
    if (m_tuner.isVisible())
        m_tuner.refresh();
}

void PluginEditor::askWhereToSave() {
    auto& presets = m_processor.presets();
    m_question.askName(
        "ENREGISTRER CE SON",
        presets.canChangeCurrent() ? presets.currentName()
                                   : presets.currentName() + juce::String::fromUTF8(" (à moi)"),
        [this](const juce::String& name) {
            if (!m_processor.presets().exists(name) || PresetLibrary::isFactoryName(name)) {
                saveAs(name);
                return;
            }
            m_question.confirm(juce::String::fromUTF8("CE NOM EXISTE DÉJÀ"),
                               juce::String::fromUTF8("Remplacer « ") + name +
                                   juce::String::fromUTF8(" » par ce que tu entends ?"),
                               "Remplacer", [this, name] { saveAs(name); });
        });
}

void PluginEditor::saveAs(const juce::String& name) {
    if (const auto result = m_processor.presets().saveAs(name); result.failed())
        m_question.tell(juce::String::fromUTF8("Ça n'a pas marché"), result.getErrorMessage());
}

void PluginEditor::askToRemove() {
    m_question.confirm("SUPPRIMER CE SON ?",
                       juce::String::fromUTF8("« ") + m_processor.presets().currentName() +
                           juce::String::fromUTF8(" » ira dans la corbeille de Windows."),
                       "Supprimer", [this] {
                           if (const auto result = m_processor.presets().remove(); result.failed())
                               m_question.tell(juce::String::fromUTF8("Ça n'a pas marché"),
                                               result.getErrorMessage());
                       });
}
