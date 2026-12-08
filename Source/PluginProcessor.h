#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Params.h"
#include "DSP/SynthEngine.h"
#include "DSP/Arpeggiator.h"
#include "DSP/Effects.h"
#include "UndoHistory.h"

namespace tmt
{
/** Lock-free ring of recent output samples for the oscilloscope. */
struct ScopeBuffer
{
    static constexpr int kSize = 4096;
    float data[kSize] {};
    std::atomic<int> writePos { 0 };

    void push (const float* l, const float* r, int n) noexcept
    {
        int w = writePos.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) { data[w] = 0.5f * (l[i] + r[i]); w = (w + 1) & (kSize - 1); }
        writePos.store (w, std::memory_order_release);
    }
    void copyLatest (float* dest, int n) const noexcept
    {
        int w = writePos.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i) dest[i] = data[(w - n + i + kSize) & (kSize - 1)];
    }
};

class TransmuteProcessor : public juce::AudioProcessor,
                           private juce::AudioProcessorValueTreeState::Listener,
                           private juce::AsyncUpdater
{
public:
    TransmuteProcessor();
    ~TransmuteProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "GranularLogic"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int index) override { loadPreset (index); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    void loadPreset (int index);
    static constexpr double kMaxSampleSeconds = 300.0;   // 5 minutes
    bool loadSample (int source, const juce::File& file, bool* wasTrimmed = nullptr);
    void useBuiltinSample (int source);
    std::shared_ptr<const SampleData> getSampleForUI (int source) const;

    juce::String getMacroName (int m) const;
    int getPresetChangeCounter() const noexcept { return presetCounter.load(); }
    int getSampleChangeCounter() const noexcept { return sampleCounter.load(); }
    int getActiveVoices() const noexcept { return activeVoices.load(); }
    void flushPendingTypeSync() { handleUpdateNowIfNeeded(); }
    float getPlayhead (int s) const noexcept { return playheads[s].load (std::memory_order_relaxed); }

    /** Estimated memory held by this plug-in instance (synth engine, effects buffers and all loaded samples). */
    size_t getMemoryUsageBytes() const;

    juce::AudioProcessorValueTreeState apvts;
    ScopeBuffer scope;
    UndoHistory undo;   // declared after apvts so it detaches before the parameters go away

private:
    void cacheParameterPointers();

    // keeps the sample start when switching a source between Granular / Sampler / Granular Sample
    void parameterChanged (const juce::String& id, float newValue) override;
    void handleAsyncUpdate() override;
    void syncTypeMemory();
    std::atomic<int> lastSourceType[kNumSources] { -1, -1, -1, -1 };
    void updateParams (double bpm);
    void setSampleInternal (int s, std::shared_ptr<SampleData> sd);

    SynthEngine engine;
    Arpeggiator arp;
    Effects fx;
    SynthParams synthParams;
    FxParams fxParams;
    Arpeggiator::Params arpParams;
    juce::MidiBuffer arpOut;
    juce::AudioBuffer<float> monoScratch;
    bool lastArpOn = false;
    float masterGainSmoothed = 0.7f;

    // sample hand-over (message thread -> audio thread)
    std::shared_ptr<SampleData> builtin;
    std::shared_ptr<SampleData> activeSamples[kNumSources];
    std::shared_ptr<SampleData> pendingSamples[kNumSources];
    bool pendingFlags[kNumSources] {};
    mutable juce::SpinLock sampleLock;
    std::shared_ptr<SampleData> uiSamples[kNumSources];
    mutable juce::CriticalSection uiLock;
    juce::String samplePaths[kNumSources];
    juce::AudioFormatManager formatManager;

    juce::String macroNames[kNumMacros];
    int currentPreset = 0;
    std::atomic<int> presetCounter { 0 }, sampleCounter { 0 }, activeVoices { 0 };
    std::atomic<float> playheads[kNumSources] { -1.0f, -1.0f, -1.0f, -1.0f };

    struct Ptrs
    {
        struct Src { std::atomic<float> *on, *type, *level, *pan, *coarse, *fine, *timbre, *color, *spread, *unison, *width, *start, *end, *loop, *reverse, *speed, *spitch, *sfine, *smpfollow, *gsfollow; } src[kNumSources];
        std::atomic<float> *morphOn, *morphX, *morphY;
        struct Flt { std::atomic<float> *type, *cutoff, *reso, *drive, *env, *key; } flt[2];
        std::atomic<float>* routing;
        struct Env { std::atomic<float> *a, *d, *s, *r; } env[3];
        std::atomic<float>* ampVel;
        struct Lfo { std::atomic<float> *rate, *shape, *sync, *div, *retrig; } lfo[kNumLfos];
        struct Mod { std::atomic<float> *src, *dst, *amt; } mod[kNumModSlots];
        std::atomic<float>* macro[kNumMacros];
        std::atomic<float> *perfX, *perfY;
        std::atomic<float> *arpOn, *arpMode, *arpRate, *arpOct, *arpGate, *arpSwing, *arpLatch;
        std::atomic<float> *distOn, *distDrive, *distMix, *choOn, *choRate, *choDepth, *choMix,
                           *dlyOn, *dlyDiv, *dlyFb, *dlyMix, *dlyPP, *revOn, *revSize, *revDamp, *revMix;
        std::atomic<float> *voiceMode, *glide, *bend, *master;
    } ptr {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransmuteProcessor)
};
}
