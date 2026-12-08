#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <juce_core/juce_core.h>

namespace tmt
{
constexpr float  kPi     = 3.14159265358979f;
constexpr float  kTwoPi  = 6.28318530717959f;
constexpr int    kBlock  = 32;   // control-rate sub-block size in samples

struct FastRandom
{
    uint32_t s = 0x9E3779B9u;
    void seed (uint32_t v) noexcept          { s = v ? v : 0x9E3779B9u; }
    inline uint32_t next() noexcept          { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float bip() noexcept              { return (float) (int32_t) next() * (1.0f / 2147483648.0f); }   // -1..1
    inline float uni() noexcept              { return (float) (next() >> 8) * (1.0f / 16777216.0f); }       // 0..1
};

inline float fastTanh (float x) noexcept
{
    x = std::clamp (x, -3.0f, 3.0f);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

inline float clamp01 (float x) noexcept { return std::clamp (x, 0.0f, 1.0f); }

/** Equal-power pan law, unity gain at centre. */
inline void panGains (float pos, float& l, float& r) noexcept
{
    const float a = (std::clamp (pos, -1.0f, 1.0f) + 1.0f) * 0.25f * kPi;
    l = std::cos (a) * 1.41421356f;
    r = std::sin (a) * 1.41421356f;
}

/** Mono audio used by the granular engine. Immutable once handed to the audio thread. */
struct SampleData
{
    std::vector<float> data;
    double sampleRate = 44100.0;
    double rootHz     = 261.6256;   // MIDI 60
    juce::String name, path;
    std::vector<float> overview;    // peak envelope for the UI

    void buildOverview (int points = 512)
    {
        overview.assign ((size_t) points, 0.0f);
        if (data.empty()) return;
        const size_t per = std::max<size_t> (1, data.size() / (size_t) points);
        float maxPeak = 1.0e-6f;
        for (int i = 0; i < points; ++i)
        {
            float pk = 0.0f;
            const size_t start = (size_t) i * per;
            for (size_t j = start; j < std::min (data.size(), start + per); ++j)
                pk = std::max (pk, std::abs (data[j]));
            overview[(size_t) i] = pk;
            maxPeak = std::max (maxPeak, pk);
        }
        for (auto& v : overview) v /= maxPeak;
    }
};
}
