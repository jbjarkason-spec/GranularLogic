#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
#include <deque>

namespace tmt
{
/** Undo/redo for everything the user does in the editor.

    Steps are built from parameter *gestures* (a knob drag, a combo pick, a pad move, a marker drag),
    so a whole drag is one step and host automation playback - which sends no gestures - never fills
    the history. Preset loads are recorded as snapshot steps, including extra state supplied by the
    owner (macro names, current preset). Message-thread only. */
class UndoHistory : private juce::AudioProcessorParameter::Listener
{
public:
    struct Meta
    {
        juce::StringArray macroNames;
        int preset = 0;
    };

    std::function<Meta()> getMeta;
    std::function<void (const Meta&)> setMeta;

    static constexpr size_t kMaxSteps = 100;

    ~UndoHistory() override { detach(); }

    void attach (juce::AudioProcessor& p)
    {
        params = p.getParameters();
        for (auto* prm : params) prm->addListener (this);
    }

    void detach()
    {
        for (auto* prm : params) prm->removeListener (this);
        params.clear();
    }

    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }
    juce::String getUndoName() const { return canUndo() ? undoStack.back().name : juce::String(); }
    juce::String getRedoName() const { return canRedo() ? redoStack.back().name : juce::String(); }
    int getChangeCounter() const noexcept { return changeCounter; }

    void undo()
    {
        if (! canUndo() || ! isMessageThread()) return;
        auto step = std::move (undoStack.back());
        undoStack.pop_back();
        apply (step, true);
        redoStack.push_back (std::move (step));
        ++changeCounter;
    }

    void redo()
    {
        if (! canRedo() || ! isMessageThread()) return;
        auto step = std::move (redoStack.back());
        redoStack.pop_back();
        apply (step, false);
        undoStack.push_back (std::move (step));
        ++changeCounter;
    }

    /** Wrap a bulk change (e.g. loading a preset) so it becomes a single undo step. */
    void clear() { undoStack.clear(); redoStack.clear(); pending.clear(); openGestures = 0; ++changeCounter; }

    void beginSnapshot (const juce::String& name)
    {
        if (params.isEmpty() || ! isMessageThread()) return;
        snapshotName = name;
        snapshotBefore = captureAll();
        snapshotMetaBefore = getMeta ? getMeta() : Meta();
        inSnapshot = true;
    }

    void endSnapshot()
    {
        if (! inSnapshot) return;
        inSnapshot = false;
        Step step;
        step.name = snapshotName;
        const auto after = captureAll();
        for (size_t i = 0; i < after.size(); ++i)
            if (std::abs (after[i] - snapshotBefore[i]) > 1.0e-6f)
                step.params.push_back ({ (int) i, snapshotBefore[i], after[i] });
        step.hasMeta = true;
        step.metaBefore = snapshotMetaBefore;
        step.metaAfter = getMeta ? getMeta() : Meta();
        push (std::move (step));
    }

private:
    struct ParamChange { int index; float before, after; };
    struct Step
    {
        juce::String name;
        std::vector<ParamChange> params;
        bool hasMeta = false;
        Meta metaBefore, metaAfter;
    };

    static bool isMessageThread()
    {
        auto* mm = juce::MessageManager::getInstanceWithoutCreating();
        return mm != nullptr && mm->isThisTheMessageThread();
    }

    std::vector<float> captureAll() const
    {
        std::vector<float> v;
        v.reserve ((size_t) params.size());
        for (auto* p : params) v.push_back (p->getValue());
        return v;
    }

    void apply (const Step& step, bool toBefore)
    {
        applying = true;
        for (const auto& c : step.params)
            if (auto* p = params[c.index])
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (toBefore ? c.before : c.after);
                p->endChangeGesture();
            }
        if (step.hasMeta && setMeta) setMeta (toBefore ? step.metaBefore : step.metaAfter);
        applying = false;
    }

    void push (Step step)
    {
        if (step.params.empty() && ! step.hasMeta) return;
        undoStack.push_back (std::move (step));
        while (undoStack.size() > kMaxSteps) undoStack.pop_front();
        redoStack.clear();
        ++changeCounter;
    }

    // juce::AudioProcessorParameter::Listener
    void parameterValueChanged (int, float) override {}

    void parameterGestureChanged (int index, bool starting) override
    {
        if (applying || inSnapshot || ! isMessageThread()) return;
        if (starting)
        {
            if (openGestures == 0) pending.clear();
            ++openGestures;
            if (pending.find (index) == pending.end() && juce::isPositiveAndBelow (index, params.size()))
                pending[index] = params[index]->getValue();
            return;
        }

        openGestures = std::max (0, openGestures - 1);
        if (openGestures > 0) return;

        Step step;
        for (const auto& [idx, before] : pending)
        {
            const float after = params[idx]->getValue();
            if (std::abs (after - before) > 1.0e-6f) step.params.push_back ({ idx, before, after });
        }
        if (! step.params.empty())
        {
            const auto* first = params[step.params.front().index];
            step.name = step.params.size() == 1 ? first->getName (40) : first->getName (40) + " and more";
        }
        pending.clear();
        push (std::move (step));
    }

    juce::Array<juce::AudioProcessorParameter*> params;
    std::deque<Step> undoStack, redoStack;
    std::map<int, float> pending;
    int openGestures = 0, changeCounter = 0;
    bool applying = false, inSnapshot = false;
    juce::String snapshotName;
    std::vector<float> snapshotBefore;
    Meta snapshotMetaBefore;
};
}
