#include "SynthEngine.h"

namespace tmt
{
static constexpr float kVoiceGain = 0.3f;

//==============================================================================
void Voice::prepare (double sr)
{
    sampleRate = (float) sr;
    ampEnv.setSampleRate (sr);
    filtEnv.setSampleRate (sr);
    modEnv.setSampleRate (sr);
    active = false;
}

void Voice::start (int n, float velocity, float fromPitch, const SynthParams& p, uint32_t seed, const double* freeLfoPhase)
{
    note = n; vel = velocity;
    targetPitch = (float) n;
    pitch = fromPitch;
    active = true; releasing = false; killing = false; sustained = false;
    firstBlock = true;

    rnd.seed (seed * 2654435761u + 12345u);
    randomVal = rnd.bip();

    for (int s = 0; s < kNumSources; ++s)
    {
        va[s].start (rnd, p.src[s].unison);
        add[s].start (rnd);
        grain[s].start();
        spec[s].start();
        samp[s].start();
        gsamp[s].start();
        prevGL[s] = prevGR[s] = 0.0f;
    }
    for (int l = 0; l < kNumLfos; ++l)
    {
        lfoPhase[l] = p.lfo[l].retrig ? 0.0 : freeLfoPhase[l];
        shValue[l]  = rnd.bip();
    }

    f1.reset(); f2.reset();
    ampEnv.reset();  ampEnv.noteOn();
    filtEnv.reset(); filtEnv.noteOn();
    modEnv.reset();  modEnv.noteOn();
}

void Voice::setTarget (int n, float velocity, bool retrigger, const SynthParams& p)
{
    note = n; vel = velocity;
    targetPitch = (float) n;
    releasing = false; sustained = false; killing = false;
    if (retrigger)
    {
        ampEnv.noteOn(); filtEnv.noteOn(); modEnv.noteOn();
        for (auto& sg : samp) sg.start();
        for (auto& gs : gsamp) gs.start();
        for (int l = 0; l < kNumLfos; ++l)
            if (p.lfo[l].retrig) lfoPhase[l] = 0.0;
    }
}

static inline float lfoShape (int shape, float ph, float sh) noexcept
{
    switch (shape)
    {
        case lsSine:    return std::sin (kTwoPi * ph);
        case lsTri:     return 1.0f - 4.0f * std::abs (ph - 0.5f);
        case lsSawUp:   return 2.0f * ph - 1.0f;
        case lsSawDown: return 1.0f - 2.0f * ph;
        case lsSquare:  return ph < 0.5f ? 1.0f : -1.0f;
        case lsSH:      return sh;
        default:        return 0.0f;
    }
}

void Voice::render (float* outL, float* outR, int n, const SynthParams& p, const EngineContext& ctx) noexcept
{
    // ---- modulation sources -----------------------------------------------------------
    float src[msCount] {};
    src[msLfo1]       = lfoShape (p.lfo[0].shape, (float) lfoPhase[0], shValue[0]);
    src[msLfo2]       = lfoShape (p.lfo[1].shape, (float) lfoPhase[1], shValue[1]);
    src[msModEnv]     = modEnv.getValue();
    src[msFiltEnv]    = filtEnv.getValue();
    src[msVelocity]   = vel;
    src[msKey]        = ((float) note - 60.0f) / 60.0f;
    src[msModWheel]   = ctx.modWheel;
    src[msAftertouch] = ctx.aftertouch;
    src[msRandom]     = randomVal;
    for (int m = 0; m < kNumMacros; ++m) src[msMacro1 + m] = p.macros[m];
    src[msPerfX] = (p.perfX - 0.5f) * 2.0f;
    src[msPerfY] = (p.perfY - 0.5f) * 2.0f;

    float dst[mdCount] {};
    for (const auto& m : p.mod)
        if (m.src > 0 && m.dst > 0 && m.src < msCount && m.dst < mdCount)
            dst[m.dst] += src[m.src] * m.amt;

    // ---- LFOs -----------------------------------------------------------------------------
    for (int l = 0; l < kNumLfos; ++l)
    {
        const float rate = p.lfo[l].rateHz * std::exp2 (std::clamp (dst[mdLfo1Rate + l], -1.0f, 1.0f) * 4.0f);
        lfoPhase[l] += (double) rate * n / sampleRate;
        if (lfoPhase[l] >= 1.0)
        {
            lfoPhase[l] -= std::floor (lfoPhase[l]);
            shValue[l] = rnd.bip();
        }
    }

    // ---- envelopes ------------------------------------------------------------------------
    const float atkMul = std::exp2 (std::clamp (dst[mdAttack], -1.0f, 1.0f) * 4.0f);
    const float relMul = std::exp2 (std::clamp (dst[mdRelease], -1.0f, 1.0f) * 4.0f);
    ampEnv.setParams  (p.ampEnv.a * atkMul, p.ampEnv.d, p.ampEnv.s, p.ampEnv.r * relMul);
    filtEnv.setParams (p.filtEnv.a, p.filtEnv.d, p.filtEnv.s, p.filtEnv.r);
    modEnv.setParams  (p.modEnv.a, p.modEnv.d, p.modEnv.s, p.modEnv.r);

    const float fenvVal = filtEnv.getValue();
    for (int i = 0; i < n; ++i) { filtEnv.next(); modEnv.next(); }

    // ---- pitch / glide --------------------------------------------------------------------
    if (p.glide > 0.0005f)
    {
        const float coef = 1.0f - std::exp (-(float) n / (p.glide / 4.6f * sampleRate));
        pitch += (targetPitch - pitch) * coef;
    }
    else
        pitch = targetPitch;

    const float basePitch = pitch + ctx.pitchBend * p.bendRange + dst[mdPitch] * 12.0f;

    // ---- morph weights --------------------------------------------------------------------
    float w[kNumSources] = { 1, 1, 1, 1 };
    if (p.morphOn)
    {
        const float mx = clamp01 (p.morphX + dst[mdMorphX]);
        const float my = clamp01 (p.morphY + dst[mdMorphY]);
        w[0] = std::sqrt ((1.0f - mx) * my);          // A  top-left
        w[1] = std::sqrt (mx * my);                   // B  top-right
        w[2] = std::sqrt ((1.0f - mx) * (1.0f - my)); // C  bottom-left
        w[3] = std::sqrt (mx * (1.0f - my));          // D  bottom-right
    }

    // ---- sources --------------------------------------------------------------------------
    float mixL[kBlock] {}, mixR[kBlock] {};
    const float invN = 1.0f / (float) n;

    for (int s = 0; s < kNumSources; ++s)
    {
        const auto& sp = p.src[s];
        const float level = sp.on ? sp.level * std::clamp (1.0f + dst[mdLevelA + s], 0.0f, 2.0f) * w[s] : 0.0f;
        float gl, gr;
        panGains (sp.pan + dst[mdPan], gl, gr);
        gl *= level; gr *= level;

        if (gl < 1.0e-6f && gr < 1.0e-6f && prevGL[s] < 1.0e-6f && prevGR[s] < 1.0e-6f)
        {
            prevGL[s] = prevGR[s] = 0.0f;
            continue;
        }

        SourceControl c;
        const bool sampleType = sp.type == stGranular || sp.type == stSampler || sp.type == stGranSample;
        const float sampleTune = sampleType ? sp.samplePitch + sp.sampleFine * 0.01f : 0.0f;   // tunes the sample itself
        c.freq       = std::clamp (440.0f * std::exp2 ((basePitch + sp.coarse + sp.fine * 0.01f + sampleTune - 69.0f) / 12.0f), 1.0f, sampleRate * 0.45f);
        c.timbre     = clamp01 (sp.timbre + dst[mdTimbreA + s] + dst[mdTimbreAll]);
        c.color      = clamp01 (sp.color + dst[mdColorAll]);
        c.spread     = clamp01 (sp.spread + dst[mdSpreadAll]);
        c.width      = sp.width;
        c.unison     = sp.unison;
        c.sampleRate = sampleRate;
        c.sample     = ctx.samples[s];
        c.start      = sp.start;
        c.end        = sp.end;
        c.loop       = sp.loop;
        c.reverse    = sp.reverse;
        c.speed      = sp.speed;
        c.speedFollowsPitch = sp.type == stSampler ? sp.samplerFollows : sp.gsFollows;

        float tL[kBlock] {}, tR[kBlock] {};
        switch (sp.type)
        {
            case stVA:       va[s].render (tL, tR, n, c); break;
            case stAdditive: add[s].render (tL, tR, n, c); break;
            case stGranular: grain[s].render (tL, tR, n, c, rnd); break;
            case stSpectral: spec[s].render (tL, tR, n, c, rnd); break;
            case stSampler:
                samp[s].render (tL, tR, n, c, rnd);
                if (ctx.playheads != nullptr && ! releasing) ctx.playheads[s].store (samp[s].getPlayhead(), std::memory_order_relaxed);
                break;
            case stGranSample:
                gsamp[s].render (tL, tR, n, c, rnd);
                if (ctx.playheads != nullptr && ! releasing) ctx.playheads[s].store (gsamp[s].getPlayhead(), std::memory_order_relaxed);
                break;
            default: break;
        }

        float cl = prevGL[s], cr = prevGR[s];
        const float dl = (gl - cl) * invN, dr = (gr - cr) * invN;
        for (int i = 0; i < n; ++i)
        {
            cl += dl; cr += dr;
            mixL[i] += tL[i] * cl;
            mixR[i] += tR[i] * cr;
        }
        prevGL[s] = gl; prevGR[s] = gr;
    }

    // ---- filters --------------------------------------------------------------------------
    const float keyOff = (float) note - 60.0f;
    const float cut1 = p.f1.cutoff * std::exp2 ((fenvVal * p.f1.env * 60.0f + keyOff * p.f1.key + dst[mdCutoff1] * 60.0f) / 12.0f);
    const float cut2 = p.f2.cutoff * std::exp2 ((fenvVal * p.f2.env * 60.0f + keyOff * p.f2.key + dst[mdCutoff2] * 60.0f) / 12.0f);
    f1.set (p.f1.type, cut1, p.f1.reso + dst[mdReso1], clamp01 (p.f1.drive + dst[mdDrive]), sampleRate);
    f2.set (p.f2.type, cut2, p.f2.reso, p.f2.drive, sampleRate);
    const bool parallel = p.parallel && p.f2.type != ftOff && p.f1.type != ftOff;

    // ---- amp ------------------------------------------------------------------------------
    const float velGain = 1.0f - p.ampVel + p.ampVel * vel;
    const float ampMod  = std::clamp (1.0f + dst[mdAmp], 0.0f, 2.0f) * velGain * kVoiceGain;
    if (firstBlock) { prevAmp = ampMod; firstBlock = false; }
    float a = prevAmp;
    const float da = (ampMod - prevAmp) * invN;

    for (int i = 0; i < n; ++i)
    {
        float l = mixL[i], r = mixR[i];
        if (parallel)
        {
            float l2 = l, r2 = r;
            f1.process (l, r);
            f2.process (l2, r2);
            l = (l + l2) * 0.7f;
            r = (r + r2) * 0.7f;
        }
        else
        {
            f1.process (l, r);
            f2.process (l, r);
        }
        a += da;
        const float g = ampEnv.next() * a;
        outL[i] += l * g;
        outR[i] += r * g;
    }
    prevAmp = ampMod;

    if (! ampEnv.isActive())
        active = false;
}

//==============================================================================
void SynthEngine::prepare (double sampleRate)
{
    sr = sampleRate;
    ctx.sampleRate = (float) sampleRate;
    for (auto& v : voices) v.prepare (sampleRate);
    monoStack.clear();
    monoStack.reserve (128);
    sustainDown = false;
}

void SynthEngine::setParams (const SynthParams& p)
{
    params = p;
    if (params.voiceMode != lastVoiceMode)
    {
        allNotesOff (false);
        lastVoiceMode = params.voiceMode;
    }
}

int SynthEngine::getActiveVoiceCount() const noexcept
{
    int c = 0;
    for (auto& v : voices) if (v.active) ++c;
    return c;
}

void SynthEngine::allNotesOff (bool hard)
{
    for (auto& v : voices)
    {
        if (! v.active) continue;
        if (hard) v.hardStop(); else v.release();
    }
    monoStack.clear();
}

Voice* SynthEngine::allocateVoice()
{
    int playing = 0;
    for (auto& v : voices) if (v.active && ! v.killing) ++playing;

    if (playing >= kMaxPoly)
    {
        Voice* victim = nullptr;
        for (auto& v : voices)                           // quietest released voice first
            if (v.active && ! v.killing && v.releasing && (victim == nullptr || v.ampLevel() < victim->ampLevel()))
                victim = &v;
        if (victim == nullptr)
            for (auto& v : voices)                       // otherwise the oldest
                if (v.active && ! v.killing && (victim == nullptr || v.order < victim->order))
                    victim = &v;
        if (victim != nullptr) victim->kill();
    }

    for (auto& v : voices) if (! v.active) return &v;

    Voice* q = nullptr;
    for (auto& v : voices)
        if (v.killing && (q == nullptr || v.ampLevel() < q->ampLevel())) q = &v;
    if (q == nullptr) q = &voices[0];
    q->hardStop();
    return q;
}

void SynthEngine::noteOn (int note, float vel)
{
    const bool glideOn = params.glide > 0.0005f && lastPitch >= 0.0f;

    if (params.voiceMode == vmPoly)
    {
        Voice* v = allocateVoice();
        v->order = ++orderCounter;
        v->start (note, vel, glideOn ? lastPitch : (float) note, params, ++seedCounter, freeLfoPhase);
    }
    else
    {
        monoStack.erase (std::remove_if (monoStack.begin(), monoStack.end(), [note] (auto& e) { return e.first == note; }), monoStack.end());
        monoStack.emplace_back (note, vel);

        Voice& v = voices[0];
        if (v.active && ! v.killing)
        {
            const bool held = ! v.releasing;
            const bool retrig = ! (held && params.voiceMode == vmLegato);
            v.setTarget (note, vel, retrig, params);
        }
        else
        {
            v.order = ++orderCounter;
            v.start (note, vel, glideOn ? lastPitch : (float) note, params, ++seedCounter, freeLfoPhase);
        }
    }
    lastPitch = (float) note;
}

void SynthEngine::noteOff (int note)
{
    if (params.voiceMode == vmPoly)
    {
        for (auto& v : voices)
            if (v.active && v.note == note && ! v.releasing)
            {
                if (sustainDown) v.sustained = true;
                else v.release();
            }
        return;
    }

    monoStack.erase (std::remove_if (monoStack.begin(), monoStack.end(), [note] (auto& e) { return e.first == note; }), monoStack.end());
    Voice& v = voices[0];
    if (! v.active || v.releasing) return;

    if (monoStack.empty())
    {
        if (v.note == note)
        {
            if (sustainDown) v.sustained = true;
            else v.release();
        }
    }
    else if (v.note == note)
    {
        auto& top = monoStack.back();
        v.setTarget (top.first, top.second, params.voiceMode == vmMono, params);
        lastPitch = (float) top.first;
    }
}

void SynthEngine::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())
        noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        noteOff (m.getNoteNumber());
    else if (m.isPitchWheel())
        ctx.pitchBend = ((float) m.getPitchWheelValue() - 8192.0f) / 8192.0f;
    else if (m.isChannelPressure())
        ctx.aftertouch = (float) m.getChannelPressureValue() / 127.0f;
    else if (m.isAftertouch())
        ctx.aftertouch = (float) m.getAfterTouchValue() / 127.0f;
    else if (m.isController())
    {
        const int cc = m.getControllerNumber();
        if (cc == 1)
            ctx.modWheel = (float) m.getControllerValue() / 127.0f;
        else if (cc == 64)
        {
            sustainDown = m.getControllerValue() >= 64;
            if (! sustainDown)
                for (auto& v : voices)
                    if (v.active && v.sustained) { v.sustained = false; v.release(); }
        }
        else if (cc == 120)
            allNotesOff (true);
        else if (cc == 123)
            allNotesOff (false);
    }
    else if (m.isAllNotesOff())
        allNotesOff (false);
    else if (m.isAllSoundOff())
        allNotesOff (true);
}

void SynthEngine::render (float* L, float* R, int n) noexcept
{
    int pos = 0;
    while (pos < n)
    {
        const int len = std::min (kBlock, n - pos);
        for (auto& v : voices)
            if (v.active)
                v.render (L + pos, R + pos, len, params, ctx);

        for (int l = 0; l < kNumLfos; ++l)
        {
            freeLfoPhase[l] += (double) params.lfo[l].rateHz * len / sr;
            freeLfoPhase[l] -= std::floor (freeLfoPhase[l]);
        }
        pos += len;
    }
}
}
