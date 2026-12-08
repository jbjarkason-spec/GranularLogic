#pragma once
#include "Widgets.h"
#include "../PluginProcessor.h"

namespace tmt
{
/** Zoomable waveform display for a granular source.
    Scroll wheel zooms around the mouse, drag pans, horizontal scroll pans, double-click calls onDoubleClick.
    The grain window (Position / Grain / Spray) is drawn on top and the view follows Position when it moves. */
class WaveView : public juce::Component, private juce::Timer
{
public:
    WaveView (TransmuteProcessor& p, int source, bool largeView) : proc (p), s (source), large (largeView)
    {
        auto& st = p.apvts;
        on = st.getRawParameterValue (srcId (s, "on"));
        timbre = st.getRawParameterValue (srcId (s, "timbre"));
        color = st.getRawParameterValue (srcId (s, "color"));
        spread = st.getRawParameterValue (srcId (s, "spread"));
        positionParam = st.getParameter (srcId (s, "timbre"));
        type    = st.getRawParameterValue (srcId (s, "type"));
        rStart  = st.getRawParameterValue (srcId (s, "start"));
        rEnd    = st.getRawParameterValue (srcId (s, "end"));
        rLoop   = st.getRawParameterValue (srcId (s, "loop"));
        rRev    = st.getRawParameterValue (srcId (s, "reverse"));
        startParam = st.getParameter (srcId (s, "start"));
        endParam   = st.getParameter (srcId (s, "end"));
        startTimerHz (30);
    }

    std::function<void()> onDoubleClick;
    bool follow = true;

    void zoomBy (double factor, double anchorNorm = 0.5)
    {
        const double anchor = viewStart + anchorNorm * viewLen;
        viewLen = juce::jlimit (minLen(), 1.0, viewLen * factor);
        viewStart = anchor - anchorNorm * viewLen;
        clampView();
        repaint();
    }
    void zoomToFit()                      { viewStart = 0.0; viewLen = 1.0; repaint(); }
    void zoomToGrain()
    {
        if (isSampler())
        {
            const double r0 = std::min (rStart->load(), rEnd->load()), r1 = std::max (rStart->load(), rEnd->load());
            viewLen = juce::jlimit (minLen(), 1.0, (r1 - r0) * 1.1);
            viewStart = r0 - (r1 - r0) * 0.05;
            clampView();
            repaint();
            return;
        }
        const double gw = grainNorm();
        viewLen = juce::jlimit (minLen(), 1.0, std::max (gw * 4.0, minLen()));
        viewStart = (double) timbre->load() - viewLen * 0.25;
        clampView();
        repaint();
    }
    double getZoom() const                { return 1.0 / viewLen; }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (Pal::well);
        g.fillRoundedRectangle (b, large ? 8.0f : 5.0f);

        auto sd = proc.getSampleForUI (s);
        if (sd == nullptr || sd->data.empty()) return;
        updateCache (sd);

        const auto col = Pal::pink.withAlpha (on->load() > 0.5f ? 1.0f : 0.35f);
        auto area = b.reduced (large ? 12.0f : 6.0f, large ? 10.0f : 6.0f);
        juce::Rectangle<float> ruler;
        if (large) ruler = area.removeFromBottom (18.0f);

        g.saveState();
        g.reduceClipRegion (area.toNearestInt());

        const double N = (double) sd->data.size();
        const float cy = area.getCentreY();
        const float amp = area.getHeight() * 0.5f / 0.85f;

        g.setColour (Pal::outline.withAlpha (0.45f));
        g.drawHorizontalLine ((int) cy, area.getX(), area.getRight());

        // grain window + spray (under the waveform)
        const bool sampler = isSampler();
        const double pos = timbre->load();
        const double gw = grainNorm();
        const double spray = spread->load() * 0.25;
        auto toX = [&] (double norm) { return area.getX() + (float) ((norm - viewStart) / viewLen) * area.getWidth(); };
        if (! sampler)
        {
        g.setColour (Pal::text.withAlpha (0.06f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (toX (pos - spray), area.getY(), toX (pos + gw + spray), area.getBottom()));
        g.setColour (Pal::text.withAlpha (0.16f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (toX (pos), area.getY(), std::max (toX (pos) + 1.0f, toX (pos + gw)), area.getBottom()));
        }

        // waveform
        const int W = (int) area.getWidth();
        const double s0 = viewStart * N;
        const double spp = viewLen * N / (double) W;
        const auto& d = sd->data;

        if (spp >= 1.0)
        {
            g.setColour (col.withAlpha (0.85f));
            for (int x = 0; x < W; ++x)
            {
                const double a = s0 + x * spp, e = a + spp;
                float mn = 0.0f, mx = 0.0f;
                if (spp >= (double) kBlockSize * 2.0)
                {
                    const size_t ia = (size_t) std::max (0.0, a / kBlockSize);
                    const size_t ib = std::min (blockMin.size(), (size_t) std::ceil (e / kBlockSize));
                    mn = 1.0f; mx = -1.0f;
                    for (size_t k = ia; k < ib; ++k) { mn = std::min (mn, blockMin[k]); mx = std::max (mx, blockMax[k]); }
                    if (mn > mx) mn = mx = 0.0f;
                }
                else
                {
                    const size_t ia = (size_t) std::max (0.0, a);
                    const size_t ib = std::min (d.size(), (size_t) std::ceil (e));
                    mn = 1.0f; mx = -1.0f;
                    for (size_t k = ia; k < ib; ++k) { mn = std::min (mn, d[k]); mx = std::max (mx, d[k]); }
                    if (mn > mx) mn = mx = 0.0f;
                }
                const float top = cy - mx * amp, bot = cy - mn * amp;
                g.drawVerticalLine ((int) area.getX() + x, top, std::max (bot, top + 1.0f));
            }
        }
        else
        {
            // zoomed past one sample per pixel: draw the actual sample curve
            juce::Path p;
            const int first = (int) std::floor (s0), last = std::min ((int) N - 1, (int) std::ceil (s0 + viewLen * N) + 1);
            for (int i = std::max (0, first); i <= last; ++i)
            {
                const float x = toX ((double) i / N), y = cy - d[(size_t) i] * amp;
                if (i == std::max (0, first)) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            g.setColour (col);
            g.strokePath (p, juce::PathStrokeType (1.5f));
            if (spp < 0.12)
                for (int i = std::max (0, first); i <= last; ++i)
                    g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ toX ((double) i / N), cy - d[(size_t) i] * amp }));
        }

        if (sampler)
        {
            // dim everything outside the region, then draw the start/end markers
            const double r0 = std::min (rStart->load(), rEnd->load()), r1 = std::max (rStart->load(), rEnd->load());
            const float x0 = toX (r0), x1 = toX (r1);
            g.setColour (Pal::well.withAlpha (0.72f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (area.getX(), area.getY(), juce::jlimit (area.getX(), area.getRight(), x0), area.getBottom()));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jlimit (area.getX(), area.getRight(), x1), area.getY(), area.getRight(), area.getBottom()));
            const float flag = large ? 16.0f : 11.0f;
            g.setFont (uiFont (large ? 11.0f : 9.0f, true));
            for (int m = 0; m < 2; ++m)
            {
                const float x = m == 0 ? toX (rStart->load()) : toX (rEnd->load());
                g.setColour (Pal::text);
                g.fillRect (juce::Rectangle<float> (x - 1.0f, area.getY(), 2.0f, area.getHeight()));
                auto fr = m == 0 ? juce::Rectangle<float> (x, area.getY(), flag, flag) : juce::Rectangle<float> (x - flag, area.getY(), flag, flag);
                g.setColour (Pal::pink);
                g.fillRect (fr);
                g.setColour (Pal::bg);
                g.drawText (m == 0 ? "S" : "E", fr, juce::Justification::centred);
            }
            juce::String badge;
            if (rLoop->load() > 0.5f) badge << "LOOP";
            if (rRev->load() > 0.5f)  badge << (badge.isEmpty() ? "" : "  ") << "REVERSE";
            if (badge.isNotEmpty())
            {
                g.setColour (Pal::pink);
                g.setFont (uiFont (large ? 11.0f : 9.0f, true));
                g.drawText (badge, juce::Rectangle<float> (std::max (area.getX(), x0) + flag + 4.0f, area.getY(), 200.0f, flag),
                            juce::Justification::centredLeft);
            }

            const float play = proc.getPlayhead (s);
            const double head = play >= 0.0f ? (double) play : (rRev->load() > 0.5f ? r1 : r0);
            if (isGranSample())
            {
                // grains are read around the playhead: show grain size and spray
                const double sprayN = spread->load() * 0.25 * (r1 - r0);
                g.setColour (Pal::text.withAlpha (0.07f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (toX (head - sprayN), area.getY() + flag, toX (head + sprayN + gw), area.getBottom()));
                g.setColour (Pal::text.withAlpha (0.16f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (toX (head), area.getY() + flag, std::max (toX (head) + 1.0f, toX (head + gw)), area.getBottom()));
            }
            if (play >= 0.0f)
            {
                g.setColour (Pal::text.withAlpha (0.9f));
                g.fillRect (juce::Rectangle<float> (toX (play) - 0.75f, area.getY() + flag, 1.5f, area.getHeight() - flag));
            }
        }
        else
        {
            // position marker
            g.setColour (Pal::text);
            g.fillRect (juce::Rectangle<float> (toX (pos) - 0.75f, area.getY(), 1.5f, area.getHeight()));
        }
        g.restoreState();

        // labels
        g.setFont (uiFont (large ? 12.0f : 10.0f));
        if (viewLen < 0.999)
        {
            g.setColour (Pal::text.withAlpha (0.8f));
            g.drawText (juce::String (1.0 / viewLen, viewLen > 0.1 ? 1 : 0) + "x", area.reduced (3.0f), juce::Justification::topRight);
        }
        else if (! large && isMouseOver())
        {
            g.setColour (Pal::dim);
            g.drawText (isSampler() ? "drag S/E  -  ctrl+click: start  -  alt+click: end" : "ctrl+click: set start  -  scroll: zoom  -  dbl-click: expand",
                        area.reduced (3.0f), juce::Justification::bottomRight);
        }

        if (large)
            drawRuler (g, ruler, sd->data.size() / sd->sampleRate);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const auto area = getLocalBounds().toFloat().reduced (large ? 12.0f : 6.0f);
        if (std::abs (w.deltaX) > std::abs (w.deltaY))
        {
            viewStart -= w.deltaX * viewLen * 0.5;
            clampView();
        }
        else
        {
            const double anchor = juce::jlimit (0.0, 1.0, (double) ((e.position.x - area.getX()) / area.getWidth()));
            zoomBy (std::exp (-(double) w.deltaY * (w.isReversed ? -2.5 : 2.5)), anchor);
        }
        repaint();
    }
    void mouseMagnify (const juce::MouseEvent& e, float scale) override
    {
        const auto area = getLocalBounds().toFloat();
        zoomBy (1.0 / std::max (0.1f, scale), juce::jlimit (0.0, 1.0, (double) (e.position.x / area.getWidth())));
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        dragStartView = viewStart;
        dragTarget = nullptr;
        const bool ctrl = e.mods.isCtrlDown() || e.mods.isCommandDown();
        if (isSampler())
        {
            if (e.mods.isAltDown() || (ctrl && e.mods.isShiftDown())) dragTarget = endParam;
            else if (ctrl)                                            dragTarget = startParam;
            else if (std::abs (e.position.x - markerX (rStart->load())) < 7.0f) dragTarget = startParam;
            else if (std::abs (e.position.x - markerX (rEnd->load())) < 7.0f)   dragTarget = endParam;
        }
        else if (ctrl)
            dragTarget = positionParam;

        if (dragTarget != nullptr)
        {
            dragTarget->beginChangeGesture();
            setParamFromX (dragTarget, e.position.x);
        }
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragTarget != nullptr) dragTarget->endChangeGesture();
        dragTarget = nullptr;
    }
    void mouseMove (const juce::MouseEvent& e) override
    {
        if (isSampler() && (std::abs (e.position.x - markerX (rStart->load())) < 7.0f || std::abs (e.position.x - markerX (rEnd->load())) < 7.0f))
            setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        else if (e.mods.isCtrlDown() || e.mods.isCommandDown() || e.mods.isAltDown())
            setMouseCursor (juce::MouseCursor::CrosshairCursor);
        else
            setMouseCursor (juce::MouseCursor::NormalCursor);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragTarget != nullptr) { setParamFromX (dragTarget, e.position.x); return; }   // marker / position drag
        if (viewLen >= 0.999) return;
        const float w = std::max (1.0f, (float) getWidth() - (large ? 24.0f : 12.0f));
        viewStart = dragStartView - (double) e.getDistanceFromDragStartX() / w * viewLen;
        clampView();
        repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.mods.isCtrlDown() || e.mods.isCommandDown()) return;
        if (onDoubleClick) onDoubleClick();
    }
    void modifierKeysChanged (const juce::ModifierKeys& m) override
    {
        setMouseCursor ((m.isCtrlDown() || m.isCommandDown() || (isSampler() && m.isAltDown())) ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
    }
    void mouseEnter (const juce::MouseEvent&) override       { repaint(); }
    void mouseExit (const juce::MouseEvent&) override        { repaint(); }

private:
    static constexpr int kBlockSize = 128;

    bool isSampler() const { const int t = (int) std::lround (type->load()); return t == stSampler || t == stGranSample; }
    bool isGranSample() const { return (int) std::lround (type->load()) == stGranSample; }

    float markerX (double norm) const
    {
        const auto area = getLocalBounds().toFloat().reduced (large ? 12.0f : 6.0f, 0.0f);
        return area.getX() + (float) ((norm - viewStart) / viewLen) * area.getWidth();
    }

    /** Sets a 0..1 sample-position parameter (Position, Start or End) to the sample point under x. */
    void setParamFromX (juce::RangedAudioParameter* p, float x)
    {
        const auto area = getLocalBounds().toFloat().reduced (large ? 12.0f : 6.0f, 0.0f);
        const double norm = juce::jlimit (0.0, 1.0, viewStart + (double) ((x - area.getX()) / area.getWidth()) * viewLen);
        p->setValueNotifyingHost (p->convertTo0to1 ((float) norm));
        repaint();
    }

    juce::RangedAudioParameter *positionParam = nullptr, *startParam = nullptr, *endParam = nullptr, *dragTarget = nullptr;
    std::atomic<float> *type = nullptr, *rStart = nullptr, *rEnd = nullptr, *rLoop = nullptr, *rRev = nullptr;

    double grainNorm() const
    {
        auto sd = proc.getSampleForUI (s);
        if (sd == nullptr || sd->data.empty()) return 0.01;
        const double lenSec = sd->data.size() / sd->sampleRate;
        const float c = color->load();
        return juce::jlimit (0.0005, 1.0, (0.01 + c * c * 0.4) / lenSec);
    }
    double minLen() const
    {
        auto sd = proc.getSampleForUI (s);
        const double N = sd != nullptr ? (double) sd->data.size() : 1000.0;
        return std::min (1.0, 24.0 / std::max (1.0, N));
    }
    void clampView()
    {
        viewLen = juce::jlimit (minLen(), 1.0, viewLen);
        viewStart = juce::jlimit (0.0, 1.0 - viewLen, viewStart);
    }

    void updateCache (const std::shared_ptr<const SampleData>& sd)
    {
        if (sd.get() == cached.get()) return;
        cached = sd;
        const size_t nb = (sd->data.size() + kBlockSize - 1) / kBlockSize;
        blockMin.assign (nb, 0.0f);
        blockMax.assign (nb, 0.0f);
        for (size_t b = 0; b < nb; ++b)
        {
            float mn = 1.0f, mx = -1.0f;
            for (size_t i = b * kBlockSize; i < std::min (sd->data.size(), (b + 1) * kBlockSize); ++i)
            {
                mn = std::min (mn, sd->data[i]);
                mx = std::max (mx, sd->data[i]);
            }
            blockMin[b] = mn; blockMax[b] = mx;
        }
        viewStart = 0.0; viewLen = 1.0;
    }

    void drawRuler (juce::Graphics& g, juce::Rectangle<float> r, double lenSec)
    {
        const double t0 = viewStart * lenSec, span = viewLen * lenSec;
        const double steps[] = { 0.0001, 0.0002, 0.0005, 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10 };
        double step = 10.0;
        for (double st : steps) if (span / st <= 10.0) { step = st; break; }
        g.setFont (uiFont (10.5f));
        for (double t = std::ceil (t0 / step) * step; t <= t0 + span; t += step)
        {
            const float x = r.getX() + (float) ((t - t0) / span) * r.getWidth();
            g.setColour (Pal::outline);
            g.drawVerticalLine ((int) x, r.getY(), r.getY() + 5.0f);
            g.setColour (Pal::dim);
            const juce::String label = step >= 1.0 ? juce::String (t, 0) + " s"
                                     : step >= 0.01 ? juce::String (t, step >= 0.1 ? 1 : 2) + " s"
                                     : juce::String (t * 1000.0, step >= 0.001 ? 0 : 1) + " ms";
            g.drawText (label, juce::Rectangle<float> (x + 3.0f, r.getY(), 70.0f, r.getHeight()), juce::Justification::centredLeft);
        }
    }

    void timerCallback() override
    {
        const float pos = isSampler() ? rStart->load() : timbre->load();
        if (follow && pos != lastPos)
        {
            const double gw = grainNorm();
            if (pos < viewStart || pos + gw > viewStart + viewLen)
            {
                viewStart = pos - viewLen * 0.25;
                clampView();
            }
        }
        lastPos = pos;

        const double h = on->load() * 1.1 + pos * 7.7 + color->load() * 13.1 + spread->load() * 17.3
                       + proc.getSampleChangeCounter() * 23.0 + viewStart * 31.0 + viewLen * 37.0
                       + type->load() * 41.0 + rStart->load() * 43.0 + rEnd->load() * 47.0 + rLoop->load() * 53.0 + rRev->load() * 59.0
                       + proc.getPlayhead (s) * 61.0;
        if (h != lastHash) { lastHash = h; repaint(); }
    }

    TransmuteProcessor& proc;
    int s;
    bool large;
    std::atomic<float> *on, *timbre, *color, *spread;
    std::shared_ptr<const SampleData> cached;
    std::vector<float> blockMin, blockMax;
    double viewStart = 0.0, viewLen = 1.0, dragStartView = 0.0, lastHash = -1.0;
    float lastPos = -1.0f;
};

//==============================================================================
inline bool isAudioFileName (const juce::String& f)
{
    return f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".aif") || f.endsWithIgnoreCase (".aiff")
        || f.endsWithIgnoreCase (".flac") || f.endsWithIgnoreCase (".mp3") || f.endsWithIgnoreCase (".m4a")
        || f.endsWithIgnoreCase (".caf") || f.endsWithIgnoreCase (".ogg");
}

inline juce::String formatBytes (double bytes)
{
    if (bytes >= 1024.0 * 1024.0 * 1024.0) return juce::String (bytes / (1024.0 * 1024.0 * 1024.0), 2) + " GB";
    if (bytes >= 1024.0 * 1024.0)          return juce::String (bytes / (1024.0 * 1024.0), 1) + " MB";
    return juce::String (juce::roundToInt (bytes / 1024.0)) + " KB";
}

inline juce::String formatDuration (double secs)
{
    if (secs < 60.0) return juce::String (secs, secs < 10.0 ? 2 : 1) + " s";
    const int m = (int) (secs / 60.0);
    return juce::String (m) + ":" + juce::String ((int) secs - m * 60).paddedLeft ('0', 2);
}

/** Loads a file into a source and tells the user if it failed or was cut to the length limit. */
inline void loadSampleWithFeedback (TransmuteProcessor& proc, int s, const juce::File& f)
{
    bool trimmed = false;
    if (! proc.loadSample (s, f, &trimmed))
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "GranularLogic",
                                                "Couldn't read \"" + f.getFileName() + "\" as audio.");
    else if (trimmed)
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "GranularLogic",
                                                "\"" + f.getFileName() + "\" is longer than "
                                                + formatDuration (TransmuteProcessor::kMaxSampleSeconds)
                                                + ", so only the first " + formatDuration (TransmuteProcessor::kMaxSampleSeconds) + " was loaded.");
}

/** Switches a source to Granular, turns it on, and loads the first audio file in the list. */
inline void dropSampleOnSource (TransmuteProcessor& proc, int s, const juce::StringArray& files)
{
    for (const auto& f : files)
    {
        if (! isAudioFileName (f)) continue;
        if (auto* t = proc.apvts.getParameter (srcId (s, "type")))
        {
            const int cur = (int) std::lround (t->convertFrom0to1 (t->getValue()));
            if (cur != stGranular && cur != stSampler && cur != stGranSample) t->setValueNotifyingHost (t->convertTo0to1 ((float) stGranular));
        }
        if (auto* o = proc.apvts.getParameter (srcId (s, "on")))   o->setValueNotifyingHost (1.0f);
        loadSampleWithFeedback (proc, s, juce::File (f));
        return;
    }
}

//==============================================================================
/** Full-size sample view that opens over the Sources page. */
class SampleEditorOverlay : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit SampleEditorOverlay (TransmuteProcessor& p) : proc (p)
    {
        for (auto* b : { &zoomIn, &zoomOut, &fit, &grainBtn, &loadBtn, &closeBtn }) addAndMakeVisible (b);
        zoomIn.setButtonText ("+");
        zoomOut.setButtonText ("-");
        fit.setButtonText ("Fit");
        grainBtn.setButtonText ("Zoom to Grain");
        loadBtn.setButtonText ("Load Sample...");
        closeBtn.setButtonText ("Close");
        followBtn.setButtonText ("FOLLOW POSITION");
        followBtn.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (followBtn);

        zoomIn.onClick   = [this] { if (wave) wave->zoomBy (0.5); };
        zoomOut.onClick  = [this] { if (wave) wave->zoomBy (2.0); };
        fit.onClick      = [this] { if (wave) wave->zoomToFit(); };
        grainBtn.onClick = [this] { if (wave) wave->zoomToGrain(); };
        followBtn.onClick = [this] { if (wave) wave->follow = followBtn.getToggleState(); };
        closeBtn.onClick = [this] { setVisible (false); };
        loadBtn.onClick  = [this] { if (onLoadRequest) onLoadRequest (source); };
        setInterceptsMouseClicks (true, true);
        startTimerHz (4);
    }

    std::function<void (int)> onLoadRequest;
    WaveView* getWave() noexcept { return wave.get(); }

    void open (int s)
    {
        source = s;
        wave = std::make_unique<WaveView> (proc, s, true);
        wave->onDoubleClick = [this] { wave->zoomToFit(); };
        wave->follow = followBtn.getToggleState();
        followBtn.setColour (juce::ToggleButton::tickColourId, Pal::forSource (s));
        addAndMakeVisible (*wave);
        knobs.clear();
        toggles.clear();
        const int srcType = (int) std::lround (proc.apvts.getRawParameterValue (srcId (s, "type"))->load());
        isSamplerMode = srcType == stSampler || srcType == stGranSample;
        auto addKnob = [&] (const char* id, const char* label) { knobs.push_back (std::make_unique<Knob> (proc.apvts, srcId (s, id), label)); };
        if (srcType == stGranSample)
        {
            addKnob ("start", "Start");
            addKnob ("end", "End");
            addKnob ("speed", "Speed");
            addKnob ("color", "Grain");
            addKnob ("spread", "Spray");
            addKnob ("unison", "Density");
            toggles.push_back (std::make_unique<ToggleBox> (proc.apvts, srcId (s, "loop"), "LOOP", Pal::pink));
        }
        else if (isSamplerMode)
        {
            addKnob ("start", "Start");
            addKnob ("end", "End");
            addKnob ("spread", "Loop X-Fade");
            toggles.push_back (std::make_unique<ToggleBox> (proc.apvts, srcId (s, "loop"), "LOOP", Pal::pink));
        }
        else
        {
            addKnob ("timbre", "Position");
            addKnob ("color", "Grain");
            addKnob ("spread", "Spray");
            addKnob ("unison", "Density");
        }
        toggles.push_back (std::make_unique<ToggleBox> (proc.apvts, srcId (s, "reverse"), "REVERSE", Pal::pink));
        if (srcType == stSampler || srcType == stGranSample)
            toggles.push_back (std::make_unique<ToggleBox> (proc.apvts, srcId (s, srcType == stSampler ? "smpfollow" : "gsfollow"),
                                                            "SPEED FOLLOWS PITCH", Pal::pink));
        addKnob ("spitch", "Sample Pitch");
        addKnob ("sfine", "Sample Fine");
        grainBtn.setButtonText (isSamplerMode ? "Zoom to Region" : "Zoom to Grain");
        for (auto& k : knobs)   { addAndMakeVisible (*k); k->sendLookAndFeelChange(); }   // created after the look-and-feel was set
        for (auto& t : toggles) { addAndMakeVisible (*t); t->sendLookAndFeelChange(); }
        wave->sendLookAndFeelChange();
        resized();
        setVisible (true);
        toFront (false);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.6f));
        drawPanel (g, panel, "Source " + juce::String::charToString ((juce::juce_wchar) ('A' + source)) + " Sample", Pal::forSource (source));

        auto sd = proc.getSampleForUI (source);
        if (sd != nullptr)
        {
            g.setColour (Pal::dim);
            g.setFont (uiFont (12.0f));
            const double secs = sd->data.size() / sd->sampleRate;
            g.drawText (sd->name + "   |   " + formatDuration (secs) + "   |   " + juce::String (juce::roundToInt (sd->sampleRate)) + " Hz   |   "
                            + formatBytes ((double) sd->data.size() * sizeof (float)),
                        panel.getX() + 200, panel.getY() + 6, panel.getWidth() - 300, 20, juce::Justification::centredLeft);
        }
        if (dragOver)
        {
            g.setColour (Pal::forSource (source));
            g.drawRoundedRectangle (panel.toFloat().reduced (2.0f), 6.0f, 3.0f);
        }
        g.setColour (Pal::dim);
        g.setFont (uiFont (11.5f));
        g.drawText (isSamplerMode ? "Drag S / E markers  -  Ctrl+click: start  -  Alt+click: end  -  scroll: zoom  -  drag: scroll"
                                  : "Ctrl+click: set start  -  scroll: zoom  -  drag: scroll  -  dbl-click: fit  -  drop file: replace",
                    hintArea, juce::Justification::centredLeft);
    }

    void resized() override
    {
        panel = getLocalBounds().reduced (24, 28);
        auto r = panel.reduced (14).withTrimmedTop (26);
        closeBtn.setBounds (panel.getRight() - 84, panel.getY() + 6, 74, 22);

        auto bottom = r.removeFromBottom (120);
        r.removeFromBottom (10);
        if (wave) wave->setBounds (r);

        auto tools = bottom.removeFromTop (28);
        zoomOut.setBounds (tools.removeFromLeft (32));
        tools.removeFromLeft (4);
        zoomIn.setBounds (tools.removeFromLeft (32));
        tools.removeFromLeft (8);
        fit.setBounds (tools.removeFromLeft (50));
        tools.removeFromLeft (8);
        grainBtn.setBounds (tools.removeFromLeft (110));
        tools.removeFromLeft (16);
        followBtn.setBounds (tools.removeFromLeft (160));
        loadBtn.setBounds (tools.removeFromRight (120));
        hintArea = tools.reduced (10, 0);

        bottom.removeFromTop (6);
        int x = 0;
        for (auto& k : knobs) { k->setBounds (bottom.getX() + x, bottom.getY(), 90, bottom.getHeight()); x += 96; }
        x += 20;
        int ty = bottom.getY() + 22;
        for (auto& t : toggles) { t->setBounds (bottom.getX() + x, ty - 14, 190, 24); ty += 30; }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! panel.contains (e.getPosition())) setVisible (false);   // click outside closes
    }

    bool isInterestedInFileDrag (const juce::StringArray& files) override
    {
        for (auto& f : files) if (isAudioFileName (f)) return true;
        return false;
    }
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        dragOver = false;
        dropSampleOnSource (proc, source, files);
        repaint();
    }

private:
    void timerCallback() override { if (isVisible()) repaint (panel.getX(), panel.getY(), panel.getWidth(), 34); }

    TransmuteProcessor& proc;
    int source = 0;
    std::unique_ptr<WaveView> wave;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<ToggleBox>> toggles;
    bool isSamplerMode = false;
    juce::TextButton zoomIn, zoomOut, fit, grainBtn, loadBtn, closeBtn;
    juce::ToggleButton followBtn;
    juce::Rectangle<int> panel, hintArea;
    bool dragOver = false;
};
}
