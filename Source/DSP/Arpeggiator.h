#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Common.h"
#include "../Params.h"

namespace tmt
{
/** Tempo-synced arpeggiator. Follows the host transport when playing, free-runs otherwise. */
class Arpeggiator
{
public:
    struct Params
    {
        bool   on = false;
        int    mode = amUp;
        double stepBeats = 0.25;
        int    octaves = 1;
        float  gate = 0.5f;
        float  swing = 0.0f;   // fraction of a step (0..0.5) applied to odd steps
        bool   latch = false;
    };

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        held.reserve (128); pattern.reserve (128); sounding.reserve (128); seq.reserve (1024); base.reserve (128);
        reset();
    }

    void reset()
    {
        held.clear(); pattern.clear(); sounding.clear();
        lastIdx = -1; posStart = 0; noteOffAt = -1; stepCounter = 0; wasOn = false;
    }

    /** ppq < 0 means no host position. */
    void process (const juce::MidiBuffer& in, juce::MidiBuffer& out, int numSamples,
                  const Params& p, double bpm, bool playing, double ppq)
    {
        out.clear();
        if (! p.on)
        {
            if (wasOn) { allOff (out, 0); held.clear(); pattern.clear(); wasOn = false; }
            out.addEvents (in, 0, numSamples, 0);
            return;
        }
        wasOn = true;

        bpm = std::clamp (bpm, 20.0, 400.0);
        const double stepLen = 60.0 / bpm * p.stepBeats * sr;
        const bool synced = playing && ppq >= 0.0;

        if (synced)
        {
            posStart = ppq / p.stepBeats;
            const auto fl = (long long) std::floor (posStart);
            if (fl < lastIdx - 1 || fl > lastIdx + 64) lastIdx = fl - 1;   // transport jumped
        }

        auto trigPos = [&] (long long idx) { return (double) idx + ((idx & 1) ? (double) p.swing : 0.0); };

        double cursor = 0.0;
        long long pendingIdx = 0;
        auto it = in.begin();

        for (int guard = 0; guard < 100000; ++guard)
        {
            const double evT = it != in.end() ? (double) (*it).samplePosition : 1.0e18;

            double trigT = 1.0e18;
            if (! pattern.empty())
            {
                const double pc = posStart + cursor / stepLen;
                long long idx = std::max (lastIdx + 1, (long long) std::floor (pc));
                while (trigPos (idx) < pc - 1.0e-9) ++idx;
                trigT = (trigPos (idx) - posStart) * stepLen;
                pendingIdx = idx;
            }
            const double offT = (! sounding.empty() && noteOffAt >= 0.0) ? noteOffAt : 1.0e18;

            const double tmin = std::min ({ evT, trigT, offT });
            if (tmin >= (double) numSamples) break;
            const int ts = std::clamp ((int) tmin, 0, numSamples - 1);

            if (offT <= tmin)
            {
                allOff (out, ts);
                noteOffAt = -1.0;
                cursor = std::max (cursor, offT);
                continue;
            }
            if (trigT <= tmin)
            {
                doStep (out, ts, p);
                lastIdx = pendingIdx;
                noteOffAt = trigT + std::max (1.0, (double) p.gate * stepLen);
                cursor = std::max (cursor, trigT);
                continue;
            }

            const auto msg = (*it).getMessage();
            handleEvent (msg, out, ts, p, synced, cursor, stepLen);
            ++it;
            cursor = std::max (cursor, evT);
        }

        if (noteOffAt >= 0.0) noteOffAt -= numSamples;
        if (! synced) posStart += numSamples / stepLen;
    }

private:
    struct N { int note; int vel; };

    void allOff (juce::MidiBuffer& out, int t)
    {
        for (int n : sounding) out.addEvent (juce::MidiMessage::noteOff (1, n), t);
        sounding.clear();
    }

    void handleEvent (const juce::MidiMessage& m, juce::MidiBuffer& out, int t, const Params& p, bool synced, double cursor, double stepLen)
    {
        if (m.isNoteOn())
        {
            const int note = m.getNoteNumber();
            if (p.latch && held.empty()) pattern.clear();
            if (std::find (held.begin(), held.end(), note) == held.end()) held.push_back (note);

            const bool wasEmpty = pattern.empty();
            bool found = false;
            for (auto& e : pattern) if (e.note == note) { e.vel = m.getVelocity(); found = true; }
            if (! found) pattern.push_back ({ note, (int) m.getVelocity() });

            if (wasEmpty)
            {
                stepCounter = 0;
                if (! synced) posStart = (double) (lastIdx + 1) - cursor / stepLen;   // fire immediately
            }
        }
        else if (m.isNoteOff())
        {
            const int note = m.getNoteNumber();
            held.erase (std::remove (held.begin(), held.end(), note), held.end());
            if (! p.latch)
            {
                pattern.erase (std::remove_if (pattern.begin(), pattern.end(), [note] (const N& e) { return e.note == note; }), pattern.end());
                if (pattern.empty()) { allOff (out, t); noteOffAt = -1.0; }
            }
        }
        else
        {
            if (m.isAllNotesOff() || m.isAllSoundOff())
            {
                held.clear(); pattern.clear(); allOff (out, t);
            }
            out.addEvent (m, t);
        }
    }

    void doStep (juce::MidiBuffer& out, int t, const Params& p)
    {
        allOff (out, t);
        if (pattern.empty()) return;

        base.clear();
        for (auto& e : pattern) base.push_back (e);
        if (p.mode != amAsPlayed)
            std::sort (base.begin(), base.end(), [] (const N& a, const N& b) { return a.note < b.note; });

        const int oct = std::clamp (p.octaves, 1, 4);

        if (p.mode == amChord)
        {
            const int o = (int) (stepCounter % (long long) oct);
            for (auto& e : base)
            {
                const int nn = e.note + 12 * o;
                if (nn <= 127) { out.addEvent (juce::MidiMessage::noteOn (1, nn, (juce::uint8) e.vel), t); sounding.push_back (nn); }
            }
            ++stepCounter;
            return;
        }

        seq.clear();
        for (int o = 0; o < oct; ++o)
            for (auto& e : base)
                if (e.note + 12 * o <= 127) seq.push_back ({ e.note + 12 * o, e.vel });
        if (p.mode == amDown) std::reverse (seq.begin(), seq.end());

        const long long L = (long long) seq.size();
        if (L == 0) return;
        long long idx = 0;
        switch (p.mode)
        {
            case amUpDown:
                if (L > 1) { const long long k = stepCounter % (2 * L - 2); idx = k < L ? k : 2 * L - 2 - k; }
                break;
            case amRandom:
                idx = (long long) (rnd.uni() * (float) L) % L;
                break;
            default:
                idx = stepCounter % L;
                break;
        }
        const auto& e = seq[(size_t) idx];
        out.addEvent (juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.vel), t);
        sounding.push_back (e.note);
        ++stepCounter;
    }

    double sr = 48000;
    std::vector<int> held, sounding;
    std::vector<N> pattern, seq, base;
    long long lastIdx = -1, stepCounter = 0;
    double posStart = 0, noteOffAt = -1;
    bool wasOn = false;
    FastRandom rnd;
};
}
