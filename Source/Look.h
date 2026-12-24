// Dietcoke audio - "bain de couleur" style: the whole window is washed in one colour per plugin, with matte
// charcoal knobs, a white value arc, translucent panels and pill buttons. Outfit typeface (SIL OFL 1.1).
// To reuse it in another plugin, only the Theme below changes.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace ui
{
struct Theme
{
    juce::Colour tint, warm;   // background colour, and the colour it drifts to in the lower right corner
    juce::Colour ink, deep;    // text, and the strong accent (name, lit LEDs)
};

const Theme theme { juce::Colour (0xfff0c64a), juce::Colour (0xffa8480f).withAlpha (0.42f),
                    juce::Colour (0xff3a2407), juce::Colour (0xff6b3600) };

const juce::Colour ink = theme.ink, deep = theme.deep, charcoal (0xff2b2c33);
const juce::Colour veil  = juce::Colours::white.withAlpha (0.34f);   // buttons, segment tracks
const juce::Colour field = juce::Colours::white.withAlpha (0.42f);   // value boxes
const juce::Colour panel = juce::Colours::white.withAlpha (0.55f);
const juce::Colour off   = juce::Colours::white.withAlpha (0.50f);   // unlit LEDs

struct Fonts
{
    juce::Typeface::Ptr regular, medium, semibold;

    static Fonts& get()
    {
        static Fonts f;
        return f;
    }

private:
    Fonts()
    {
        regular  = juce::Typeface::createSystemTypefaceFor (BinaryData::OutfitRegular_ttf,  BinaryData::OutfitRegular_ttfSize);
        medium   = juce::Typeface::createSystemTypefaceFor (BinaryData::OutfitMedium_ttf,   BinaryData::OutfitMedium_ttfSize);
        semibold = juce::Typeface::createSystemTypefaceFor (BinaryData::OutfitSemiBold_ttf, BinaryData::OutfitSemiBold_ttfSize);
    }
};

// size: em size in pixels, as in the mock-ups (not JUCE's ascent + descent height). weight: 1 regular, 2 medium, 3 semibold
inline juce::Font font (float size, int weight = 1, float kerning = 0.0f)
{
    auto& f = Fonts::get();
    auto t = weight <= 1 ? f.regular : weight == 2 ? f.medium : f.semibold;
    return juce::Font (juce::FontOptions (t).withPointHeight (size).withKerningFactor (kerning));
}

inline juce::Point<float> polar (juce::Point<float> c, float r, float angle)
{
    return { c.x + r * std::sin (angle), c.y - r * std::cos (angle) };
}

inline void drawBackground (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (theme.tint);
    g.fillRect (r);
    const float w = r.getWidth() * 0.12f;
    juce::ColourGradient cg (juce::Colours::white.withAlpha (0.42f), r.getCentreX() - w, r.getY(),
                             theme.warm, r.getCentreX() + w, r.getBottom(), false);
    cg.addColour (0.50, juce::Colours::white.withAlpha (0.0f));
    cg.addColour (0.54, theme.warm.withAlpha (0.0f));
    g.setGradientFill (cg);
    g.fillRect (r);
}

// A knob occupies a square of 3 radii: cap radius R, value arc at 1.25 R, and room for the shadow.
constexpr float knobSpan = 3.0f;

inline void drawKnob (juce::Graphics& g, juce::Point<float> c, float R, float pos, float startA, float endA, bool hot, bool bipolar = false)
{
    using namespace juce;
    const float ra = R * 1.25f, sw = R * 0.165f, a = startA + pos * (endA - startA);
    Path track, value;
    track.addCentredArc (c.x, c.y, ra, ra, 0, startA, endA, true);
    g.setColour (ink.withAlpha (hot ? 0.20f : 0.14f));
    g.strokePath (track, PathStrokeType (sw));
    const float from = bipolar ? 0.5f * (startA + endA) : startA;                 // the arc starts from the middle on ± settings
    value.addCentredArc (c.x, c.y, ra, ra, 0, jmin (a, from), jmax (a, jmin (a, from) + 0.02f, from), true);
    g.setColour (Colours::white);
    g.strokePath (value, PathStrokeType (sw));

    const auto sc = c.translated (0, R * 0.18f);                                  // soft shadow
    ColourGradient sh (ink.withAlpha (0.55f), sc.x, sc.y, ink.withAlpha (0.0f), sc.x, sc.y + R * 1.22f, true);
    sh.addColour (0.72, ink.withAlpha (0.42f));
    g.setGradientFill (sh);
    g.fillEllipse (Rectangle<float> (R * 2.44f, R * 2.44f).withCentre (sc));

    ColourGradient cap (Colour (hot ? 0xff666774 : 0xff5b5c67), c.x - R * 0.16f, c.y - R * 0.6f,
                        Colour (0xff222329), c.x - R * 0.16f, c.y + R * 1.3f, true);
    cap.addColour (0.55, Colour (0xff35363d));
    g.setGradientFill (cap);
    g.fillEllipse (Rectangle<float> (R * 2, R * 2).withCentre (c));
    g.setColour (Colours::white.withAlpha (0.16f));
    g.drawEllipse (Rectangle<float> (R * 2, R * 2).withCentre (c).reduced (0.7f), 1.2f);

    const float d = R > 40.0f ? 9.6f : 6.4f;                                      // pointer dot
    g.setColour (Colours::white);
    g.fillEllipse (Rectangle<float> (d, d).withCentre (polar (c, R * 0.68f, a)));
}
// ---------------------------------------------------------------- building blocks shared by the plugins
inline juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

// French number format with a real minus sign
inline juce::String num (float v, int decimals, bool plus = false)
{
    if (std::abs (v) < 0.5f * std::pow (10.0f, (float) -decimals)) v = 0.0f;
    auto s = (decimals > 0 ? juce::String (std::abs (v), decimals) : juce::String (juce::roundToInt (std::abs (v)))).replaceCharacter ('.', ',');
    if (v < 0) return fr ("\xe2\x88\x92") + s;
    return (plus && v > 0 ? "+" : "") + s;
}

inline void text (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, float size, int weight = 1,
                  juce::Justification j = juce::Justification::centredLeft, juce::Colour c = ink)
{
    g.setColour (c);
    g.setFont (font (size, weight));
    g.drawText (t, r, j, false);
}

inline void drawPanel (juce::Graphics& g, juce::Rectangle<int> r)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r.toFloat(), 14.0f);
}

// name of the plugin and brand, under the top bar
inline void wordmark (juce::Graphics& g, const juce::String& name, int y = 48)
{
    g.setColour (deep);
    g.setFont (font (50.0f, 3, -0.02f));
    g.drawText (name, 30, y, 420, 64, juce::Justification::centredLeft, false);
    text (g, "dietcoke audio", { 32.0f, (float) y + 64.0f, 200.0f, 17.0f }, 13.0f);
}

// centre and cap radius of a knob
inline void placeKnob (juce::Slider& s, int cx, int cy, int R)
{
    const int d = juce::roundToInt ((float) R * knobSpan);
    s.setBounds (cx - d / 2, cy - d / 2, d, d);
    s.getProperties().set ("r", R);
}
inline juce::Rectangle<int> knobValueBox (const juce::Slider& s, int w = 92)
{
    const auto c = s.getBounds().getCentre();
    return { c.x - w / 2, c.y + juce::roundToInt ((float) (int) s.getProperties()["r"] * 1.12f) + 6, w, 26 };
}
inline void knobTitle (juce::Graphics& g, const juce::Slider& s, const juce::String& title, float alpha = 1.0f)
{
    const auto c = s.getBounds().getCentre();
    const int R = (int) s.getProperties()["r"];
    text (g, title, juce::Rectangle<int> (c.x - 70, c.y - juce::roundToInt ((float) R * 1.4f) - 26, 140, 20).toFloat(),
          R > 40 ? 16.0f : 14.0f, 2, juce::Justification::centred, ink.withMultipliedAlpha (alpha));
}
inline void knobCaption (juce::Graphics& g, const juce::Slider& s, const juce::String& title, const juce::String& value, int w = 92)
{
    knobTitle (g, s, title);
    const auto box = knobValueBox (s, w).toFloat();
    g.setColour (field);
    g.fillRoundedRectangle (box, 6.0f);
    text (g, value, box, (int) s.getProperties()["r"] > 40 ? 17.0f : 14.0f, 2, juce::Justification::centred);
}

// ---- segments: pills side by side on one track. A single button is a switch and draws its own pill.
inline int pillWidth (const juce::Button& b)
{
    return juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (14.0f, 1), b.getButtonText())) + 26;
}
using Buttons = std::vector<juce::Button*>;
inline int segmentWidth (const Buttons& bs) { int w = 0; for (auto* b : bs) w += pillWidth (*b); return w; }

inline juce::Rectangle<int> placeSegment (const Buttons& bs, int x, int y)
{
    juce::Rectangle<int> track (x, y, 0, 30);
    for (auto* b : bs)
    {
        const int w = pillWidth (*b);
        b->setBounds (track.getRight(), y, w, 30);
        if (bs.size() > 1) b->getProperties().set ("seg", true);
        track.setWidth (track.getWidth() + w);
    }
    return track;
}
inline void segment (juce::Graphics& g, juce::Rectangle<int> track, const juce::String& title, bool drawTrack = true)
{
    if (drawTrack)
    {
        g.setColour (veil);
        g.fillRoundedRectangle (track.toFloat(), (float) track.getHeight() * 0.5f);
    }
    text (g, title, juce::Rectangle<int> (track.getX() + 4, track.getY() - 23, 260, 18).toFloat(), 13.0f, 2);
}

// top bar: buttons on the left, on the right (from the edge inwards), and one component taking what is left
inline void placeTopBar (int width, const Buttons& left, juce::Component* middle, const Buttons& right)
{
    juce::Rectangle<int> bar (16, 14, width - 32, 30);
    for (auto* b : left)  { b->setBounds (bar.removeFromLeft  (juce::jmax (34, pillWidth (*b)))); bar.removeFromLeft (6); }
    for (auto* b : right) { b->setBounds (bar.removeFromRight (pillWidth (*b))); bar.removeFromRight (6); }
    if (middle != nullptr) middle->setBounds (bar);
}

// horizontal level bar, -48 to 0 dB
inline void levelBar (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& label, float db)
{
    text (g, label, r.withWidth (40), 13.0f);
    text (g, db < -60.0f ? fr ("\xe2\x88\x92\xe2\x88\x9e") : num (db, 1), r.withTrimmedLeft (r.getWidth() - 40), 13.0f, 2, juce::Justification::centredRight);
    auto b = r.withTrimmedLeft (44).withTrimmedRight (46).withSizeKeepingCentre (r.getWidth() - 90, 8.0f);
    g.setColour (off);
    g.fillRoundedRectangle (b, 4.0f);
    const float w = b.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f);
    g.setColour (deep);
    if (w > 1.0f) g.fillRoundedRectangle (b.withWidth (juce::jmax (8.0f, w)), 4.0f);
}
} // namespace ui

class WashLookAndFeel : public juce::LookAndFeel_V4
{
public:
    WashLookAndFeel()
    {
        using namespace juce;
        setDefaultSansSerifTypeface (ui::Fonts::get().regular);
        setColour (ComboBox::textColourId, ui::ink);
        setColour (ComboBox::arrowColourId, ui::ink);
        const auto paper = ui::theme.tint.interpolatedWith (Colours::white, 0.82f);
        setColour (PopupMenu::backgroundColourId, paper);
        setColour (PopupMenu::textColourId, ui::ink);
        setColour (PopupMenu::highlightedBackgroundColourId, ui::charcoal);
        setColour (PopupMenu::highlightedTextColourId, Colours::white);
        setColour (TooltipWindow::backgroundColourId, paper);
        setColour (TooltipWindow::textColourId, ui::ink);
        setColour (TooltipWindow::outlineColourId, ui::ink.withAlpha (0.25f));
        setColour (TextButton::buttonOnColourId, ui::charcoal);
        setColour (TextButton::textColourOffId, ui::ink);
        setColour (TextButton::textColourOnId, Colours::white);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float startA, float endA, juce::Slider& s) override
    {
        const auto b = juce::Rectangle<int> (x, y, w, h).toFloat();
        ui::drawKnob (g, b.getCentre(), juce::jmin (b.getWidth(), b.getHeight()) / ui::knobSpan, pos, startA, endA,
                      s.isMouseOverOrDragging(), s.getProperties().contains ("bi"));
    }

    // ---- pills. Buttons with the "seg" property sit on a shared track, so they stay transparent when off.
    static void pill (juce::Graphics& g, juce::Button& b, juce::Colour onColour, bool over, bool down)
    {
        const auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState(), seg = b.getProperties().contains ("seg");
        auto c = on ? onColour : seg ? juce::Colours::white.withAlpha (0.0f) : ui::veil;
        if (over || down) c = on ? c.brighter (0.12f) : juce::Colours::white.withAlpha (down ? 0.62f : seg ? 0.28f : 0.50f);
        g.setColour (c);
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour ((on ? juce::Colours::white : ui::ink).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f));
        g.setFont (ui::font (14.0f, 1));
        g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        pill (g, b, b.findColour (juce::TextButton::buttonOnColourId), over, down);
    }
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override {}
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down) override { pill (g, b, ui::charcoal, over, down); }

    // ---- selectors
    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace juce;
        g.setColour (down || box.isMouseOver (true) ? Colours::white.withAlpha (0.50f) : ui::veil);
        g.fillRoundedRectangle (0, 0, (float) w, (float) h, (float) h * 0.5f);
        Path arrow;
        const float ax = (float) w - 17.0f, ay = (float) h * 0.5f;
        arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
        arrow.lineTo (ax, ay + 2.0f);
        arrow.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (ui::ink);
        g.strokePath (arrow, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return ui::font (14.0f, 1); }
    juce::Font getPopupMenuFont() override { return ui::font (14.0f, 1); }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (8, 0, box.getWidth() - 36, box.getHeight());
        label.setFont (getComboBoxFont (box));
    }
    void drawComboBoxTextWhenNothingSelected (juce::Graphics& g, juce::ComboBox& box, juce::Label& label) override
    {
        g.setColour (ui::ink);
        g.setFont (getComboBoxFont (box));
        g.drawText (box.getTextWhenNothingSelected(), label.getBounds().withTrimmedLeft (6), juce::Justification::centredLeft, false);
    }

    // ---- tooltips
    juce::Rectangle<int> getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent) override
    {
        auto layout = tooltipLayout (text, 340.0f);
        const int w = (int) std::ceil (layout.getWidth()) + 26, h = (int) std::ceil (layout.getHeight()) + 18;
        return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                                     pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h) override
    {
        const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
        g.setColour (findColour (juce::TooltipWindow::backgroundColourId));
        g.fillRect (r);
        g.setColour (findColour (juce::TooltipWindow::outlineColourId));
        g.drawRect (r, 1.0f);
        // lay out with the same maximum width as getTooltipBounds, so the text wraps identically and is never cut
        tooltipLayout (text, 340.0f).draw (g, r.reduced (13.0f, 9.0f));
    }

private:
    static juce::TextLayout tooltipLayout (const juce::String& text, float maxWidth)
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::topLeft);
        s.append (text, ui::font (13.0f, 1), ui::ink);
        s.setLineSpacing (2.0f);
        juce::TextLayout tl;
        tl.createLayout (s, maxWidth);
        return tl;
    }
};
