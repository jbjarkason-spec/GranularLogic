#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace tmt
{
using APVTS = juce::AudioProcessorValueTreeState;

namespace Pal
{
    const juce::Colour bg      { 0xff030304 };
    const juce::Colour panel   { 0xff0a0b0e };
    const juce::Colour panelHi { 0xff14161c };
    const juce::Colour well    { 0xff010102 };
    const juce::Colour outline { 0xff20242d };
    const juce::Colour text    { 0xffdfe4ec };
    const juce::Colour dim     { 0xff8a92a2 };
    const juce::Colour accent  { 0xffff5fae };   // pink (whole UI uses one accent)
    const juce::Colour accent2 { 0xffff5fae };
    const juce::Colour accent3 { 0xffff5fae };
    const juce::Colour accent4 { 0xffff5fae };
    const juce::Colour pink    { 0xffff5fae };   // knobs and source displays
    inline juce::Colour forSource (int s)
    {
        const juce::Colour c[] = { accent, accent2, accent3, accent4 };
        return c[s & 3];
    }
}

inline juce::Font uiFont (float size, bool bold = false)
{
    auto o = juce::FontOptions (size);
    if (bold) o = o.withStyle ("Bold");
    return juce::Font (o);
}

//==============================================================================
class TMLook : public juce::LookAndFeel_V4
{
public:
    TMLook()
    {
        setColour (juce::ResizableWindow::backgroundColourId, Pal::bg);
        setColour (juce::Label::textColourId, Pal::text);
        setColour (juce::Slider::textBoxTextColourId, Pal::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, Pal::accent.withAlpha (0.3f));
        setColour (juce::Slider::rotarySliderFillColourId, Pal::accent);
        setColour (juce::Slider::trackColourId, Pal::accent);
        setColour (juce::ComboBox::backgroundColourId, Pal::panelHi);
        setColour (juce::ComboBox::outlineColourId, Pal::outline);
        setColour (juce::ComboBox::textColourId, Pal::text);
        setColour (juce::ComboBox::arrowColourId, Pal::dim);
        setColour (juce::PopupMenu::backgroundColourId, Pal::panel);
        setColour (juce::PopupMenu::textColourId, Pal::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Pal::accent.withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, Pal::text);
        setColour (juce::PopupMenu::headerTextColourId, Pal::accent2);
        setColour (juce::TextButton::buttonColourId, Pal::panelHi);
        setColour (juce::TextButton::buttonOnColourId, Pal::accent.withAlpha (0.2f));
        setColour (juce::TextButton::textColourOffId, Pal::dim);
        setColour (juce::TextButton::textColourOnId, Pal::text);
        setColour (juce::ToggleButton::textColourId, Pal::text);
        setColour (juce::ListBox::backgroundColourId, Pal::well);
        setColour (juce::ListBox::outlineColourId, Pal::outline);
        setColour (juce::ScrollBar::thumbColourId, Pal::outline);
        setColour (juce::TextEditor::backgroundColourId, Pal::well);
        setColour (juce::TextEditor::textColourId, Pal::text);
        setColour (juce::CaretComponent::caretColourId, Pal::accent);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
        const float size = std::min (bounds.getWidth(), bounds.getHeight());
        auto r = bounds.withSizeKeepingCentre (size, size);
        const float radius = size * 0.5f;
        const float cx = r.getCentreX(), cy = r.getCentreY();
        const float lw = std::max (2.5f, radius * 0.13f);
        const float arcR = radius - lw * 0.5f;
        const auto col = s.findColour (juce::Slider::rotarySliderFillColourId);
        const bool enabled = s.isEnabled();

        // body
        auto body = r.reduced (lw * 1.9f);
        g.setGradientFill (juce::ColourGradient (Pal::panelHi.brighter (0.15f), body.getX(), body.getY(),
                                                 Pal::panel.darker (0.3f), body.getRight(), body.getBottom(), false));
        g.fillEllipse (body);
        g.setColour (Pal::outline);
        g.drawEllipse (body, 1.0f);

        // track
        juce::Path track;
        track.addCentredArc (cx, cy, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (Pal::well);
        g.strokePath (track, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // value arc
        const float angle = startAngle + pos * (endAngle - startAngle);
        const bool bip = (bool) s.getProperties().getWithDefault ("bipolar", false);
        const float from = bip ? (startAngle + endAngle) * 0.5f : startAngle;
        if (std::abs (angle - from) > 0.001f)
        {
            juce::Path val;
            val.addCentredArc (cx, cy, arcR, arcR, 0.0f, std::min (from, angle), std::max (from, angle), true);
            g.setColour ((enabled ? col : Pal::dim).withAlpha (0.25f));
            g.strokePath (val, juce::PathStrokeType (lw * 2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (enabled ? col : Pal::dim);
            g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // pointer
        const float pr0 = body.getWidth() * 0.12f, pr1 = body.getWidth() * 0.42f;
        const float sx = std::sin (angle), sy = -std::cos (angle);
        g.setColour (enabled ? Pal::text : Pal::dim);
        g.drawLine (cx + sx * pr0, cy + sy * pr0, cx + sx * pr1, cy + sy * pr1, std::max (1.5f, lw * 0.6f));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                           const juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, 0, 0, style, s);
            return;
        }
        auto r = juce::Rectangle<float> ((float) x, (float) y + h * 0.5f - 3.0f, (float) w, 6.0f);
        g.setColour (Pal::well);
        g.fillRoundedRectangle (r, 3.0f);
        const bool bip = (bool) s.getProperties().getWithDefault ("bipolar", false);
        const float mid = bip ? r.getCentreX() : r.getX();
        const auto col = s.findColour (juce::Slider::trackColourId);
        auto fill = juce::Rectangle<float>::leftTopRightBottom (std::min (mid, sliderPos), r.getY(), std::max (mid, sliderPos), r.getBottom());
        g.setColour (col);
        g.fillRoundedRectangle (fill, 3.0f);
        g.setColour (Pal::text);
        g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ sliderPos, r.getCentreY() }));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) override
    {
        auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        const auto col = b.findColour (juce::ToggleButton::tickColourId);
        auto led = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.26f);
        if (on)
        {
            g.setColour (col.withAlpha (0.3f));
            g.fillEllipse (led.expanded (3.0f));
        }
        g.setColour (on ? col : Pal::well);
        g.fillEllipse (led);
        g.setColour (on ? col.brighter (0.4f) : Pal::outline);
        g.drawEllipse (led, 1.0f);
        g.setColour (on ? Pal::text : (highlighted ? Pal::text : Pal::dim));
        g.setFont (uiFont (12.0f, true));
        g.drawText (b.getButtonText(), r.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        if ((bool) b.getProperties().getWithDefault ("tab", false))
        {
            if (on)
            {
                g.setColour (Pal::accent.withAlpha (0.12f));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (Pal::accent);
                g.fillRect (r.removeFromBottom (2.0f).reduced (8.0f, 0.0f));
            }
            else if (over)
            {
                g.setColour (Pal::panelHi);
                g.fillRoundedRectangle (r, 4.0f);
            }
            return;
        }
        g.setColour (down ? Pal::accent.withAlpha (0.3f) : (over ? Pal::panelHi.brighter (0.1f) : Pal::panelHi));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (Pal::outline);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return uiFont (std::min (13.0f, h * 0.55f), true); }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (box.hasKeyboardFocus (true) ? Pal::accent.withAlpha (0.6f) : Pal::outline);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        juce::Path arrow;
        const float ax = (float) w - 13.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (Pal::dim);
        g.fillPath (arrow);
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override  { return uiFont (12.5f); }
    juce::Font getPopupMenuFont() override                 { return uiFont (13.0f); }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 0, box.getWidth() - 24, box.getHeight());
        label.setFont (getComboBoxFont (box));
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (uiFont (11.0f));
        l->setColour (juce::Label::textColourId, Pal::dim);
        l->setColour (juce::Label::outlineWhenEditingColourId, Pal::accent);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::TextEditor::backgroundColourId, Pal::well);
        return l;
    }
};

//==============================================================================
inline void drawPanel (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title, juce::Colour accent = Pal::accent)
{
    auto r = area.toFloat();
    g.setColour (Pal::panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Pal::outline.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (accent);
        g.fillRoundedRectangle (r.getX() + 10.0f, r.getY() + 10.0f, 3.0f, 12.0f, 1.5f);
        g.setColour (Pal::text);
        g.setFont (uiFont (12.0f, true));
        g.drawText (title.toUpperCase(), (int) r.getX() + 18, (int) r.getY() + 6, 200, 20, juce::Justification::centredLeft);
    }
}

//==============================================================================
class Knob : public juce::Component
{
public:
    Knob (APVTS& state, const juce::String& paramId, const juce::String& labelText,
          juce::Colour col = Pal::accent, bool showValue = true)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (showValue ? juce::Slider::TextBoxBelow : juce::Slider::NoTextBox, false, 80, 14);
        juce::ignoreUnused (col);
        slider.setColour (juce::Slider::rotarySliderFillColourId, Pal::pink);
        slider.setMouseDragSensitivity (180);
        if (auto* rp = state.getParameter (paramId))
        {
            const auto range = rp->getNormalisableRange();
            if (range.start < 0.0f && range.end > 0.0f) slider.getProperties().set ("bipolar", true);
            attachment = std::make_unique<APVTS::SliderAttachment> (state, paramId, slider);
            slider.setDoubleClickReturnValue (true, rp->convertFrom0to1 (rp->getDefaultValue()));
        }
        else
            jassertfalse;

        label.setText (labelText, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (uiFont (11.5f));
        label.setColour (juce::Label::textColourId, Pal::dim);
        label.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (slider);
        addAndMakeVisible (label);
    }

    void setLabel (const juce::String& t) { label.setText (t, juce::dontSendNotification); }
    void setLabelFont (float size)        { label.setFont (uiFont (size, true)); label.setColour (juce::Label::textColourId, Pal::text); }

    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds (b.removeFromTop (15));
        slider.setBounds (b);
    }

    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

//==============================================================================
class ChoiceBox : public juce::Component
{
public:
    ChoiceBox (APVTS& state, const juce::String& paramId, const juce::String& labelText = {})
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (paramId)))
            box.addItemList (p->choices, 1);
        else
            jassertfalse;
        attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, paramId, box);
        addAndMakeVisible (box);
        if (labelText.isNotEmpty())
        {
            label.setText (labelText, juce::dontSendNotification);
            label.setFont (uiFont (11.5f));
            label.setColour (juce::Label::textColourId, Pal::dim);
            label.setJustificationType (juce::Justification::centredLeft);
            addAndMakeVisible (label);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds();
        if (label.isVisible()) label.setBounds (b.removeFromTop (15));
        box.setBounds (b.withSizeKeepingCentre (b.getWidth(), std::min (b.getHeight(), 24)));
    }

    juce::ComboBox box;
    juce::Label label;
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

//==============================================================================
class ToggleBox : public juce::Component
{
public:
    ToggleBox (APVTS& state, const juce::String& paramId, const juce::String& text, juce::Colour col = Pal::accent)
    {
        button.setButtonText (text);
        button.setColour (juce::ToggleButton::tickColourId, col);
        attachment = std::make_unique<APVTS::ButtonAttachment> (state, paramId, button);
        addAndMakeVisible (button);
    }
    void resized() override { button.setBounds (getLocalBounds()); }

    juce::ToggleButton button;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

//==============================================================================
/** Small labelled on/off cell that shows its state as a word (used for Speed Mode: PITCH / FIXED). */
class ModeToggleCell : public juce::Component
{
public:
    ModeToggleCell (APVTS& state, const juce::String& paramId, const juce::String& labelText,
                    juce::String onText, juce::String offText, const juce::String& tip)
        : textOn (std::move (onText)), textOff (std::move (offText))
    {
        label.setText (labelText, juce::dontSendNotification);
        label.setJustificationType (juce::Justification::centred);
        label.setFont (uiFont (11.5f));
        label.setColour (juce::Label::textColourId, Pal::dim);
        label.setInterceptsMouseClicks (false, false);
        button.setClickingTogglesState (true);
        button.setTooltip (tip);
        button.onStateChange = [this] { refresh(); };
        attachment = std::make_unique<APVTS::ButtonAttachment> (state, paramId, button);
        addAndMakeVisible (label);
        addAndMakeVisible (button);
        refresh();
    }
    void resized() override
    {
        auto b = getLocalBounds();
        label.setBounds (b.removeFromTop (15));
        button.setBounds (b.withSizeKeepingCentre (b.getWidth() - 6, 24));
    }
private:
    void refresh()
    {
        const bool on = button.getToggleState();
        button.setButtonText (on ? textOn : textOff);
        button.setColour (juce::TextButton::textColourOffId, on ? Pal::pink : Pal::dim);
        button.setColour (juce::TextButton::textColourOnId, on ? Pal::pink : Pal::dim);
    }
    juce::String textOn, textOff;
    juce::Label label;
    juce::TextButton button;
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

//==============================================================================
/** Two-parameter XY pad with gesture handling. Optional corner weights display (for the morph pad). */
class XYPad : public juce::Component
{
public:
    XYPad (juce::RangedAudioParameter& px, juce::RangedAudioParameter& py, juce::Colour col)
        : pX (px), pY (py), colour (col)
    {
        ax = std::make_unique<juce::ParameterAttachment> (px, [this] (float v) { x = pX.convertTo0to1 (v); repaint(); });
        ay = std::make_unique<juce::ParameterAttachment> (py, [this] (float v) { y = pY.convertTo0to1 (v); repaint(); });
        ax->sendInitialUpdate();
        ay->sendInitialUpdate();
    }

    std::array<juce::String, 4> corners;      // A (top-left), B (top-right), C (bottom-left), D (bottom-right)
    std::array<juce::String, 4> cornerSub;
    std::array<bool, 4> cornerActive { true, true, true, true };
    bool showWeights = false;
    juce::String axisX, axisY;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (Pal::well);
        g.fillRoundedRectangle (r, 8.0f);

        auto pad = padArea();
        g.setColour (Pal::outline.withAlpha (0.35f));
        for (int i = 1; i < 8; ++i)
        {
            const float gx = pad.getX() + pad.getWidth() * i / 8.0f;
            const float gy = pad.getY() + pad.getHeight() * i / 8.0f;
            g.drawLine (gx, pad.getY(), gx, pad.getBottom(), 0.5f);
            g.drawLine (pad.getX(), gy, pad.getRight(), gy, 0.5f);
        }

        const juce::Point<float> puck (pad.getX() + x * pad.getWidth(), pad.getY() + (1.0f - y) * pad.getHeight());

        if (showWeights)
        {
            const float w[4] = { (1 - x) * y, x * y, (1 - x) * (1 - y), x * (1 - y) };
            const juce::Point<float> cp[4] = { pad.getTopLeft(), pad.getTopRight(), pad.getBottomLeft(), pad.getBottomRight() };
            for (int i = 0; i < 4; ++i)
            {
                if (! cornerActive[(size_t) i]) continue;
                const float rad = 6.0f + 34.0f * std::sqrt (w[i]);
                g.setColour (colour.withAlpha (0.18f));
                g.fillEllipse (juce::Rectangle<float> (rad * 2, rad * 2).withCentre (cp[i]));
                g.setColour (colour.withAlpha (0.45f));
                g.drawLine ({ cp[i], puck }, 1.0f + 2.5f * w[i]);
            }
        }

        g.setColour (colour.withAlpha (0.25f));
        g.drawLine (pad.getX(), puck.y, pad.getRight(), puck.y, 1.0f);
        g.drawLine (puck.x, pad.getY(), puck.x, pad.getBottom(), 1.0f);

        for (int i = 3; i > 0; --i)
        {
            g.setColour (colour.withAlpha (0.08f * (float) (4 - i)));
            g.fillEllipse (juce::Rectangle<float> (14.0f + i * 8.0f, 14.0f + i * 8.0f).withCentre (puck));
        }
        g.setColour (colour);
        g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (puck));
        g.setColour (Pal::text);
        g.drawEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (puck), 1.5f);

        // labels
        g.setFont (uiFont (12.0f, true));
        const juce::Justification just[4] = { juce::Justification::topLeft, juce::Justification::topRight,
                                              juce::Justification::bottomLeft, juce::Justification::bottomRight };
        auto inner = r.reduced (8.0f);
        for (int i = 0; i < 4; ++i)
        {
            if (corners[(size_t) i].isEmpty()) continue;
            const bool active = cornerActive[(size_t) i];
            g.setColour (showWeights ? (active ? colour : Pal::dim.withAlpha (0.5f)) : Pal::dim);
            juce::String t = corners[(size_t) i];
            if (cornerSub[(size_t) i].isNotEmpty()) t << "  " << cornerSub[(size_t) i];
            g.drawText (t, inner, just[i]);
        }
        if (axisX.isNotEmpty() || axisY.isNotEmpty())
        {
            g.setColour (Pal::dim);
            g.setFont (uiFont (11.0f));
            g.drawText (axisX, inner, juce::Justification::centredBottom);
            g.drawText (axisY, inner, juce::Justification::centredTop);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override        { ax->beginGesture(); ay->beginGesture(); update (e); }
    void mouseDrag (const juce::MouseEvent& e) override        { update (e); }
    void mouseUp (const juce::MouseEvent&) override            { ax->endGesture(); ay->endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override
    {
        ax->setValueAsCompleteGesture (pX.convertFrom0to1 (0.5f));
        ay->setValueAsCompleteGesture (pY.convertFrom0to1 (0.5f));
    }

private:
    juce::Rectangle<float> padArea() const { return getLocalBounds().toFloat().reduced (22.0f); }

    void update (const juce::MouseEvent& e)
    {
        auto pad = padArea();
        const float nx = juce::jlimit (0.0f, 1.0f, (e.position.x - pad.getX()) / pad.getWidth());
        const float ny = juce::jlimit (0.0f, 1.0f, 1.0f - (e.position.y - pad.getY()) / pad.getHeight());
        ax->setValueAsPartOfGesture (pX.convertFrom0to1 (nx));
        ay->setValueAsPartOfGesture (pY.convertFrom0to1 (ny));
    }

    juce::RangedAudioParameter& pX;
    juce::RangedAudioParameter& pY;
    juce::Colour colour;
    std::unique_ptr<juce::ParameterAttachment> ax, ay;
    float x = 0.5f, y = 0.5f;
};

//==============================================================================
/** ADSR shape display driven by four parameters. */
class EnvView : public juce::Component, private juce::Timer
{
public:
    EnvView (APVTS& state, const juce::String& prefix, juce::Colour col) : colour (col)
    {
        a = state.getRawParameterValue (prefix + "a");
        d = state.getRawParameterValue (prefix + "d");
        s = state.getRawParameterValue (prefix + "s");
        r = state.getRawParameterValue (prefix + "r");
        startTimerHz (20);
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (Pal::well);
        g.fillRoundedRectangle (b, 5.0f);
        b = b.reduced (8.0f, 8.0f);

        const float wa = std::sqrt (a->load() / 10.0f), wd = std::sqrt (d->load() / 10.0f), wr = std::sqrt (r->load() / 15.0f);
        const float hold = 0.25f;
        const float total = wa + wd + hold + wr + 1.0e-4f;
        const float sx = b.getWidth() / total;
        const float sus = s->load();

        const float x0 = b.getX(), yb = b.getBottom(), yt = b.getY();
        const float x1 = x0 + wa * sx, x2 = x1 + wd * sx, x3 = x2 + hold * sx, x4 = x3 + wr * sx;
        const float ys = yb - sus * b.getHeight();

        juce::Path p;
        p.startNewSubPath (x0, yb);
        p.lineTo (x1, yt);
        p.quadraticTo (x1 + (x2 - x1) * 0.15f, ys, x2, ys);
        p.lineTo (x3, ys);
        p.quadraticTo (x3 + (x4 - x3) * 0.15f, yb, x4, yb);

        juce::Path fill (p);
        fill.lineTo (x0, yb);
        fill.closeSubPath();
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.35f), 0, yt, colour.withAlpha (0.02f), 0, yb, false));
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    void timerCallback() override
    {
        const float h = a->load() * 1.3f + d->load() * 2.1f + s->load() * 3.7f + r->load() * 5.3f;
        if (h != lastHash) { lastHash = h; repaint(); }
    }
    std::atomic<float> *a, *d, *s, *r;
    juce::Colour colour;
    float lastHash = -1.0f;
};
}
