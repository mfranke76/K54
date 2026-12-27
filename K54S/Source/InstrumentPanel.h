#pragma once
#include "PanelKit.h"

// ---------------------------------------------------------------------------
//  Reiter INSTRUMENTE: echte Aufnahmen (Fluegel, Streicher, Blaeser, Mallets)
// ---------------------------------------------------------------------------
class InstrumentPanel : public KitPanel, private juce::Timer
{
public:
    explicit InstrumentPanel (K55Processor& p) : KitPanel (p)
    {
        using namespace ParamChoices;
        realOn  = &toggle (ParamID::realOn,  "Instrument an", u8 ("Echte Instrumente ein- oder ausschalten"));
        synthOn = &toggle (ParamID::synthOn, "Synth an", "Synth dazu spielen");
        oct     = &choice (ParamID::realOct, "Oktave");
        sec = "Klang";
        level   = &knob (ParamID::realLevel, u8 ("Lautstärke"));
        bright  = &knob (ParamID::realBright, u8 ("Dunkel / Hell"), true);
        dyn     = &knob (ParamID::realDyn, "Dynamik");
        dyn->s.setTooltip (u8 ("Wie stark dein Anschlag die Lautstärke und Farbe ändert"));
        width   = &knob (ParamID::realWidth, "Breite");
        sec = "Kurve";
        attack  = &knob (ParamID::realAttack, "Einschwingen");
        release = &knob (ParamID::realRelease, "Ausklang");
        sec = "Klang";
        reso    = &knob (ParamID::realReso, "Saitenklang");
        reso->s.setTooltip (u8 ("Mitschwingen der übrigen Saiten, vor allem bei gedrücktem Pedal"));
        mech    = &knob (ParamID::realMech, "Mechanik");
        mech->s.setTooltip (u8 ("Geräusche von Dämpfern und Pedal"));
        sec = "Raum";
        room    = &knob (ParamID::revSend, "Raum");
        size    = &knob (ParamID::revSize, u8 ("Raumgröße"));
        startTimerHz (10);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        secList = r.removeFromLeft (660); r.removeFromLeft (12);
        secSound = r;
        // Kacheln nach Gruppen
        tiles.clear(); groups.clear();
        juce::StringArray names;
        for (auto& i : RealInst::list()) names.addIfNotAlreadyThere (juce::String (juce::CharPointer_UTF8 (i.group)));
        auto a = secList.reduced (16).withTrimmedTop (26);
        const int gw = 5, tw = (a.getWidth() - 4 * 8) / gw;
        const float rowH = (float) (a.getHeight() + 6) / (float) names.size();
        int y = 0;
        for (auto& gname : names)
        {
            auto row = juce::Rectangle<int> (a.getX(), a.getY() + juce::roundToInt (rowH * (float) y++), a.getWidth(), juce::roundToInt (rowH) - 6);
            groups.add ({ gname, row.removeFromTop (19) });
            int n = 0;
            for (auto& i : RealInst::list()) n += juce::String (juce::CharPointer_UTF8 (i.group)) == gname ? 1 : 0;
            const int w = n > gw ? (a.getWidth() - (n - 1) * 8) / n : tw;
            for (int i = 0; i < (int) RealInst::list().size(); ++i)
                if (juce::String (juce::CharPointer_UTF8 (RealInst::list()[(size_t) i].group)) == gname)
                {
                    tiles.add ({ i, row.removeFromLeft (w) });
                    row.removeFromLeft (8);
                }
        }
        {
            auto s = secSound.reduced (16).withTrimmedTop (26);
            title = s.removeFromTop (54);
            auto row = s.removeFromTop (30);
            realOn->b.setBounds (row.removeFromLeft (124)); row.removeFromLeft (8);
            synthOn->b.setBounds (row.removeFromLeft (92)); row.removeFromLeft (8);
            oct->l.setVisible (false);
            octLabel = row.removeFromLeft (54);
            oct->b.setBounds (row.removeFromLeft (70));
            s.removeFromTop (12);
            const int cw = s.getWidth() / 4, kh = 96;
            row = s.removeFromTop (kh);
            for (auto* k : { level, bright, dyn, width }) place (*k, row.removeFromLeft (cw).reduced (2, 0));
            s.removeFromTop (8);
            row = s.removeFromTop (kh);
            for (auto* k : { attack, release, reso, mech }) place (*k, row.removeFromLeft (cw).reduced (2, 0));
            s.removeFromTop (8);
            row = s.removeFromTop (kh);
            for (auto* k : { room, size }) place (*k, row.removeFromLeft (cw).reduced (2, 0));
            hint = row.reduced (10, 14);
        }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace K54Colours;
        drawSection (g, secList, ParamChoices::u8 ("Echte Instrumente"));
        drawSection (g, secSound, "Klang");
        const bool on = proc.apvts.getRawParameterValue (ParamID::realOn)->load() > 0.5f;
        for (auto& [name, r] : groups) drawSubtitle (g, r, name);
        for (auto& t : tiles)
        {
            const bool sel = t.inst == current;
            auto b = t.r.toFloat();
            g.setColour (sel ? (on ? gold : goldDim) : (t.inst == hover ? panelHi.brighter (0.1f) : panelHi));
            g.fillRoundedRectangle (b, 9.0f);
            g.setColour (sel ? black : cream);
            g.setFont (K54Fonts::text (13.5f, true));
            g.drawFittedText (RealInst::nameOf (t.inst), t.r.reduced (8, 4), juce::Justification::centred, 2, 0.9f);
        }
        auto tr = title;
        g.setColour (cream);
        g.setFont (K54Fonts::text (22.0f, true));
        g.drawText (RealInst::nameOf (current), tr.removeFromTop (30), juce::Justification::centredLeft);
        g.setColour (creamDim);
        g.setFont (K54Fonts::text (13.0f));
        const auto& in = RealInst::list()[(size_t) current];
        g.drawText (ParamChoices::u8 ("Klingt am besten von ") + juce::MidiMessage::getMidiNoteName (in.lo, true, true, 3) + " bis "
                        + juce::MidiMessage::getMidiNoteName (in.hi, true, true, 3) + (proc.isPianoLoading() ? ParamChoices::u8 (", wird geladen …") : juce::String()),
                    tr.removeFromTop (18), juce::Justification::centredLeft);
        g.drawText ("Oktave", octLabel, juce::Justification::centredLeft);
        drawHint (g, hint, in.piano ? ParamChoices::u8 ("Das Haltepedal lässt die Saiten mitschwingen.")
                         : in.sustained ? ParamChoices::u8 ("Das Mod-Rad gibt Vibrato.") : juce::String());
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.getPosition()); if (h != hover) { hover = h; setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint (secList); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint (secList); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int h = hit (e.getPosition());
        if (h < 0) return;
        auto set = [this] (const char* id, float v)
        {
            auto* p = proc.apvts.getParameter (id);
            p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture();
        };
        // erste Wahl bei ausgeschalteter Ebene: nur das Instrument spielen
        if (proc.apvts.getRawParameterValue (ParamID::realOn)->load() < 0.5f) { set (ParamID::synthOn, 0.0f); set (ParamID::keysOn, 0.0f); set (ParamID::realOn, 1.0f); }
        set (ParamID::realInst, (float) h);
        proc.ensureInstruments();
        timerCallback();
    }

private:
    int hit (juce::Point<int> q) const { for (auto& t : tiles) if (t.r.contains (q)) return t.inst; return -1; }
    void timerCallback() override
    {
        const int i = juce::jlimit (0, (int) RealInst::list().size() - 1, juce::roundToInt (proc.apvts.getRawParameterValue (ParamID::realInst)->load()));
        const bool on = proc.apvts.getRawParameterValue (ParamID::realOn)->load() > 0.5f, ld = proc.isPianoLoading();
        if (i == current && on == lastOn && ld == lastLoad && ready) return;
        current = i; lastOn = on; lastLoad = ld; ready = true;
        const bool pn = RealInst::list()[(size_t) i].piano;
        for (auto* k : { reso, mech }) { k->s.setEnabled (pn); k->s.setAlpha (pn ? 1.0f : 0.35f); k->l.setAlpha (pn ? 1.0f : 0.35f); }
        repaint();
    }
    struct Tile { int inst; juce::Rectangle<int> r; };
    juce::Array<Tile> tiles;
    juce::Array<std::pair<juce::String, juce::Rectangle<int>>> groups;
    Toggle *realOn = nullptr, *synthOn = nullptr;
    Choice* oct = nullptr;
    Knob *level = nullptr, *bright = nullptr, *dyn = nullptr, *width = nullptr, *attack = nullptr, *release = nullptr, *reso = nullptr, *mech = nullptr, *room = nullptr, *size = nullptr;
    juce::Rectangle<int> secList, secSound, title, octLabel, hint;
    int current = 0, hover = -1;
    bool lastOn = false, lastLoad = false, ready = false;
};
