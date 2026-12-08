// Offline test: renders every factory preset, checks for NaN/clipping/silence and CPU cost,
// writes WAVs, and (with --gui) snapshots every editor page to PNG.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/Presets.h"
#include "../Source/UI/Pages.h"
#include "../Source/UI/AdvancedPage.h"

using namespace tmt;

static void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    if (auto* w = wav.createWriterFor (os.get(), sr, 2, 24, {}, 0))
    {
        os.release();
        std::unique_ptr<juce::AudioFormatWriter> writer (w);
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile ("render_out");
    outDir.createDirectory();
    const bool gui = argc > 1 && juce::String (argv[1]) == "--gui";

    if (gui)
    {
        TransmuteProcessor proc;
        proc.loadPreset (2);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* te = dynamic_cast<TransmuteEditor*> (ed.get());
        for (int i = 0; i < 6; ++i)
        {
            te->showPage (i);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto f = outDir.getChildFile ("page" + juce::String (i) + ".png");
            f.deleteFile();
            juce::FileOutputStream fos (f);
            juce::PNGImageFormat().writeImageToStream (img, fos);
        }
        // sample view: switch C to granular, zoom the small view, then open + zoom the large overlay
        proc.apvts.getParameter (srcId (2, "on"))->setValueNotifyingHost (1.0f);
        te->showPage (2);
        std::function<juce::Component* (juce::Component*, std::function<bool (juce::Component*)>)> find;
        find = [&find] (juce::Component* c, std::function<bool (juce::Component*)> pred) -> juce::Component*
        {
            if (pred (c)) return c;
            for (auto* ch : c->getChildren()) if (auto* r = find (ch, pred)) return r;
            return nullptr;
        };
        // Advanced page: every top / middle / bottom view
        te->showPage (1);
        if (auto* adv = dynamic_cast<AdvancedPage*> (find (ed.get(), [] (juce::Component* c) { return dynamic_cast<AdvancedPage*> (c) != nullptr; })))
        {
            const int combos[][3] = { { 0, 0, 0 }, { 1, 2, 1 }, { 3, 1, 2 }, { 5, 3, 0 } };
            for (int k = 0; k < 4; ++k)
            {
                adv->selectViews (combos[k][0], combos[k][1], combos[k][2]);
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                auto f = outDir.getChildFile ("advanced" + juce::String (k) + ".png"); f.deleteFile();
                juce::FileOutputStream fos (f); juce::PNGImageFormat().writeImageToStream (img, fos);
            }
        }

        te->showPage (2);
        if (auto* wv = dynamic_cast<WaveView*> (find (ed.get(), [] (juce::Component* c) { auto* w = dynamic_cast<WaveView*> (c); return w != nullptr && w->isVisible(); })))
            wv->zoomBy (0.25, 0.5);
        auto snap = [&] (const juce::String& name)
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            auto f = outDir.getChildFile (name); f.deleteFile();
            juce::FileOutputStream fos (f); juce::PNGImageFormat().writeImageToStream (img, fos);
        };
        snap ("page1_zoomed.png");
        // sampler view: a fresh editor with source C already in Sampler mode (looped + reversed region)
        {
            TransmuteProcessor p2;
            p2.loadPreset (2);
            auto set = [&] (const juce::String& id, float v) { auto* q = p2.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
            set (srcId (2, "on"), 1.0f); set (srcId (2, "type"), (float) stSampler); set (srcId (2, "start"), 0.2f); set (srcId (2, "end"), 0.65f);
            set (srcId (2, "loop"), 1.0f); set (srcId (2, "reverse"), 1.0f);
            std::unique_ptr<juce::AudioProcessorEditor> ed2 (p2.createEditor());
            dynamic_cast<TransmuteEditor*> (ed2.get())->showPage (2);
            auto snap2 = [&] (const juce::String& name)
            {
                auto img = ed2->createComponentSnapshot (ed2->getLocalBounds(), true, 1.0f);
                auto f = outDir.getChildFile (name); f.deleteFile();
                juce::FileOutputStream fos (f); juce::PNGImageFormat().writeImageToStream (img, fos);
            };
            snap2 ("sampler_page.png");
            {
                TransmuteProcessor p3;
                p3.loadPreset (2);
                auto set3 = [&] (const juce::String& id, float v) { auto* q = p3.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
                set3 (srcId (2, "on"), 1.0f); set3 (srcId (2, "type"), (float) stGranSample); set3 (srcId (2, "start"), 0.15f); set3 (srcId (2, "end"), 0.8f);
                set3 (srcId (2, "loop"), 1.0f); set3 (srcId (2, "speed"), 0.25f);
                std::unique_ptr<juce::AudioProcessorEditor> ed3 (p3.createEditor());
                dynamic_cast<TransmuteEditor*> (ed3.get())->showPage (2);
                auto snap3 = [&] (const juce::String& name)
                {
                    auto img = ed3->createComponentSnapshot (ed3->getLocalBounds(), true, 1.0f);
                    auto f = outDir.getChildFile (name); f.deleteFile();
                    juce::FileOutputStream fos (f); juce::PNGImageFormat().writeImageToStream (img, fos);
                };
                snap3 ("gransample_page.png");
                if (auto* ov = dynamic_cast<SampleEditorOverlay*> (find (ed3.get(), [] (juce::Component* c) { return dynamic_cast<SampleEditorOverlay*> (c) != nullptr; })))
                {
                    ov->open (2);
                    snap3 ("gransample_overlay.png");
                }
            }
            if (auto* ov = dynamic_cast<SampleEditorOverlay*> (find (ed2.get(), [] (juce::Component* c) { return dynamic_cast<SampleEditorOverlay*> (c) != nullptr; })))
            {
                ov->open (2);
                snap2 ("sampler_overlay.png");
            }
        }
        if (auto* ov = dynamic_cast<SampleEditorOverlay*> (find (ed.get(), [] (juce::Component* c) { return dynamic_cast<SampleEditorOverlay*> (c) != nullptr; })))
        {
            ov->open (2);
            snap ("overlay_fit.png");
            ov->getWave()->zoomBy (0.02, 0.3);
            snap ("overlay_zoom50.png");
            ov->getWave()->zoomBy (0.003, 0.5);
            snap ("overlay_samples.png");
        }
        std::cout << "GUI snapshots written" << std::endl;
        return 0;
    }

    const double sr = 48000.0;
    const int block = 256;
    const auto& presets = getFactoryPresets();
    int failures = 0;

    for (int pi = 0; pi < (int) presets.size(); ++pi)
    {
        TransmuteProcessor proc;
        proc.setPlayConfigDetails (0, 2, sr, block);
        proc.loadPreset (pi);
        proc.prepareToPlay (sr, block);

        const auto& pre = presets[(size_t) pi];
        const bool bass = pre.category == "Bass";
        std::vector<int> notes = bass ? std::vector<int> { 36, 43, 36 } : std::vector<int> { 48, 55, 60, 64 };
        const bool mono = (int) proc.apvts.getRawParameterValue ("voice_mode")->load() != 0;
        if (mono) notes = bass ? std::vector<int> { 36 } : std::vector<int> { 60 };

        const int total = (int) (sr * 6.0);
        const int offAt = (int) (sr * 3.0);
        juce::AudioBuffer<float> out (2, total);
        juce::AudioBuffer<float> buf (2, block);
        double maxPeak = 0, sumSq = 0; long cnt = 0; bool nan = false;

        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int pos = 0; pos < total; pos += block)
        {
            juce::MidiBuffer midi;
            if (pos == 0)
                for (size_t k = 0; k < notes.size(); ++k)
                    midi.addEvent (juce::MidiMessage::noteOn (1, notes[k], (juce::uint8) 100), (int) k * 3);
            if (mono && pos == (int) (sr * 1.5) - ((int) (sr * 1.5) % block))
            {   // legato move to test glide
                midi.addEvent (juce::MidiMessage::noteOn (1, notes[0] + 7, (juce::uint8) 100), 0);
                midi.addEvent (juce::MidiMessage::noteOff (1, notes[0]), 1);
            }
            if (pos <= offAt && offAt < pos + block)
                for (int n : notes) { midi.addEvent (juce::MidiMessage::noteOff (1, n), offAt - pos); midi.addEvent (juce::MidiMessage::noteOff (1, n + 7), offAt - pos); }

            buf.clear();
            proc.processBlock (buf, midi);
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* d = buf.getReadPointer (ch);
                for (int i = 0; i < block && pos + i < total; ++i)
                {
                    if (! std::isfinite (d[i])) nan = true;
                    maxPeak = std::max (maxPeak, (double) std::abs (d[i]));
                    if (pos + i < offAt) { sumSq += (double) d[i] * d[i]; ++cnt; }
                }
                out.copyFrom (ch, pos, buf, ch, 0, std::min (block, total - pos));
            }
        }
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;

        // full 16-voice stress for CPU
        juce::MidiBuffer stress;
        for (int k = 0; k < 16; ++k) stress.addEvent (juce::MidiMessage::noteOn (1, 40 + k * 2, (juce::uint8) 90), 0);
        buf.clear();
        proc.processBlock (buf, stress);
        juce::MidiBuffer none;
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        const int stressBlocks = (int) (sr * 2.0 / block);
        for (int b = 0; b < stressBlocks; ++b) { buf.clear(); proc.processBlock (buf, none); }
        const double stressMs = juce::Time::getMillisecondCounterHiRes() - t1;

        const double rms = cnt ? std::sqrt (sumSq / cnt) : 0.0;
        const double rmsDb = juce::Decibels::gainToDecibels (rms, -120.0);
        const double peakDb = juce::Decibels::gainToDecibels (maxPeak, -120.0);
        const bool bad = nan || maxPeak > 1.0 || rmsDb < -45.0;
        if (bad) ++failures;

        std::printf ("%-20s %-9s peak %6.1f dB  rms %6.1f dB  render %5.0f%% RT  16-voice %5.0f%% RT %s%s\n",
                     pre.name.toRawUTF8(), pre.category.toRawUTF8(), peakDb, rmsDb,
                     100.0 * ms / 6000.0, 100.0 * stressMs / 2000.0,
                     nan ? " NaN!" : "", bad ? "  <-- CHECK" : "");

        writeWav (outDir.getChildFile (juce::String (pi).paddedLeft ('0', 2) + "_" + pre.name.replaceCharacter (' ', '_') + ".wav"), out, sr);
    }

    // state round trip
    {
        TransmuteProcessor a, b;
        a.loadPreset (5);
        a.apvts.getParameter ("macro3")->setValueNotifyingHost (0.7f);
        juce::MemoryBlock mb;
        a.getStateInformation (mb);
        b.setStateInformation (mb.getData(), (int) mb.getSize());
        const bool ok = std::abs (b.apvts.getRawParameterValue ("macro3")->load() - 0.7f) < 1e-4f
                     && b.getMacroName (0) == a.getMacroName (0) && b.getCurrentProgram() == 5;
        std::printf ("State round-trip: %s\n", ok ? "OK" : "FAILED");
        if (! ok) ++failures;
    }

    // long-sample test: a 6-minute file must load as exactly 5 minutes, be flagged as trimmed, and show in memory usage
    {
        const double fsr = 48000.0;
        auto wavFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("transmute_long_test.wav");
        {
            juce::AudioBuffer<float> b (1, (int) (fsr * 360.0));
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.5f * std::sin (2.0 * juce::MathConstants<double>::pi * 261.63 * i / fsr));
            wavFile.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (wavFile.createOutputStream().release());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), fsr, 1, 16, {}, 0));
            os.release();
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        TransmuteProcessor p;
        p.prepareToPlay (48000.0, 256);
        const size_t before = p.getMemoryUsageBytes();
        bool trimmed = false;
        const bool ok = p.loadSample (2, wavFile, &trimmed);
        auto sd = p.getSampleForUI (2);
        const double secs = sd ? sd->data.size() / sd->sampleRate : 0.0;
        // render with it to make sure the engine copes with long buffers
        p.apvts.getParameter (srcId (2, "on"))->setValueNotifyingHost (1.0f);
        p.apvts.getParameter (srcId (2, "timbre"))->setValueNotifyingHost (0.95f);
        juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 72, (juce::uint8) 100), 0);
        bool finite = true;
        for (int k = 0; k < 400; ++k) { buf.clear(); p.processBlock (buf, m); m.clear(); for (int i = 0; i < 256; ++i) finite &= std::isfinite (buf.getSample (0, i)); }
        const size_t after = p.getMemoryUsageBytes();
        std::printf ("Long sample: loaded=%d trimmed=%d length=%.1f s  memory %.1f MB -> %.1f MB  finite=%d\n",
                     ok, trimmed, secs, before / 1048576.0, after / 1048576.0, finite);
        if (! ok || ! trimmed || std::abs (secs - 300.0) > 0.01 || ! finite) ++failures;
        wavFile.deleteFile();
    }

    // Sampler: region, one-shot vs loop, forward vs reverse (run at the built-in sample's own rate so playback is 1:1)
    {
        auto runSampler = [&] (bool loop, bool reverse, std::vector<float>& outL)
        {
            TransmuteProcessor p;
            p.setPlayConfigDetails (0, 2, 44100.0, 256);
            p.loadPreset (0);
            auto set = [&] (const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
            set (srcId (0, "type"), (float) stSampler);
            set (srcId (0, "start"), 0.25f); set (srcId (0, "end"), 0.5f);     // 1.0 s of the 4 s built-in sample
            set (srcId (0, "loop"), loop ? 1.0f : 0.0f); set (srcId (0, "reverse"), reverse ? 1.0f : 0.0f);
            set ("f1_type", 0.0f); set ("amp_a", 0.001f); set ("amp_s", 1.0f); set ("amp_vel", 0.0f);
            p.prepareToPlay (44100.0, 256);
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0);
            outL.clear();
            for (int k = 0; k < (int) (2.0 * 44100 / 256); ++k)
            {
                buf.clear(); p.processBlock (buf, m); m.clear();
                for (int i = 0; i < 256; ++i) outL.push_back (buf.getSample (0, i));
            }
            return p.getSampleForUI (0);
        };
        auto rms = [] (const std::vector<float>& v, double t0, double t1)
        {
            double s = 0; int c = 0;
            for (int i = (int) (t0 * 44100); i < std::min ((int) v.size(), (int) (t1 * 44100)); ++i) { s += v[(size_t) i] * v[(size_t) i]; ++c; }
            return c ? std::sqrt (s / c) : 0.0;
        };
        auto corr = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            double ab = 0, aa = 0, bb = 0;
            for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
            return ab / std::sqrt (aa * bb + 1e-12);
        };

        std::vector<float> once, looped, rev;
        auto sd = runSampler (false, false, once);
        runSampler (true, false, looped);
        runSampler (false, true, rev);

        const auto& d = sd->data;
        const size_t a = (size_t) (0.25 * d.size()), b = (size_t) (0.5 * d.size());
        std::vector<float> fwdRef, revRef, outF, outR;
        for (size_t k = 2000; k < 30000; ++k)
        {
            fwdRef.push_back (d[a + k]);  outF.push_back (once[k]);
            revRef.push_back (d[b - 1 - k]); outR.push_back (rev[k]);
        }
        const double cF = corr (fwdRef, outF), cR = corr (revRef, outR);
        const double onceTail = rms (once, 1.1, 1.9), loopTail = rms (looped, 1.1, 1.9), onceBody = rms (once, 0.1, 0.9);
        std::printf ("Sampler: forward match %.3f  reverse match %.3f  one-shot body %.4f tail %.6f  loop tail %.4f\n",
                     cF, cR, onceBody, onceTail, loopTail);
        if (cF < 0.99 || cR < 0.99 || onceTail > 1e-4 || loopTail < onceBody * 0.5) ++failures;
    }

    // Granular Sample: playhead through the region, one-shot vs loop, speed 0 freeze, reverse, playhead position
    {
        struct R { std::vector<float> out; float headAtHalfSec = -2.0f; };
        auto run = [&] (bool loop, bool reverse, float speed)
        {
            R r;
            TransmuteProcessor p;
            p.setPlayConfigDetails (0, 2, 44100.0, 256);
            p.loadPreset (0);
            auto set = [&] (const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
            set (srcId (0, "type"), (float) stGranSample);
            set (srcId (0, "start"), 0.25f); set (srcId (0, "end"), 0.5f);
            set (srcId (0, "loop"), loop ? 1.0f : 0.0f); set (srcId (0, "reverse"), reverse ? 1.0f : 0.0f);
            set (srcId (0, "speed"), speed); set (srcId (0, "color"), 0.4f);
            set ("f1_type", 0.0f); set ("amp_a", 0.001f); set ("amp_s", 1.0f); set ("amp_vel", 0.0f);
            p.prepareToPlay (44100.0, 256);
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0);
            for (int k = 0; k < (int) (2.0 * 44100 / 256); ++k)
            {
                buf.clear(); p.processBlock (buf, m); m.clear();
                for (int i = 0; i < 256; ++i) { const float v = buf.getSample (0, i); if (! std::isfinite (v)) r.out.push_back (1.0e9f); else r.out.push_back (v); }
                if (k == (int) (0.5 * 44100 / 256)) r.headAtHalfSec = p.getPlayhead (0);
            }
            return r;
        };
        auto rms = [] (const std::vector<float>& v, double t0, double t1)
        {
            double s = 0; int c = 0;
            for (int i = (int) (t0 * 44100); i < std::min ((int) v.size(), (int) (t1 * 44100)); ++i) { s += v[(size_t) i] * v[(size_t) i]; ++c; }
            return c ? std::sqrt (s / c) : 0.0;
        };
        const auto once = run (false, false, 1.0f), looped = run (true, false, 1.0f), frozen = run (false, false, 0.0f),
                   rev = run (false, true, 1.0f), slow = run (false, false, 0.25f);
        const double body = rms (once.out, 0.1, 0.9), tail = rms (once.out, 1.5, 1.95), loopTail = rms (looped.out, 1.5, 1.95),
                     frozenTail = rms (frozen.out, 1.5, 1.95), revBody = rms (rev.out, 0.1, 0.9), slowTail = rms (slow.out, 1.5, 1.95);
        std::printf ("Granular Sample: body %.4f  one-shot tail %.6f  loop tail %.4f  speed0 tail %.4f  speed25%% tail %.4f  reverse body %.4f\n",
                     body, tail, loopTail, frozenTail, slowTail, revBody);
        std::printf ("Granular Sample playhead @0.5s: fwd %.3f (expect ~0.375)  rev %.3f (expect ~0.375)  speed25%% %.3f (expect ~0.281)\n",
                     once.headAtHalfSec, rev.headAtHalfSec, slow.headAtHalfSec);
        if (body < 0.005 || tail > 1e-4 || loopTail < body * 0.5 || frozenTail < body * 0.3 || slowTail < body * 0.3 || revBody < 0.005
            || std::abs (once.headAtHalfSec - 0.375f) > 0.01f || std::abs (rev.headAtHalfSec - 0.375f) > 0.01f || std::abs (slow.headAtHalfSec - 0.281f) > 0.01f)
            ++failures;
    }

    // Sample Pitch / Sample Fine: +12 st must play the sample at exactly 2x, +100 ct must equal +1 st, and VA must ignore them
    {
        auto runTuned = [&] (int type, float spitch, float sfine, std::vector<float>& out)
        {
            TransmuteProcessor p;
            p.setPlayConfigDetails (0, 2, 44100.0, 256);
            p.loadPreset (0);
            auto set = [&] (const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
            set (srcId (0, "type"), (float) type); set (srcId (0, "start"), 0.25f); set (srcId (0, "end"), 0.75f);
            set (srcId (0, "spitch"), spitch); set (srcId (0, "sfine"), sfine);
            set ("f1_type", 0.0f); set ("amp_a", 0.001f); set ("amp_s", 1.0f); set ("amp_vel", 0.0f);
            p.prepareToPlay (44100.0, 256);
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 127), 0);
            out.clear();
            for (int k = 0; k < 120; ++k) { buf.clear(); p.processBlock (buf, m); m.clear(); for (int i = 0; i < 256; ++i) out.push_back (buf.getSample (0, i)); }
            return p.getSampleForUI (0);
        };
        auto corr = [] (const std::vector<float>& a, const std::vector<float>& b)
        {
            double ab = 0, aa = 0, bb = 0;
            for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) { ab += a[i] * b[i]; aa += a[i] * a[i]; bb += b[i] * b[i]; }
            return ab / std::sqrt (aa * bb + 1e-12);
        };
        std::vector<float> up12, fine100, vaA, vaB;
        auto sd = runTuned (stSampler, 12.0f, 0.0f, up12);
        runTuned (stSampler, 11.0f, 100.0f, fine100);
        runTuned (stVA, 0.0f, 0.0f, vaA);
        runTuned (stVA, 12.0f, 50.0f, vaB);
        const size_t a = (size_t) (0.25 * sd->data.size());
        std::vector<float> ref, out;
        for (size_t k = 2000; k < 20000; ++k) { ref.push_back (sd->data[a + 2 * k]); out.push_back (up12[k]); }
        const double cUp = corr (ref, out), cSame = corr (up12, fine100), cVa = corr (vaA, vaB);
        std::printf ("Sample tuning: +12 st = 2x speed match %.3f  (+11 st +100 ct) vs +12 st %.3f  VA unaffected %.3f\n", cUp, cSame, cVa);
        if (cUp < 0.99 || cSame < 0.99 || cVa < 0.99) ++failures;
    }

    // Speed follows pitch: playhead speed and output pitch for both Sampler and Granular Sample, one octave up (note 72)
    {
        struct Res { float head; double period; };
        auto run = [&] (int type, bool follow, int note)
        {
            TransmuteProcessor p;
            p.setPlayConfigDetails (0, 2, 44100.0, 256);
            p.loadPreset (0);
            auto set = [&] (const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
            set (srcId (0, "type"), (float) type); set (srcId (0, "start"), 0.25f); set (srcId (0, "end"), 0.75f);
            set (srcId (0, "smpfollow"), follow ? 1.0f : 0.0f); set (srcId (0, "gsfollow"), follow ? 1.0f : 0.0f);
            set (srcId (0, "spread"), 0.0f); set (srcId (0, "color"), 0.4f);
            set ("f1_type", 0.0f); set ("amp_a", 0.001f); set ("amp_s", 1.0f); set ("amp_vel", 0.0f);
            p.prepareToPlay (44100.0, 256);
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 127), 0);
            std::vector<float> out;
            Res r { -2.0f, 0.0 };
            for (int k = 0; k < (int) (0.8 * 44100 / 256); ++k)
            {
                buf.clear(); p.processBlock (buf, m); m.clear();
                for (int i = 0; i < 256; ++i) out.push_back (buf.getSample (0, i));
                if (k == (int) (0.5 * 44100 / 256)) r.head = p.getPlayhead (0);
            }
            // fundamental period from the autocorrelation peak (lags 50..250)
            const int s0 = (int) (0.2 * 44100), W = 8192;
            double best = -1e9; int bestLag = 0;
            for (int lag = 50; lag < 250; ++lag)
            {
                double acc = 0;
                for (int i = 0; i < W; ++i) acc += out[(size_t) (s0 + i)] * out[(size_t) (s0 + i + lag)];
                if (acc > best) { best = acc; bestLag = lag; }
            }
            r.period = bestLag;
            return r;
        };
        const auto smpFollow = run (stSampler, true, 72), smpFixed = run (stSampler, false, 72), smpFixedRoot = run (stSampler, false, 60);
        const auto gsFollow = run (stGranSample, true, 72), gsFixed = run (stGranSample, false, 72);
        std::printf ("Speed mode @ note 72 (playhead at 0.5 s, period in samples; root period ~169):\n"
                     "  Sampler PITCH  head %.3f (expect 0.500) period %.0f (expect ~84)\n"
                     "  Sampler FIXED  head %.3f (expect 0.375) period %.0f (expect ~84)   at root: period %.0f\n"
                     "  GranSmp PITCH  head %.3f (expect 0.500) period %.0f\n"
                     "  GranSmp FIXED  head %.3f (expect 0.375) period %.0f\n",
                     smpFollow.head, smpFollow.period, smpFixed.head, smpFixed.period, smpFixedRoot.period,
                     gsFollow.head, gsFollow.period, gsFixed.head, gsFixed.period);
        auto near = [] (double v, double e, double tol) { return std::abs (v - e) <= tol; };
        if (! near (smpFollow.head, 0.5, 0.01) || ! near (smpFixed.head, 0.375, 0.01) || ! near (gsFollow.head, 0.5, 0.01) || ! near (gsFixed.head, 0.375, 0.01)
            || ! near (smpFollow.period, 84.3, 3) || ! near (smpFixed.period, 84.3, 3) || ! near (smpFixedRoot.period, 168.6, 4)
            || ! near (gsFollow.period, 84.3, 3) || ! near (gsFixed.period, 84.3, 3))
            ++failures;
    }

    // Undo / redo: gestures, preset loads (with macro names), automation ignored
    {
        TransmuteProcessor p;
        auto* cut = p.apvts.getParameter ("f1_cutoff");
        auto* res = p.apvts.getParameter ("f1_reso");
        const bool startsEmpty = ! p.undo.canUndo();
        const float c0 = cut->getValue();

        // a knob drag: several values inside one gesture = one step
        cut->beginChangeGesture(); cut->setValueNotifyingHost (0.2f); cut->setValueNotifyingHost (0.3f); cut->setValueNotifyingHost (0.4f); cut->endChangeGesture();
        // a second edit
        res->beginChangeGesture(); res->setValueNotifyingHost (0.9f); res->endChangeGesture();
        // automation (no gesture) must not create a step
        cut->setValueNotifyingHost (0.45f);
        cut->setValueNotifyingHost (0.4f);

        p.undo.undo();
        const bool resBack = std::abs (res->getValue() - p.apvts.getParameter ("f1_reso")->getDefaultValue()) < 1e-4f || res->getValue() < 0.9f;
        p.undo.undo();
        const bool cutBack = std::abs (cut->getValue() - c0) < 1e-5f;
        p.undo.redo();
        const bool cutRedo = std::abs (cut->getValue() - 0.4f) < 1e-5f;

        // preset load is one step, and undo brings back the old macro names
        const auto nameBefore = p.getMacroName (0);
        const int presetBefore = p.getCurrentProgram();
        p.loadPreset (5);
        const auto nameAfter = p.getMacroName (0);
        p.undo.undo();
        const bool presetUndone = p.getMacroName (0) == nameBefore && p.getCurrentProgram() == presetBefore && std::abs (cut->getValue() - 0.4f) < 1e-5f;
        p.undo.redo();
        const bool presetRedone = p.getMacroName (0) == nameAfter && p.getCurrentProgram() == 5;

        std::printf ("Undo: starts empty %d  reso undone %d  cutoff undone %d  cutoff redone %d  preset undone %d  preset redone %d\n",
                     startsEmpty, resBack, cutBack, cutRedo, presetUndone, presetRedone);
        if (! (startsEmpty && resBack && cutBack && cutRedo && presetUndone && presetRedone)) ++failures;
    }

    // Switching type keeps the sample start (Granular Position <-> Sampler/Granular Sample Start); presets are not affected
    {
        TransmuteProcessor p;
        auto set = [&] (const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        auto get = [&] (const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); };
        auto pump = [&] { p.flushPendingTypeSync(); };
        set (srcId (2, "type"), (float) stGranular); pump();
        set (srcId (2, "timbre"), 0.37f);
        set (srcId (2, "type"), (float) stSampler); pump();
        const bool toSampler = std::abs (get (srcId (2, "start")) - 0.37f) < 1e-4f;
        set (srcId (2, "start"), 0.62f);
        set (srcId (2, "type"), (float) stGranSample); pump();
        const bool toGS = std::abs (get (srcId (2, "start")) - 0.62f) < 1e-4f;
        set (srcId (2, "type"), (float) stGranular); pump();
        const bool toGran = std::abs (get (srcId (2, "timbre")) - 0.62f) < 1e-4f;
        // start past the end pushes End to the end of the sample
        set (srcId (2, "end"), 0.5f); set (srcId (2, "timbre"), 0.8f);
        set (srcId (2, "type"), (float) stSampler); pump();
        const bool endFixed = std::abs (get (srcId (2, "start")) - 0.8f) < 1e-4f && get (srcId (2, "end")) > 0.99f;
        // loading a preset keeps the preset's own values
        p.loadPreset (2); pump();
        const float presetTimbreC = get (srcId (2, "timbre"));
        p.loadPreset (3); pump();   // Glass Cathedral: C is Granular at 0.85
        const bool presetKept = std::abs (get (srcId (2, "timbre")) - 0.85f) < 1e-4f;
        juce::ignoreUnused (presetTimbreC);
        std::printf ("Type switch keeps start: ->Sampler %d  ->GranSample %d  ->Granular %d  end pushed %d  presets untouched %d\n",
                     toSampler, toGS, toGran, endFixed, presetKept);
        if (! (toSampler && toGS && toGran && endFixed && presetKept)) ++failures;
    }

    std::printf ("%d problem(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
