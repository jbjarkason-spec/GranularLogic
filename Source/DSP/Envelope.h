#pragma once
#include "Common.h"

namespace tmt
{
/** ADSR with linear attack and exponential decay/release (times are to -60 dB). */
class Envelope
{
public:
    enum Stage { Idle, Attack, Decay, Sustain, Release };

    void setSampleRate (double sr) noexcept { sampleRate = (float) sr; }

    void setParams (float a, float d, float s, float r) noexcept
    {
        attackInc = 1.0f / std::max (1.0f, a * sampleRate);
        decayCoef = std::exp (-6.9f / std::max (1.0f, d * sampleRate));
        sustain   = clamp01 (s);
        if (! fastKill)
            releaseCoef = std::exp (-6.9f / std::max (1.0f, r * sampleRate));
    }

    void noteOn() noexcept                { stage = Attack; fastKill = false; }
    void noteOff() noexcept               { if (stage != Idle) stage = Release; }
    void kill (float seconds) noexcept
    {
        fastKill = true;
        releaseCoef = std::exp (-6.9f / std::max (1.0f, seconds * sampleRate));
        if (stage != Idle) stage = Release;
    }
    void reset() noexcept                 { stage = Idle; value = 0.0f; fastKill = false; }
    bool isActive() const noexcept        { return stage != Idle; }
    bool isReleasing() const noexcept     { return stage == Release; }
    float getValue() const noexcept       { return value; }

    inline float next() noexcept
    {
        switch (stage)
        {
            case Attack:
                value += attackInc;
                if (value >= 1.0f) { value = 1.0f; stage = Decay; }
                break;
            case Decay:
                value = sustain + (value - sustain) * decayCoef;
                if (std::abs (value - sustain) < 1.0e-4f) { value = sustain; stage = Sustain; }
                break;
            case Sustain:
                value += (sustain - value) * 0.002f;   // follow sustain changes smoothly
                break;
            case Release:
                value *= releaseCoef;
                if (value < 1.0e-5f) { value = 0.0f; stage = Idle; }
                break;
            case Idle:
            default:
                break;
        }
        return value;
    }

private:
    Stage stage = Idle;
    float sampleRate = 48000.0f, value = 0.0f;
    float attackInc = 0.01f, decayCoef = 0.999f, sustain = 1.0f, releaseCoef = 0.999f;
    bool fastKill = false;
};
}
