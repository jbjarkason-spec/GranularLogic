#pragma once
#include "Pages.h"

namespace tmt
{
//==============================================================================
/** A parameter choice box with < > step buttons beside it. */
class ChoiceStepper : public juce::Component
{
public:
    ChoiceStepper (APVTS& st, const juce::String& id) : choice (st, id)
    {
        param = dynamic_cast<juce::AudioParameterChoice*> (st.getParameter (id));
        prev.setButtonText ("<");
        next.setButtonText (">");
        prev.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };
        addAndMakeVisible (choice);
        addAndMakeVisible (prev);
        addAndMakeVisible (next);
    }
    void resized() override
    {
        auto b = getLocalBounds();
        next.setBounds (b.removeFromRight (20).withSizeKeepingCentre (20, 22));
        prev.setBounds (b.removeFromRight (20).withSizeKeepingCentre (20, 22));
        b.removeFromRight (3);
        choice.setBounds (b);
    }
    ChoiceBox choice;

private:
    void step (int d)
    {
        if (param == nullptr) return;
        const int n = param->choices.size();
        const int i = (param->getIndex() + d + n) % n;
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) i));
        param->endChangeGesture();
    }
    juce::AudioParameterChoice* param = nullptr;
    juce::TextButton prev, next;
};

//==============================================================================
/** Vertical list of section buttons (GLOBAL / A / B ...). */
class SideNav : public juce::Component
{
public:
    explicit SideNav (juce::StringArray names, bool isHorizontal = false) : horizontal (isHorizontal)
    {
        for (int i = 0; i < names.size(); ++i)
        {
            auto* b = buttons.add (new juce::TextButton (names[i]));
            b->getProperties().set ("tab", true);
            b->onClick = [this, i] { select (i); };
            addAndMakeVisible (b);
        }
        select (0);
    }
    std::function<void (int)> onSelect;
    int getSelected() const { return selected; }

    void select (int i)
    {
        selected = i;
        for (int k = 0; k < buttons.size(); ++k) buttons[k]->setToggleState (k == i, juce::dontSendNotification);
        if (onSelect) onSelect (i);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (Pal::well);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (4);
        if (horizontal)
        {
            const int w = std::min (130, r.getWidth() / std::max (1, buttons.size()));
            for (auto* b : buttons) b->setBounds (r.removeFromLeft (w).reduced (2, 0));
            return;
        }
        const int h = std::min (34, r.getHeight() / std::max (1, buttons.size()));
        for (auto* b : buttons) b->setBounds (r.removeFromTop (h).reduced (0, 2));
    }

private:
    bool horizontal = false;
    juce::OwnedArray<juce::TextButton> buttons;
    int selected = 0;
};

//==============================================================================
/** LFO shape preview. */
class LfoView : public juce::Component, private juce::Timer
{
public:
    LfoView (APVTS& st, int l)
    {
        shape = st.getRawParameterValue (lfoId (l, "shape"));
        rate  = st.getRawParameterValue (lfoId (l, "rate"));
        sync  = st.getRawParameterValue (lfoId (l, "sync"));
        startTimerHz (15);
    }
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (Pal::well);
        g.fillRoundedRectangle (b, 6.0f);
        b = b.reduced (10.0f, 12.0f);
        g.setColour (Pal::outline.withAlpha (0.5f));
        g.drawHorizontalLine ((int) b.getCentreY(), b.getX(), b.getRight());

        const int sh = (int) std::lround (shape->load());
        static const float sAndH[] = { 0.6f, -0.3f, 0.9f, -0.8f, 0.1f, -0.5f, 0.7f, -0.1f };
        juce::Path p;
        const int W = (int) b.getWidth();
        for (int i = 0; i <= W; ++i)
        {
            const float t = 2.0f * (float) i / (float) W;         // two cycles
            const float ph = t - std::floor (t);
            float v = 0.0f;
            switch (sh)
            {
                case lsSine:    v = std::sin (kTwoPi * ph); break;
                case lsTri:     v = 1.0f - 4.0f * std::abs (ph - 0.5f); break;
                case lsSawUp:   v = 2.0f * ph - 1.0f; break;
                case lsSawDown: v = 1.0f - 2.0f * ph; break;
                case lsSquare:  v = ph < 0.5f ? 1.0f : -1.0f; break;
                default:        v = sAndH[std::min (7, (int) (t * 4.0f))]; break;
            }
            const float y = b.getCentreY() - v * b.getHeight() * 0.45f;
            if (i == 0) p.startNewSubPath (b.getX(), y); else p.lineTo (b.getX() + (float) i, y);
        }
        juce::Path fill (p);
        fill.lineTo (b.getRight(), b.getCentreY());
        fill.lineTo (b.getX(), b.getCentreY());
        fill.closeSubPath();
        g.setColour (Pal::pink.withAlpha (0.18f));
        g.fillPath (fill);
        g.setColour (Pal::pink);
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        g.setColour (Pal::dim);
        g.setFont (uiFont (11.0f));
        g.drawText (sync->load() > 0.5f ? "TEMPO SYNC" : juce::String (rate->load(), 2) + " Hz",
                    getLocalBounds().reduced (8, 4), juce::Justification::topRight);
    }

private:
    void timerCallback() override
    {
        const float h = shape->load() * 3.0f + rate->load() * 7.0f + sync->load() * 11.0f;
        if (h != last) { last = h; repaint(); }
    }
    std::atomic<float> *shape, *rate, *sync;
    float last = -1.0f;
};

//==============================================================================
/** Section box with a title, like the boxes in the Advanced view. */
inline void drawBox (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    g.setColour (Pal::panel);
    g.fillRoundedRectangle (r.toFloat(), 6.0f);
    g.setColour (Pal::outline.withAlpha (0.7f));
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 6.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (Pal::text);
        g.setFont (uiFont (13.0f, true));
        g.drawText (title, r.getX() + 12, r.getY() + 6, 300, 20, juce::Justification::centredLeft);
    }
}

//==============================================================================
/** Compact source strip for the GLOBAL view: badge + type, Vol, Coarse, Fine, Pan. */
class SourceStrip : public juce::Component
{
public:
    SourceStrip (TransmuteProcessor& p, int s)
        : on (p.apvts, srcId (s, "on"), juce::String::charToString ((juce::juce_wchar) ('A' + s)), Pal::pink),
          type (p.apvts, srcId (s, "type")),
          level (p.apvts, srcId (s, "level"), "Vol"),
          coarse (p.apvts, srcId (s, "coarse"), "Coarse"),
          fine (p.apvts, srcId (s, "fine"), "Fine"),
          pan (p.apvts, srcId (s, "pan"), "Pan")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &on, &type, &level, &coarse, &fine, &pan }) addAndMakeVisible (c);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (Pal::panelHi.withAlpha (0.5f));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (6);
        auto head = r.removeFromTop (24);
        on.setBounds (head.removeFromLeft (44));
        type.setBounds (head);
        r.removeFromTop (4);
        const int w = r.getWidth() / 4;
        for (auto* k : { &level, &coarse, &fine, &pan }) k->setBounds (r.removeFromLeft (w).reduced (2, 0));
    }

private:
    ToggleBox on;
    ChoiceStepper type;
    Knob level, coarse, fine, pan;
};

//==============================================================================
/** One source in detail (A-D view): waveform display + every knob for that source. */
class SourceDetail : public juce::Component, private juce::Timer
{
public:
    SourceDetail (TransmuteProcessor& p, int src)
        : s (src),
          on (p.apvts, srcId (s, "on"), "SOURCE " + juce::String::charToString ((juce::juce_wchar) ('A' + s)), Pal::pink),
          type (p.apvts, srcId (s, "type")),
          view (p, s),
          timbre (p.apvts, srcId (s, "timbre"), "Timbre"), color (p.apvts, srcId (s, "color"), "Color"),
          spread (p.apvts, srcId (s, "spread"), "Spread"), unison (p.apvts, srcId (s, "unison"), "Unison"),
          width (p.apvts, srcId (s, "width"), "Width"),
          level (p.apvts, srcId (s, "level"), "Level"), pan (p.apvts, srcId (s, "pan"), "Pan"),
          coarse (p.apvts, srcId (s, "coarse"), "Coarse"), fine (p.apvts, srcId (s, "fine"), "Fine"),
          startK (p.apvts, srcId (s, "start"), "Start"), endK (p.apvts, srcId (s, "end"), "End"),
          speedK (p.apvts, srcId (s, "speed"), "Speed"),
          spitch (p.apvts, srcId (s, "spitch"), "Smp Pitch"), sfine (p.apvts, srcId (s, "sfine"), "Smp Fine"),
          loopT (p.apvts, srcId (s, "loop"), "LOOP", Pal::pink), revT (p.apvts, srcId (s, "reverse"), "REVERSE", Pal::pink)
    {
        typeParam = p.apvts.getRawParameterValue (srcId (s, "type"));
        for (auto* c : std::initializer_list<juce::Component*> { &on, &type, &view, &timbre, &color, &spread, &unison, &width,
                                                                 &level, &pan, &coarse, &fine })
            addAndMakeVisible (c);
        for (auto* c : std::initializer_list<juce::Component*> { &startK, &endK, &speedK, &spitch, &sfine, &loopT, &revT })
            addChildComponent (c);
        update();
        startTimerHz (8);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto head = r.removeFromTop (24);
        on.setBounds (head.removeFromLeft (120));
        type.setBounds (head.removeFromLeft (190));
        head.removeFromLeft (12);
        loopT.setBounds (head.removeFromLeft (80));
        revT.setBounds (head.removeFromLeft (100));
        r.removeFromTop (6);
        view.setBounds (r.removeFromLeft (190).reduced (0, 4));
        r.removeFromLeft (8);
        const int rowH = r.getHeight() / 2;
        auto row1 = r.removeFromTop (rowH), row2 = r;
        const int w = row1.getWidth() / 6;
        Knob* top[] = { &timbre, &color, &spread, &unison, &width };
        Knob* bot[] = { &level, &pan, &coarse, &fine, &spitch, &sfine };
        for (auto* k : top) k->setBounds (row1.removeFromLeft (w).reduced (2, 0));
        for (auto* k : bot) k->setBounds (row2.removeFromLeft (w).reduced (2, 0));
        startK.setBounds (timbre.getBounds()); speedK.setBounds (timbre.getBounds());   // Sampler / Granular Sample swap these in
        endK.setBounds (color.getBounds());
    }

private:
    void timerCallback() override { if ((int) std::lround (typeParam->load()) != lastType) update(); }

    void update()
    {
        lastType = (int) std::lround (typeParam->load());
        static const char* labels[6][4] = { { "Wave", "Pulse W", "Detune", "Unison" }, { "Bright", "Odd/Even", "Stretch", "Partials" },
                                            { "Position", "Grain", "Spray", "Density" }, { "Tonal", "Bright", "Stretch", "Bands" },
                                            { "Start", "End", "X-Fade", "-" }, { "Speed", "Grain", "Spray", "Density" } };
        const int t = juce::jlimit (0, 5, lastType);
        timbre.setLabel (labels[t][0]); color.setLabel (labels[t][1]); spread.setLabel (labels[t][2]); unison.setLabel (labels[t][3]);
        const bool sampler = t == stSampler, gsample = t == stGranSample, sampleType = sampler || gsample || t == stGranular;
        timbre.setVisible (! sampler && ! gsample);
        color.setVisible (! sampler);
        startK.setVisible (sampler); endK.setVisible (sampler); speedK.setVisible (gsample);
        unison.setEnabled (! sampler);
        spitch.setVisible (sampleType); sfine.setVisible (sampleType);
        loopT.setVisible (sampler || gsample); revT.setVisible (sampleType);
    }

    int s;
    ToggleBox on;
    ChoiceStepper type;
    SourceView view;
    Knob timbre, color, spread, unison, width, level, pan, coarse, fine, startK, endK, speedK, spitch, sfine;
    ToggleBox loopT, revT;
    std::atomic<float>* typeParam = nullptr;
    int lastType = -1;
};

//==============================================================================
class AdvancedPage : public juce::Component, private juce::Timer
{
public:
    explicit AdvancedPage (TransmuteProcessor& p)
        : proc (p),
          topNav ({ "GLOBAL", "A", "B", "C", "D", "MORPH" }),
          morphPad (*p.apvts.getParameter ("morph_x"), *p.apvts.getParameter ("morph_y"), Pal::pink),
          morphOn (p.apvts, "morph_on", "MORPH ON", Pal::pink),
          f1Type (p.apvts, "f1_type"), f2Type (p.apvts, "f2_type"),
          f1Cut (p.apvts, "f1_cutoff", "Cutoff"), f1Res (p.apvts, "f1_reso", "Res"), f1Drv (p.apvts, "f1_drive", "Drive"), f1Env (p.apvts, "f1_env", "Env"),
          f2Cut (p.apvts, "f2_cutoff", "Cutoff"), f2Res (p.apvts, "f2_reso", "Res"), f2Drv (p.apvts, "f2_drive", "Drive"), f2Env (p.apvts, "f2_env", "Env"),
          routing (p.apvts, "filter_routing"),
          master (p.apvts, "master", "Vol"), glide (p.apvts, "glide", "Glide"), bend (p.apvts, "bend", "Bend"),
          velo (p.apvts, "amp_vel", "Velocity"), voiceMode (p.apvts, "voice_mode", "Mode"),
          modTabs ({ "LFO 1", "LFO 2", "AMP ENV", "FILTER ENV", "MOD ENV" }, true),
          bottomNav ({ "PERFORM", "ARP", "EFFECTS" }),
          macros (p, false),
          perfMorph (*p.apvts.getParameter ("morph_x"), *p.apvts.getParameter ("morph_y"), Pal::pink),
          perfPad (*p.apvts.getParameter ("perf_x"), *p.apvts.getParameter ("perf_y"), Pal::pink),
          arpOn (p.apvts, "arp_on", "ARP ON", Pal::pink), arpLatch (p.apvts, "arp_latch", "LATCH", Pal::pink),
          arpMode (p.apvts, "arp_mode", "Mode"), arpRate (p.apvts, "arp_rate", "Rate"),
          arpOct (p.apvts, "arp_oct", "Octaves"), arpGate (p.apvts, "arp_gate", "Gate"), arpSwing (p.apvts, "arp_swing", "Swing")
    {
        auto& st = p.apvts;

        // ---- top: sources / morph
        addAndMakeVisible (topNav);
        for (int s = 0; s < kNumSources; ++s)
        {
            strips[(size_t) s] = std::make_unique<SourceStrip> (p, s);
            details[(size_t) s] = std::make_unique<SourceDetail> (p, s);
            addChildComponent (*strips[(size_t) s]);
            addChildComponent (*details[(size_t) s]);
        }
        morphPad.corners = { "A", "B", "C", "D" };
        morphPad.showWeights = true;
        addChildComponent (morphPad);
        addChildComponent (morphOn);
        topNav.onSelect = [this] (int) { showTop(); };

        // ---- filter / master / voices
        for (auto* c : std::initializer_list<juce::Component*> { &f1Type, &f2Type, &f1Cut, &f1Res, &f1Drv, &f1Env, &f2Cut, &f2Res, &f2Drv, &f2Env,
                                                                 &routing, &master, &glide, &bend, &velo, &voiceMode })
            addAndMakeVisible (c);

        // ---- modulation matrix (scrolling list)
        for (int m = 0; m < kNumModSlots; ++m)
        {
            auto& row = rows[(size_t) m];
            row.num.setText (juce::String (m + 1), juce::dontSendNotification);
            row.num.setFont (uiFont (11.0f, true));
            row.num.setColour (juce::Label::textColourId, Pal::dim);
            row.src = std::make_unique<ChoiceBox> (st, modId (m, "src"));
            row.dst = std::make_unique<ChoiceBox> (st, modId (m, "dst"));
            row.amt.setSliderStyle (juce::Slider::LinearHorizontal);
            row.amt.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
            row.amt.getProperties().set ("bipolar", true);
            row.amt.setColour (juce::Slider::trackColourId, Pal::pink);
            row.att = std::make_unique<APVTS::SliderAttachment> (st, modId (m, "amt"), row.amt);
            row.amt.setDoubleClickReturnValue (true, 0.0);
            for (auto* c : std::initializer_list<juce::Component*> { &row.num, row.src.get(), row.dst.get(), &row.amt }) modList.addAndMakeVisible (c);
        }
        modViewport.setViewedComponent (&modList, false);
        modViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (modViewport);

        // ---- LFO / envelope tabs
        addAndMakeVisible (modTabs);
        for (int l = 0; l < kNumLfos; ++l)
        {
            auto& u = lfoUi[(size_t) l];
            u.view  = std::make_unique<LfoView> (st, l);
            u.shape = std::make_unique<ChoiceStepper> (st, lfoId (l, "shape"));
            u.rate  = std::make_unique<Knob> (st, lfoId (l, "rate"), "Rate");
            u.sync  = std::make_unique<ToggleBox> (st, lfoId (l, "sync"), "SYNC", Pal::pink);
            u.div   = std::make_unique<ChoiceBox> (st, lfoId (l, "div"), "Division");
            u.retrig = std::make_unique<ToggleBox> (st, lfoId (l, "retrig"), "RETRIGGER", Pal::pink);
            for (auto* c : u.all()) addChildComponent (c);
        }
        const char* envPre[] = { "amp_", "fenv_", "menv_" };
        for (int e = 0; e < 3; ++e)
        {
            auto& u = envUi[(size_t) e];
            const juce::String pre (envPre[e]);
            u.view = std::make_unique<EnvView> (st, pre, Pal::pink);
            u.a = std::make_unique<Knob> (st, pre + "a", "Attack");
            u.d = std::make_unique<Knob> (st, pre + "d", "Decay");
            u.s = std::make_unique<Knob> (st, pre + "s", "Sustain");
            u.r = std::make_unique<Knob> (st, pre + "r", "Release");
            for (auto* c : u.all()) addChildComponent (c);
        }
        modTabs.onSelect = [this] (int) { showModTab(); };

        // ---- bottom: perform / arp / effects
        addAndMakeVisible (bottomNav);
        perfMorph.corners = { "A", "B", "C", "D" };
        perfMorph.showWeights = true;
        perfPad.axisX = "X1"; perfPad.axisY = "Y1";
        for (auto* c : std::initializer_list<juce::Component*> { &macros, &perfMorph, &perfPad }) addChildComponent (c);
        for (auto* c : std::initializer_list<juce::Component*> { &arpOn, &arpLatch, &arpMode, &arpRate, &arpOct, &arpGate, &arpSwing }) addChildComponent (c);
        fx.push_back (std::make_unique<ToggleBox> (st, "dist_on", "DISTORTION", Pal::pink));
        fx.push_back (std::make_unique<ToggleBox> (st, "cho_on", "CHORUS", Pal::pink));
        fx.push_back (std::make_unique<ToggleBox> (st, "dly_on", "DELAY", Pal::pink));
        fx.push_back (std::make_unique<ToggleBox> (st, "rev_on", "REVERB", Pal::pink));
        for (auto& t : fx) addChildComponent (*t);
        const char* fxIds[4][3] = { { "dist_drive", "dist_mix", nullptr }, { "cho_rate", "cho_depth", "cho_mix" },
                                    { "dly_fb", "dly_mix", nullptr }, { "rev_size", "rev_damp", "rev_mix" } };
        const char* fxNames[4][3] = { { "Drive", "Mix", nullptr }, { "Rate", "Depth", "Mix" }, { "Feedback", "Mix", nullptr }, { "Size", "Damp", "Mix" } };
        for (int i = 0; i < 4; ++i)
            for (int k = 0; k < 3; ++k)
                if (fxIds[i][k] != nullptr)
                {
                    fxKnobs[(size_t) i].push_back (std::make_unique<Knob> (st, fxIds[i][k], fxNames[i][k]));
                    addChildComponent (*fxKnobs[(size_t) i].back());
                }
        dlyTime = std::make_unique<ChoiceBox> (st, "dly_div", "Time");
        addChildComponent (*dlyTime);
        bottomNav.onSelect = [this] (int) { showBottom(); };

        showTop(); showModTab(); showBottom();
        startTimerHz (4);
    }

    void refresh() { macros.refresh(); }
    void selectViews (int top, int modTab, int bottom) { topNav.select (top); modTabs.select (modTab); bottomNav.select (bottom); }

    void paint (juce::Graphics& g) override
    {
        drawBox (g, sourcesBox, topNav.getSelected() == 0 ? "SOURCES" : (topNav.getSelected() == 5 ? "MORPH" : "SOURCE " + juce::String::charToString ((juce::juce_wchar) ('A' + topNav.getSelected() - 1))));
        drawBox (g, filterBox, "FILTER");
        drawBox (g, masterBox, "MASTER");
        drawBox (g, voicesBox, "VOICES");
        drawBox (g, modBox, "MODULATION");
        drawBox (g, modTabBox, {});
        drawBox (g, bottomBox, {});
        g.setColour (Pal::dim);
        g.setFont (uiFont (10.5f, true));
        g.drawText ("SOURCE", modHeader.withWidth (150).translated (26, 0), juce::Justification::centredLeft);
        g.drawText ("TARGET", modHeader.withWidth (150).translated (26 + 138, 0), juce::Justification::centredLeft);
        g.drawText ("DEPTH", modHeader.withWidth (150).translated (26 + 276, 0), juce::Justification::centredLeft);
        g.setFont (uiFont (11.0f, true));
        g.setColour (Pal::pink);
        g.drawText ("1", f1Label, juce::Justification::centred);
        g.drawText ("2", f2Label, juce::Justification::centred);
        g.setColour (Pal::dim);
        g.setFont (uiFont (11.0f));
        g.drawText ("Par/Ser", routingLabel, juce::Justification::centredRight);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (236);  r.removeFromTop (8);
        auto mid = r.removeFromTop (226);  r.removeFromTop (8);
        auto bot = r;

        // ---- top row
        topNav.setBounds (top.removeFromLeft (84));
        top.removeFromLeft (6);
        sourcesBox = top.removeFromLeft (590);
        top.removeFromLeft (6);
        filterBox = top.removeFromLeft (300);
        top.removeFromLeft (6);
        masterBox = top.removeFromTop (106);
        top.removeFromTop (6);
        voicesBox = top;

        auto sb = sourcesBox.reduced (10).withTrimmedTop (22);
        {
            auto rowA = sb.removeFromTop (sb.getHeight() / 2);
            const int hw = sb.getWidth() / 2;
            strips[0]->setBounds (rowA.removeFromLeft (hw).reduced (3));
            strips[1]->setBounds (rowA.reduced (3));
            strips[2]->setBounds (sb.removeFromLeft (hw).reduced (3));
            strips[3]->setBounds (sb.reduced (3));
        }
        for (auto& d : details) d->setBounds (sourcesBox.reduced (10).withTrimmedTop (24));
        {
            auto m = sourcesBox.reduced (10).withTrimmedTop (24);
            morphOn.setBounds (m.removeFromLeft (120).removeFromTop (24));
            morphPad.setBounds (m.withSizeKeepingCentre (m.getHeight() * 2, m.getHeight()));
        }

        auto fb = filterBox.reduced (10).withTrimmedTop (24);
        auto fRow1 = fb.removeFromTop (fb.getHeight() / 2), fRow2 = fb;
        auto layFilter = [] (juce::Rectangle<int> row, juce::Rectangle<int>& label, ChoiceStepper& type, std::initializer_list<Knob*> knobs)
        {
            label = row.removeFromLeft (14).removeFromTop (24);
            type.setBounds (row.removeFromTop (24));
            row.removeFromTop (2);
            const int w = row.getWidth() / (int) knobs.size();
            for (auto* k : knobs) k->setBounds (row.removeFromLeft (w).reduced (1, 0));
        };
        layFilter (fRow1, f1Label, f1Type, { &f1Cut, &f1Res, &f1Drv, &f1Env });
        layFilter (fRow2.withTrimmedTop (2), f2Label, f2Type, { &f2Cut, &f2Res, &f2Drv, &f2Env });
        routing.setBounds (filterBox.getRight() - 96, filterBox.getY() + 6, 86, 22);
        routingLabel = juce::Rectangle<int> (routing.getX() - 52, routing.getY(), 48, 22);

        auto mb = masterBox.reduced (8).withTrimmedTop (20);
        const int mw = mb.getWidth() / 3;
        master.setBounds (mb.removeFromLeft (mw)); glide.setBounds (mb.removeFromLeft (mw)); bend.setBounds (mb);
        auto vb = voicesBox.reduced (8).withTrimmedTop (22);
        voiceMode.setBounds (vb.removeFromLeft (vb.getWidth() / 2).removeFromTop (44).reduced (2, 0));
        velo.setBounds (vb.withSizeKeepingCentre (std::min (vb.getWidth(), 90), std::min (vb.getHeight(), 84)));

        // ---- middle row
        modBox = mid.removeFromLeft (470);
        mid.removeFromLeft (8);
        modTabBox = mid;
        auto mlist = modBox.reduced (10).withTrimmedTop (24);
        modHeader = mlist.removeFromTop (16);
        modViewport.setBounds (mlist);
        const int rowH = 30, listW = mlist.getWidth() - 10;
        modList.setSize (listW, rowH * kNumModSlots);
        for (int m = 0; m < kNumModSlots; ++m)
        {
            auto rr = juce::Rectangle<int> (0, m * rowH, listW, rowH).reduced (0, 3);
            auto& row = rows[(size_t) m];
            row.num.setBounds (rr.removeFromLeft (22));
            rr.removeFromLeft (4);
            row.src->setBounds (rr.removeFromLeft (132));
            rr.removeFromLeft (6);
            row.dst->setBounds (rr.removeFromLeft (132));
            rr.removeFromLeft (6);
            row.amt.setBounds (rr);
        }

        auto tb = modTabBox.reduced (10);
        modTabs.setBounds (tb.removeFromTop (30));
        tb.removeFromTop (8);
        tabContent = tb;
        for (auto& u : lfoUi)
        {
            auto c = tabContent;
            u.view->setBounds (c.removeFromLeft (c.getWidth() / 2));
            c.removeFromLeft (12);
            auto line = c.removeFromTop (24);
            u.shape->setBounds (line.removeFromLeft (180));
            c.removeFromTop (6);
            auto knobArea = c.removeFromLeft (100);
            u.rate->setBounds (knobArea.removeFromTop (std::min (knobArea.getHeight(), 104)));
            c.removeFromLeft (8);
            u.sync->setBounds (c.removeFromTop (24));
            c.removeFromTop (4);
            u.div->setBounds (c.removeFromTop (42).removeFromLeft (140));
            c.removeFromTop (8);
            u.retrig->setBounds (c.removeFromTop (24));
        }
        for (auto& u : envUi)
        {
            auto c = tabContent;
            u.view->setBounds (c.removeFromLeft (c.getWidth() / 2));
            c.removeFromLeft (12);
            const int w = c.getWidth() / 4;
            for (auto* k : { u.a.get(), u.d.get(), u.s.get(), u.r.get() }) k->setBounds (c.removeFromLeft (w).withSizeKeepingCentre (std::min (w, 90), std::min (c.getHeight(), 96)));
        }

        // ---- bottom row
        bottomNav.setBounds (bot.removeFromLeft (100).withHeight (std::min (bot.getHeight(), 3 * 34 + 8)));
        bot.removeFromLeft (8);
        bottomBox = bot;
        auto bb = bot.reduced (10);
        {
            auto pads = bb.removeFromRight (bb.getHeight() * 2 + 10);
            perfMorph.setBounds (pads.removeFromLeft (bb.getHeight()));
            pads.removeFromLeft (10);
            perfPad.setBounds (pads);
            bb.removeFromRight (10);
            macros.setBounds (bb);
        }
        {
            auto a = bottomBox.reduced (16);
            auto c1 = a.removeFromLeft (150);
            arpOn.setBounds (c1.removeFromTop (24)); c1.removeFromTop (6);
            arpLatch.setBounds (c1.removeFromTop (24)); c1.removeFromTop (8);
            arpMode.setBounds (c1.removeFromTop (44));
            a.removeFromLeft (12);
            arpRate.setBounds (a.removeFromLeft (120).removeFromTop (44));
            a.removeFromLeft (12);
            for (auto* k : { &arpOct, &arpGate, &arpSwing }) k->setBounds (a.removeFromLeft (96).removeFromTop (std::min (a.getHeight(), 96)));
        }
        {
            auto a = bottomBox.reduced (12);
            const int w = a.getWidth() / 4;
            for (int i = 0; i < 4; ++i)
            {
                auto col = a.removeFromLeft (w).reduced (6, 0);
                fx[(size_t) i]->setBounds (col.removeFromTop (24));
                col.removeFromTop (4);
                if (i == 2) { dlyTime->setBounds (col.removeFromLeft (84).removeFromTop (44)); col.removeFromLeft (4); }
                const int kw = col.getWidth() / std::max (1, (int) fxKnobs[(size_t) i].size());
                for (auto& k : fxKnobs[(size_t) i]) k->setBounds (col.removeFromLeft (kw).withSizeKeepingCentre (std::min (kw, 84), std::min (col.getHeight(), 92)).withY (col.getY()));
            }
        }
    }

private:
    void showTop()
    {
        const int sel = topNav.getSelected();
        for (int s = 0; s < kNumSources; ++s)
        {
            strips[(size_t) s]->setVisible (sel == 0);
            details[(size_t) s]->setVisible (sel == s + 1);
        }
        morphPad.setVisible (sel == 5);
        morphOn.setVisible (sel == 5);
        repaint();
    }
    void showModTab()
    {
        const int sel = modTabs.getSelected();
        for (int l = 0; l < kNumLfos; ++l) for (auto* c : lfoUi[(size_t) l].all()) c->setVisible (sel == l);
        for (int e = 0; e < 3; ++e)       for (auto* c : envUi[(size_t) e].all()) c->setVisible (sel == e + 2);
    }
    void showBottom()
    {
        const int sel = bottomNav.getSelected();
        for (auto* c : std::initializer_list<juce::Component*> { &macros, &perfMorph, &perfPad }) c->setVisible (sel == 0);
        for (auto* c : std::initializer_list<juce::Component*> { &arpOn, &arpLatch, &arpMode, &arpRate, &arpOct, &arpGate, &arpSwing }) c->setVisible (sel == 1);
        for (auto& t : fx) t->setVisible (sel == 2);
        for (auto& v : fxKnobs) for (auto& k : v) k->setVisible (sel == 2);
        dlyTime->setVisible (sel == 2);
    }
    void timerCallback() override
    {
        const auto names = sourceTypeNames();
        for (int s = 0; s < kNumSources; ++s)
        {
            const int t = (int) std::lround (proc.apvts.getRawParameterValue (srcId (s, "type"))->load());
            const bool on = proc.apvts.getRawParameterValue (srcId (s, "on"))->load() > 0.5f;
            for (auto* pad : { &morphPad, &perfMorph })
            {
                pad->cornerSub[(size_t) s] = names[t];
                pad->cornerActive[(size_t) s] = on;
            }
        }
        morphPad.repaint(); perfMorph.repaint();
    }

    struct LfoUi
    {
        std::unique_ptr<LfoView> view; std::unique_ptr<ChoiceStepper> shape; std::unique_ptr<Knob> rate;
        std::unique_ptr<ToggleBox> sync; std::unique_ptr<ChoiceBox> div; std::unique_ptr<ToggleBox> retrig;
        std::vector<juce::Component*> all() { return { view.get(), shape.get(), rate.get(), sync.get(), div.get(), retrig.get() }; }
    };
    struct EnvUi
    {
        std::unique_ptr<EnvView> view; std::unique_ptr<Knob> a, d, s, r;
        std::vector<juce::Component*> all() { return { view.get(), a.get(), d.get(), s.get(), r.get() }; }
    };
    struct ModRow
    {
        juce::Label num; std::unique_ptr<ChoiceBox> src, dst; juce::Slider amt; std::unique_ptr<APVTS::SliderAttachment> att;
    };

    TransmuteProcessor& proc;
    SideNav topNav;
    std::array<std::unique_ptr<SourceStrip>, kNumSources> strips;
    std::array<std::unique_ptr<SourceDetail>, kNumSources> details;
    XYPad morphPad;
    ToggleBox morphOn;
    ChoiceStepper f1Type, f2Type;
    Knob f1Cut, f1Res, f1Drv, f1Env, f2Cut, f2Res, f2Drv, f2Env;
    ChoiceBox routing;
    Knob master, glide, bend, velo;
    ChoiceBox voiceMode;
    juce::Component modList;
    juce::Viewport modViewport;
    std::array<ModRow, kNumModSlots> rows;
    SideNav modTabs;
    std::array<LfoUi, kNumLfos> lfoUi;
    std::array<EnvUi, 3> envUi;
    SideNav bottomNav;
    MacroStrip macros;
    XYPad perfMorph, perfPad;
    ToggleBox arpOn, arpLatch;
    ChoiceBox arpMode, arpRate;
    Knob arpOct, arpGate, arpSwing;
    std::vector<std::unique_ptr<ToggleBox>> fx;
    std::array<std::vector<std::unique_ptr<Knob>>, 4> fxKnobs;
    std::unique_ptr<ChoiceBox> dlyTime;
    juce::Rectangle<int> sourcesBox, filterBox, masterBox, voicesBox, modBox, modTabBox, bottomBox, tabContent, modHeader, f1Label, f2Label, routingLabel;
};
}
