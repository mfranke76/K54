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
        loadBtn.setButtonText (u8 ("Instrument laden …"));
        loadBtn.setTooltip (u8 ("SFZ, Decent Sampler oder ZIP öffnen, zum Beispiel einen Schimmel-Flügel"));
        folderBtn.setButtonText ("Ordner");
        folderBtn.setTooltip (u8 ("Ordner mit Aufnahmen öffnen, in deren Dateinamen der Ton steht, zum Beispiel C3"));
        for (auto* b : { &loadBtn, &folderBtn }) addAndMakeVisible (*b);
        loadBtn.onClick = [this] { choose (false); };
        folderBtn.onClick = [this] { choose (true); };
        startTimerHz (10);
    }

    void choose (bool folder)
    {
        chooser = std::make_unique<juce::FileChooser> (folder ? "Ordner mit Aufnahmen" : "Instrument laden", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"),
                                                       folder ? juce::String() : juce::String ("*.sfz;*.dspreset;*.dslibrary;*.zip"));
        juce::Component::SafePointer<InstrumentPanel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | (folder ? juce::FileBrowserComponent::canSelectDirectories : juce::FileBrowserComponent::canSelectFiles), [safe] (const juce::FileChooser& fc)
        {
            if (safe != nullptr && fc.getResult().exists()) safe->proc.loadInstrument (fc.getResult(), true);
        });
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
        // Klaviere brauchen drei Reihen Kacheln, alle anderen Gruppen eine
        auto count = [] (const juce::String& gname) { int n = 0; for (auto& i : RealInst::list()) n += juce::String (juce::CharPointer_UTF8 (i.group)) == gname ? 1 : 0; return n; };
        auto rowsOf = [&] (const juce::String& gname) { return gname == "Klavier" ? 3 : 1; };
        int tileRows = 0;
        for (auto& gname : names) tileRows += rowsOf (gname);
        const int head = 19, gap = 6;
        const float tileH = (float) (a.getHeight() - names.size() * (head + gap) - (tileRows - names.size()) * gap + gap) / (float) tileRows;
        float yPos = (float) a.getY();
        for (auto& gname : names)
        {
            const int n = count (gname), rows = rowsOf (gname), perRow = rows > 1 ? (n + rows - 1) / rows : n;
            groups.add ({ gname, { a.getX(), juce::roundToInt (yPos), a.getWidth(), head } });
            yPos += (float) head;
            const int w = juce::jmin (tw, (a.getWidth() - (perRow - 1) * 8) / juce::jmax (1, perRow));
            int k = 0;
            // Klaviere: erst die Fluegel, dann die Klaviere, ganz hinten das eigene
            using namespace RealInst;
            std::vector<int> order { iGrand, iSteinB, iKawai, iBrilliant, iPop, iFelt, iPianoStrings, iYamahaUp, iKnight, iUpright, iHarpsi, iCustom };
            for (int i = 0; i < (int) RealInst::list().size(); ++i) if (std::find (order.begin(), order.end(), i) == order.end()) order.push_back (i);
            for (int i : order)
                if (juce::String (juce::CharPointer_UTF8 (RealInst::list()[(size_t) i].group)) == gname)
                {
                    tiles.add ({ i, { a.getX() + (k % perRow) * (w + 8), juce::roundToInt (yPos + (float) (k / perRow) * (tileH + (float) gap)), w, juce::roundToInt (tileH) } });
                    ++k;
                }
            yPos += (float) rows * (tileH + (float) gap);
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
            s.removeFromTop (8);
            const int cw = s.getWidth() / 4, kh = 92;
            row = s.removeFromTop (kh);
            for (auto* k : { level, bright, dyn, width }) place (*k, row.removeFromLeft (cw).reduced (2, 0));
            s.removeFromTop (3);
            row = s.removeFromTop (kh);
            for (auto* k : { attack, release, reso, mech }) place (*k, row.removeFromLeft (cw).reduced (2, 0));
            s.removeFromTop (3);
            row = s.removeFromTop (kh);
            for (auto* k : { room, size }) place (*k, row.removeFromLeft (cw).reduced (2, 0));
            info = row.withTrimmedLeft (10).withTrimmedTop (4);
            row = s.removeFromBottom (32);
            loadBtn.setBounds (row.removeFromLeft (180)); row.removeFromLeft (8);
            folderBtn.setBounds (row.removeFromLeft (90));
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
            g.drawFittedText (nameFor (t.inst), t.r.reduced (8, 3), juce::Justification::centred, 2, 0.85f);
        }
        auto tr = title;
        g.setColour (cream);
        g.setFont (K54Fonts::text (22.0f, true));
        g.drawText (nameFor (current), tr.removeFromTop (30), juce::Justification::centredLeft);
        g.setColour (creamDim);
        g.setFont (K54Fonts::text (13.0f));
        const auto& in = RealInst::list()[(size_t) current];
        g.drawText (ParamChoices::u8 ("Klingt am besten von ") + juce::MidiMessage::getMidiNoteName (in.lo, true, true, 3) + " bis "
                        + juce::MidiMessage::getMidiNoteName (in.hi, true, true, 3) + (proc.isPianoLoading() ? ParamChoices::u8 (", wird geladen …") : juce::String()),
                    tr.removeFromTop (18), juce::Justification::centredLeft);
        const auto msg = proc.getInstrumentMessage();
        g.setColour (msg.isNotEmpty() ? K54Colours::gold : creamDim);
        g.drawFittedText (msg.isNotEmpty() ? msg
                          : proc.instrumentLoading.load() ? ParamChoices::u8 ("Wird geladen … ") + juce::String (juce::roundToInt (proc.instrumentProgress.load() * 100.0f)) + " %"
                          : originOf (current), info, juce::Justification::topLeft, 5, 0.95f);
        g.setColour (creamDim);
        g.drawText ("Oktave", octLabel, juce::Justification::centredLeft);
    }

    void mouseMove (const juce::MouseEvent& e) override { const int h = hit (e.getPosition()); if (h != hover) { hover = h; setMouseCursor (h >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); repaint (secList); } }
    void mouseExit (const juce::MouseEvent&) override { hover = -1; repaint (secList); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int h = hit (e.getPosition());
        if (h < 0) return;
        if (h == RealInst::iCustom && proc.getInstrumentName().isEmpty()) { choose (false); return; }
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
    juce::String nameFor (int i) const { const auto n = i == RealInst::iCustom ? proc.getInstrumentName() : juce::String(); return n.isNotEmpty() ? n : i == RealInst::iCustom ? ParamChoices::u8 ("Eigenes laden …") : RealInst::nameOf (i); }
    static juce::String originOf (int i)
    {
        using namespace RealInst; using ParamChoices::u8;
        switch (i)
        {
            case iGrand: case iPop: case iFelt: case iPianoStrings: return u8 ("Aufgenommen an einem Yamaha C5, vier Anschlagstärken.");
            case iSteinB:    return u8 ("Aufgenommen an einem Steinway Modell B, drei Anschlagstärken.");
            case iBrilliant: return u8 ("Steinway Modell B, heller eingestellt. Setzt sich im Mix gut durch.");
            case iKawai:     return u8 ("Aufgenommen an einem Kawai-Flügel, drei Anschlagstärken.");
            case iYamahaUp:  return u8 ("Aufgenommen an einem Yamaha-Klavier.");
            case iKnight:    return u8 ("Aufgenommen an einem Knight-Klavier.");
            case iHarpsi:    return u8 ("Aufgenommen an einem Cembalo französischer Bauart.");
            case iCustom:    return u8 ("Dein eigenes Instrument, es wird mit dem Projekt gemerkt.");
            default:         return u8 ("Du kannst auch eigene Instrumente laden, als SFZ, Decent Sampler, ZIP oder Ordner.");
        }
    }
    int hit (juce::Point<int> q) const { for (auto& t : tiles) if (t.r.contains (q)) return t.inst; return -1; }
    void timerCallback() override
    {
        const int i = juce::jlimit (0, (int) RealInst::list().size() - 1, juce::roundToInt (proc.apvts.getRawParameterValue (ParamID::realInst)->load()));
        const bool on = proc.apvts.getRawParameterValue (ParamID::realOn)->load() > 0.5f, ld = proc.isPianoLoading();
        const auto text = proc.getInstrumentName() + proc.getInstrumentMessage() + juce::String (proc.instrumentLoading.load() ? juce::roundToInt (proc.instrumentProgress.load() * 100.0f) : -1);
        if (i == current && on == lastOn && ld == lastLoad && ready && text == lastText) return;
        lastText = text;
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
    juce::Rectangle<int> secList, secSound, title, octLabel, info;
    juce::TextButton loadBtn, folderBtn;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String lastText;
    int current = 0, hover = -1;
    bool lastOn = false, lastLoad = false, ready = false;
};
