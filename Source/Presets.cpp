#include "Presets.h"
#include "Params.h"

namespace tmt
{
namespace
{
// Shorthand constants
constexpr int VA = stVA, ADD = stAdditive, GRN = stGranular, SPC = stSpectral, SMP = stSampler, GSM = stGranSample;
constexpr float SINE = 0.0f, TRI = 0.3333f, SAW = 0.6667f, SQR = 1.0f;

struct B
{
    PresetDef p;

    B (const char* name, const char* cat)
    {
        p.name = name; p.category = cat;
        for (int i = 0; i < 8; ++i) p.macros[(size_t) i] = "Macro " + juce::String (i + 1);
        set ("srcA_on", 0);   // every preset switches on exactly the sources it uses
    }

    B& set (const juce::String& id, float v) { p.values.push_back ({ id, v }); return *this; }

    B& src (int s, int type, float level, float timbre, float color, float spread, int unison,
            float width = 0.5f, float coarse = 0.0f, float fine = 0.0f, float pan = 0.0f)
    {
        set (srcId (s, "on"), 1); set (srcId (s, "type"), (float) type); set (srcId (s, "level"), level);
        set (srcId (s, "timbre"), timbre); set (srcId (s, "color"), color); set (srcId (s, "spread"), spread);
        set (srcId (s, "unison"), (float) unison); set (srcId (s, "width"), width);
        set (srcId (s, "coarse"), coarse); set (srcId (s, "fine"), fine); set (srcId (s, "pan"), pan);
        return *this;
    }
    B& region (int s, float start, float end, bool loop, bool reverse)
    {
        set (srcId (s, "start"), start); set (srcId (s, "end"), end);
        set (srcId (s, "loop"), loop ? 1.0f : 0.0f); return set (srcId (s, "reverse"), reverse ? 1.0f : 0.0f);
    }
    B& morph (float x, float y) { set ("morph_on", 1); set ("morph_x", x); return set ("morph_y", y); }
    B& f1 (int type, float cut, float reso, float env = 0, float key = 0.3f, float drive = 0)
    {
        set ("f1_type", (float) type); set ("f1_cutoff", cut); set ("f1_reso", reso);
        set ("f1_env", env); set ("f1_key", key); return set ("f1_drive", drive);
    }
    B& f2 (int type, float cut, float reso, float env = 0, float key = 0, bool parallel = false)
    {
        set ("f2_type", (float) type); set ("f2_cutoff", cut); set ("f2_reso", reso);
        set ("f2_env", env); set ("f2_key", key); return set ("filter_routing", parallel ? 1.0f : 0.0f);
    }
    B& env (const char* pre, float a, float d, float s, float r)
    {
        const juce::String p0 (pre);
        set (p0 + "a", a); set (p0 + "d", d); set (p0 + "s", s); return set (p0 + "r", r);
    }
    B& amp (float a, float d, float s, float r, float vel = 0.5f) { env ("amp_", a, d, s, r); return set ("amp_vel", vel); }
    B& fenv (float a, float d, float s, float r) { return env ("fenv_", a, d, s, r); }
    B& menv (float a, float d, float s, float r) { return env ("menv_", a, d, s, r); }
    B& lfo (int l, float rate, int shape, bool retrig = false, int syncDiv = -1)
    {
        set (lfoId (l, "rate"), rate); set (lfoId (l, "shape"), (float) shape); set (lfoId (l, "retrig"), retrig ? 1.0f : 0.0f);
        set (lfoId (l, "sync"), syncDiv >= 0 ? 1.0f : 0.0f);
        if (syncDiv >= 0) set (lfoId (l, "div"), (float) syncDiv);
        return *this;
    }
    B& mod (int s, int d, float amt) { p.mods.push_back ({ s, d, amt }); return *this; }
    B& macro (int m, const char* name, int dst, float amt)
    {
        p.macros[(size_t) m] = name;
        return mod (msMacro1 + m, dst, amt);
    }
    B& voice (int mode, float glide) { set ("voice_mode", (float) mode); return set ("glide", glide); }
    B& dist (float drive, float mix) { set ("dist_on", 1); set ("dist_drive", drive); return set ("dist_mix", mix); }
    B& cho (float rate, float depth, float mix) { set ("cho_on", 1); set ("cho_rate", rate); set ("cho_depth", depth); return set ("cho_mix", mix); }
    B& dly (int div, float fb, float mix, bool pp = true) { set ("dly_on", 1); set ("dly_div", (float) div); set ("dly_fb", fb); set ("dly_mix", mix); return set ("dly_pp", pp ? 1.0f : 0.0f); }
    B& rev (float size, float damp, float mix) { set ("rev_on", 1); set ("rev_size", size); set ("rev_damp", damp); return set ("rev_mix", mix); }
    B& arp (int mode, int rate, int oct, float gate, float swing = 0.0f)
    {
        set ("arp_on", 1); set ("arp_mode", (float) mode); set ("arp_rate", (float) rate);
        set ("arp_oct", (float) oct); set ("arp_gate", gate); return set ("arp_swing", swing);
    }
    B& master (float db) { return set ("master", db); }

    operator PresetDef() const { return p; }
};

// LFO sync division indices (see syncDivs()) and arp rate indices (see arpRates())
enum { D1_1, D1_2, D1_4, D1_4T, D1_8, D1_8D, D1_8T, D1_16, D1_16T, D1_32 };
enum { AR4, AR8, AR8T, AR16, AR16T, AR32 };

std::vector<PresetDef> build()
{
    std::vector<PresetDef> v;

    // ===================================================================== INIT
    v.push_back (B ("Init Patch", "Init")
        .src (0, VA, 0.8f, SAW, 0.5f, 0.15f, 1)
        .macro (0, "Brightness", mdCutoff1, 0.5f)
        .macro (1, "Resonance", mdReso1, 0.6f)
        .macro (2, "Attack", mdAttack, 0.6f)
        .macro (3, "Release", mdRelease, 0.6f));

    // ===================================================================== MORPH
    v.push_back (B ("Morph Explorer", "Morph")
        .src (0, VA, 0.8f, SAW, 0.5f, 0.35f, 5, 0.8f)
        .src (1, ADD, 0.8f, 0.8f, 0.85f, 0.1f, 5, 0.7f)
        .src (2, GRN, 0.8f, 0.12f, 0.55f, 0.3f, 6, 0.9f)
        .src (3, SPC, 0.8f, 0.8f, 0.5f, 0.05f, 5, 0.8f, 12)
        .morph (0.5f, 0.5f)
        .f1 (ftLP24, 6000, 0.1f, 0.0f, 0.3f)
        .amp (0.08f, 1.0f, 0.9f, 1.5f)
        .lfo (1, 0.06f, lsSine)
        .mod (msLfo2, mdMorphX, 0.2f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Motion", mdLfo2Rate, 0.6f)
        .macro (2, "Timbre", mdTimbreAll, 0.3f)
        .macro (3, "Spread", mdSpreadAll, 0.4f)
        .macro (4, "Attack", mdAttack, 0.6f)
        .macro (5, "Space", mdRevMix, 0.5f)
        .cho (0.4f, 0.3f, 0.3f).rev (0.75f, 0.4f, 0.25f).master (-4));

    // ===================================================================== PADS
    v.push_back (B ("Aurora Veil", "Pads")
        .src (0, VA, 0.75f, SAW, 0.5f, 0.4f, 7, 0.9f)
        .src (3, SPC, 0.75f, 0.75f, 0.45f, 0.1f, 4, 0.8f, 12)
        .morph (0.5f, 0.5f)
        .f1 (ftLP24, 2200, 0.15f, 0.2f, 0.3f)
        .fenv (1.5f, 2.0f, 0.6f, 3.0f)
        .amp (1.2f, 1.0f, 0.9f, 2.8f)
        .lfo (0, 0.4f, lsSine).lfo (1, 0.12f, lsTri)
        .mod (msLfo2, mdMorphX, 0.35f)
        .mod (msLfo1, mdCutoff1, 0.03f)
        .macro (0, "Brightness", mdCutoff1, 0.45f)
        .macro (1, "Shimmer", mdSpreadAll, 0.5f)
        .macro (2, "Air", mdMorphY, -0.5f)
        .macro (3, "Swell", mdAttack, 0.6f)
        .macro (4, "Tail", mdRelease, 0.5f)
        .macro (5, "Space", mdRevMix, 0.5f)
        .macro (6, "Motion", mdLfo2Rate, 0.5f)
        .macro (7, "Soften", mdTimbreA, -0.33f)
        .cho (0.3f, 0.35f, 0.35f).rev (0.85f, 0.35f, 0.35f).master (-2));

    v.push_back (B ("Glass Cathedral", "Pads")
        .src (0, ADD, 0.75f, 0.75f, 0.5f, 0.35f, 6, 0.8f)
        .src (2, GRN, 0.75f, 0.85f, 0.55f, 0.35f, 6, 1.0f, 12)
        .morph (0.0f, 0.5f)
        .f1 (ftLP12, 6500, 0.1f, 0.0f, 0.2f)
        .amp (0.9f, 1.0f, 0.85f, 3.5f)
        .lfo (0, 0.2f, lsSine).lfo (1, 0.08f, lsTri)
        .mod (msLfo2, mdMorphY, 0.4f)
        .mod (msLfo1, mdTimbreC, 0.1f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Bells", mdMorphY, 0.5f)
        .macro (2, "Sparkle", mdTimbreA, 0.25f)
        .macro (3, "Stretch", mdSpreadAll, 0.4f)
        .macro (4, "Swell", mdAttack, 0.6f)
        .macro (5, "Space", mdRevMix, 0.5f)
        .macro (6, "Echoes", mdDlyMix, 0.4f)
        .macro (7, "Motion", mdLfo2Rate, 0.6f)
        .dly (D1_8D, 0.4f, 0.18f).rev (0.9f, 0.3f, 0.4f).master (-2));

    v.push_back (B ("Dust Choir", "Pads")
        .src (0, GRN, 0.85f, 0.3f, 0.6f, 0.45f, 7, 1.0f)
        .src (1, SPC, 0.65f, 0.6f, 0.5f, 0.0f, 5, 0.8f)
        .morph (0.3f, 1.0f)
        .f1 (ftLP24, 5000, 0.05f, 0.0f, 0.2f)
        .amp (0.7f, 1.0f, 0.9f, 2.5f)
        .lfo (0, 0.3f, lsSine).lfo (1, 0.05f, lsTri)
        .mod (msLfo2, mdTimbreA, 0.25f)
        .mod (msLfo1, mdMorphX, 0.2f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Vowel", mdTimbreA, 0.3f)
        .macro (2, "Breath", mdMorphX, 0.5f)
        .macro (3, "Scatter", mdSpreadAll, 0.4f)
        .macro (4, "Swell", mdAttack, 0.6f)
        .macro (5, "Space", mdRevMix, 0.5f)
        .cho (0.25f, 0.3f, 0.3f).rev (0.8f, 0.4f, 0.35f).master (1));

    v.push_back (B ("Slow Tides", "Pads")
        .src (0, VA, 0.75f, SAW, 0.5f, 0.25f, 3, 0.7f)
        .src (1, VA, 0.75f, SQR, 0.35f, 0.25f, 3, 0.7f, -12)
        .morph (0.5f, 1.0f)
        .f1 (ftLP24, 900, 0.35f, 0.15f, 0.3f)
        .amp (1.5f, 1.0f, 1.0f, 3.0f)
        .lfo (0, 0.07f, lsSine).lfo (1, 0.11f, lsTri)
        .mod (msLfo1, mdCutoff1, 0.2f)
        .mod (msLfo2, mdMorphX, 0.4f)
        .macro (0, "Brightness", mdCutoff1, 0.5f)
        .macro (1, "Resonance", mdReso1, 0.5f)
        .macro (2, "Tide Speed", mdLfo1Rate, 0.6f)
        .macro (3, "Warmth", mdDrive, 0.6f)
        .macro (4, "Tail", mdRelease, 0.5f)
        .macro (5, "Space", mdRevMix, 0.5f)
        .cho (0.4f, 0.4f, 0.4f).rev (0.8f, 0.5f, 0.3f).master (-3));

    v.push_back (B ("Frozen Air", "Pads")
        .src (0, SPC, 0.85f, 0.92f, 0.55f, 0.05f, 6, 0.9f)
        .src (3, ADD, 0.6f, 0.85f, 0.7f, 0.2f, 4, 0.8f, 12)
        .morph (0.5f, 0.5f)
        .f1 (ftLP12, 9000, 0.05f, 0.0f, 0.0f)
        .f2 (ftHP, 250, 0.1f)
        .amp (2.0f, 1.0f, 1.0f, 4.0f)
        .lfo (1, 0.09f, lsTri)
        .mod (msLfo2, mdMorphX, 0.45f)
        .macro (0, "Breath", mdTimbreA, -0.5f)
        .macro (1, "Darken", mdCutoff1, -0.3f)
        .macro (2, "Shine", mdMorphX, 0.5f)
        .macro (3, "Swell", mdAttack, 0.6f)
        .macro (4, "Space", mdRevMix, 0.5f)
        .macro (5, "Motion", mdLfo2Rate, 0.6f)
        .dly (D1_4, 0.45f, 0.15f).rev (0.95f, 0.2f, 0.45f).master (-1));

    // ===================================================================== KEYS
    v.push_back (B ("Velvet EP", "Keys")
        .src (0, ADD, 0.8f, 0.3f, 0.35f, 0.3f, 3, 0.3f)
        .src (1, VA, 0.35f, SINE, 0.5f, 0.0f, 1, 0.0f)
        .f1 (ftLP12, 3000, 0.05f, 0.25f, 0.5f)
        .fenv (0.001f, 0.8f, 0.1f, 0.5f)
        .amp (0.002f, 2.2f, 0.25f, 0.45f, 0.7f)
        .menv (0.001f, 0.5f, 0.0f, 0.3f)
        .lfo (0, 4.5f, lsSine)
        .mod (msModEnv, mdTimbreA, 0.35f)
        .mod (msVelocity, mdTimbreA, 0.3f)
        .mod (msLfo1, mdPan, 0.2f)
        .macro (0, "Tone", mdCutoff1, 0.4f)
        .macro (1, "Bark", mdTimbreA, 0.3f)
        .macro (2, "Release", mdRelease, 0.6f)
        .macro (3, "Drive", mdDrive, 0.5f)
        .macro (4, "Room", mdRevMix, 0.4f)
        .macro (5, "Tine Stretch", mdSpreadAll, 0.4f)
        .cho (0.6f, 0.25f, 0.3f).rev (0.5f, 0.5f, 0.18f).master (0));

    v.push_back (B ("Crystal Bells", "Keys")
        .src (0, ADD, 0.8f, 0.8f, 0.5f, 0.62f, 4, 0.7f)
        .src (1, ADD, 0.4f, 0.5f, 0.9f, 0.4f, 2, 0.5f, 12)
        .f1 (ftLP12, 12000, 0.0f, 0.0f, 0.0f)
        .amp (0.001f, 3.0f, 0.0f, 3.0f, 0.6f)
        .menv (0.001f, 0.9f, 0.0f, 1.0f)
        .mod (msModEnv, mdTimbreAll, 0.3f)
        .mod (msVelocity, mdTimbreA, 0.2f)
        .macro (0, "Metal", mdSpreadAll, 0.3f)
        .macro (1, "Brightness", mdTimbreAll, 0.3f)
        .macro (2, "Ring", mdRelease, 0.5f)
        .macro (3, "Echoes", mdDlyMix, 0.4f)
        .macro (4, "Space", mdRevMix, 0.5f)
        .dly (D1_8D, 0.35f, 0.2f).rev (0.8f, 0.3f, 0.3f).master (-3));

    v.push_back (B ("Marimba Glow", "Keys")
        .src (0, ADD, 0.8f, 0.35f, 0.9f, 0.7f, 2, 0.4f)
        .src (1, VA, 0.3f, SINE, 0.5f, 0.0f, 1, 0.0f)
        .f1 (ftLP12, 6000, 0.0f, 0.0f, 0.5f)
        .amp (0.001f, 0.7f, 0.0f, 0.6f, 0.7f)
        .menv (0.001f, 0.15f, 0.0f, 0.1f)
        .mod (msModEnv, mdTimbreA, 0.4f)
        .mod (msVelocity, mdTimbreA, 0.2f)
        .macro (0, "Hardness", mdTimbreA, 0.3f)
        .macro (1, "Body", mdLevelB, 1.0f)
        .macro (2, "Ring", mdRelease, 0.6f)
        .macro (3, "Wood", mdSpreadAll, -0.4f)
        .macro (4, "Room", mdRevMix, 0.4f)
        .rev (0.55f, 0.5f, 0.18f).master (-2));

    // ===================================================================== BASS
    v.push_back (B ("Sub Foundation", "Bass")
        .src (0, VA, 0.8f, SINE, 0.5f, 0.0f, 1, 0.0f, -12)
        .src (1, VA, 0.5f, SAW, 0.5f, 0.15f, 2, 0.3f)
        .f1 (ftLP24, 350, 0.2f, 0.35f, 0.5f)
        .fenv (0.001f, 0.35f, 0.15f, 0.3f)
        .amp (0.002f, 0.5f, 0.9f, 0.15f)
        .voice (vmLegato, 0.04f)
        .mod (msModWheel, mdCutoff1, 0.3f)
        .macro (0, "Growl", mdCutoff1, 0.4f)
        .macro (1, "Sub", mdLevelA, 0.5f)
        .macro (2, "Drive", mdDrive, 0.7f)
        .macro (3, "Resonance", mdReso1, 0.5f)
        .dist (0.25f, 0.3f).master (-2));

    v.push_back (B ("Acid Morph", "Bass")
        .src (0, VA, 0.9f, SAW, 0.5f, 0.0f, 1, 0.0f, -12)
        .src (1, VA, 0.9f, SQR, 0.5f, 0.0f, 1, 0.0f, -12)
        .morph (0.15f, 1.0f)
        .f1 (ftLadder, 250, 0.78f, 0.55f, 0.3f, 0.35f)
        .fenv (0.001f, 0.22f, 0.0f, 0.2f)
        .amp (0.001f, 0.3f, 0.8f, 0.08f, 0.6f)
        .voice (vmLegato, 0.07f)
        .mod (msVelocity, mdCutoff1, 0.15f)
        .mod (msModWheel, mdCutoff1, 0.4f)
        .macro (0, "Cutoff", mdCutoff1, 0.5f)
        .macro (1, "Resonance", mdReso1, 0.22f)
        .macro (2, "Saw/Square", mdMorphX, 0.85f)
        .macro (3, "Drive", mdDrive, 0.6f)
        .macro (4, "Echo", mdDlyMix, 0.4f)
        .dist (0.4f, 0.35f).dly (D1_8D, 0.3f, 0.15f).master (-4));

    v.push_back (B ("Growl Engine", "Bass")
        .src (0, VA, 0.8f, SQR, 0.3f, 0.2f, 3, 0.5f, -12)
        .src (1, ADD, 0.6f, 0.7f, 0.15f, 0.1f, 4, 0.3f, -12)
        .morph (0.5f, 1.0f)
        .f1 (ftLP24, 600, 0.45f, 0.3f, 0.3f)
        .fenv (0.001f, 0.3f, 0.2f, 0.3f)
        .amp (0.002f, 0.4f, 0.9f, 0.12f)
        .voice (vmLegato, 0.03f)
        .lfo (0, 2.0f, lsSine, true, D1_8)
        .mod (msLfo1, mdCutoff1, 0.25f)
        .mod (msLfo1, mdMorphX, 0.4f)
        .mod (msModWheel, mdLfo1Rate, 0.25f)
        .macro (0, "Cutoff", mdCutoff1, 0.4f)
        .macro (1, "Wobble Rate", mdLfo1Rate, 0.25f)
        .macro (2, "Drive", mdDrive, 0.6f)
        .macro (3, "Resonance", mdReso1, 0.4f)
        .dist (0.5f, 0.5f).master (-4));

    v.push_back (B ("Rubber Pluck Bass", "Bass")
        .src (0, VA, 0.9f, SQR, 0.25f, 0.0f, 1, 0.0f, -12)
        .src (1, VA, 0.5f, SINE, 0.5f, 0.0f, 1, 0.0f, -12)
        .f1 (ftLP12, 300, 0.45f, 0.45f, 0.4f)
        .fenv (0.001f, 0.18f, 0.0f, 0.1f)
        .amp (0.001f, 0.4f, 0.5f, 0.1f, 0.6f)
        .mod (msVelocity, mdCutoff1, 0.2f)
        .macro (0, "Cutoff", mdCutoff1, 0.4f)
        .macro (1, "Squelch", mdReso1, 0.4f)
        .macro (2, "Length", mdRelease, 0.5f)
        .macro (3, "Width", mdColorAll, 0.25f)
        .master (-6));

    // ===================================================================== LEADS
    v.push_back (B ("Solar Lead", "Leads")
        .src (0, VA, 0.8f, SAW, 0.5f, 0.3f, 5, 0.6f)
        .src (1, VA, 0.4f, SQR, 0.5f, 0.0f, 1, 0.0f, 12)
        .f1 (ftLP24, 3500, 0.2f, 0.2f, 0.5f)
        .fenv (0.005f, 0.5f, 0.5f, 0.4f)
        .amp (0.005f, 0.3f, 0.9f, 0.25f)
        .voice (vmLegato, 0.08f)
        .lfo (0, 5.5f, lsSine)
        .mod (msLfo1, mdPitch, 0.008f)
        .mod (msAftertouch, mdCutoff1, 0.2f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Width", mdSpreadAll, 0.4f)
        .macro (2, "Octave", mdLevelB, 0.8f)
        .macro (3, "Drive", mdDrive, 0.5f)
        .macro (4, "Echo", mdDlyMix, 0.4f)
        .macro (5, "Space", mdRevMix, 0.4f)
        .dly (D1_8D, 0.4f, 0.2f).rev (0.6f, 0.4f, 0.2f).master (-4));

    v.push_back (B ("Glass Lead", "Leads")
        .src (0, ADD, 0.8f, 0.9f, 1.0f, 0.0f, 3, 0.4f)
        .src (1, VA, 0.45f, TRI, 0.5f, 0.1f, 2, 0.5f, 12)
        .f1 (ftLP12, 6000, 0.15f, 0.0f, 0.5f)
        .amp (0.01f, 0.5f, 0.85f, 0.35f)
        .voice (vmLegato, 0.05f)
        .lfo (0, 5.0f, lsSine)
        .mod (msLfo1, mdPitch, 0.008f)
        .mod (msVelocity, mdTimbreA, 0.2f)
        .macro (0, "Brightness", mdTimbreA, 0.3f)
        .macro (1, "Fill", mdColorAll, -0.5f)
        .macro (2, "Octave Glass", mdLevelB, 0.6f)
        .macro (3, "Echo", mdDlyMix, 0.4f)
        .macro (4, "Space", mdRevMix, 0.4f)
        .dly (D1_8, 0.35f, 0.25f).rev (0.6f, 0.4f, 0.2f).master (-4));

    v.push_back (B ("Vowel Talker", "Leads")
        .src (0, GRN, 0.9f, 0.1f, 0.35f, 0.05f, 6, 0.5f)
        .src (1, VA, 0.35f, SAW, 0.5f, 0.2f, 3, 0.4f)
        .f1 (ftLP24, 5000, 0.05f, 0.0f, 0.3f)
        .amp (0.01f, 0.4f, 0.9f, 0.3f)
        .voice (vmLegato, 0.06f)
        .lfo (0, 5.5f, lsSine)
        .mod (msLfo1, mdPitch, 0.008f)
        .mod (msPerfX, mdTimbreA, 0.25f)
        .mod (msModWheel, mdTimbreA, 0.5f)
        .macro (0, "Vowel", mdTimbreA, 0.5f)
        .macro (1, "Brightness", mdCutoff1, 0.3f)
        .macro (2, "Buzz", mdLevelB, 0.8f)
        .macro (3, "Grit", mdSpreadAll, 0.4f)
        .cho (0.5f, 0.3f, 0.3f).dly (D1_8D, 0.3f, 0.15f).master (0));

    // ===================================================================== PLUCKS & SEQUENCES
    v.push_back (B ("Prism Pluck", "Plucks")
        .src (0, VA, 0.8f, SAW, 0.5f, 0.25f, 3, 0.7f)
        .src (1, ADD, 0.5f, 0.8f, 0.5f, 0.1f, 3, 0.6f, 12)
        .f1 (ftLP24, 500, 0.25f, 0.55f, 0.5f)
        .fenv (0.001f, 0.3f, 0.0f, 0.3f)
        .amp (0.001f, 0.6f, 0.0f, 0.5f)
        .mod (msVelocity, mdCutoff1, 0.25f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Release", mdRelease, 0.5f)
        .macro (2, "Sparkle", mdLevelB, 0.6f)
        .macro (3, "Echo", mdDlyMix, 0.4f)
        .macro (4, "Space", mdRevMix, 0.4f)
        .dly (D1_8D, 0.4f, 0.25f).rev (0.7f, 0.4f, 0.25f).master (-3));

    v.push_back (B ("Arp Crystals", "Plucks")
        .src (0, ADD, 0.8f, 0.75f, 0.55f, 0.4f, 4, 0.7f)
        .src (1, VA, 0.4f, SINE, 0.5f, 0.0f, 1, 0.0f, 12)
        .f1 (ftLP12, 7000, 0.0f, 0.0f, 0.3f)
        .amp (0.001f, 0.35f, 0.0f, 0.35f)
        .menv (0.001f, 0.2f, 0.0f, 0.2f)
        .arp (amUp, AR16, 2, 0.5f)
        .mod (msModEnv, mdTimbreA, 0.3f)
        .macro (0, "Brightness", mdTimbreAll, 0.3f)
        .macro (1, "Length", mdRelease, 0.5f)
        .macro (2, "Echo", mdDlyMix, 0.4f)
        .macro (3, "Space", mdRevMix, 0.4f)
        .macro (4, "Metal", mdSpreadAll, 0.5f)
        .dly (D1_8T, 0.45f, 0.25f).rev (0.7f, 0.3f, 0.25f).master (-4));

    v.push_back (B ("Pulse Runner", "Plucks")
        .src (0, VA, 0.85f, SQR, 0.4f, 0.2f, 2, 0.5f)
        .f1 (ftLP24, 700, 0.4f, 0.35f, 0.3f)
        .fenv (0.001f, 0.15f, 0.0f, 0.15f)
        .amp (0.001f, 0.2f, 0.3f, 0.15f)
        .arp (amUpDown, AR16, 2, 0.45f)
        .lfo (1, 0.5f, lsTri, false, D1_1)
        .mod (msLfo2, mdCutoff1, 0.2f)
        .mod (msVelocity, mdCutoff1, 0.1f)
        .macro (0, "Cutoff", mdCutoff1, 0.4f)
        .macro (1, "Resonance", mdReso1, 0.4f)
        .macro (2, "PWM", mdColorAll, 0.4f)
        .macro (3, "Echo", mdDlyMix, 0.4f)
        .dly (D1_8T, 0.4f, 0.2f).master (-4));

    // ===================================================================== TEXTURES
    v.push_back (B ("Granular Drift", "Textures")
        .src (0, GRN, 0.9f, 0.5f, 0.8f, 0.7f, 8, 1.0f)
        .src (2, SPC, 0.5f, 0.3f, 0.3f, 0.0f, 3, 1.0f, -12)
        .morph (0.0f, 0.7f)
        .f1 (ftLP24, 4000, 0.1f, 0.0f, 0.2f)
        .amp (2.0f, 1.0f, 1.0f, 5.0f)
        .lfo (0, 0.03f, lsTri).lfo (1, 0.07f, lsSine)
        .mod (msLfo1, mdTimbreA, 0.45f)
        .mod (msLfo2, mdMorphY, 0.3f)
        .macro (0, "Position", mdTimbreA, 0.5f)
        .macro (1, "Scatter", mdSpreadAll, 0.3f)
        .macro (2, "Brightness", mdCutoff1, 0.4f)
        .macro (3, "Rumble", mdMorphY, -0.6f)
        .macro (4, "Drift Speed", mdLfo1Rate, 0.6f)
        .macro (5, "Space", mdRevMix, 0.5f)
        .rev (0.95f, 0.5f, 0.45f).master (0));

    v.push_back (B ("Breath Machine", "Textures")
        .src (0, SPC, 0.85f, 0.3f, 0.5f, 0.0f, 4, 1.0f)
        .src (1, SPC, 0.85f, 0.85f, 0.4f, 0.1f, 6, 0.8f)
        .morph (0.5f, 1.0f)
        .f1 (ftLP24, 3000, 0.2f, 0.0f, 0.3f)
        .amp (0.6f, 1.0f, 0.9f, 2.0f)
        .lfo (0, 0.15f, lsSine).lfo (1, 0.23f, lsTri)
        .mod (msLfo1, mdMorphX, 0.45f)
        .mod (msLfo2, mdCutoff1, 0.1f)
        .macro (0, "Tone", mdMorphX, 0.5f)
        .macro (1, "Brightness", mdCutoff1, 0.4f)
        .macro (2, "Focus", mdTimbreAll, 0.3f)
        .macro (3, "Breath Rate", mdLfo1Rate, 0.6f)
        .macro (4, "Space", mdRevMix, 0.5f)
        .cho (0.3f, 0.4f, 0.3f).rev (0.8f, 0.4f, 0.3f).master (-3));

    v.push_back (B ("Metallic Swarm", "Textures")
        .src (0, ADD, 0.8f, 0.7f, 0.5f, 1.0f, 5, 1.0f)
        .src (1, VA, 0.6f, SAW, 0.5f, 0.85f, 8, 1.0f)
        .morph (0.5f, 1.0f)
        .f1 (ftLP24, 3000, 0.35f, 0.0f, 0.3f)
        .amp (0.4f, 1.0f, 0.8f, 2.0f)
        .lfo (0, 0.2f, lsTri).lfo (1, 3.0f, lsSH)
        .mod (msLfo1, mdMorphX, 0.5f)
        .mod (msLfo2, mdPan, 0.3f)
        .macro (0, "Order", mdSpreadAll, -0.6f)
        .macro (1, "Brightness", mdCutoff1, 0.4f)
        .macro (2, "Ring", mdReso1, 0.4f)
        .macro (3, "Swarm Speed", mdLfo2Rate, 0.5f)
        .macro (4, "Space", mdRevMix, 0.5f)
        .macro (5, "Grit", mdDrive, 0.6f)
        .dist (0.3f, 0.25f).rev (0.8f, 0.3f, 0.3f).master (-5));

    v.push_back (B ("Dark Matter Drone", "Textures")
        .src (0, VA, 0.8f, SAW, 0.5f, 0.35f, 5, 0.9f, -12)
        .src (1, VA, 0.6f, SAW, 0.5f, 0.35f, 3, 0.9f, -24)
        .src (2, GRN, 0.5f, 0.9f, 0.7f, 0.5f, 6, 1.0f)
        .f1 (ftLadder, 400, 0.55f, 0.0f, 0.2f, 0.3f)
        .amp (3.0f, 1.0f, 1.0f, 6.0f)
        .lfo (0, 0.04f, lsSine).lfo (1, 0.1f, lsTri)
        .mod (msLfo1, mdCutoff1, 0.25f)
        .mod (msLfo2, mdLevelC, 0.8f)
        .macro (0, "Open", mdCutoff1, 0.5f)
        .macro (1, "Resonance", mdReso1, 0.4f)
        .macro (2, "Heat", mdDrive, 0.6f)
        .macro (3, "Glass", mdLevelC, 0.8f)
        .macro (4, "Void", mdRevMix, 0.5f)
        .rev (0.95f, 0.6f, 0.4f).master (-5));

    // ===================================================================== SAMPLER
    v.push_back (B ("Vox Loop", "Sampler")
        .src (0, SMP, 0.9f, 0.5f, 0.5f, 0.5f, 1, 0.5f)
        .region (0, 0.06f, 0.55f, true, false)
        .f1 (ftLP24, 7000, 0.1f, 0.0f, 0.3f)
        .amp (0.02f, 1.0f, 1.0f, 0.8f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Release", mdRelease, 0.6f)
        .macro (2, "Space", mdRevMix, 0.5f)
        .cho (0.4f, 0.3f, 0.3f).rev (0.7f, 0.4f, 0.25f).master (5));

    v.push_back (B ("Reverse Vox", "Sampler")
        .src (0, SMP, 0.9f, 0.5f, 0.5f, 0.3f, 1, 0.5f)
        .region (0, 0.25f, 0.75f, false, true)
        .f1 (ftLP12, 9000, 0.0f, 0.0f, 0.3f)
        .amp (0.005f, 1.0f, 1.0f, 1.2f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Echo", mdDlyMix, 0.4f)
        .macro (2, "Space", mdRevMix, 0.5f)
        .dly (D1_8D, 0.4f, 0.2f).rev (0.9f, 0.3f, 0.4f).master (5));

    // ===================================================================== GRANULAR SAMPLE
    v.push_back (B ("Stretched Choir", "Granular Sample")
        .src (0, GSM, 0.9f, 0.5f, 0.6f, 0.25f, 6, 0.9f)
        .region (0, 0.03f, 0.95f, true, false)
        .set (srcId (0, "speed"), 0.15f)
        .f1 (ftLP24, 6000, 0.1f, 0.0f, 0.2f)
        .amp (0.6f, 1.0f, 1.0f, 3.0f)
        .macro (0, "Swell", mdAttack, 0.6f)
        .macro (1, "Brightness", mdCutoff1, 0.4f)
        .macro (2, "Scatter", mdSpreadAll, 0.4f)
        .macro (3, "Space", mdRevMix, 0.5f)
        .cho (0.3f, 0.3f, 0.3f).rev (0.85f, 0.4f, 0.35f).master (5));

    v.push_back (B ("Reverse Smear", "Granular Sample")
        .src (0, GSM, 0.9f, 0.5f, 0.75f, 0.45f, 7, 1.0f)
        .region (0, 0.1f, 0.9f, true, true)
        .set (srcId (0, "speed"), 0.5f)
        .f1 (ftLP12, 8000, 0.0f, 0.0f, 0.2f)
        .amp (1.0f, 1.0f, 1.0f, 3.5f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Scatter", mdSpreadAll, 0.4f)
        .macro (2, "Echo", mdDlyMix, 0.4f)
        .macro (3, "Space", mdRevMix, 0.5f)
        .dly (D1_4, 0.4f, 0.2f).rev (0.9f, 0.4f, 0.4f).master (3));

    // ===================================================================== STRINGS & BRASS
    v.push_back (B ("Analog Strings", "Strings")
        .src (0, VA, 0.8f, SAW, 0.5f, 0.33f, 6, 1.0f)
        .src (1, VA, 0.4f, SAW, 0.5f, 0.33f, 4, 1.0f, 12)
        .f1 (ftLP12, 3200, 0.05f, 0.0f, 0.4f)
        .amp (0.35f, 1.0f, 0.9f, 0.9f)
        .mod (msVelocity, mdCutoff1, 0.15f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Bow", mdAttack, 0.6f)
        .macro (2, "Release", mdRelease, 0.5f)
        .macro (3, "Octave", mdLevelB, 0.8f)
        .macro (4, "Ensemble", mdSpreadAll, 0.4f)
        .macro (5, "Hall", mdRevMix, 0.4f)
        .cho (0.5f, 0.35f, 0.35f).rev (0.75f, 0.5f, 0.25f).master (-4));

    v.push_back (B ("Brass Section", "Strings")
        .src (0, VA, 0.85f, SAW, 0.5f, 0.2f, 3, 0.6f)
        .f1 (ftLP24, 700, 0.1f, 0.45f, 0.5f)
        .fenv (0.06f, 0.5f, 0.45f, 0.3f)
        .amp (0.03f, 0.3f, 0.9f, 0.25f, 0.6f)
        .lfo (0, 5.0f, lsSine)
        .mod (msVelocity, mdCutoff1, 0.2f)
        .mod (msLfo1, mdPitch, 0.004f)
        .mod (msAftertouch, mdCutoff1, 0.2f)
        .macro (0, "Brightness", mdCutoff1, 0.4f)
        .macro (1, "Swell", mdAttack, 0.6f)
        .macro (2, "Section", mdSpreadAll, 0.4f)
        .macro (3, "Bite", mdDrive, 0.6f)
        .macro (4, "Hall", mdRevMix, 0.4f)
        .rev (0.6f, 0.5f, 0.2f).master (-4));

    return v;
}
}

const std::vector<PresetDef>& getFactoryPresets()
{
    static const std::vector<PresetDef> presets = build();
    return presets;
}
}
