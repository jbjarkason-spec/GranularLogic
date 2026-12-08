#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include <array>

namespace tmt
{
struct PresetDef
{
    struct Mod { int src, dst; float amt; };

    juce::String name, category;
    std::array<juce::String, 8> macros;
    std::vector<std::pair<juce::String, float>> values;   // parameter id -> real (denormalised) value
    std::vector<Mod> mods;                               // assigned to matrix slots 1..n
};

const std::vector<PresetDef>& getFactoryPresets();
}
