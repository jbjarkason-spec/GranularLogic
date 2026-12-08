#pragma once
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "Common.h"

namespace tmt
{
struct FxParams
{
    bool  distOn = false; float distDrive = 0.3f, distMix = 0.5f;
    bool  choOn = false;  float choRate = 0.5f, choDepth = 0.3f, choMix = 0.4f;
    bool  dlyOn = false;  double dlyBeats = 0.75; float dlyFb = 0.35f, dlyMix = 0.25f; bool dlyPP = true;
    bool  revOn = false;  float revSize = 0.6f, revDamp = 0.4f, revMix = 0.25f;
};

/** Master effects rack: distortion > chorus > tempo delay > reverb. */
class Effects
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) maxBlock, 2 };
        chorus.prepare (spec);
        chorus.setCentreDelay (7.0f);
        chorus.setFeedback (0.1f);
        reverb.setSampleRate (sampleRate);
        const int dlen = (int) (sampleRate * 4.0) + 8;
        for (auto& d : dl) d.assign ((size_t) dlen, 0.0f);
        reset();
    }

    void reset()
    {
        chorus.reset();
        reverb.reset();
        for (auto& d : dl) std::fill (d.begin(), d.end(), 0.0f);
        wpos = 0; dlyLP[0] = dlyLP[1] = 0; curDelay = -1;
        dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0;
    }

    size_t getMemoryBytes() const noexcept { return (dl[0].capacity() + dl[1].capacity()) * sizeof (float); }

    void process (juce::AudioBuffer<float>& buf, const FxParams& p, double bpm)
    {
        const int n = buf.getNumSamples();
        float* L = buf.getWritePointer (0);
        float* R = buf.getNumChannels() > 1 ? buf.getWritePointer (1) : buf.getWritePointer (0);

        if (p.distOn)
        {
            const float g = 1.0f + p.distDrive * 24.0f;
            const float comp = 1.0f / fastTanh (0.5f * g + 0.0001f) * 0.5f;
            for (int i = 0; i < n; ++i)
            {
                const float wl = fastTanh (L[i] * g + 0.1f * p.distDrive) - fastTanh (0.1f * p.distDrive);
                const float wr = fastTanh (R[i] * g + 0.1f * p.distDrive) - fastTanh (0.1f * p.distDrive);
                L[i] += (wl * comp - L[i]) * p.distMix;
                R[i] += (wr * comp - R[i]) * p.distMix;
            }
        }

        if (p.choOn && buf.getNumChannels() > 1)
        {
            chorus.setRate (p.choRate);
            chorus.setDepth (p.choDepth);
            chorus.setMix (p.choMix);
            juce::dsp::AudioBlock<float> block (buf);
            chorus.process (juce::dsp::ProcessContextReplacing<float> (block));
        }

        if (p.dlyOn)
        {
            const int len = (int) dl[0].size();
            const float target = (float) std::clamp (p.dlyBeats * 60.0 / std::clamp (bpm, 20.0, 400.0) * sr, 16.0, (double) len - 4);
            if (curDelay < 0) curDelay = target;
            const float lpc = 0.35f;
            for (int i = 0; i < n; ++i)
            {
                curDelay += (target - curDelay) * 0.0005f;
                float rp = (float) wpos - curDelay;
                if (rp < 0) rp += (float) len;
                const int i0 = (int) rp;
                const int i1 = (i0 + 1) % len;
                const float fr = rp - (float) i0;
                const float yl = dl[0][(size_t) i0] + (dl[0][(size_t) i1] - dl[0][(size_t) i0]) * fr;
                const float yr = dl[1][(size_t) i0] + (dl[1][(size_t) i1] - dl[1][(size_t) i0]) * fr;
                dlyLP[0] += (yl - dlyLP[0]) * lpc;
                dlyLP[1] += (yr - dlyLP[1]) * lpc;
                if (p.dlyPP)
                {
                    dl[0][(size_t) wpos] = (L[i] + R[i]) * 0.5f + dlyLP[1] * p.dlyFb;
                    dl[1][(size_t) wpos] = dlyLP[0] * p.dlyFb;
                }
                else
                {
                    dl[0][(size_t) wpos] = L[i] + dlyLP[0] * p.dlyFb;
                    dl[1][(size_t) wpos] = R[i] + dlyLP[1] * p.dlyFb;
                }
                L[i] += yl * p.dlyMix;
                R[i] += yr * p.dlyMix;
                if (++wpos >= len) wpos = 0;
            }
        }

        if (p.revOn)
        {
            juce::Reverb::Parameters rp;
            rp.roomSize   = 0.3f + p.revSize * 0.68f;
            rp.damping    = p.revDamp;
            rp.width      = 1.0f;
            rp.wetLevel   = p.revMix * 0.45f;
            rp.dryLevel   = 0.5f;          // juce::Reverb applies a x2 dry scale
            rp.freezeMode = 0.0f;
            reverb.setParameters (rp);
            reverb.processStereo (L, R, n);
        }

        // DC blocker (~8 Hz) on the master output
        const float c = 1.0f - (float) (2.0 * juce::MathConstants<double>::pi * 8.0 / sr);
        for (int i = 0; i < n; ++i)
        {
            const float yl = L[i] - dcX[0] + c * dcY[0]; dcX[0] = L[i]; dcY[0] = yl; L[i] = yl;
            const float yr = R[i] - dcX[1] + c * dcY[1]; dcX[1] = R[i]; dcY[1] = yr; R[i] = yr;
        }
    }

private:
    double sr = 48000;
    juce::dsp::Chorus<float> chorus;
    juce::Reverb reverb;
    std::vector<float> dl[2];
    int wpos = 0;
    float dlyLP[2] {}, curDelay = -1;
    float dcX[2] {}, dcY[2] {};
};
}
