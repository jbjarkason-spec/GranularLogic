#include "PluginEditor.h"
#include "UI/Pages.h"
#include "UI/AdvancedPage.h"
#include "Presets.h"
#include "UI/WaveView.h"

namespace tmt
{
static constexpr int kHeaderH = 58;

/** Round arrow button for undo (left) / redo (right). */
class ArrowButton : public juce::Button
{
public:
    ArrowButton (bool isRedo) : juce::Button (isRedo ? "Redo" : "Undo"), redo (isRedo) {}
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (down ? Pal::panelHi.brighter (0.2f) : (over && isEnabled() ? Pal::panelHi.brighter (0.1f) : Pal::panelHi));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (Pal::outline);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        const auto col = isEnabled() ? Pal::pink : Pal::dim.withAlpha (0.4f);
        const float cx = r.getCentreX() + 1.0f, cy = r.getCentreY() + 1.0f, rad = r.getHeight() * 0.25f;
        juce::Path arc;   // from 9 o'clock, over the top, round to about 4 o'clock
        arc.addCentredArc (cx, cy, rad, rad, 0.0f, -juce::MathConstants<float>::halfPi, 2.1f, true);
        juce::Path head;  // arrowhead at 9 o'clock pointing down (the way an undo arrow returns)
        const float hx = cx - rad;
        head.addTriangle (hx - 4.0f, cy - 1.5f, hx + 4.0f, cy - 1.5f, hx, cy + 4.5f);
        auto t = redo ? juce::AffineTransform::scale (-1.0f, 1.0f, r.getCentreX(), cy) : juce::AffineTransform();
        g.setColour (col);
        g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), t);
        g.fillPath (head, t);
    }
private:
    bool redo;
};

TransmuteEditor::TransmuteEditor (TransmuteProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{

    perform   = std::make_unique<PerformPage> (p);
    sources   = std::make_unique<SourcesPage> (p);
    filterEnv = std::make_unique<FilterEnvPage> (p);
    modPage   = std::make_unique<ModPage> (p);
    arpFx     = std::make_unique<ArpFxPage> (p);
    advanced  = std::make_unique<AdvancedPage> (p);
    pages = { perform.get(), advanced.get(), sources.get(), filterEnv.get(), modPage.get(), arpFx.get() };
    for (auto* pg : pages) addChildComponent (pg);

    const char* names[] = { "PERFORM", "ADVANCED", "SOURCES", "FILTER / ENV", "MOD", "ARP / FX" };
    for (int i = 0; i < 6; ++i)
    {
        auto& t = tabs[(size_t) i];
        t.setButtonText (names[i]);
        t.setClickingTogglesState (false);
        t.getProperties().set ("tab", true);
        t.onClick = [this, i] { showPage (i); };
        addAndMakeVisible (t);
    }

    // preset selector, grouped by category
    const auto& presets = getFactoryPresets();
    juce::String lastCat;
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        if (presets[(size_t) i].category != lastCat)
        {
            lastCat = presets[(size_t) i].category;
            presetBox.addSectionHeading (lastCat);
        }
        presetBox.addItem (presets[(size_t) i].name, i + 1);
    }
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0 && id - 1 != proc.getCurrentProgram()) proc.loadPreset (id - 1);
    };
    addAndMakeVisible (presetBox);

    prevBtn.onClick = [this] { stepPreset (-1); };
    nextBtn.onClick = [this] { stepPreset (1); };
    addAndMakeVisible (prevBtn);
    addAndMakeVisible (nextBtn);

    master = std::make_unique<Knob> (p.apvts, "master", "Master", Pal::accent, false);
    addAndMakeVisible (*master);

    undoBtn = std::make_unique<ArrowButton> (false);
    redoBtn = std::make_unique<ArrowButton> (true);
    undoBtn->onClick = [this] { proc.undo.undo(); refreshUndoButtons(); };
    redoBtn->onClick = [this] { proc.undo.redo(); refreshUndoButtons(); };
    addAndMakeVisible (*undoBtn);
    addAndMakeVisible (*redoBtn);
    setWantsKeyboardFocus (true);

    memLabel.setFont (uiFont (11.0f));
    memLabel.setColour (juce::Label::textColourId, Pal::dim);
    memLabel.setJustificationType (juce::Justification::centredRight);
    memLabel.setTooltip ("Memory used by this GranularLogic instance: synth engine, effect buffers and all loaded samples");
    addAndMakeVisible (memLabel);

    setLookAndFeel (&look);   // after all children exist, so every widget picks it up
    setSize (1180, 760);
    showPage (0);
    refreshPresetUI();
    refreshUndoButtons();
    timerCallback();
    startTimerHz (15);
}

TransmuteEditor::~TransmuteEditor()
{
    setLookAndFeel (nullptr);
}

void TransmuteEditor::showPage (int index)
{
    currentPage = index;
    for (int i = 0; i < 6; ++i)
    {
        pages[(size_t) i]->setVisible (i == index);
        tabs[(size_t) i].setToggleState (i == index, juce::dontSendNotification);
    }
}

void TransmuteEditor::stepPreset (int delta)
{
    const int n = proc.getNumPrograms();
    proc.loadPreset ((proc.getCurrentProgram() + delta + n) % n);
}

void TransmuteEditor::refreshPresetUI()
{
    lastPresetCounter = proc.getPresetChangeCounter();
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    perform->refresh();
    modPage->refresh();
    advanced->refresh();
}

void TransmuteEditor::refreshUndoButtons()
{
    lastUndoCounter = proc.undo.getChangeCounter();
    undoBtn->setEnabled (proc.undo.canUndo());
    redoBtn->setEnabled (proc.undo.canRedo());
    undoBtn->setTooltip (proc.undo.canUndo() ? "Undo " + proc.undo.getUndoName() + "  (Ctrl+Z)" : "Nothing to undo");
    redoBtn->setTooltip (proc.undo.canRedo() ? "Redo " + proc.undo.getRedoName() + "  (Ctrl+Y)" : "Nothing to redo");
}

bool TransmuteEditor::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    const bool cmd = mods.isCommandDown() || mods.isCtrlDown();
    const int code = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) key.getKeyCode());
    if (cmd && code == 'z' && ! mods.isShiftDown()) { proc.undo.undo(); refreshUndoButtons(); return true; }
    if (cmd && (code == 'y' || (code == 'z' && mods.isShiftDown()))) { proc.undo.redo(); refreshUndoButtons(); return true; }
    return false;
}

void TransmuteEditor::timerCallback()
{
    if (proc.undo.getChangeCounter() != lastUndoCounter)
        refreshUndoButtons();
    if (memTick++ % 8 == 0)
        memLabel.setText ("MEM " + formatBytes ((double) proc.getMemoryUsageBytes()), juce::dontSendNotification);

    if (proc.getPresetChangeCounter() != lastPresetCounter)
        refreshPresetUI();
}

void TransmuteEditor::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg);

    auto header = getLocalBounds().removeFromTop (kHeaderH);
    g.setGradientFill (juce::ColourGradient (Pal::panel.brighter (0.05f), 0, 0, Pal::bg, 0, (float) kHeaderH, false));
    g.fillRect (header);
    g.setColour (Pal::outline);
    g.drawHorizontalLine (kHeaderH - 1, 0.0f, (float) getWidth());

    // logo: four coloured facets + wordmark
    const float lx = 18.0f, ly = 15.0f, ls = 28.0f;
    juce::Path diamond;
    diamond.addTriangle (lx + ls * 0.5f, ly, lx + ls, ly + ls * 0.5f, lx + ls * 0.5f, ly + ls * 0.5f);
    for (int i = 0; i < 4; ++i)
    {
        g.setColour (Pal::forSource (i));
        g.fillPath (diamond, juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi * (float) i, lx + ls * 0.5f, ly + ls * 0.5f));
    }
    g.setColour (Pal::text);
    g.setFont (uiFont (18.0f, true));
    g.drawText ("GRANULARLOGIC", 56, 0, 190, kHeaderH, juce::Justification::centredLeft);
    g.setColour (Pal::dim);
    g.setFont (uiFont (10.5f));
    g.drawText ("MORPHING SYNTHESIZER", 58, 36, 170, 14, juce::Justification::centredLeft);
}

void TransmuteEditor::resized()
{
    auto r = getLocalBounds();
    auto header = r.removeFromTop (kHeaderH).reduced (10, 0);
    header.removeFromLeft (232);

    master->setBounds (header.removeFromRight (64).withTrimmedTop (2));
    header.removeFromRight (10);
    auto presetArea = header.removeFromRight (232).withSizeKeepingCentre (232, 28);
    prevBtn.setBounds (presetArea.removeFromLeft (28));
    nextBtn.setBounds (presetArea.removeFromRight (28));
    presetBox.setBounds (presetArea.reduced (4, 0));
    header.removeFromRight (8);
    auto undoArea = header.removeFromRight (62).withSizeKeepingCentre (62, 28);
    undoBtn->setBounds (undoArea.removeFromLeft (29));
    redoBtn->setBounds (undoArea.removeFromRight (29));
    header.removeFromRight (6);
    memLabel.setBounds (header.removeFromRight (80).withSizeKeepingCentre (80, 20));
    header.removeFromRight (6);

    const int tw = std::min (120, header.getWidth() / 6);
    auto tabArea = header.withSizeKeepingCentre (tw * 6, 32);
    for (auto& t : tabs) t.setBounds (tabArea.removeFromLeft (tw).reduced (2, 0));

    for (auto* pg : pages) pg->setBounds (r);
}
}
