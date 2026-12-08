#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/Widgets.h"

namespace tmt
{
class PerformPage; class SourcesPage; class FilterEnvPage; class ModPage; class ArpFxPage; class AdvancedPage;

class TransmuteEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit TransmuteEditor (TransmuteProcessor&);
    ~TransmuteEditor() override;

    void paint (juce::Graphics&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void resized() override;

    void showPage (int index);

private:
    void timerCallback() override;
    void refreshPresetUI();
    void stepPreset (int delta);

    TransmuteProcessor& proc;
    TMLook look;
    juce::TooltipWindow tooltips { this, 600 };

    std::unique_ptr<PerformPage> perform;
    std::unique_ptr<SourcesPage> sources;
    std::unique_ptr<FilterEnvPage> filterEnv;
    std::unique_ptr<ModPage> modPage;
    std::unique_ptr<ArpFxPage> arpFx;
    std::unique_ptr<AdvancedPage> advanced;
    std::array<juce::Component*, 6> pages {};
    std::array<juce::TextButton, 6> tabs;

    juce::ComboBox presetBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" };
    std::unique_ptr<Knob> master;
    juce::Label memLabel;
    std::unique_ptr<juce::Button> undoBtn, redoBtn;
    int lastUndoCounter = -1;
    void refreshUndoButtons();
    int memTick = 0;
    int lastPresetCounter = -1;
    int currentPage = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransmuteEditor)
};
}
