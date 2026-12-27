#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

// Farben aus dem Keller54-Logo (Schwarz / Gold / Creme)
namespace K54Colours
{
    inline const juce::Colour black    { 0xff14161B };   // Grundflaeche (Nachtblau-Grau statt Schwarz)
    inline const juce::Colour deep     { 0xff0E1014 };   // Anzeigen
    inline const juce::Colour panel    { 0xff1D2128 };
    inline const juce::Colour panelHi  { 0xff292E37 };
    inline const juce::Colour line     { 0xff363C47 };
    inline const juce::Colour knobBody { 0xff303641 };
    // ab 1.4 umschaltbar (ANSICHT): Hauptfarbe, gedimmte Hauptfarbe, Zweitfarbe
    inline juce::Colour accent2  { 0xff6FB7F0 };   // Modulation / Loop (kuehles Blau)
    inline juce::Colour gold     { 0xffE2B866 };
    inline juce::Colour goldDim  { 0xff9A7430 };
    inline const juce::Colour cream    { 0xffF6F2EA };
    inline const juce::Colour creamDim { 0xffB4B7BE };
}

struct K54Fonts
{
    // Oberflaeche: Manrope (gut lesbar). Die Namen stammen aus 1.x, wo dort Syncopate stand.
    static juce::Typeface::Ptr syncopateBold()
    {
        static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::ManropeBold_ttf, BinaryData::ManropeBold_ttfSize);
        return t;
    }
    static juce::Typeface::Ptr syncopate()
    {
        static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::ManropeMedium_ttf, BinaryData::ManropeMedium_ttfSize);
        return t;
    }
    /** nur fuer das Logo */
    static juce::Typeface::Ptr logo()
    {
        static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::SyncopateBold_ttf, BinaryData::SyncopateBold_ttfSize);
        return t;
    }
    static juce::Typeface::Ptr monoton()
    {
        static auto t = juce::Typeface::createSystemTypefaceFor (BinaryData::MonotonRegular_ttf, BinaryData::MonotonRegular_ttfSize);
        return t;
    }
    static juce::Font make (juce::Typeface::Ptr tf, float height, float kerning = 0.0f)
    {
        // Groessen aus 1.x: Syncopate laeuft breit und klein, Manrope braucht mehr Hoehe und keine Sperrung
        if (tf == syncopate() || tf == syncopateBold())
            return juce::Font (juce::FontOptions (tf).withHeight (height < 13.0f ? juce::jmax (12.5f, height * 1.45f) : height * 1.15f));
        return juce::Font (juce::FontOptions (tf).withHeight (height).withKerningFactor (kerning));
    }
    static juce::Font text (float height, bool bold = false)
    {
        return juce::Font (juce::FontOptions (bold ? syncopateBold() : syncopate()).withHeight (height));
    }
};

// Keller54-Signet: Pegelanzeige mit goldener Spitze (aus dem Logo)
inline void drawKellerMeter (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour bars, juce::Colour peak)
{
    const float sc = std::min (area.getWidth(), area.getHeight()) / 64.0f;
    const auto o = area.getCentre() - juce::Point<float> (32.0f * sc, 32.0f * sc);
    auto P = [&] (float x, float y) { return o + juce::Point<float> (x * sc, y * sc); };

    const float bx[] { 11, 18, 25, 32, 39, 46, 53 };
    const float by[] { 42, 30, 27, 27, 24, 36, 48 };
    juce::PathStrokeType stroke (3.4f * sc, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path p;
    for (int i = 0; i < 7; ++i)
    {
        p.startNewSubPath (P (bx[i], 58));
        p.lineTo (P (bx[i], by[i]));
    }
    g.setColour (bars);
    g.strokePath (p, stroke);

    juce::Path pk;
    pk.startNewSubPath (P (25, 21)); pk.lineTo (P (25, 18));
    pk.startNewSubPath (P (32, 21)); pk.lineTo (P (32, 6));
    g.setColour (peak);
    g.strokePath (pk, stroke);
}

// Ansicht (ANSICHT-Fenster): farbige Oberflaeche und Akzentfarben der Sektionen
namespace K54View
{
    inline bool colorful = true;
    inline int accentMode = 0;                       // 0 bunt je Sektion, 1 eigene Akzentfarbe
    inline juce::Colour customAccent { 0xffffb03a };

    inline juce::Colour rainbow (float t, float alpha = 1.0f)
    {
        return juce::Colour::fromHSV (0.80f * juce::jlimit (0.0f, 1.0f, t), 0.70f, 1.0f, alpha);
    }

    inline juce::ColourGradient rainbowGradient (float x0, float x1, float y, float alpha)
    {
        juce::ColourGradient g (rainbow (0.0f, alpha), x0, y, rainbow (1.0f, alpha), x1, y, false);
        for (int i = 1; i < 8; ++i) g.addColour (i / 8.0, rainbow ((float) i / 8.0f, alpha));
        return g;
    }

    /** Farbe = Aufgabe: Klangquelle gold, Filter koralle, Huellkurven mint, Bewegung blau, Effekte flieder */
    inline juce::Colour sectionAccent (const juce::String& title)
    {
        if (! colorful) return K54Colours::gold;
        if (accentMode == 1) return customAccent;
        auto has = [&] (std::initializer_list<const char*> w) { for (auto* x : w) if (title.containsIgnoreCase (x)) return true; return false; };
        if (has ({ "filter", "klangfarbe" }))                               return juce::Colour (0xffF2836B);
        if (has ({ "kurve", "spielweise", "ausgang", "akkord" }))           return juce::Colour (0xff62D2A8);
        if (has ({ "lfo", "matrix", "bewegung", "rad", "talkbox" }))        return juce::Colour (0xff6FB7F0);
        if (has ({ "effekt", "chorus", "raum", "eingang", "loops" }))       return juce::Colour (0xffB9A0F5);
        return K54Colours::gold;
    }
}

// Modul: ruhige Flaeche, Titel mit Farbpunkt
inline void drawK55Section (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    using namespace K54Colours;
    auto b = r.toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (b, 12.0f);
    if (title.isEmpty()) return;
    g.setColour (K54View::sectionAccent (title));
    g.fillEllipse (b.getX() + 14.0f, b.getY() + 15.0f, 7.0f, 7.0f);
    g.setColour (cream);
    g.setFont (K54Fonts::text (15.5f, true));
    g.drawText (title, juce::Rectangle<float> (b.getX() + 28.0f, b.getY() + 8.0f, b.getWidth() - 36.0f, 21.0f), juce::Justification::centredLeft);
}

class K54LookAndFeel : public juce::LookAndFeel_V4
{
public:
    K54LookAndFeel() { refreshColours(); }

    // nach einem Farbwechsel (ANSICHT) erneut aufrufen
    void refreshColours()
    {
        using namespace K54Colours;
        setColour (juce::Slider::textBoxTextColourId,        creamDim);
        setColour (juce::Slider::textBoxOutlineColourId,     juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId,  juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId,   goldDim);
        setColour (juce::Label::textColourId,                creamDim);
        setColour (juce::ComboBox::backgroundColourId,       panelHi);
        setColour (juce::ComboBox::outlineColourId,          line);
        setColour (juce::ComboBox::textColourId,             cream);
        setColour (juce::ComboBox::arrowColourId,            gold);
        setColour (juce::ComboBox::focusedOutlineColourId,   goldDim);
        setColour (juce::PopupMenu::backgroundColourId,      panelHi);
        setColour (juce::PopupMenu::textColourId,            cream);
        setColour (juce::PopupMenu::headerTextColourId,      gold);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, goldDim);
        setColour (juce::PopupMenu::highlightedTextColourId, black);
        setColour (juce::TextButton::buttonColourId,         panelHi);
        setColour (juce::TextButton::buttonOnColourId,       goldDim);
        setColour (juce::TextButton::textColourOffId,        cream);
        setColour (juce::TextButton::textColourOnId,         black);
        setColour (juce::AlertWindow::backgroundColourId,    panel);
        setColour (juce::AlertWindow::textColourId,          cream);
        setColour (juce::AlertWindow::outlineColourId,       gold);
        setColour (juce::TextEditor::backgroundColourId,     panelHi);
        setColour (juce::TextEditor::textColourId,           cream);
        setColour (juce::TextEditor::outlineColourId,        line);
        setColour (juce::TextEditor::focusedOutlineColourId, gold);
        setColour (juce::CaretComponent::caretColourId,      gold);
    }

    // Regler: kraeftiger Farbbogen in der Farbe des Moduls, ruhiger Knopf, Punkt als Zeiger
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        using namespace K54Colours;
        auto b = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (2.0f);
        const float r  = std::min (b.getWidth(), b.getHeight()) * 0.5f;
        const float cx = b.getCentreX(), cy = b.getCentreY();
        const float lineW = juce::jlimit (3.0f, 7.0f, r * 0.15f);
        const float arcR = r - lineW * 0.5f;
        const float angle = startAngle + pos * (endAngle - startAngle);
        const bool on = s.isEnabled();
        const auto& props = s.getProperties();
        const juce::Colour col = props.contains ("sec") ? K54View::sectionAccent (props["sec"].toString())
                               : props.contains ("accent") ? accent2 : gold;

        const juce::PathStrokeType stroke (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        juce::Path track;
        track.addCentredArc (cx, cy, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (panelHi.brighter (0.04f));
        g.strokePath (track, stroke);

        const bool bipolar = (bool) props.getWithDefault ("bipolar", false);
        const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
        if (std::abs (angle - from) > 0.001f)
        {
            juce::Path val;
            val.addCentredArc (cx, cy, arcR, arcR, 0.0f, std::min (from, angle), std::max (from, angle), true);
            g.setColour (on ? col : line);
            g.strokePath (val, stroke);
        }
        const float kr = r - lineW - 3.0f;
        g.setColour (s.isMouseOverOrDragging() && on ? knobBody.brighter (0.12f) : knobBody);
        g.fillEllipse (cx - kr, cy - kr, kr * 2.0f, kr * 2.0f);
        const float pr = juce::jmax (1.9f, kr * 0.14f), pd = kr - pr - juce::jmax (2.0f, kr * 0.16f);
        g.setColour (on ? cream : creamDim.withAlpha (0.4f));
        g.fillEllipse (cx + std::sin (angle) * pd - pr, cy - std::cos (angle) * pd - pr, pr * 2.0f, pr * 2.0f);
    }

    // Wertanzeige unter den Reglern: ohne Kasten, gleiche Schrift
    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (K54Fonts::text (12.5f));
        l->setColour (juce::Label::textColourId, K54Colours::creamDim);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::outlineWhenEditingColourId, K54Colours::goldDim);
        l->setJustificationType (juce::Justification::centred);
        return l;
    }

    // Balken-Regler (Mod-Matrix): bipolar von der Mitte aus
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float minPos, float maxPos,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearBar)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, minPos, maxPos, style, s);
            return;
        }
        using namespace K54Colours;
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (0.5f, 3.0f);
        g.setColour (panelHi);
        g.fillRoundedRectangle (r, 6.0f);
        const float mid = r.getCentreX();
        const float pos = juce::jlimit (r.getX(), r.getRight(), sliderPos);
        auto fill = juce::Rectangle<float> (std::min (mid, pos), r.getY(), std::abs (pos - mid), r.getHeight());
        g.setColour (s.isEnabled() ? accent2.withAlpha (0.85f) : line);
        g.fillRoundedRectangle (fill, 3.0f);
        g.setColour (line.brighter (0.3f));
        g.fillRect (mid - 0.5f, r.getY() + 2.0f, 1.0f, r.getHeight() - 4.0f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        using namespace K54Colours;
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle (r, 7.0f);
        if (box.isMouseOver (true)) { g.setColour (line); g.drawRoundedRectangle (r, 7.0f, 1.0f); }

        juce::Path arrow;
        const float ax = (float) w - 13.0f, ay = (float) h * 0.5f;
        arrow.startNewSubPath (ax - 4.0f, ay - 2.0f); arrow.lineTo (ax, ay + 2.2f); arrow.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (box.isEnabled() ? creamDim : line);
        g.strokePath (arrow, { 1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded });
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override   { return K54Fonts::text (13.5f); }
    juce::Font getPopupMenuFont() override                   { return K54Fonts::text (15.0f); }
    juce::Font getLabelFont (juce::Label& l) override        { return l.getFont(); }
    juce::Font getTextButtonFont (juce::TextButton& b, int) override
    {
        const float size = b.getProperties().contains ("fontSize") ? (float) b.getProperties()["fontSize"] : 10.0f;
        return K54Fonts::text (size > 12.0f ? size * 1.15f : (size < 9.5f ? 12.5f : 13.5f), true);
    }
    juce::Font getAlertWindowMessageFont() override          { return K54Fonts::text (15.0f); }
    juce::Font getAlertWindowTitleFont() override            { return K54Fonts::text (18.0f, true); }

    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace K54Colours;
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        if ((bool) b.getProperties().getWithDefault ("tab", false))           // Reiter: Text mit Strich darunter
        {
            if (on || over)
            {
                g.setColour (on ? gold : line);
                g.fillRoundedRectangle (r.getX() + 8.0f, r.getBottom() - 3.0f, r.getWidth() - 16.0f, 3.0f, 1.5f);
            }
            return;
        }
        g.setColour (! b.isEnabled() ? panelHi.withAlpha (0.45f) : (on ? gold : (down ? line : (over ? panelHi.brighter (0.1f) : panelHi))));
        g.fillRoundedRectangle (r, 7.0f);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (getTextButtonFont (b, b.getHeight()));
        auto col = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
        if ((bool) b.getProperties().getWithDefault ("tab", false)) col = b.getToggleState() ? K54Colours::cream : K54Colours::creamDim;
        g.setColour (b.isEnabled() ? col : col.withAlpha (0.35f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 2), juce::Justification::centred, 1, 0.8f);
    }
};
