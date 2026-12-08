#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace tmt
{
    constexpr int kNumSources  = 4;
    constexpr int kNumMacros   = 8;
    constexpr int kNumModSlots = 12;
    constexpr int kNumLfos     = 2;

    enum SourceType { stVA, stAdditive, stGranular, stSpectral, stSampler, stGranSample };
    enum FilterType { ftOff, ftLP12, ftLP24, ftLadder, ftBP, ftHP, ftNotch };
    enum LfoShape   { lsSine, lsTri, lsSawUp, lsSawDown, lsSquare, lsSH };
    enum VoiceMode  { vmPoly, vmMono, vmLegato };
    enum ArpMode    { amUp, amDown, amUpDown, amRandom, amAsPlayed, amChord };

    enum ModSrc
    {
        msNone, msLfo1, msLfo2, msModEnv, msFiltEnv, msVelocity, msKey, msModWheel, msAftertouch, msRandom,
        msMacro1, msMacro2, msMacro3, msMacro4, msMacro5, msMacro6, msMacro7, msMacro8,
        msPerfX, msPerfY,
        msCount
    };

    enum ModDst
    {
        mdNone, mdPitch, mdCutoff1, mdReso1, mdCutoff2, mdMorphX, mdMorphY, mdAmp, mdPan,
        mdTimbreA, mdTimbreB, mdTimbreC, mdTimbreD, mdTimbreAll, mdColorAll,
        mdLevelA, mdLevelB, mdLevelC, mdLevelD, mdSpreadAll,
        mdLfo1Rate, mdLfo2Rate, mdDrive, mdAttack, mdRelease, mdRevMix, mdDlyMix,
        mdCount
    };

    inline juce::StringArray sourceTypeNames() { return { "VA", "Additive", "Granular", "Spectral", "Sampler", "Granular Sample" }; }
    inline juce::StringArray filterTypeNames() { return { "Off", "LP 12", "LP 24", "Ladder", "BP 12", "HP 12", "Notch" }; }
    inline juce::StringArray lfoShapeNames()   { return { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H" }; }
    inline juce::StringArray voiceModeNames()  { return { "Poly", "Mono", "Legato" }; }
    inline juce::StringArray arpModeNames()    { return { "Up", "Down", "Up/Down", "Random", "As Played", "Chord" }; }

    inline juce::StringArray modSourceNames()
    {
        return { "None", "LFO 1", "LFO 2", "Mod Env", "Filter Env", "Velocity", "Key", "Mod Wheel", "Aftertouch", "Random",
                 "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Macro 5", "Macro 6", "Macro 7", "Macro 8",
                 "Perf X", "Perf Y" };
    }

    inline juce::StringArray modDestNames()
    {
        return { "None", "Pitch", "Cutoff 1", "Reso 1", "Cutoff 2", "Morph X", "Morph Y", "Amp", "Pan",
                 "Timbre A", "Timbre B", "Timbre C", "Timbre D", "Timbre All", "Color All",
                 "Level A", "Level B", "Level C", "Level D", "Spread All",
                 "LFO 1 Rate", "LFO 2 Rate", "Drive", "Attack", "Release", "Reverb Mix", "Delay Mix" };
    }

    struct DivInfo { const char* name; double beats; };

    inline const std::array<DivInfo, 10>& syncDivs()
    {
        static const std::array<DivInfo, 10> d {{ { "1/1", 4.0 }, { "1/2", 2.0 }, { "1/4", 1.0 }, { "1/4T", 2.0 / 3.0 },
                                                  { "1/8", 0.5 }, { "1/8D", 0.75 }, { "1/8T", 1.0 / 3.0 },
                                                  { "1/16", 0.25 }, { "1/16T", 1.0 / 6.0 }, { "1/32", 0.125 } }};
        return d;
    }

    inline const std::array<DivInfo, 6>& arpRates()
    {
        static const std::array<DivInfo, 6> d {{ { "1/4", 1.0 }, { "1/8", 0.5 }, { "1/8T", 1.0 / 3.0 },
                                                 { "1/16", 0.25 }, { "1/16T", 1.0 / 6.0 }, { "1/32", 0.125 } }};
        return d;
    }

    inline juce::String srcId (int s, const char* name)
    {
        return juce::String ("src") + juce::String::charToString ((juce::juce_wchar) ('A' + s)) + "_" + name;
    }
    inline juce::String lfoId (int l, const char* name)  { return "lfo" + juce::String (l + 1) + "_" + name; }
    inline juce::String modId (int m, const char* name)  { return "mod" + juce::String (m + 1) + "_" + name; }
    inline juce::String macroId (int m)                  { return "macro" + juce::String (m + 1); }

    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
}
