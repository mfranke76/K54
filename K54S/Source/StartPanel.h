#pragma once
#include "PanelKit.h"

// ============================================================================
//  Reiter START: Klang aussuchen, Ebenen mischen, sechs grosse Regler - mehr braucht man nicht
// ============================================================================
namespace SoundGroups
{
    inline const juce::StringArray& names()
    {
        static const juce::StringArray n { "Klavier", "E-Piano", "Orgel", "Streicher", ParamChoices::u8 ("Bläser"), "Zupf & Mallet",
                                           "Bass", "Lead", "Pad", "Poly & Pluck", "Wavetable", "Eigene" };
        return n;
    }
    enum { gPiano = 0, gEp, gOrgan, gStrings, gWind, gMallet, gBass, gLead, gPad, gPoly, gWt, gOwn };

    /** Gruppe eines Werks-Klangs */
    inline int groupOf (const FactoryPreset& p)
    {
        const juce::String c (p.category), n (p.name);
        auto has = [&] (std::initializer_list<const char*> w) { for (auto* x : w) if (n.containsIgnoreCase (x)) return true; return false; };
        if (c == "Init") return gPoly;
        if (c == "Piano") return gPiano;
        if (c == "Orgel" || c == "Tonewheel & Leslie" || c == "Kirchenorgeln der Welt") return gOrgan;
        if (c == "Streicher") return gStrings;
        if (c == "Blaeser & Holz" || has ({ "Harp Through", "Blues Harp", "Chromatic Harp" })) return gWind;
        if (c == "Zupf & Mallet" || has ({ "Bells", "Bell", "Celesta", "Marimba", "Vibes" })) return gMallet;
        if (c == "Sample") return gOwn;
        if (c == "Wavetable") return gWt;
        if (has ({ "Bass", "Sub", "Reese", "Acid" })) return gBass;
        if (c == "E-Piano & Keys" || c == "FM Klassiker") return gEp;
        if (c == "Soul Keys 70s") return has ({ "Lead", "Talk" }) ? gLead : has ({ "Brass" }) ? gPoly : gEp;
        if (c == "Lead" || c == "Vintage Mono") return gLead;
        if (c == "Pad" || has ({ "Pad", "Strings", "Choir" })) return gPad;
        return gPoly;
    }
    /** Klaenge, die einen eigenen Sound brauchen, waeren ohne ihn stumm - dann nicht anbieten */
    inline bool playable (const FactoryPreset& p, const K55Processor& proc) { return groupOf (p) != gOwn || proc.getSample() != nullptr; }
    /** Umlaute fuer die Anzeige (die gespeicherten Namen bleiben) */
    inline juce::String pretty (const juce::String& s)
    {
        static const char* m[][2] { { "fluegel", "flügel" }, { "Fluegel", "Flügel" }, { "Floete", "Flöte" }, { "Koeln", "Köln" }, { "Muenster", "Münster" }, { "Blaeser", "Bläser" } };
        auto t = s;
        for (auto& r : m) t = t.replace (r[0], juce::String::fromUTF8 (r[1]));
        return t;
    }
}

class StartPanel : public KitPanel, private juce::Timer
{
public:
    std::function<void (int)> onOpenPage;            // Seiten-Nummer des Editors
    std::function<void()> onLoadFile, onRecord;
    std::function<void (const juce::File&)> onOwnSoundMenu;
    void refreshList() { list.layout(); }
    static constexpr int pgSynth = 0, pgSample = 2, pgFx = 3, pgKeys = 5, pgReal = 7;

    explicit StartPanel (K55Processor& p) : KitPanel (p), list (*this)
    {
        using namespace ParamChoices;
        view.setViewedComponent (&list, false);
        view.setScrollBarsShown (true, false);
        view.setScrollBarThickness (8);
        addAndMakeVisible (view);
        struct L { const char* on; const char* lev; };
        const L l[] { { ParamID::synthOn, ParamID::master }, { ParamID::realOn, ParamID::realLevel }, { ParamID::keysOn, ParamID::keysLevel } };
        for (int i = 0; i < 3; ++i)
        {
            on[i] = &toggle (l[i].on, "An", u8 ("Ebene ein- oder ausschalten"));
            vol[i].setSliderStyle (juce::Slider::LinearHorizontal);
            vol[i].setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            vol[i].setTooltip (u8 ("Lautstärke der Ebene"));
            vol[i].setColour (juce::Slider::trackColourId, K54Colours::gold);
            vol[i].setColour (juce::Slider::backgroundColourId, K54Colours::line);
            vol[i].setColour (juce::Slider::thumbColourId, K54Colours::cream);
            addAndMakeVisible (vol[i]);
            vol[i].setParamID (l[i].lev);
            volAtt[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, l[i].lev, vol[i]);
            edit[i].setButtonText ("Bearbeiten");
            addAndMakeVisible (edit[i]);
        }
        edit[0].onClick = [this] { if (onOpenPage) onOpenPage (pgSynth); };
        edit[1].onClick = [this] { if (onOpenPage) onOpenPage (pgReal); };
        edit[2].onClick = [this] { if (onOpenPage) onOpenPage (pgKeys); };
        loadBtn.setTooltip (u8 ("WAV, AIFF, FLAC, MP3 … Der Grundton wird erkannt, danach kannst du sofort spielen."));
        recBtn.setTooltip (u8 ("Über Mikrofon oder Interface einspielen (bis 60 Sekunden)"));
        loadBtn.onClick = [this] { if (onLoadFile) onLoadFile(); };
        recBtn.onClick  = [this] { if (onRecord) onRecord(); };
        addAndMakeVisible (loadBtn);
        addAndMakeVisible (recBtn);
        for (auto& m : macro)
        {
            m.s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            m.s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 18);
            m.s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            m.s.setRotaryParameters (juce::MathConstants<float>::pi * 1.22f, juce::MathConstants<float>::pi * 2.78f, true);
            m.s.setMouseDragSensitivity (220);
            addAndMakeVisible (m.s);
            m.l.setJustificationType (juce::Justification::centred);
            m.l.setFont (K54Fonts::text (14.0f, true));
            m.l.setColour (juce::Label::textColourId, K54Colours::cream);
            addAndMakeVisible (m.l);
        }
        timerCallback();
        startTimerHz (8);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        secGroups = r.removeFromLeft (170); r.removeFromLeft (12);
        secList = r.removeFromLeft (438);   r.removeFromLeft (12);
        secMix = r.removeFromTop (246);     r.removeFromTop (12);
        secMacro = r;
        view.setBounds (secList.reduced (10, 10).withTrimmedTop (30));
        list.layout();
        auto a = secMix.reduced (16, 12).withTrimmedTop (28);
        for (int i = 0; i < 4; ++i)
        {
            auto row = a.removeFromTop (42); a.removeFromTop (7);
            rows[i] = row;
            row = row.reduced (8, 8);
            if (i == 3)
            {
                recBtn.setBounds (row.removeFromRight (108)); row.removeFromRight (6);
                loadBtn.setBounds (row.removeFromRight (90));
                continue;
            }
            on[i]->b.setBounds (row.removeFromLeft (40));
            edit[i].setBounds (row.removeFromRight (90)); row.removeFromRight (8);
            vol[i].setBounds (row.removeFromRight (124));
        }
        auto m = secMacro.reduced (12, 10);
        const int cw = m.getWidth() / 3, ch = m.getHeight() / 2;
        for (int i = 0; i < 6; ++i)
        {
            juce::Rectangle<int> c (m.getX() + (i % 3) * cw, m.getY() + (i / 3) * ch, cw, ch);
            c = c.reduced (4, 2);
            macro[i].l.setBounds (c.removeFromTop (18));
            macro[i].s.setBounds (c);
        }
    }

    void paint (juce::Graphics& g) override
    {
        using namespace K54Colours;
        drawSection (g, secGroups, {});
        drawSection (g, secList, group == SoundGroups::gOwn ? ParamChoices::u8 ("Eigene Klänge") : SoundGroups::names()[group]);
        drawSection (g, secMix, "Was gerade spielt");
        drawSection (g, secMacro, {});
        for (int i = 0; i < SoundGroups::names().size(); ++i)
        {
            auto r = groupRect (i);
            if (i == group || i == hover) { g.setColour (i == group ? gold : panelHi); g.fillRoundedRectangle (r.toFloat(), 8.0f); }
            g.setColour (i == group ? black : cream);
            g.setFont (K54Fonts::text (15.0f, i == group));
            g.drawText (SoundGroups::names()[i], r.reduced (12, 0), juce::Justification::centredLeft);
        }
        const juce::String names[] { "Synth", RealInst::nameOf (juce::roundToInt (val (ParamID::realInst))),
                                     ParamChoices::keysModels[juce::jlimit (0, (int) ParamChoices::numKeysModels - 1, juce::roundToInt (val (ParamID::keysModel)))], "Eigener Sound" };
        for (int i = 0; i < 4; ++i)
        {
            const bool active = i == 3 ? proc.getSample() != nullptr : on[i]->b.getToggleState();
            g.setColour (panelHi.withAlpha (0.45f));
            g.fillRoundedRectangle (rows[i].toFloat(), 9.0f);
            g.setColour (active ? cream : creamDim.withAlpha (0.7f));
            g.setFont (K54Fonts::text (14.5f, true));
            auto t = rows[i].withTrimmedLeft (i == 3 ? 14 : 58);
            t = t.withRight (i == 3 ? loadBtn.getX() - 6 : vol[i].getX() - 4);
            juce::String s = names[i];
            if (i == 3 && active) s = proc.getSample()->name;
            g.drawFittedText (s, t, juce::Justification::centredLeft, 1, 0.8f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.getPosition()); if (h != hover) { hover = h; repaint (secGroups); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint (secGroups); }
    void mouseDown (const juce::MouseEvent& e) override { const int h = hit (e.getPosition()); if (h >= 0) showGroup (h); }
    void showGroup (int gr) { group = gr; view.setViewPosition (0, 0); list.layout(); repaint(); }

    /** Klaenge, die auf den neuen Teilen von 2.0 aufbauen (stehen in den Listen oben) */
    static bool isNewSound (const FactoryPreset& p) { for (auto& [id, v] : p.values) { juce::ignoreUnused (v); if (juce::String (id) == ParamID::fltModel || juce::String (id) == ParamID::realInst) return true; } return false; }

private:
    float val (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    juce::Rectangle<int> groupRect (int i) const
    {
        auto a = secGroups.reduced (8, 8);
        const float h = (float) a.getHeight() / (float) SoundGroups::names().size();
        return { a.getX(), a.getY() + juce::roundToInt (h * (float) i), a.getWidth(), juce::roundToInt (h) - 2 };
    }
    int hit (juce::Point<int> q) const { for (int i = 0; i < SoundGroups::names().size(); ++i) if (groupRect (i).contains (q)) return i; return -1; }

    // ---- Liste der Klaenge (zwei Spalten)
    struct SoundList : public juce::Component
    {
        explicit SoundList (StartPanel& s) : own (s) {}
        struct Item { juce::String name, raw; int factory; juce::File file; };
        juce::Array<Item> items;
        int hover = -1;
        static constexpr int rowH = 34;
        void layout()
        {
            items.clear();
            const auto& l = getFactoryPresets();
            // die neuen Klaenge zuerst, dann die aus 1.x
            for (int pass = 0; pass < 2; ++pass)
                for (int i = 0; i < (int) l.size(); ++i)
                    if (SoundGroups::groupOf (l[(size_t) i]) == own.group && SoundGroups::playable (l[(size_t) i], own.proc) && isNewSound (l[(size_t) i]) == (pass == 0))
                        items.add ({ SoundGroups::pretty (l[(size_t) i].name), l[(size_t) i].name, i, {} });
            if (own.group == SoundGroups::gOwn)
                for (auto& f : own.proc.getUserPresets()) items.insert (0, { f.getFileNameWithoutExtension(), f.getFileNameWithoutExtension(), -1, f });
            setSize (own.view.getWidth() - 10, juce::jmax (own.view.getHeight(), (items.size() + 1) / 2 * rowH));
            repaint();
        }
        juce::Rectangle<int> cell (int i) const { const int w = getWidth() / 2; return { (i % 2) * w, (i / 2) * rowH, w - 4, rowH - 3 }; }
        int hit (juce::Point<int> q) const { for (int i = 0; i < items.size(); ++i) if (cell (i).contains (q)) return i; return -1; }
        void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.getPosition()); if (h != hover) { hover = h; repaint(); } }
        void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint(); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            const int h = hit (e.getPosition());
            if (h < 0) return;
            const auto it = items[h];
            if (e.mods.isPopupMenu()) { if (it.factory < 0 && own.onOwnSoundMenu) own.onOwnSoundMenu (it.file); return; }
            if (it.factory >= 0) own.proc.loadFactoryPreset (it.factory); else own.proc.loadUserPreset (it.file);
            own.timerCallback();
        }
        void paint (juce::Graphics& g) override
        {
            using namespace K54Colours;
            const auto cur = own.proc.getPresetName();
            for (int i = 0; i < items.size(); ++i)
            {
                auto r = cell (i);
                const bool sel = items[i].raw.equalsIgnoreCase (cur);
                if (sel || i == hover) { g.setColour (sel ? gold : panelHi); g.fillRoundedRectangle (r.toFloat(), 7.0f); }
                g.setColour (sel ? black : cream);
                g.setFont (K54Fonts::text (14.0f, sel));
                g.drawFittedText (items[i].name, r.reduced (10, 0), juce::Justification::centredLeft, 1, 0.85f);
            }
            if (items.isEmpty())
            {
                g.setColour (creamDim);
                g.setFont (K54Fonts::text (14.0f));
                g.drawFittedText (ParamChoices::u8 ("Noch leer. Rechts bei „Eigener Sound“ eine Datei laden oder etwas aufnehmen. Hier erscheinen auch die Klänge, die du mit „Speichern“ ablegst."), getLocalBounds().removeFromTop (90).reduced (10), juce::Justification::centredLeft, 4);
            }
        }
        StartPanel& own;
    };

    // ---- grosse Regler: haengen je nach spielender Ebene am passenden Parameter
    struct Macro
    {
        LearnSlider s;
        juce::Label l;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> a;
    };
    void bind (int i, const char* id, const juce::String& name, const char* colour, bool bipolar = false)
    {
        auto& m = macro[i];
        m.a.reset();
        m.s.getProperties().set ("sec", colour);
        m.s.getProperties().set ("bipolar", bipolar);
        m.s.setParamID (id);
        m.a = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, m.s);
        if (auto* p = proc.apvts.getParameter (id)) m.s.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        m.l.setText (name, juce::dontSendNotification);
        m.s.repaint();
    }

    void timerCallback() override
    {
        // welche Ebene ist die Hauptsache?
        const int main = val (ParamID::synthOn) > 0.5f && val (ParamID::realOn) < 0.5f && val (ParamID::keysOn) < 0.5f ? 0
                       : val (ParamID::realOn) > 0.5f ? 1 : val (ParamID::keysOn) > 0.5f ? 2 : 0;
        if (main != boundTo)
        {
            boundTo = main;
            using namespace ParamChoices;
            if (main == 0)      { bind (0, ParamID::cutoff, "Klangfarbe", "Klangfarbe"); bind (1, ParamID::ampAttack, "Einschwingen", "Kurve"); bind (2, ParamID::ampRelease, "Ausklang", "Kurve"); }
            else if (main == 1) { bind (0, ParamID::realBright, "Klangfarbe", "Klangfarbe", true); bind (1, ParamID::realAttack, "Einschwingen", "Kurve"); bind (2, ParamID::realRelease, "Ausklang", "Kurve"); }
            else                { bind (0, ParamID::keysTone, "Klangfarbe", "Klangfarbe"); bind (1, ParamID::keysDrive, "Schmutz", "Kurve"); bind (2, ParamID::keysDecay, "Ausklang", "Kurve"); }
            bind (3, ParamID::chorusMix, "Chorus", "Effekt");
            bind (4, ParamID::delayMix, "Echo", "Effekt");
            bind (5, ParamID::revSend, "Raum", "Effekt");
        }
        const int pv = proc.presetVersion.load() * 64 + proc.sourceVersion.load() * 8 + juce::roundToInt (val (ParamID::realInst)) * 4096 + juce::roundToInt (val (ParamID::keysModel)) * 131072
                     + (on[0]->b.getToggleState() ? 1 : 0) + (on[1]->b.getToggleState() ? 2 : 0) + (on[2]->b.getToggleState() ? 4 : 0);
        if (pv != lastPv)
        {
            lastPv = pv;
            for (auto* t : on) t->b.setButtonText (t->b.getToggleState() ? "An" : "Aus");
            if (group == SoundGroups::gOwn) list.layout();
            repaint();
        }
        const bool rec = proc.getRecState() == K55Processor::recArmed || proc.getRecState() == K55Processor::recRunning;
        recBtn.setToggleState (rec, juce::dontSendNotification);
    }

    juce::Viewport view;
    SoundList list;
    int group = SoundGroups::gPiano, hover = -1, boundTo = -1, lastPv = -1;
    Toggle* on[3] {};
    LearnSlider vol[3];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volAtt[3];
    juce::TextButton edit[3], loadBtn { "Laden" }, recBtn { "Aufnehmen" };
    Macro macro[6];
    juce::Rectangle<int> secGroups, secList, secMix, secMacro, rows[4];
};
