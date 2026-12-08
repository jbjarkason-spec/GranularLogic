#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include "../Params.h"
#include "Common.h"
#include "Envelope.h"
#include "Filter.h"
#include "Sources.h"

namespace tmt
{
//==============================================================================
struct SourceParams  { bool on = false; int type = 0; float level = 0.8f, pan = 0, coarse = 0, fine = 0, timbre = 0.5f, color = 0.5f, spread = 0.1f, width = 0.5f; int unison = 1;
                       float start = 0.0f, end = 1.0f; bool loop = false, reverse = false; float speed = 1.0f;
                       float samplePitch = 0.0f, sampleFine = 0.0f; bool samplerFollows = true, gsFollows = false; };
struct FilterParams  { int type = 0; float cutoff = 8000, reso = 0, drive = 0, env = 0, key = 0; };
struct EnvParams     { float a = 0.01f, d = 0.3f, s = 0.8f, r = 0.3f; };
struct LfoParams     { float rateHz = 1; int shape = 0; bool retrig = false; };
struct ModSlot       { int src = 0, dst = 0; float amt = 0; };

/** A plain snapshot of every synthesis parameter, refreshed once per audio block. */
struct SynthParams
{
    SourceParams src[kNumSources];
    bool  morphOn = false;
    float morphX = 0.5f, morphY = 0.5f;
    FilterParams f1, f2;
    bool  parallel = false;
    EnvParams ampEnv, filtEnv, modEnv;
    float ampVel = 0.5f;
    LfoParams lfo[kNumLfos];
    ModSlot mod[kNumModSlots];
    float macros[kNumMacros] {};
    float perfX = 0.5f, perfY = 0.5f;
    int   voiceMode = vmPoly;
    float glide = 0.0f, bendRange = 2.0f;
};

struct EngineContext
{
    float sampleRate = 48000.0f;
    float modWheel = 0, aftertouch = 0, pitchBend = 0;
    const SampleData* samples[kNumSources] {};
    std::atomic<float>* playheads = nullptr;     // per-source playhead (0..1) for the UI, -1 when idle
};

//==============================================================================
class Voice
{
public:
    void prepare (double sr);
    void start (int note, float velocity, float fromPitch, const SynthParams& p, uint32_t seed, const double* freeLfoPhase);
    void setTarget (int note, float velocity, bool retriggerEnvelopes, const SynthParams& p);
    void release() noexcept   { releasing = true; ampEnv.noteOff(); filtEnv.noteOff(); modEnv.noteOff(); }
    void kill() noexcept      { killing = true; releasing = true; ampEnv.kill (0.006f); }
    void hardStop() noexcept  { active = false; ampEnv.reset(); }
    void render (float* outL, float* outR, int n, const SynthParams& p, const EngineContext& ctx) noexcept;

    bool  active = false, releasing = false, killing = false, sustained = false;
    int   note = -1;
    float vel = 0;
    uint64_t order = 0;
    float ampLevel() const noexcept { return ampEnv.getValue(); }

private:
    float sampleRate = 48000;
    float pitch = 60, targetPitch = 60;
    float randomVal = 0;
    double lfoPhase[kNumLfos] {};
    float  shValue[kNumLfos] {};
    float  prevGL[kNumSources] {}, prevGR[kNumSources] {};
    float  prevAmp = 0;
    bool   firstBlock = true;
    FastRandom rnd;

    Envelope ampEnv, filtEnv, modEnv;
    VAGen    va[kNumSources];
    AddGen   add[kNumSources];
    GrainGen grain[kNumSources];
    SpecGen  spec[kNumSources];
    SampleGen samp[kNumSources];
    GranSampleGen gsamp[kNumSources];
    FilterUnit f1, f2;
};

//==============================================================================
class SynthEngine
{
public:
    static constexpr int kMaxVoices = 24;
    static constexpr int kMaxPoly   = 16;

    void prepare (double sampleRate);
    void setParams (const SynthParams& p);
    void setSample (int s, const SampleData* d) noexcept { ctx.samples[s] = d; }
    void setPlayheadOutputs (std::atomic<float>* p) noexcept { ctx.playheads = p; }
    void handleMidi (const juce::MidiMessage& m);
    void render (float* L, float* R, int n) noexcept;
    void allNotesOff (bool hard);

    float getModWheel() const noexcept    { return ctx.modWheel; }
    float getAftertouch() const noexcept  { return ctx.aftertouch; }
    int   getActiveVoiceCount() const noexcept;
    const SynthParams& getParams() const noexcept { return params; }

private:
    void noteOn (int note, float vel);
    void noteOff (int note);
    Voice* allocateVoice();

    std::array<Voice, kMaxVoices> voices;
    SynthParams params;
    EngineContext ctx;
    double sr = 48000;
    std::vector<std::pair<int, float>> monoStack;
    bool sustainDown = false;
    uint64_t orderCounter = 0;
    float lastPitch = -1.0f;
    double freeLfoPhase[kNumLfos] {};
    uint32_t seedCounter = 1;
    int lastVoiceMode = vmPoly;
};
}
