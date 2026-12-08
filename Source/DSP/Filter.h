#pragma once
#include "Common.h"

namespace tmt
{
/** Zero-delay-feedback state variable filter (Simper/Cytomic topology). */
struct SVF
{
    float ic1 = 0, ic2 = 0, a1 = 1, a2 = 0, a3 = 0, k = 1.4f;

    void set (float g, float kk) noexcept
    {
        k  = kk;
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    inline void process (float v0, float& lp, float& bp, float& hp) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = v0 - k * v1 - v2;
    }
    void reset() noexcept { ic1 = ic2 = 0; }
};

/** 4-pole transistor-ladder style low-pass, TPT one-poles with solved global feedback. */
struct Ladder
{
    float s[4] {}, G = 0.5f, k = 0.0f;

    void set (float g, float res) noexcept
    {
        G = g / (1.0f + g);
        k = res * 3.92f;
    }
    inline float process (float x) noexcept
    {
        const float b  = 1.0f - G;
        const float G2 = G * G, G3 = G2 * G, G4 = G3 * G;
        const float S  = b * (G3 * s[0] + G2 * s[1] + G * s[2] + s[3]);
        float y = fastTanh ((x - k * S) / (1.0f + k * G4));
        for (int i = 0; i < 4; ++i)
        {
            const float v = (y - s[i]) * G;
            const float o = v + s[i];
            s[i] = o + v;
            y = o;
        }
        return y * (1.0f + k * 0.3f);
    }
    void reset() noexcept { s[0] = s[1] = s[2] = s[3] = 0; }
};

/** Stereo multimode filter with pre-drive. */
class FilterUnit
{
public:
    void reset() noexcept
    {
        for (int c = 0; c < 2; ++c) { a[c].reset(); b[c].reset(); lad[c].reset(); }
    }

    void set (int newType, float cutoffHz, float reso, float drive, float sampleRate) noexcept
    {
        if (newType != type) reset();
        type = newType;
        if (type == 0) return;

        const float fc = std::clamp (cutoffHz, 16.0f, sampleRate * 0.45f);
        const float g  = std::tan (kPi * fc / sampleRate);
        reso = clamp01 (reso);

        switch (type)
        {
            case 2: // LP24: Butterworth pair, resonance on 2nd stage
                for (int c = 0; c < 2; ++c)
                {
                    a[c].set (g, 1.8478f);
                    b[c].set (g, 0.7654f * (1.0f - reso) + 0.02f * reso);
                }
                break;
            case 3:
                for (int c = 0; c < 2; ++c) lad[c].set (g, reso);
                break;
            default:
                for (int c = 0; c < 2; ++c) a[c].set (g, 2.0f - 1.97f * reso);
                break;
        }

        drv     = drive;
        drvGain = 1.0f + drive * 10.0f;
        drvComp = 1.0f / (1.0f + drive * 2.5f);
    }

    inline void process (float& l, float& r) noexcept
    {
        if (type == 0) return;
        if (drv > 0.001f)
        {
            l = fastTanh (l * drvGain) * drvComp;
            r = fastTanh (r * drvGain) * drvComp;
        }
        l = tick (0, l);
        r = tick (1, r);
    }

    int getType() const noexcept { return type; }

private:
    inline float tick (int c, float x) noexcept
    {
        float lp, bp, hp;
        switch (type)
        {
            case 1: a[c].process (x, lp, bp, hp); return lp;
            case 2: { a[c].process (x, lp, bp, hp); float l2, b2, h2; b[c].process (lp, l2, b2, h2); return l2; }
            case 3: return lad[c].process (x);
            case 4: a[c].process (x, lp, bp, hp); return bp * a[c].k;   // normalised band-pass
            case 5: a[c].process (x, lp, bp, hp); return hp;
            case 6: a[c].process (x, lp, bp, hp); return lp + hp;
            default: return x;
        }
    }

    SVF a[2], b[2];
    Ladder lad[2];
    int type = -1;
    float drv = 0, drvGain = 1, drvComp = 1;
};
}
