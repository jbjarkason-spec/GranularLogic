#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

namespace tmt
{
//==============================================================================
/** Generates the built-in granular source: a 4 s sung "ah > oh > ee" vowel sweep that ends in a glassy shimmer. */
static std::shared_ptr<SampleData> makeBuiltinSample()
{
    auto sd = std::make_shared<SampleData>();
    const double sr = 44100.0;
    const int len = (int) (sr * 4.0);
    const double f0 = 261.6256;
    constexpr int H = 36;

    sd->data.assign ((size_t) len, 0.0f);
    sd->sampleRate = sr;
    sd->rootHz = f0;
    sd->name = "Built-in: Vox Spectra";

    struct Formants { double f1, f2, f3; };
    const Formants keys[] = { { 730, 1090, 2440 }, { 570, 840, 2410 }, { 300, 2290, 3010 }, { 440, 1020, 2240 }, { 400, 1700, 2600 } };

    auto formant = [] (double f, double F, double bw) { const double x = (f - F) / bw; return 1.0 / (1.0 + x * x); };

    double ph[H] {};
    double amps[H] {};
    FastRandom rnd; rnd.seed (777);
    float lp = 0.0f;

    for (int i0 = 0; i0 < len; i0 += 64)
    {
        const double t = i0 / sr;
        const int k = std::min (3, (int) t);
        const double fr = juce::jlimit (0.0, 1.0, t - k);
        const double sm = fr * fr * (3.0 - 2.0 * fr);
        const double F1 = keys[k].f1 + (keys[k + 1].f1 - keys[k].f1) * sm;
        const double F2 = keys[k].f2 + (keys[k + 1].f2 - keys[k].f2) * sm;
        const double F3 = keys[k].f3 + (keys[k + 1].f3 - keys[k].f3) * sm;
        const double glass = juce::jlimit (0.0, 1.0, (t - 2.9) / 0.6);

        for (int h = 0; h < H; ++h)
        {
            const double hf = f0 * (h + 1);
            double a = std::pow (h + 1.0, -0.5) * (formant (hf, F1, 90) + 0.6 * formant (hf, F2, 120) + 0.35 * formant (hf, F3, 160) + 0.02);
            const double g = ((h + 1) % 2 == 1 ? 1.0 : 0.08) * std::pow (h + 1.0, -0.35);
            amps[h] = a + (g * 0.6 - a) * glass;
        }

        const int end = std::min (len, i0 + 64);
        for (int i = i0; i < end; ++i)
        {
            const double vib = 1.0 + 0.0015 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.0 * i / sr);
            double s = 0.0;
            for (int h = 0; h < H; ++h)
            {
                const double hf = f0 * (h + 1) * vib * (1.0 + glass * 0.0006 * h * h);
                if (hf > sr * 0.45) continue;
                s += amps[h] * std::sin (ph[h]);
                ph[h] += 2.0 * juce::MathConstants<double>::pi * hf / sr;
                if (ph[h] > 6.283185307179586) ph[h] -= 6.283185307179586;
            }
            lp += (rnd.bip() - lp) * 0.2f;
            const float breath = lp * (0.05f + 0.04f * (float) std::sin (t * 1.7));
            sd->data[(size_t) i] = (float) s + breath;
        }
    }

    float peak = 1.0e-6f;
    for (auto v : sd->data) peak = std::max (peak, std::abs (v));
    for (auto& v : sd->data) v *= 0.8f / peak;
    // soft fade at both ends so looped grains don't click
    const int fade = 2048;
    for (int i = 0; i < fade; ++i)
    {
        const float g = (float) i / fade;
        sd->data[(size_t) i] *= g;
        sd->data[(size_t) (len - 1 - i)] *= g;
    }
    sd->buildOverview();
    return sd;
}

//==============================================================================
TransmuteProcessor::TransmuteProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "TransmuteState", createParameterLayout())
{
    formatManager.registerBasicFormats();
    builtin = makeBuiltinSample();
    for (int s = 0; s < kNumSources; ++s)
    {
        activeSamples[s] = builtin;
        uiSamples[s] = builtin;
    }
    cacheParameterPointers();
    engine.setPlayheadOutputs (playheads);
    loadPreset (0);

    undo.getMeta = [this]
    {
        UndoHistory::Meta m;
        const juce::ScopedLock sl (uiLock);
        for (auto& n : macroNames) m.macroNames.add (n);
        m.preset = currentPreset;
        return m;
    };
    undo.setMeta = [this] (const UndoHistory::Meta& m)
    {
        {
            const juce::ScopedLock sl (uiLock);
            for (int i = 0; i < kNumMacros && i < m.macroNames.size(); ++i) macroNames[i] = m.macroNames[i];
        }
        currentPreset = m.preset;
        ++presetCounter;
    };
    undo.attach (*this);

    syncTypeMemory();
    for (int s = 0; s < kNumSources; ++s) apvts.addParameterListener (srcId (s, "type"), this);
}

TransmuteProcessor::~TransmuteProcessor()
{
    cancelPendingUpdate();
    for (int s = 0; s < kNumSources; ++s) apvts.removeParameterListener (srcId (s, "type"), this);
}

void TransmuteProcessor::syncTypeMemory()
{
    for (int s = 0; s < kNumSources; ++s)
        lastSourceType[s].store ((int) std::lround (ptr.src[s].type->load()));
}

void TransmuteProcessor::parameterChanged (const juce::String&, float)
{
    triggerAsyncUpdate();   // may be called from any thread; do the work on the message thread
}

void TransmuteProcessor::handleAsyncUpdate()
{
    auto isRegionType = [] (int t) { return t == stSampler || t == stGranSample; };
    auto setReal = [this] (const juce::String& id, float v)
    {
        if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v));
    };

    for (int s = 0; s < kNumSources; ++s)
    {
        const int now = (int) std::lround (ptr.src[s].type->load());
        const int before = lastSourceType[s].exchange (now);
        if (before < 0 || before == now) continue;

        if (before == stGranular && isRegionType (now))
        {
            const float pos = ptr.src[s].timbre->load();
            setReal (srcId (s, "start"), pos);
            if (pos >= ptr.src[s].end->load() - 0.005f) setReal (srcId (s, "end"), 1.0f);
        }
        else if (isRegionType (before) && now == stGranular)
        {
            setReal (srcId (s, "timbre"), ptr.src[s].start->load());
        }
    }
}

void TransmuteProcessor::cacheParameterPointers()
{
    auto P = [this] (const juce::String& id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };

    for (int s = 0; s < kNumSources; ++s)
    {
        auto& d = ptr.src[s];
        d.on = P (srcId (s, "on")); d.type = P (srcId (s, "type")); d.level = P (srcId (s, "level"));
        d.pan = P (srcId (s, "pan")); d.coarse = P (srcId (s, "coarse")); d.fine = P (srcId (s, "fine"));
        d.timbre = P (srcId (s, "timbre")); d.color = P (srcId (s, "color")); d.spread = P (srcId (s, "spread"));
        d.unison = P (srcId (s, "unison")); d.width = P (srcId (s, "width"));
        d.start = P (srcId (s, "start")); d.end = P (srcId (s, "end"));
        d.loop = P (srcId (s, "loop")); d.reverse = P (srcId (s, "reverse")); d.speed = P (srcId (s, "speed"));
        d.spitch = P (srcId (s, "spitch")); d.sfine = P (srcId (s, "sfine"));
        d.smpfollow = P (srcId (s, "smpfollow")); d.gsfollow = P (srcId (s, "gsfollow"));
    }
    ptr.morphOn = P ("morph_on"); ptr.morphX = P ("morph_x"); ptr.morphY = P ("morph_y");
    for (int f = 0; f < 2; ++f)
    {
        const juce::String p = "f" + juce::String (f + 1) + "_";
        auto& d = ptr.flt[f];
        d.type = P (p + "type"); d.cutoff = P (p + "cutoff"); d.reso = P (p + "reso");
        d.drive = P (p + "drive"); d.env = P (p + "env"); d.key = P (p + "key");
    }
    ptr.routing = P ("filter_routing");
    const char* pre[] = { "amp_", "fenv_", "menv_" };
    for (int e = 0; e < 3; ++e)
    {
        const juce::String p (pre[e]);
        ptr.env[e] = { P (p + "a"), P (p + "d"), P (p + "s"), P (p + "r") };
    }
    ptr.ampVel = P ("amp_vel");
    for (int l = 0; l < kNumLfos; ++l)
        ptr.lfo[l] = { P (lfoId (l, "rate")), P (lfoId (l, "shape")), P (lfoId (l, "sync")), P (lfoId (l, "div")), P (lfoId (l, "retrig")) };
    for (int m = 0; m < kNumModSlots; ++m)
        ptr.mod[m] = { P (modId (m, "src")), P (modId (m, "dst")), P (modId (m, "amt")) };
    for (int m = 0; m < kNumMacros; ++m) ptr.macro[m] = P (macroId (m));
    ptr.perfX = P ("perf_x"); ptr.perfY = P ("perf_y");

    ptr.arpOn = P ("arp_on"); ptr.arpMode = P ("arp_mode"); ptr.arpRate = P ("arp_rate"); ptr.arpOct = P ("arp_oct");
    ptr.arpGate = P ("arp_gate"); ptr.arpSwing = P ("arp_swing"); ptr.arpLatch = P ("arp_latch");

    ptr.distOn = P ("dist_on"); ptr.distDrive = P ("dist_drive"); ptr.distMix = P ("dist_mix");
    ptr.choOn = P ("cho_on"); ptr.choRate = P ("cho_rate"); ptr.choDepth = P ("cho_depth"); ptr.choMix = P ("cho_mix");
    ptr.dlyOn = P ("dly_on"); ptr.dlyDiv = P ("dly_div"); ptr.dlyFb = P ("dly_fb"); ptr.dlyMix = P ("dly_mix"); ptr.dlyPP = P ("dly_pp");
    ptr.revOn = P ("rev_on"); ptr.revSize = P ("rev_size"); ptr.revDamp = P ("rev_damp"); ptr.revMix = P ("rev_mix");

    ptr.voiceMode = P ("voice_mode"); ptr.glide = P ("glide"); ptr.bend = P ("bend"); ptr.master = P ("master");
}

bool TransmuteProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void TransmuteProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    arp.prepare (sampleRate);
    fx.prepare (sampleRate, std::max (samplesPerBlock, 32));
    arpOut.ensureSize (4096);
    monoScratch.setSize (1, std::max (samplesPerBlock, 32) * 2);
    masterGainSmoothed = juce::Decibels::decibelsToGain (ptr.master->load());
}

//==============================================================================
void TransmuteProcessor::updateParams (double bpm)
{
    auto ld  = [] (std::atomic<float>* p) { return p->load (std::memory_order_relaxed); };
    auto ldi = [] (std::atomic<float>* p) { return (int) std::lround (p->load (std::memory_order_relaxed)); };
    auto ldb = [] (std::atomic<float>* p) { return p->load (std::memory_order_relaxed) > 0.5f; };

    auto& sp = synthParams;
    for (int s = 0; s < kNumSources; ++s)
    {
        auto& d = ptr.src[s];
        auto& o = sp.src[s];
        o.on = ldb (d.on); o.type = ldi (d.type); o.level = ld (d.level); o.pan = ld (d.pan);
        o.coarse = ld (d.coarse); o.fine = ld (d.fine); o.timbre = ld (d.timbre); o.color = ld (d.color);
        o.spread = ld (d.spread); o.unison = ldi (d.unison); o.width = ld (d.width);
        o.start = ld (d.start); o.end = ld (d.end); o.loop = ldb (d.loop); o.reverse = ldb (d.reverse); o.speed = ld (d.speed);
        o.samplePitch = ld (d.spitch); o.sampleFine = ld (d.sfine);
        o.samplerFollows = ldb (d.smpfollow); o.gsFollows = ldb (d.gsfollow);
    }
    sp.morphOn = ldb (ptr.morphOn); sp.morphX = ld (ptr.morphX); sp.morphY = ld (ptr.morphY);

    FilterParams* fp[2] = { &sp.f1, &sp.f2 };
    for (int f = 0; f < 2; ++f)
    {
        auto& d = ptr.flt[f];
        *fp[f] = { ldi (d.type), ld (d.cutoff), ld (d.reso), ld (d.drive), ld (d.env), ld (d.key) };
    }
    sp.parallel = ldi (ptr.routing) == 1;

    EnvParams* ep[3] = { &sp.ampEnv, &sp.filtEnv, &sp.modEnv };
    for (int e = 0; e < 3; ++e)
        *ep[e] = { ld (ptr.env[e].a), ld (ptr.env[e].d), ld (ptr.env[e].s), ld (ptr.env[e].r) };
    sp.ampVel = ld (ptr.ampVel);

    for (int l = 0; l < kNumLfos; ++l)
    {
        auto& d = ptr.lfo[l];
        float rate = ld (d.rate);
        if (ldb (d.sync))
        {
            const int div = std::clamp (ldi (d.div), 0, (int) syncDivs().size() - 1);
            rate = (float) (bpm / 60.0 / syncDivs()[(size_t) div].beats);
        }
        sp.lfo[l] = { rate, ldi (d.shape), ldb (d.retrig) };
    }
    for (int m = 0; m < kNumModSlots; ++m)
        sp.mod[m] = { ldi (ptr.mod[m].src), ldi (ptr.mod[m].dst), ld (ptr.mod[m].amt) };
    for (int m = 0; m < kNumMacros; ++m) sp.macros[m] = ld (ptr.macro[m]);
    sp.perfX = ld (ptr.perfX); sp.perfY = ld (ptr.perfY);
    sp.voiceMode = ldi (ptr.voiceMode);
    sp.glide = ld (ptr.glide);
    sp.bendRange = ld (ptr.bend);

    // arpeggiator
    arpParams.on = ldb (ptr.arpOn);
    arpParams.mode = ldi (ptr.arpMode);
    arpParams.stepBeats = arpRates()[(size_t) std::clamp (ldi (ptr.arpRate), 0, (int) arpRates().size() - 1)].beats;
    arpParams.octaves = ldi (ptr.arpOct);
    arpParams.gate = ld (ptr.arpGate);
    arpParams.swing = ld (ptr.arpSwing) * 0.5f;
    arpParams.latch = ldb (ptr.arpLatch);

    // effects + global (non-voice) modulation of the FX sends
    float revMod = 0.0f, dlyMod = 0.0f;
    for (auto& m : sp.mod)
    {
        if (m.dst != mdRevMix && m.dst != mdDlyMix) continue;
        float v = 0.0f;
        if (m.src >= msMacro1 && m.src <= msMacro8) v = sp.macros[m.src - msMacro1];
        else if (m.src == msPerfX) v = (sp.perfX - 0.5f) * 2.0f;
        else if (m.src == msPerfY) v = (sp.perfY - 0.5f) * 2.0f;
        else if (m.src == msModWheel) v = engine.getModWheel();
        else if (m.src == msAftertouch) v = engine.getAftertouch();
        (m.dst == mdRevMix ? revMod : dlyMod) += v * m.amt;
    }

    auto& f = fxParams;
    f.distOn = ldb (ptr.distOn); f.distDrive = ld (ptr.distDrive); f.distMix = ld (ptr.distMix);
    f.choOn = ldb (ptr.choOn); f.choRate = ld (ptr.choRate); f.choDepth = ld (ptr.choDepth); f.choMix = ld (ptr.choMix);
    f.dlyOn = ldb (ptr.dlyOn) || dlyMod > 0.001f;
    f.dlyBeats = syncDivs()[(size_t) std::clamp (ldi (ptr.dlyDiv), 0, (int) syncDivs().size() - 1)].beats;
    f.dlyFb = ld (ptr.dlyFb);
    f.dlyMix = clamp01 ((ldb (ptr.dlyOn) ? ld (ptr.dlyMix) : 0.0f) + dlyMod);
    f.dlyPP = ldb (ptr.dlyPP);
    f.revOn = ldb (ptr.revOn) || revMod > 0.001f;
    f.revSize = ld (ptr.revSize); f.revDamp = ld (ptr.revDamp);
    f.revMix = clamp01 ((ldb (ptr.revOn) ? ld (ptr.revMix) : 0.0f) + revMod);
}

void TransmuteProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    // host transport
    double bpm = 120.0, ppq = -1.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
            playing = pos->getIsPlaying();
        }

    updateParams (bpm);
    engine.setParams (synthParams);

    // pick up newly loaded samples
    {
        const juce::SpinLock::ScopedTryLockType lock (sampleLock);
        if (lock.isLocked())
            for (int s = 0; s < kNumSources; ++s)
                if (pendingFlags[s])
                {
                    std::swap (activeSamples[s], pendingSamples[s]);   // old one is freed later on the message thread
                    pendingFlags[s] = false;
                }
    }
    for (int s = 0; s < kNumSources; ++s)
        engine.setSample (s, activeSamples[s].get());

    // arpeggiator
    if (arpParams.on != lastArpOn)
    {
        engine.allNotesOff (false);
        arp.reset();
        lastArpOn = arpParams.on;
    }
    const juce::MidiBuffer* events = &midi;
    if (arpParams.on)
    {
        arp.process (midi, arpOut, n, arpParams, bpm, playing, ppq);
        events = &arpOut;
    }

    // render, splitting at MIDI events
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (R == nullptr)
    {
        if (monoScratch.getNumSamples() < n) monoScratch.setSize (1, n, false, false, true);
        monoScratch.clear();
        R = monoScratch.getWritePointer (0);
    }

    int pos = 0;
    for (const auto meta : *events)
    {
        const int t = std::clamp (meta.samplePosition, 0, n);
        if (t > pos) { engine.render (L + pos, R + pos, t - pos); pos = t; }
        engine.handleMidi (meta.getMessage());
    }
    if (pos < n) engine.render (L + pos, R + pos, n - pos);

    if (buffer.getNumChannels() > 1)
        fx.process (buffer, fxParams, bpm);
    else
        for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + R[i]);

    // master gain (smoothed)
    const float target = juce::Decibels::decibelsToGain (ptr.master->load());
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float g = masterGainSmoothed;
        float* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i) { g += (target - g) * 0.002f; d[i] *= g; }
        if (ch == buffer.getNumChannels() - 1) masterGainSmoothed = g;
    }

    scope.push (buffer.getReadPointer (0), buffer.getReadPointer (buffer.getNumChannels() > 1 ? 1 : 0), n);
    activeVoices.store (engine.getActiveVoiceCount());
    if (engine.getActiveVoiceCount() == 0)
        for (auto& p : playheads) p.store (-1.0f, std::memory_order_relaxed);
}

//==============================================================================
int TransmuteProcessor::getNumPrograms() { return (int) getFactoryPresets().size(); }

const juce::String TransmuteProcessor::getProgramName (int index)
{
    const auto& p = getFactoryPresets();
    return juce::isPositiveAndBelow (index, (int) p.size()) ? p[(size_t) index].name : juce::String();
}

void TransmuteProcessor::loadPreset (int index)
{
    const auto& presets = getFactoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) presets.size())) return;
    const auto& pre = presets[(size_t) index];
    undo.beginSnapshot ("Load " + pre.name);

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());

    auto setReal = [this] (const juce::String& id, float v)
    {
        if (auto* rp = apvts.getParameter (id))
            rp->setValueNotifyingHost (rp->convertTo0to1 (v));
        else
            jassertfalse;
    };

    for (auto& [id, v] : pre.values) setReal (id, v);
    for (size_t m = 0; m < pre.mods.size() && m < (size_t) kNumModSlots; ++m)
    {
        setReal (modId ((int) m, "src"), (float) pre.mods[m].src);
        setReal (modId ((int) m, "dst"), (float) pre.mods[m].dst);
        setReal (modId ((int) m, "amt"), pre.mods[m].amt);
    }

    {
        const juce::ScopedLock sl (uiLock);
        for (int m = 0; m < kNumMacros; ++m) macroNames[m] = pre.macros[(size_t) m];
    }
    for (int s = 0; s < kNumSources; ++s)
        if (samplePaths[s].isNotEmpty()) useBuiltinSample (s);

    currentPreset = index;
    ++presetCounter;
    syncTypeMemory();          // a preset's own positions win over the switch-type carry-over
    undo.endSnapshot();
}

juce::String TransmuteProcessor::getMacroName (int m) const
{
    const juce::ScopedLock sl (uiLock);
    return macroNames[m];
}

//==============================================================================
void TransmuteProcessor::setSampleInternal (int s, std::shared_ptr<SampleData> sd)
{
    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);
        pendingSamples[s] = sd;     // anything previously parked here is released on this (message) thread
        pendingFlags[s] = true;
    }
    {
        const juce::ScopedLock sl (uiLock);
        uiSamples[s] = sd;
        samplePaths[s] = sd->path;
    }
    ++sampleCounter;
}

bool TransmuteProcessor::loadSample (int s, const juce::File& file, bool* wasTrimmed)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples < 256) return false;

    const auto maxLen = (juce::int64) (reader->sampleRate * kMaxSampleSeconds);
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, maxLen);
    if (wasTrimmed != nullptr) *wasTrimmed = reader->lengthInSamples > maxLen;
    juce::AudioBuffer<float> tmp ((int) reader->numChannels, len);
    reader->read (&tmp, 0, len, 0, true, true);

    auto sd = std::make_shared<SampleData>();
    sd->data.assign ((size_t) len, 0.0f);
    for (int ch = 0; ch < tmp.getNumChannels(); ++ch)
    {
        const float* d = tmp.getReadPointer (ch);
        for (int i = 0; i < len; ++i) sd->data[(size_t) i] += d[i] / (float) tmp.getNumChannels();
    }
    float peak = 1.0e-6f;
    for (auto v : sd->data) peak = std::max (peak, std::abs (v));
    for (auto& v : sd->data) v *= 0.8f / peak;
    sd->sampleRate = reader->sampleRate;
    sd->rootHz = 261.6256;
    sd->name = file.getFileName();
    sd->path = file.getFullPathName();
    sd->buildOverview();

    setSampleInternal (s, sd);
    return true;
}

void TransmuteProcessor::useBuiltinSample (int s)
{
    setSampleInternal (s, builtin);
}

size_t TransmuteProcessor::getMemoryUsageBytes() const
{
    size_t total = sizeof (*this) + fx.getMemoryBytes()
                 + (size_t) monoScratch.getNumChannels() * (size_t) monoScratch.getNumSamples() * sizeof (float);

    std::vector<const SampleData*> seen;
    auto addSample = [&] (const std::shared_ptr<SampleData>& sd)
    {
        if (sd == nullptr || std::find (seen.begin(), seen.end(), sd.get()) != seen.end()) return;
        seen.push_back (sd.get());
        total += sizeof (SampleData) + (sd->data.capacity() + sd->overview.capacity()) * sizeof (float);
    };

    addSample (builtin);
    {
        const juce::ScopedLock sl (uiLock);
        for (auto& sd : uiSamples) addSample (sd);
    }
    {
        const juce::SpinLock::ScopedLockType lock (sampleLock);   // also stops the audio thread swapping meanwhile
        for (int i = 0; i < kNumSources; ++i) { addSample (activeSamples[i]); addSample (pendingSamples[i]); }
    }
    return total;
}

std::shared_ptr<const SampleData> TransmuteProcessor::getSampleForUI (int s) const
{
    const juce::ScopedLock sl (uiLock);
    return uiSamples[s];
}

//==============================================================================
void TransmuteProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetIndex", currentPreset, nullptr);
    {
        const juce::ScopedLock sl (uiLock);
        for (int m = 0; m < kNumMacros; ++m) state.setProperty ("macroName" + juce::String (m), macroNames[m], nullptr);
        for (int s = 0; s < kNumSources; ++s) state.setProperty ("samplePath" + juce::String (s), samplePaths[s], nullptr);
    }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void TransmuteProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    auto vt = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (vt);
    currentPreset = (int) vt.getProperty ("presetIndex", 0);
    {
        const juce::ScopedLock sl (uiLock);
        for (int m = 0; m < kNumMacros; ++m)
            macroNames[m] = vt.getProperty ("macroName" + juce::String (m), "Macro " + juce::String (m + 1)).toString();
    }
    undo.clear();   // a freshly loaded project starts with a clean history
    syncTypeMemory();
    for (int s = 0; s < kNumSources; ++s)
    {
        const juce::String path = vt.getProperty ("samplePath" + juce::String (s), "").toString();
        if (path.isNotEmpty() && juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile())
            loadSample (s, juce::File (path));
        else if (samplePaths[s].isNotEmpty()) useBuiltinSample (s);
    }
    ++presetCounter;
}

juce::AudioProcessorEditor* TransmuteProcessor::createEditor()
{
    return new TransmuteEditor (*this);
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new tmt::TransmuteProcessor();
}
