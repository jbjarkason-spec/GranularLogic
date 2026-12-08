#pragma once
#include "Widgets.h"
#include "../PluginProcessor.h"
#include "../Presets.h"
#include "WaveView.h"

namespace tmt
{
//==============================================================================
/** Live picture of what a source is doing: waveform, partial spectrum, sample + grain window, or resonator bank. */
class SourceView : public juce::Component, private juce::Timer
{
public:
    SourceView (TransmuteProcessor& p, int source) : proc (p), s (source), wave (p, source, false)
    {
        addChildComponent (wave);
        auto& st = p.apvts;
        on = st.getRawParameterValue (srcId (s, "on"));
        type = st.getRawParameterValue (srcId (s, "type"));
        timbre = st.getRawParameterValue (srcId (s, "timbre"));
        color = st.getRawParameterValue (srcId (s, "color"));
        spread = st.getRawParameterValue (srcId (s, "spread"));
        unison = st.getRawParameterValue (srcId (s, "unison"));
        wave.setVisible (usesSample());
        startTimerHz (15);
    }

    WaveView wave;
    void resized() override { wave.setBounds (getLocalBounds()); }
    bool usesSample() const { const int t = (int) std::lround (type->load()); return t == stGranular || t == stSampler || t == stGranSample; }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (Pal::well);
        g.fillRoundedRectangle (b, 5.0f);
        b = b.reduced (6.0f, 6.0f);
        const auto col = Pal::pink.withAlpha (on->load() > 0.5f ? 1.0f : 0.3f);
        const int t = (int) std::lround (type->load());
        const float tm = timbre->load(), cl = color->load(), sp = spread->load();
        const int un = (int) std::lround (unison->load());

        g.setColour (Pal::outline.withAlpha (0.4f));
        g.drawHorizontalLine ((int) b.getCentreY(), b.getX(), b.getRight());

        if (t == stVA)
        {
            const float tt = tm * 3.0f;
            const int seg = std::min (2, (int) tt);
            const float fr = tt - (float) seg;
            const float pw = 0.05f + 0.9f * cl;
            auto shape = [] (int k, float ph, float pw_) -> float
            {
                switch (k)
                {
                    case 0:  return std::sin (kTwoPi * ph);
                    case 1:  return 4.0f * std::abs (ph - 0.5f) - 1.0f;
                    case 2:  return 2.0f * ph - 1.0f;
                    default: return (ph < pw_ ? 1.0f : -1.0f) - (2.0f * pw_ - 1.0f);
                }
            };
            const int voices = std::min (un, 3);
            for (int v = voices - 1; v >= 0; --v)
            {
                juce::Path path;
                const float off = v * 0.07f * (0.3f + sp);
                for (int i = 0; i <= (int) b.getWidth(); ++i)
                {
                    float ph = std::fmod (2.0f * (float) i / b.getWidth() + off, 1.0f);
                    float val = shape (seg, ph, pw);
                    val += (shape (seg + 1, ph, pw) - val) * fr;
                    const float y = b.getCentreY() - val * b.getHeight() * 0.42f;
                    if (i == 0) path.startNewSubPath (b.getX(), y); else path.lineTo (b.getX() + (float) i, y);
                }
                g.setColour (v == 0 ? col : col.withAlpha (0.25f));
                g.strokePath (path, juce::PathStrokeType (v == 0 ? 1.8f : 1.0f));
            }
        }
        else if (t == stAdditive)
        {
            const int P = std::clamp (un * 8, 8, 64);
            const float tilt = 2.6f - 2.4f * tm;
            const float oddG = std::min (1.0f, 2.0f * cl), evenG = std::min (1.0f, 2.0f * (1.0f - cl));
            const float Bc = sp * sp * sp * 0.01f;
            const float maxF = 64.0f * std::sqrt (1.0f + Bc * 64.0f * 64.0f);
            for (int k = 0; k < P; ++k)
            {
                const float kk = (float) (k + 1);
                float a = std::pow (kk, -tilt);
                if (k > 0) a *= ((k + 1) % 2 == 1) ? oddG : evenG;
                const float fx = kk * std::sqrt (1.0f + Bc * kk * kk) / maxF;
                const float h = std::sqrt (a) * b.getHeight();
                g.setColour (col.withAlpha (0.85f));
                g.fillRect (juce::Rectangle<float> (b.getX() + fx * b.getWidth() - 1.5f, b.getBottom() - h, 3.0f, h));
            }
        }
        else if (t == stGranular)
        {
            // drawn by the WaveView child
        }
        else
        {
            const int Bn = std::clamp (un * 3, 3, 24);
            const float Q = 3.0f + tm * tm * 600.0f;
            const float tilt = 2.2f - 2.0f * cl;
            const float bwBins = std::max (0.04f, 3.0f / std::sqrt (Q));
            juce::Path path;
            path.startNewSubPath (b.getX(), b.getBottom());
            const float maxK = 25.0f;
            for (int i = 0; i <= (int) b.getWidth(); ++i)
            {
                const float k = 0.5f + (float) i / b.getWidth() * maxK;
                float v = 0.0f;
                for (int n = 1; n <= Bn; ++n)
                {
                    const float d = (k - (float) n) / bwBins;
                    v += std::pow ((float) n, -tilt) * std::exp (-d * d);
                }
                v = std::min (1.0f, v + (1.0f - tm) * (1.0f - tm) * 0.15f);
                path.lineTo (b.getX() + (float) i, b.getBottom() - std::sqrt (v) * b.getHeight());
            }
            path.lineTo (b.getRight(), b.getBottom());
            path.closeSubPath();
            g.setColour (col.withAlpha (0.3f));
            g.fillPath (path);
            g.setColour (col);
            g.strokePath (path, juce::PathStrokeType (1.2f));
        }
    }

private:
    void timerCallback() override
    {
        wave.setVisible (usesSample());
        const float h = on->load() * 1.1f + type->load() * 3.3f + timbre->load() * 7.7f + color->load() * 13.1f
                      + spread->load() * 17.3f + unison->load() * 19.9f + (float) proc.getSampleChangeCounter() * 23.0f;
        if (h != lastHash) { lastHash = h; repaint(); }
    }

    TransmuteProcessor& proc;
    int s;
    std::atomic<float> *on, *type, *timbre, *color, *spread, *unison;
    float lastHash = -1.0f;
};

//==============================================================================
class SourcePanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    SourcePanel (TransmuteProcessor& p, int source)
        : proc (p), s (source),
          onBtn (p.apvts, srcId (s, "on"), "SOURCE " + juce::String::charToString ((juce::juce_wchar) ('A' + s)), Pal::forSource (s)),
          type (p.apvts, srcId (s, "type")),
          view (p, s),
          level  (p.apvts, srcId (s, "level"), "Level", Pal::forSource (s)),
          pan    (p.apvts, srcId (s, "pan"), "Pan", Pal::forSource (s)),
          width  (p.apvts, srcId (s, "width"), "Width", Pal::forSource (s)),
          coarse (p.apvts, srcId (s, "coarse"), "Coarse", Pal::forSource (s)),
          fine   (p.apvts, srcId (s, "fine"), "Fine", Pal::forSource (s)),
          unison (p.apvts, srcId (s, "unison"), "Unison", Pal::forSource (s)),
          timbre (p.apvts, srcId (s, "timbre"), "Timbre", Pal::forSource (s)),
          color  (p.apvts, srcId (s, "color"), "Color", Pal::forSource (s)),
          spread (p.apvts, srcId (s, "spread"), "Spread", Pal::forSource (s)),
          startK (p.apvts, srcId (s, "start"), "Start"),
          endK   (p.apvts, srcId (s, "end"), "End"),
          speedK (p.apvts, srcId (s, "speed"), "Speed"),
          spitchK (p.apvts, srcId (s, "spitch"), "Sample Pitch"),
          sfineK  (p.apvts, srcId (s, "sfine"), "Sample Fine"),
          smpSpeedMode (p.apvts, srcId (s, "smpfollow"), "Speed Mode", "PITCH", "FIXED",
                        "PITCH: higher notes play the sample faster (tape-style). FIXED: original speed on every note."),
          gsSpeedMode  (p.apvts, srcId (s, "gsfollow"),  "Speed Mode", "PITCH", "FIXED",
                        "PITCH: the playhead moves faster on higher notes (tape-style). FIXED: same Speed on every note."),
          loopT  (p.apvts, srcId (s, "loop"), "LOOP", Pal::pink),
          revT   (p.apvts, srcId (s, "reverse"), "REVERSE", Pal::pink)
    {
        addChildComponent (startK); addChildComponent (endK); addChildComponent (speedK);
        addChildComponent (spitchK); addChildComponent (sfineK);
        addChildComponent (smpSpeedMode); addChildComponent (gsSpeedMode);
        addChildComponent (loopT);  addChildComponent (revT);
        typeParam = p.apvts.getRawParameterValue (srcId (s, "type"));
        for (auto* c : std::initializer_list<juce::Component*> { &onBtn, &type, &view, &level, &pan, &width, &coarse, &fine, &unison, &timbre, &color, &spread })
            addAndMakeVisible (c);

        loadBtn.setButtonText ("Load Sample...");
        builtinBtn.setButtonText ("Built-in");
        loadBtn.onClick = [this] { chooseSample(); };
        expandBtn.setButtonText ("Expand");
        expandBtn.onClick = [this] { if (onExpand) onExpand (s); };
        view.wave.onDoubleClick = [this] { if (onExpand) onExpand (s); };
        addChildComponent (expandBtn);
        builtinBtn.onClick = [this] { proc.useBuiltinSample (s); };
        sampleName.setFont (uiFont (11.0f));
        sampleName.setColour (juce::Label::textColourId, Pal::dim);
        sampleName.setJustificationType (juce::Justification::centredLeft);
        addChildComponent (loadBtn);
        addChildComponent (builtinBtn);
        addChildComponent (sampleName);

        updateForType();
        startTimerHz (8);
    }

    std::function<void (int)> onExpand;

    void paint (juce::Graphics& g) override { drawPanel (g, getLocalBounds(), {}, Pal::forSource (s)); }

    void paintOverChildren (juce::Graphics& g) override
    {
        if (! dragOver) return;
        auto r = getLocalBounds().toFloat();
        g.setColour (Pal::bg.withAlpha (0.75f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Pal::forSource (s));
        g.drawRoundedRectangle (r.reduced (2.0f), 6.0f, 3.0f);
        g.setFont (uiFont (15.0f, true));
        g.drawFittedText ("Drop to load into\nSource " + juce::String::charToString ((juce::juce_wchar) ('A' + s)),
                          getLocalBounds(), juce::Justification::centred, 2);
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
        dropSampleOnSource (proc, s, files);
        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (10);
        auto head = r.removeFromTop (26);
        onBtn.setBounds (head.removeFromLeft (110));
        type.setBounds (head);
        r.removeFromTop (8);
        view.setBounds (r.removeFromTop (72));
        r.removeFromTop (6);

        auto bottom = r.removeFromBottom (24);
        loadBtn.setBounds (bottom.removeFromLeft (110));
        bottom.removeFromLeft (6);
        builtinBtn.setBounds (bottom.removeFromLeft (70));
        bottom.removeFromLeft (6);
        expandBtn.setBounds (bottom);
        r.removeFromBottom (4);
        sampleName.setBounds (r.removeFromBottom (16));
        auto togRow = r.removeFromBottom (22);
        loopT.setBounds (togRow.removeFromLeft (90));
        revT.setBounds (togRow.removeFromLeft (110));
        r.removeFromBottom (2);

        const int rowH = r.getHeight() / 4;     // 4th row = Sample Pitch / Sample Fine (sample types only)
        Knob* grid[4][3] = { { &timbre, &color, &spread }, { &level, &pan, &width }, { &coarse, &fine, &unison }, { &spitchK, &sfineK, nullptr } };
        for (int row = 0; row < 4; ++row)
        {
            auto rr = r.removeFromTop (rowH);
            const int cw = rr.getWidth() / 3;
            for (int c = 0; c < 3; ++c)
            {
                auto cell = rr.removeFromLeft (cw).reduced (2, 1);
                if (grid[row][c] != nullptr) grid[row][c]->setBounds (cell);
                else { smpSpeedMode.setBounds (cell); gsSpeedMode.setBounds (cell); }
            }
        }
        startK.setBounds (timbre.getBounds());   // Sampler shows Start / End in place of the first two knobs
        endK.setBounds (color.getBounds());
        speedK.setBounds (timbre.getBounds());   // Granular Sample shows Speed in place of Position
    }

private:
    void timerCallback() override
    {
        const int t = (int) std::lround (typeParam->load());
        if (t != lastType) updateForType();
        if (proc.getSampleChangeCounter() != lastSampleCounter) updateSampleName();
    }

    void updateForType()
    {
        lastType = (int) std::lround (typeParam->load());
        static const char* labels[6][4] = { { "Wave", "Pulse W", "Detune", "Unison" },
                                            { "Bright", "Odd/Even", "Stretch", "Partials" },
                                            { "Position", "Grain", "Spray", "Density" },
                                            { "Tonal", "Bright", "Stretch", "Bands" },
                                            { "Start", "End", "X-Fade", "-" },
                                            { "Speed", "Grain", "Spray", "Density" } };
        const int t = juce::jlimit (0, 5, lastType);
        const bool sampler = t == stSampler, gsample = t == stGranSample;
        timbre.setVisible (! sampler && ! gsample); color.setVisible (! sampler);
        startK.setVisible (sampler);   endK.setVisible (sampler);
        speedK.setVisible (gsample);
        spitchK.setVisible (sampler || gsample || t == stGranular);
        sfineK.setVisible (sampler || gsample || t == stGranular);
        smpSpeedMode.setVisible (sampler);
        gsSpeedMode.setVisible (gsample);
        unison.setEnabled (! sampler);
        loopT.setVisible (sampler || gsample);
        revT.setVisible (sampler || gsample || t == stGranular);
        timbre.setLabel (labels[t][0]);
        color.setLabel (labels[t][1]);
        spread.setLabel (labels[t][2]);
        unison.setLabel (labels[t][3]);

        unison.slider.textFromValueFunction = [t] (double v)
        {
            const int n = (int) std::lround (v);
            switch (t)
            {
                case stVA:       return juce::String (n) + (n == 1 ? " voice" : " voices");
                case stAdditive: return juce::String (std::clamp (n * 8, 8, 64)) + " partials";
                case stGranular: return juce::String (n) + "x overlap";
                case stSampler:  return juce::String ("-");
                case stGranSample: return juce::String (n) + "x overlap";
                default:         return juce::String (std::clamp (n * 3, 3, 24)) + " bands";
            }
        };
        unison.slider.updateText();

        const bool gran = t == stGranular || t == stSampler || t == stGranSample;
        loadBtn.setVisible (gran);
        builtinBtn.setVisible (gran);
        expandBtn.setVisible (gran);
        sampleName.setVisible (gran);
        updateSampleName();
    }

    void updateSampleName()
    {
        lastSampleCounter = proc.getSampleChangeCounter();
        auto sd = proc.getSampleForUI (s);
        juce::String info;
        if (sd != nullptr)
            info << sd->name << "  |  " << formatDuration ((double) sd->data.size() / sd->sampleRate)
                 << "  |  " << formatBytes ((double) sd->data.size() * sizeof (float));
        sampleName.setText (info, juce::dontSendNotification);
    }

public:
    void chooseSample()
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a sample for Source " + juce::String::charToString ((juce::juce_wchar) ('A' + s)),
                                                       juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) loadSampleWithFeedback (proc, s, f);
                              });
    }

private:
    TransmuteProcessor& proc;
    int s;
    bool dragOver = false;
    ToggleBox onBtn;
    ChoiceBox type;
    SourceView view;
    Knob level, pan, width, coarse, fine, unison, timbre, color, spread, startK, endK, speedK, spitchK, sfineK;
    ToggleBox loopT, revT;
    ModeToggleCell smpSpeedMode, gsSpeedMode;
    juce::TextButton loadBtn, builtinBtn, expandBtn;
    juce::Label sampleName;
    std::unique_ptr<juce::FileChooser> chooser;
    std::atomic<float>* typeParam;
    int lastType = -1, lastSampleCounter = -1;
};

//==============================================================================
class ScopeView : public juce::Component, private juce::Timer
{
public:
    explicit ScopeView (TransmuteProcessor& p) : proc (p) { startTimerHz (30); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (Pal::well);
        g.fillRoundedRectangle (b, 6.0f);
        b = b.reduced (8.0f);
        g.setColour (Pal::outline.withAlpha (0.5f));
        g.drawHorizontalLine ((int) b.getCentreY(), b.getX(), b.getRight());

        constexpr int N = 2048, W = 900;
        float buf[N];
        proc.scope.copyLatest (buf, N);
        int start = 0;
        for (int i = 1; i < N - W; ++i)
            if (buf[i - 1] < 0.0f && buf[i] >= 0.0f) { start = i; break; }

        float peak = 0.05f;
        for (int i = 0; i < W; ++i) peak = std::max (peak, std::abs (buf[start + i]));
        const float scale = 0.45f / peak;

        juce::Path p;
        for (int i = 0; i < W; ++i)
        {
            const float x = b.getX() + b.getWidth() * (float) i / (float) (W - 1);
            const float y = b.getCentreY() - buf[start + i] * scale * b.getHeight();
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (Pal::accent.withAlpha (0.25f));
        g.strokePath (p, juce::PathStrokeType (4.0f));
        g.setColour (Pal::accent);
        g.strokePath (p, juce::PathStrokeType (1.5f));

        g.setColour (Pal::dim);
        g.setFont (uiFont (11.0f));
        g.drawText ("VOICES " + juce::String (proc.getActiveVoices()), getLocalBounds().reduced (10, 6), juce::Justification::topRight);
    }

private:
    void timerCallback() override { repaint(); }
    TransmuteProcessor& proc;
};

//==============================================================================
class PresetList : public juce::Component, public juce::ListBoxModel
{
public:
    explicit PresetList (TransmuteProcessor& p) : proc (p)
    {
        juce::String lastCat;
        const auto& presets = getFactoryPresets();
        for (int i = 0; i < (int) presets.size(); ++i)
        {
            if (presets[(size_t) i].category != lastCat)
            {
                lastCat = presets[(size_t) i].category;
                rows.push_back ({ true, lastCat, -1 });
            }
            rows.push_back ({ false, presets[(size_t) i].name, i });
        }
        list.setModel (this);
        list.setRowHeight (22);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (list);
    }

    int getNumRows() override { return (int) rows.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
        const auto& r = rows[(size_t) row];
        if (r.header)
        {
            g.setColour (Pal::accent2);
            g.setFont (uiFont (11.0f, true));
            g.drawText (r.text.toUpperCase(), 10, 0, w - 10, h, juce::Justification::bottomLeft);
            return;
        }
        const bool current = r.index == proc.getCurrentProgram();
        if (current)
        {
            g.setColour (Pal::accent.withAlpha (0.16f));
            g.fillRoundedRectangle (4.0f, 1.0f, (float) w - 8.0f, (float) h - 2.0f, 4.0f);
            g.setColour (Pal::accent);
            g.fillRoundedRectangle (6.0f, 6.0f, 3.0f, (float) h - 12.0f, 1.5f);
        }
        g.setColour (current ? Pal::text : Pal::text.withAlpha (0.75f));
        g.setFont (uiFont (13.0f));
        g.drawText (r.text, 18, 0, w - 22, h, juce::Justification::centredLeft);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent&) override
    {
        if (juce::isPositiveAndBelow (row, (int) rows.size()) && ! rows[(size_t) row].header)
            proc.loadPreset (rows[(size_t) row].index);
    }

    void refresh() { list.repaint(); }
    void resized() override { list.setBounds (getLocalBounds()); }

private:
    struct Row { bool header; juce::String text; int index; };
    TransmuteProcessor& proc;
    std::vector<Row> rows;
    juce::ListBox list;
};

//==============================================================================
class MacroStrip : public juce::Component
{
public:
    MacroStrip (TransmuteProcessor& p, bool large) : proc (p)
    {
        for (int m = 0; m < kNumMacros; ++m)
        {
            knobs[(size_t) m] = std::make_unique<Knob> (p.apvts, macroId (m), "Macro", m < 4 ? Pal::accent : Pal::accent2);
            if (large) knobs[(size_t) m]->setLabelFont (13.0f);
            addAndMakeVisible (*knobs[(size_t) m]);
        }
        refresh();
    }
    void refresh()
    {
        for (int m = 0; m < kNumMacros; ++m) knobs[(size_t) m]->setLabel (proc.getMacroName (m));
    }
    int rows = 2;
    void resized() override
    {
        auto r = getLocalBounds();
        const int perRow = kNumMacros / rows;
        const int h = r.getHeight() / rows;
        for (int row = 0; row < rows; ++row)
        {
            auto rr = r.removeFromTop (h);
            const int w = rr.getWidth() / perRow;
            for (int c = 0; c < perRow; ++c) knobs[(size_t) (row * perRow + c)]->setBounds (rr.removeFromLeft (w).reduced (6, 4));
        }
    }
private:
    TransmuteProcessor& proc;
    std::array<std::unique_ptr<Knob>, kNumMacros> knobs;
};

//==============================================================================
class PerformPage : public juce::Component, private juce::Timer
{
public:
    explicit PerformPage (TransmuteProcessor& p)
        : proc (p), presets (p), macros (p, true), scope (p),
          morphPad (*p.apvts.getParameter ("morph_x"), *p.apvts.getParameter ("morph_y"), Pal::pink),
          perfPad (*p.apvts.getParameter ("perf_x"), *p.apvts.getParameter ("perf_y"), Pal::accent2),
          morphOn (p.apvts, "morph_on", "MORPH", Pal::pink)
    {
        morphPad.corners = { "A", "B", "C", "D" };
        morphPad.showWeights = true;
        perfPad.axisX = "Perf X";
        perfPad.axisY = "Perf Y";
        for (int s = 0; s < kNumSources; ++s)
        {
            srcOn[s] = p.apvts.getRawParameterValue (srcId (s, "on"));
            srcType[s] = p.apvts.getRawParameterValue (srcId (s, "type"));
        }
        for (auto* c : std::initializer_list<juce::Component*> { &presets, &macros, &scope, &morphPad, &perfPad, &morphOn })
            addAndMakeVisible (c);
        timerCallback();
        startTimerHz (6);
    }

    void refresh() { macros.refresh(); presets.refresh(); }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, presetArea, "Presets", Pal::accent2);
        drawPanel (g, macroArea, "Performance", Pal::accent);
        drawPanel (g, scopeArea, "Output", Pal::accent);
        drawPanel (g, morphArea, "Source Morph", Pal::pink);
        drawPanel (g, perfArea, "Performance Pad", Pal::accent2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        presetArea = r.removeFromLeft (230);
        r.removeFromLeft (12);
        auto right = r.removeFromRight (300);
        r.removeFromRight (12);
        macroArea = r.removeFromTop (r.getHeight() - 200);
        r.removeFromTop (12);
        scopeArea = r;
        morphArea = right.removeFromTop ((right.getHeight() - 12) / 2);
        right.removeFromTop (12);
        perfArea = right;

        presets.setBounds (presetArea.reduced (6).withTrimmedTop (26));
        macros.setBounds (macroArea.reduced (10).withTrimmedTop (28));
        scope.setBounds (scopeArea.reduced (10).withTrimmedTop (26));
        morphPad.setBounds (morphArea.reduced (10).withTrimmedTop (26));
        morphOn.setBounds (morphArea.getRight() - 90, morphArea.getY() + 6, 80, 20);
        perfPad.setBounds (perfArea.reduced (10).withTrimmedTop (26));
    }

private:
    void timerCallback() override
    {
        const auto names = sourceTypeNames();
        for (int s = 0; s < kNumSources; ++s)
        {
            morphPad.cornerSub[(size_t) s] = names[(int) std::lround (srcType[s]->load())];
            morphPad.cornerActive[(size_t) s] = srcOn[s]->load() > 0.5f;
        }
        morphPad.repaint();
    }

    TransmuteProcessor& proc;
    PresetList presets;
    MacroStrip macros;
    ScopeView scope;
    XYPad morphPad, perfPad;
    ToggleBox morphOn;
    std::atomic<float>* srcOn[kNumSources] {};
    std::atomic<float>* srcType[kNumSources] {};
    juce::Rectangle<int> presetArea, macroArea, scopeArea, morphArea, perfArea;
};

//==============================================================================
class SourcesPage : public juce::Component, private juce::Timer
{
public:
    explicit SourcesPage (TransmuteProcessor& p)
        : proc (p),
          morphPad (*p.apvts.getParameter ("morph_x"), *p.apvts.getParameter ("morph_y"), Pal::pink),
          morphOn (p.apvts, "morph_on", "MORPH", Pal::pink),
          voiceMode (p.apvts, "voice_mode", "Voice Mode"),
          glide (p.apvts, "glide", "Glide"),
          bend (p.apvts, "bend", "Bend Range"),
          velo (p.apvts, "amp_vel", "Velocity")
    {
        for (int s = 0; s < kNumSources; ++s)
        {
            panels[(size_t) s] = std::make_unique<SourcePanel> (p, s);
            addAndMakeVisible (*panels[(size_t) s]);
            srcOn[s] = p.apvts.getRawParameterValue (srcId (s, "on"));
            srcType[s] = p.apvts.getRawParameterValue (srcId (s, "type"));
        }
        morphPad.corners = { "A", "B", "C", "D" };
        morphPad.showWeights = true;
        for (auto* c : std::initializer_list<juce::Component*> { &morphPad, &morphOn, &voiceMode, &glide, &bend, &velo })
            addAndMakeVisible (c);

        for (auto& pnl : panels) pnl->onExpand = [this] (int src) { sampleEditor.open (src); };
        sampleEditor.onLoadRequest = [this] (int src) { panels[(size_t) src]->chooseSample(); };
        addChildComponent (sampleEditor);
        timerCallback();
        startTimerHz (6);
    }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, morphArea, "Morph", Pal::pink);
        drawPanel (g, voiceArea, "Voice", Pal::accent2);
        drawPanel (g, helpArea, "How Morph Works", Pal::accent3);
        g.setColour (Pal::dim);
        g.setFont (uiFont (12.5f));
        g.drawFittedText ("With MORPH on, the pad crossfades the four sources by position: A top-left, B top-right, "
                          "C bottom-left, D bottom-right. Each corner's ring shows its current weight.\n\n"
                          "With MORPH off, every enabled source plays at its own level.\n\n"
                          "Morph X / Y are also mod-matrix destinations, so LFOs, envelopes and macros can move the puck.",
                          helpArea.reduced (14).withTrimmedTop (26), juce::Justification::topLeft, 12);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto top = r.removeFromTop (480);
        const int w = (top.getWidth() - 36) / 4;
        for (int s = 0; s < kNumSources; ++s)
        {
            panels[(size_t) s]->setBounds (top.removeFromLeft (w));
            top.removeFromLeft (12);
        }
        r.removeFromTop (12);
        morphArea = r.removeFromLeft (r.getHeight() + 60);
        r.removeFromLeft (12);
        voiceArea = r.removeFromLeft (360);
        r.removeFromLeft (12);
        helpArea = r;

        morphPad.setBounds (morphArea.reduced (10).withTrimmedTop (24));
        morphOn.setBounds (morphArea.getRight() - 90, morphArea.getY() + 6, 80, 20);
        sampleEditor.setBounds (getLocalBounds());

        auto v = voiceArea.reduced (12).withTrimmedTop (28);
        voiceMode.setBounds (v.removeFromTop (42).removeFromLeft (150));
        v.removeFromTop (8);
        const int kw = v.getWidth() / 3;
        glide.setBounds (v.removeFromLeft (kw).reduced (6, 0));
        bend.setBounds (v.removeFromLeft (kw).reduced (6, 0));
        velo.setBounds (v.reduced (6, 0));
    }

private:
    void timerCallback() override
    {
        const auto names = sourceTypeNames();
        for (int s = 0; s < kNumSources; ++s)
        {
            morphPad.cornerSub[(size_t) s] = names[(int) std::lround (srcType[s]->load())];
            morphPad.cornerActive[(size_t) s] = srcOn[s]->load() > 0.5f;
        }
        morphPad.repaint();
    }

    TransmuteProcessor& proc;
    std::array<std::unique_ptr<SourcePanel>, kNumSources> panels;
    SampleEditorOverlay sampleEditor { proc };
    XYPad morphPad;
    ToggleBox morphOn;
    ChoiceBox voiceMode;
    Knob glide, bend, velo;
    std::atomic<float>* srcOn[kNumSources] {};
    std::atomic<float>* srcType[kNumSources] {};
    juce::Rectangle<int> morphArea, voiceArea, helpArea;
};

//==============================================================================
class FilterEnvPage : public juce::Component
{
public:
    explicit FilterEnvPage (TransmuteProcessor& p)
        : routing (p.apvts, "filter_routing", "Routing"),
          ampView (p.apvts, "amp_", Pal::accent), fenvView (p.apvts, "fenv_", Pal::accent2), menvView (p.apvts, "menv_", Pal::accent3)
    {
        auto& st = p.apvts;
        for (int f = 0; f < 2; ++f)
        {
            const juce::String pre = "f" + juce::String (f + 1) + "_";
            const auto col = f == 0 ? Pal::accent : Pal::accent4;
            fType[f]  = std::make_unique<ChoiceBox> (st, pre + "type", "Type");
            fKnobs[f].push_back (std::make_unique<Knob> (st, pre + "cutoff", "Cutoff", col));
            fKnobs[f].push_back (std::make_unique<Knob> (st, pre + "reso", "Resonance", col));
            fKnobs[f].push_back (std::make_unique<Knob> (st, pre + "drive", "Drive", col));
            fKnobs[f].push_back (std::make_unique<Knob> (st, pre + "env", "Env Amt", col));
            fKnobs[f].push_back (std::make_unique<Knob> (st, pre + "key", "Key Track", col));
            addAndMakeVisible (*fType[f]);
            for (auto& k : fKnobs[f]) addAndMakeVisible (*k);
        }
        addAndMakeVisible (routing);

        const char* pre[] = { "amp_", "fenv_", "menv_" };
        const juce::Colour cols[] = { Pal::accent, Pal::accent2, Pal::accent3 };
        for (int e = 0; e < 3; ++e)
        {
            const juce::String pr (pre[e]);
            eKnobs[e].push_back (std::make_unique<Knob> (st, pr + "a", "Attack", cols[e]));
            eKnobs[e].push_back (std::make_unique<Knob> (st, pr + "d", "Decay", cols[e]));
            eKnobs[e].push_back (std::make_unique<Knob> (st, pr + "s", "Sustain", cols[e]));
            eKnobs[e].push_back (std::make_unique<Knob> (st, pr + "r", "Release", cols[e]));
            for (auto& k : eKnobs[e]) addAndMakeVisible (*k);
        }
        addAndMakeVisible (ampView); addAndMakeVisible (fenvView); addAndMakeVisible (menvView);

        for (int l = 0; l < kNumLfos; ++l)
        {
            const auto col = l == 0 ? Pal::accent : Pal::accent2;
            lShape[l] = std::make_unique<ChoiceBox> (st, lfoId (l, "shape"), "Shape");
            lDiv[l]   = std::make_unique<ChoiceBox> (st, lfoId (l, "div"), "Sync Division");
            lRate[l]  = std::make_unique<Knob> (st, lfoId (l, "rate"), "Rate", col);
            lSync[l]  = std::make_unique<ToggleBox> (st, lfoId (l, "sync"), "TEMPO SYNC", col);
            lRetrig[l] = std::make_unique<ToggleBox> (st, lfoId (l, "retrig"), "RETRIGGER", col);
            for (juce::Component* c : { (juce::Component*) lShape[l].get(), (juce::Component*) lDiv[l].get(), (juce::Component*) lRate[l].get(),
                                        (juce::Component*) lSync[l].get(), (juce::Component*) lRetrig[l].get() })
                addAndMakeVisible (c);
        }
    }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, fArea[0], "Filter 1", Pal::accent);
        drawPanel (g, fArea[1], "Filter 2", Pal::accent4);
        drawPanel (g, eArea[0], "Amp Envelope", Pal::accent);
        drawPanel (g, eArea[1], "Filter Envelope", Pal::accent2);
        drawPanel (g, eArea[2], "Mod Envelope", Pal::accent3);
        drawPanel (g, lArea[0], "LFO 1", Pal::accent);
        drawPanel (g, lArea[1], "LFO 2", Pal::accent2);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        auto row1 = r.removeFromTop (150);
        r.removeFromTop (12);
        auto row2 = r.removeFromTop (250);
        r.removeFromTop (12);
        auto row3 = r;

        const int fw = (row1.getWidth() - 12) / 2;
        fArea[0] = row1.removeFromLeft (fw);
        row1.removeFromLeft (12);
        fArea[1] = row1;
        for (int f = 0; f < 2; ++f)
        {
            auto a = fArea[f].reduced (12).withTrimmedTop (24);
            auto left = a.removeFromLeft (110);
            fType[f]->setBounds (left.removeFromTop (42));
            if (f == 1) { left.removeFromTop (10); routing.setBounds (left.removeFromTop (42)); }
            a.removeFromLeft (8);
            const int kw = a.getWidth() / 5;
            for (auto& k : fKnobs[f]) k->setBounds (a.removeFromLeft (kw).reduced (3, 0));
        }

        const int ew = (row2.getWidth() - 24) / 3;
        EnvView* views[] = { &ampView, &fenvView, &menvView };
        for (int e = 0; e < 3; ++e)
        {
            eArea[e] = row2.removeFromLeft (ew);
            row2.removeFromLeft (12);
            auto a = eArea[e].reduced (12).withTrimmedTop (24);
            views[e]->setBounds (a.removeFromTop (110));
            a.removeFromTop (8);
            const int kw = a.getWidth() / 4;
            for (auto& k : eKnobs[e]) k->setBounds (a.removeFromLeft (kw).reduced (3, 0));
        }

        const int lw = (row3.getWidth() - 12) / 2;
        for (int l = 0; l < kNumLfos; ++l)
        {
            lArea[l] = row3.removeFromLeft (lw);
            row3.removeFromLeft (12);
            auto a = lArea[l].reduced (12).withTrimmedTop (24);
            lRate[l]->setBounds (a.removeFromLeft (100).removeFromTop (120));
            a.removeFromLeft (12);
            auto c1 = a.removeFromLeft (150);
            lShape[l]->setBounds (c1.removeFromTop (42));
            c1.removeFromTop (8);
            lDiv[l]->setBounds (c1.removeFromTop (42));
            a.removeFromLeft (16);
            lSync[l]->setBounds (a.removeFromTop (26).withTrimmedTop (4));
            a.removeFromTop (8);
            lRetrig[l]->setBounds (a.removeFromTop (26));
        }
    }

private:
    std::unique_ptr<ChoiceBox> fType[2];
    std::vector<std::unique_ptr<Knob>> fKnobs[2];
    ChoiceBox routing;
    std::vector<std::unique_ptr<Knob>> eKnobs[3];
    EnvView ampView, fenvView, menvView;
    std::unique_ptr<ChoiceBox> lShape[kNumLfos], lDiv[kNumLfos];
    std::unique_ptr<Knob> lRate[kNumLfos];
    std::unique_ptr<ToggleBox> lSync[kNumLfos], lRetrig[kNumLfos];
    juce::Rectangle<int> fArea[2], eArea[3], lArea[2];
};

//==============================================================================
class ModPage : public juce::Component
{
public:
    explicit ModPage (TransmuteProcessor& p) : macros (p, false)
    {
        auto& st = p.apvts;
        for (int m = 0; m < kNumModSlots; ++m)
        {
            auto& row = rows[(size_t) m];
            row.src = std::make_unique<ChoiceBox> (st, modId (m, "src"));
            row.dst = std::make_unique<ChoiceBox> (st, modId (m, "dst"));
            row.amt.setSliderStyle (juce::Slider::LinearHorizontal);
            row.amt.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 18);
            row.amt.getProperties().set ("bipolar", true);
            row.amt.setColour (juce::Slider::trackColourId, m % 2 ? Pal::accent2 : Pal::accent);
            row.att = std::make_unique<APVTS::SliderAttachment> (st, modId (m, "amt"), row.amt);
            row.amt.setDoubleClickReturnValue (true, 0.0);
            row.num.setText (juce::String (m + 1), juce::dontSendNotification);
            row.num.setFont (uiFont (12.0f, true));
            row.num.setColour (juce::Label::textColourId, Pal::dim);
            row.num.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (*row.src); addAndMakeVisible (*row.dst); addAndMakeVisible (row.amt); addAndMakeVisible (row.num);
        }
        macros.rows = 1;
        addAndMakeVisible (macros);
    }

    void refresh() { macros.refresh(); }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, matrixArea, "Modulation Matrix", Pal::accent3);
        drawPanel (g, macroArea, "Macros", Pal::accent);
        g.setColour (Pal::dim);
        g.setFont (uiFont (11.0f, true));
        for (int c = 0; c < 2; ++c)
        {
            const auto& hdr = headerRects[c];
            g.drawText ("SOURCE", hdr.getX() + 34, hdr.getY(), 150, hdr.getHeight(), juce::Justification::centredLeft);
            g.drawText ("DESTINATION", hdr.getX() + 34 + 158, hdr.getY(), 150, hdr.getHeight(), juce::Justification::centredLeft);
            g.drawText ("AMOUNT", hdr.getX() + 34 + 316, hdr.getY(), 150, hdr.getHeight(), juce::Justification::centredLeft);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        macroArea = r.removeFromBottom (170);
        r.removeFromBottom (12);
        matrixArea = r;
        macros.setBounds (macroArea.reduced (10).withTrimmedTop (24));

        auto m = matrixArea.reduced (12).withTrimmedTop (26);
        const int colW = (m.getWidth() - 24) / 2;
        for (int c = 0; c < 2; ++c)
        {
            auto col = m.removeFromLeft (colW);
            m.removeFromLeft (24);
            headerRects[c] = col.removeFromTop (18);
            col.removeFromTop (4);
            const int rh = std::min (64, col.getHeight() / (kNumModSlots / 2));
            for (int i = 0; i < kNumModSlots / 2; ++i)
            {
                auto& row = rows[(size_t) (c * (kNumModSlots / 2) + i)];
                auto rr = col.removeFromTop (rh).withSizeKeepingCentre (col.getWidth(), 26);
                row.num.setBounds (rr.removeFromLeft (28));
                rr.removeFromLeft (6);
                row.src->setBounds (rr.removeFromLeft (150));
                rr.removeFromLeft (8);
                row.dst->setBounds (rr.removeFromLeft (150));
                rr.removeFromLeft (8);
                row.amt.setBounds (rr);
            }
        }
    }

private:
    struct Row
    {
        std::unique_ptr<ChoiceBox> src, dst;
        juce::Slider amt;
        std::unique_ptr<APVTS::SliderAttachment> att;
        juce::Label num;
    };
    std::array<Row, kNumModSlots> rows;
    MacroStrip macros;
    juce::Rectangle<int> matrixArea, macroArea, headerRects[2];
};

//==============================================================================
class ArpFxPage : public juce::Component
{
public:
    explicit ArpFxPage (TransmuteProcessor& p)
        : arpOn (p.apvts, "arp_on", "ARP ON", Pal::accent2),
          arpLatch (p.apvts, "arp_latch", "LATCH", Pal::accent2),
          arpMode (p.apvts, "arp_mode", "Mode"),
          arpRate (p.apvts, "arp_rate", "Rate"),
          arpOct (p.apvts, "arp_oct", "Octaves", Pal::accent2),
          arpGate (p.apvts, "arp_gate", "Gate", Pal::accent2),
          arpSwing (p.apvts, "arp_swing", "Swing", Pal::accent2),
          distOn (p.apvts, "dist_on", "ON"), choOn (p.apvts, "cho_on", "ON"), dlyOn (p.apvts, "dly_on", "ON"), revOn (p.apvts, "rev_on", "ON"),
          distDrive (p.apvts, "dist_drive", "Drive"), distMix (p.apvts, "dist_mix", "Mix"),
          choRate (p.apvts, "cho_rate", "Rate"), choDepth (p.apvts, "cho_depth", "Depth"), choMix (p.apvts, "cho_mix", "Mix"),
          dlyDiv (p.apvts, "dly_div", "Time"), dlyFb (p.apvts, "dly_fb", "Feedback"), dlyMix (p.apvts, "dly_mix", "Mix"),
          dlyPP (p.apvts, "dly_pp", "PING-PONG"),
          revSize (p.apvts, "rev_size", "Size"), revDamp (p.apvts, "rev_damp", "Damping"), revMix (p.apvts, "rev_mix", "Mix")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &arpOn, &arpLatch, &arpMode, &arpRate, &arpOct, &arpGate, &arpSwing,
                                                                 &distOn, &choOn, &dlyOn, &revOn, &distDrive, &distMix, &choRate, &choDepth, &choMix,
                                                                 &dlyDiv, &dlyFb, &dlyMix, &dlyPP, &revSize, &revDamp, &revMix })
            addAndMakeVisible (c);
    }

    void paint (juce::Graphics& g) override
    {
        drawPanel (g, arpArea, "Arpeggiator", Pal::accent2);
        drawPanel (g, fxArea[0], "Distortion", Pal::accent);
        drawPanel (g, fxArea[1], "Chorus", Pal::accent);
        drawPanel (g, fxArea[2], "Delay", Pal::accent);
        drawPanel (g, fxArea[3], "Reverb", Pal::accent);
        g.setColour (Pal::dim);
        g.setFont (uiFont (12.0f));
        g.drawFittedText ("Follows the host tempo and transport. When the transport is stopped it free-runs at the host tempo "
                          "(120 BPM if none). Latch holds the pattern after you let go; play a new chord to replace it.",
                          arpHelp, juce::Justification::topLeft, 4);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        arpArea = r.removeFromTop (220);
        r.removeFromTop (12);

        auto a = arpArea.reduced (14).withTrimmedTop (24);
        auto c1 = a.removeFromLeft (170);
        arpOn.setBounds (c1.removeFromTop (24));
        c1.removeFromTop (6);
        arpLatch.setBounds (c1.removeFromTop (24));
        c1.removeFromTop (10);
        arpMode.setBounds (c1.removeFromTop (42));
        a.removeFromLeft (14);
        arpRate.setBounds (a.removeFromLeft (110).removeFromTop (42));
        a.removeFromLeft (14);
        for (auto* k : { &arpOct, &arpGate, &arpSwing }) k->setBounds (a.removeFromLeft (100).reduced (4, 0).removeFromTop (110));
        a.removeFromLeft (20);
        arpHelp = a.removeFromTop (110);

        const int w = (r.getWidth() - 36) / 4;
        for (int i = 0; i < 4; ++i) { fxArea[i] = r.removeFromLeft (w); r.removeFromLeft (12); }

        auto layout = [] (juce::Rectangle<int> area, ToggleBox& on, std::initializer_list<juce::Component*> items)
        {
            auto in = area.reduced (12).withTrimmedTop (24);
            on.setBounds (area.getRight() - 64, area.getY() + 6, 56, 20);
            const int n = (int) items.size();
            const int cols = n > 2 ? 2 : n;
            const int rowsN = (n + cols - 1) / cols;
            const int cw = in.getWidth() / cols, rh = std::min (165, in.getHeight() / rowsN);
            int i = 0;
            for (auto* c : items)
            {
                const int col = i % cols, row = i / cols;
                c->setBounds (in.getX() + col * cw, in.getY() + row * rh, cw, rh);
                ++i;
            }
        };
        layout (fxArea[0], distOn, { &distDrive, &distMix });
        layout (fxArea[1], choOn, { &choRate, &choDepth, &choMix });
        layout (fxArea[3], revOn, { &revSize, &revDamp, &revMix });

        auto d = fxArea[2].reduced (12).withTrimmedTop (24);
        dlyOn.setBounds (fxArea[2].getRight() - 64, fxArea[2].getY() + 6, 56, 20);
        auto top = d.removeFromTop (46);
        dlyDiv.setBounds (top.removeFromLeft (110));
        top.removeFromLeft (10);
        dlyPP.setBounds (top.withTrimmedTop (18));
        d.removeFromTop (10);
        const int kw = d.getWidth() / 2;
        dlyFb.setBounds (d.removeFromLeft (kw).removeFromTop (165).reduced (4, 2));
        dlyMix.setBounds (d.removeFromTop (165).reduced (4, 2));
        for (auto* k : { &distDrive, &distMix, &choRate, &choDepth, &choMix, &revSize, &revDamp, &revMix })
            k->setBounds (k->getBounds().reduced (4, 2));
    }

private:
    ToggleBox arpOn, arpLatch;
    ChoiceBox arpMode, arpRate;
    Knob arpOct, arpGate, arpSwing;
    ToggleBox distOn, choOn, dlyOn, revOn;
    Knob distDrive, distMix, choRate, choDepth, choMix;
    ChoiceBox dlyDiv;
    Knob dlyFb, dlyMix;
    ToggleBox dlyPP;
    Knob revSize, revDamp, revMix;
    juce::Rectangle<int> arpArea, fxArea[4], arpHelp;
};
}
