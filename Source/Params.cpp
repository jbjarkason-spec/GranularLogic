#include "Params.h"

namespace tmt
{
using APF  = juce::AudioParameterFloat;
using APC  = juce::AudioParameterChoice;
using APB  = juce::AudioParameterBool;
using API  = juce::AudioParameterInt;
using Fmt  = std::function<juce::String (float, int)>;

static juce::String fmtPct (float v, int)  { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }
static juce::String fmtBip (float v, int)  { auto i = juce::roundToInt (v * 100.0f); return (i > 0 ? "+" : "") + juce::String (i) + "%"; }
static juce::String fmtHz (float v, int)
{
    if (v >= 1000.0f) return juce::String (v / 1000.0f, 2) + " kHz";
    return juce::String (v, v < 10.0f ? 2 : (v < 100.0f ? 1 : 0)) + " Hz";
}
static juce::String fmtSec (float v, int)
{
    if (v < 1.0f) return juce::String (juce::roundToInt (v * 1000.0f)) + " ms";
    return juce::String (v, 2) + " s";
}
static juce::String fmtDb (float v, int)   { return juce::String (v, 1) + " dB"; }
static juce::String fmtSt (float v, int)   { auto i = juce::roundToInt (v); return (i > 0 ? "+" : "") + juce::String (i) + " st"; }
static juce::String fmtCt (float v, int)   { auto i = juce::roundToInt (v); return (i > 0 ? "+" : "") + juce::String (i) + " ct"; }
static juce::String fmtPan (float v, int)
{
    auto i = juce::roundToInt (v * 100.0f);
    if (i == 0) return "C";
    return i < 0 ? "L" + juce::String (-i) : "R" + juce::String (i);
}

static juce::NormalisableRange<float> skewed (float lo, float hi, float centre)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (centre);
    return r;
}

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto addF = [&] (const juce::String& id, const juce::String& name, juce::NormalisableRange<float> range, float def, Fmt fmt)
    {
        layout.add (std::make_unique<APF> (juce::ParameterID { id, 1 }, name, range, def,
                                           juce::AudioParameterFloatAttributes().withStringFromValueFunction (fmt)));
    };
    auto addC = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
    {
        layout.add (std::make_unique<APC> (juce::ParameterID { id, 1 }, name, items, def));
    };
    auto addB = [&] (const juce::String& id, const juce::String& name, bool def)
    {
        layout.add (std::make_unique<APB> (juce::ParameterID { id, 1 }, name, def));
    };
    auto addI = [&] (const juce::String& id, const juce::String& name, int lo, int hi, int def)
    {
        layout.add (std::make_unique<API> (juce::ParameterID { id, 1 }, name, lo, hi, def));
    };

    // ---- Sources --------------------------------------------------------------------------
    for (int s = 0; s < kNumSources; ++s)
    {
        const juce::String n = "Src " + juce::String::charToString ((juce::juce_wchar) ('A' + s)) + " ";
        addB (srcId (s, "on"),     n + "On", s == 0);
        addC (srcId (s, "type"),   n + "Type", sourceTypeNames(), s);
        addF (srcId (s, "level"),  n + "Level", { 0.0f, 1.0f }, 0.8f, fmtPct);
        addF (srcId (s, "pan"),    n + "Pan", { -1.0f, 1.0f }, 0.0f, fmtPan);
        addF (srcId (s, "coarse"), n + "Coarse", { -36.0f, 36.0f, 1.0f }, 0.0f, fmtSt);
        addF (srcId (s, "fine"),   n + "Fine", { -100.0f, 100.0f }, 0.0f, fmtCt);
        addF (srcId (s, "timbre"), n + "Timbre", { 0.0f, 1.0f }, s == 0 ? 0.6667f : 0.5f, fmtPct);
        addF (srcId (s, "color"),  n + "Color", { 0.0f, 1.0f }, 0.5f, fmtPct);
        addF (srcId (s, "spread"), n + "Spread", { 0.0f, 1.0f }, 0.15f, fmtPct);
        addI (srcId (s, "unison"), n + "Unison", 1, 8, s == 0 ? 1 : 4);
        addF (srcId (s, "width"),  n + "Width", { 0.0f, 1.0f }, 0.5f, fmtPct);
        addF (srcId (s, "start"),  n + "Sample Start", { 0.0f, 1.0f }, 0.0f, fmtPct);
        addF (srcId (s, "end"),    n + "Sample End", { 0.0f, 1.0f }, 1.0f, fmtPct);
        addB (srcId (s, "loop"),   n + "Loop", false);
        addB (srcId (s, "reverse"), n + "Reverse", false);
        addF (srcId (s, "speed"),  n + "Speed", { 0.0f, 2.0f }, 1.0f, fmtPct);
        addF (srcId (s, "spitch"), n + "Sample Pitch", { -24.0f, 24.0f, 1.0f }, 0.0f, fmtSt);
        addF (srcId (s, "sfine"),  n + "Sample Fine", { -100.0f, 100.0f }, 0.0f, fmtCt);
        addB (srcId (s, "smpfollow"), n + "Sampler Speed Follows Pitch", true);
        addB (srcId (s, "gsfollow"),  n + "Granular Sample Speed Follows Pitch", false);
    }

    // ---- Morph ----------------------------------------------------------------------------
    addB ("morph_on", "Morph On", false);
    addF ("morph_x", "Morph X", { 0.0f, 1.0f }, 0.5f, fmtPct);
    addF ("morph_y", "Morph Y", { 0.0f, 1.0f }, 0.5f, fmtPct);

    // ---- Filters --------------------------------------------------------------------------
    for (int f = 0; f < 2; ++f)
    {
        const juce::String p = "f" + juce::String (f + 1) + "_";
        const juce::String n = "Filter " + juce::String (f + 1) + " ";
        addC (p + "type",   n + "Type", filterTypeNames(), f == 0 ? (int) ftLP24 : (int) ftOff);
        addF (p + "cutoff", n + "Cutoff", skewed (20.0f, 20000.0f, 1000.0f), f == 0 ? 8000.0f : 2000.0f, fmtHz);
        addF (p + "reso",   n + "Resonance", { 0.0f, 1.0f }, 0.1f, fmtPct);
        addF (p + "drive",  n + "Drive", { 0.0f, 1.0f }, 0.0f, fmtPct);
        addF (p + "env",    n + "Env Amount", { -1.0f, 1.0f }, 0.0f, fmtBip);
        addF (p + "key",    n + "Key Track", { 0.0f, 1.0f }, f == 0 ? 0.3f : 0.0f, fmtPct);
    }
    addC ("filter_routing", "Filter Routing", { "Serial", "Parallel" }, 0);

    // ---- Envelopes ------------------------------------------------------------------------
    const char* envPrefix[] = { "amp_", "fenv_", "menv_" };
    const char* envName[]   = { "Amp ", "Filter Env ", "Mod Env " };
    const float envDef[3][4] = { { 0.005f, 0.3f, 0.8f, 0.3f }, { 0.005f, 0.4f, 0.3f, 0.4f }, { 0.5f, 0.5f, 0.5f, 0.5f } };
    for (int e = 0; e < 3; ++e)
    {
        const juce::String p (envPrefix[e]), n (envName[e]);
        addF (p + "a", n + "Attack",  skewed (0.001f, 10.0f, 0.5f), envDef[e][0], fmtSec);
        addF (p + "d", n + "Decay",   skewed (0.001f, 10.0f, 0.5f), envDef[e][1], fmtSec);
        addF (p + "s", n + "Sustain", { 0.0f, 1.0f },               envDef[e][2], fmtPct);
        addF (p + "r", n + "Release", skewed (0.001f, 15.0f, 0.6f), envDef[e][3], fmtSec);
    }
    addF ("amp_vel", "Velocity Sens", { 0.0f, 1.0f }, 0.5f, fmtPct);

    // ---- LFOs -----------------------------------------------------------------------------
    juce::StringArray divNames;
    for (auto& d : syncDivs()) divNames.add (d.name);
    for (int l = 0; l < kNumLfos; ++l)
    {
        const juce::String n = "LFO " + juce::String (l + 1) + " ";
        addF (lfoId (l, "rate"),   n + "Rate", skewed (0.01f, 30.0f, 2.0f), l == 0 ? 5.0f : 0.3f, fmtHz);
        addC (lfoId (l, "shape"),  n + "Shape", lfoShapeNames(), l == 0 ? 0 : 1);
        addB (lfoId (l, "sync"),   n + "Sync", false);
        addC (lfoId (l, "div"),    n + "Division", divNames, 2);
        addB (lfoId (l, "retrig"), n + "Retrigger", l == 0);
    }

    // ---- Mod matrix -----------------------------------------------------------------------
    for (int m = 0; m < kNumModSlots; ++m)
    {
        const juce::String n = "Mod " + juce::String (m + 1) + " ";
        addC (modId (m, "src"), n + "Source", modSourceNames(), 0);
        addC (modId (m, "dst"), n + "Dest", modDestNames(), 0);
        addF (modId (m, "amt"), n + "Amount", { -1.0f, 1.0f }, 0.0f, fmtBip);
    }

    // ---- Performance ----------------------------------------------------------------------
    for (int m = 0; m < kNumMacros; ++m)
        addF (macroId (m), "Macro " + juce::String (m + 1), { 0.0f, 1.0f }, 0.0f, fmtPct);
    addF ("perf_x", "Perf X", { 0.0f, 1.0f }, 0.5f, fmtPct);
    addF ("perf_y", "Perf Y", { 0.0f, 1.0f }, 0.5f, fmtPct);

    // ---- Arpeggiator ----------------------------------------------------------------------
    juce::StringArray arpRateNames;
    for (auto& d : arpRates()) arpRateNames.add (d.name);
    addB ("arp_on", "Arp On", false);
    addC ("arp_mode", "Arp Mode", arpModeNames(), 0);
    addC ("arp_rate", "Arp Rate", arpRateNames, 3);
    addI ("arp_oct", "Arp Octaves", 1, 4, 1);
    addF ("arp_gate", "Arp Gate", { 0.05f, 1.0f }, 0.5f, fmtPct);
    addF ("arp_swing", "Arp Swing", { 0.0f, 1.0f }, 0.0f, fmtPct);
    addB ("arp_latch", "Arp Latch", false);

    // ---- Effects --------------------------------------------------------------------------
    addB ("dist_on", "Distortion On", false);
    addF ("dist_drive", "Distortion Drive", { 0.0f, 1.0f }, 0.3f, fmtPct);
    addF ("dist_mix", "Distortion Mix", { 0.0f, 1.0f }, 0.5f, fmtPct);
    addB ("cho_on", "Chorus On", false);
    addF ("cho_rate", "Chorus Rate", skewed (0.05f, 5.0f, 0.8f), 0.5f, fmtHz);
    addF ("cho_depth", "Chorus Depth", { 0.0f, 1.0f }, 0.3f, fmtPct);
    addF ("cho_mix", "Chorus Mix", { 0.0f, 1.0f }, 0.4f, fmtPct);
    addB ("dly_on", "Delay On", false);
    addC ("dly_div", "Delay Time", divNames, 5);
    addF ("dly_fb", "Delay Feedback", { 0.0f, 0.95f }, 0.35f, fmtPct);
    addF ("dly_mix", "Delay Mix", { 0.0f, 1.0f }, 0.25f, fmtPct);
    addB ("dly_pp", "Delay Ping-Pong", true);
    addB ("rev_on", "Reverb On", false);
    addF ("rev_size", "Reverb Size", { 0.0f, 1.0f }, 0.6f, fmtPct);
    addF ("rev_damp", "Reverb Damping", { 0.0f, 1.0f }, 0.4f, fmtPct);
    addF ("rev_mix", "Reverb Mix", { 0.0f, 1.0f }, 0.25f, fmtPct);

    // ---- Global ---------------------------------------------------------------------------
    addC ("voice_mode", "Voice Mode", voiceModeNames(), 0);
    addF ("glide", "Glide", skewed (0.0f, 2.0f, 0.2f), 0.0f, fmtSec);
    addI ("bend", "Bend Range", 0, 24, 2);
    addF ("master", "Master", { -48.0f, 6.0f }, -3.0f, fmtDb);

    return layout;
}
}
