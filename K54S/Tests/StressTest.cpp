// Haertetest K-54 Synth: jeder Parameter, jeder Knopf, jeder Klang, haengende Toene, Projektzustand, Laden in Echtzeit.
#include <juce_audio_utils/juce_audio_utils.h>
#include <map>
#include <set>
#include <thread>
#include "PluginProcessor.h"
#include "PluginEditor.h"

static int bad = 0;
static void say (bool ok, const juce::String& t) { if (! ok) ++bad; std::printf ("%s %s\n", ok ? "OK  " : "FAIL", t.toRawUTF8()); std::fflush (stdout); }
static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static void setP (K55Processor& p, const juce::String& id, float plain) { if (auto* x = p.apvts.getParameter (id)) x->setValueNotifyingHost (x->convertTo0to1 (plain)); else say (false, "Parameter fehlt: " + id); }
static float getP (K55Processor& p, const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); }
static int prog (K55Processor& p, const char* n) { for (int i = 0; i < p.getNumPrograms(); ++i) if (p.getProgramName (i) == n) return i; say (false, juce::String ("Klang fehlt: ") + n); return 0; }

struct Rig
{
    explicit Rig (K55Processor& q, double s = 48000.0, int b = 256, bool offline = true) : p (q), sr (s), block (b)
    { p.setNonRealtime (offline); p.setPlayConfigDetails (2, 2, sr, block); p.prepareToPlay (sr, block); }
    void run (int samples, juce::MidiBuffer first = {}, std::vector<float>* keep = nullptr)
    {
        for (int pos = 0; pos < samples; pos += block)
        {
            buf.setSize (2, block, false, false, true); buf.clear();
            juce::MidiBuffer m; if (pos == 0) m = first;
            p.processBlock (buf, m);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const float x = buf.getSample (c, i); if (! std::isfinite (x)) nan = true; else pk = juce::jmax (pk, std::abs (x)); }
            if (keep) for (int i = 0; i < block; ++i) keep->push_back (0.5f * (buf.getSample (0, i) + buf.getSample (1, i)) + 0.3f * (buf.getSample (0, i) - buf.getSample (1, i)));
        }
    }
    void secs (double t, juce::MidiBuffer first = {}, std::vector<float>* keep = nullptr) { run ((int) (t * sr), first, keep); }
    float takePeak() { const float x = pk; pk = 0; return x; }
    K55Processor& p; double sr; int block; juce::AudioBuffer<float> buf; bool nan = false; float pk = 0;
};
static juce::MidiBuffer on (std::vector<int> n, float v = 0.8f) { juce::MidiBuffer m; for (int k : n) m.addEvent (juce::MidiMessage::noteOn (1, k, v), 0); return m; }
static juce::MidiBuffer off (std::vector<int> n) { juce::MidiBuffer m; for (int k : n) m.addEvent (juce::MidiMessage::noteOff (1, k), 0); return m; }
static juce::MidiBuffer cc (int c, int v) { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::controllerEvent (1, c, v), 0); return m; }

static juce::File makeTone (const juce::File& f, double hz, double secs, int ch = 1)
{
    f.getParentDirectory().createDirectory(); f.deleteFile();
    juce::AudioBuffer<float> b (ch, (int) (44100 * secs));
    for (int c = 0; c < ch; ++c) for (int i = 0; i < b.getNumSamples(); ++i) { double v = 0; for (int h = 1; h < 8; ++h) v += std::sin (6.283185307 * hz * h * i / 44100.0) / h; b.setSample (c, i, (float) (0.3 * v)); }
    juce::WavAudioFormat w; auto* os = f.createOutputStream().release();
    std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os, 44100, (unsigned) ch, 24, {}, 0)); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

// 1) ---- Taste sofort nach dem Umschalten: der Ton muss kommen, sobald die Aufnahme geladen ist
static void firstNote()
{
    K55Processor p; Rig r (p, 48000, 256, false);
    for (auto* n : { "Konzertfluegel", "Streicher Ensemble" })
    {
        int i = -1; for (int k = 0; k < p.getNumPrograms(); ++k) if (p.getProgramName (k) == n) i = k;
        if (i < 0) for (int k = 0; k < p.getNumPrograms(); ++k) if (juce::String (getFactoryPresets()[(size_t) k].category) == "Streicher") { i = k; break; }
        p.loadFactoryPreset (i);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        r.takePeak(); r.run (256, on ({ 60, 64 }));
        double heard = -1;
        while (juce::Time::getMillisecondCounterHiRes() - t0 < 8000)
        {
            r.run (256); pump (5);
            if (heard < 0 && r.pk > 0.003f) { heard = juce::Time::getMillisecondCounterHiRes() - t0; break; }
        }
        say (heard >= 0, "Erster Ton direkt nach dem Umschalten: " + p.getProgramName (i) + (heard >= 0 ? " hoerbar nach " + juce::String (heard, 0) + " ms" : " bleibt stumm"));
        r.run (256, off ({ 60, 64 })); for (int k = 0; k < 400; ++k) r.run (256);
    }
}

// 2) ---- wirkt jeder Regler?
static std::vector<float> renderWith (std::function<void (K55Processor&)> setup, double secs = 1.1)
{
    K55Processor p; Rig r (p); setup (p); std::vector<float> out;
    juce::MidiBuffer m = on ({ 48, 60, 67 }, 0.55f); m.addEvent (juce::MidiMessage::controllerEvent (1, 1, 90), 0); m.addEvent (juce::MidiMessage::channelPressureChange (1, 80), 0); m.addEvent (juce::MidiMessage::controllerEvent (1, 2, 80), 0);
    r.secs (secs * 0.6, m, &out);
    juce::MidiBuffer o = off ({ 48, 60, 67 }); o.addEvent (juce::MidiMessage::noteOn (1, 62, 0.9f), 0); o.addEvent (juce::MidiMessage::pitchWheel (1, 15000), 0);
    r.secs (secs * 0.25, o, &out);
    juce::MidiBuffer o2 = off ({ 62 }); o2.addEvent (juce::MidiMessage::pitchWheel (1, 2000), 0); o2.addEvent (juce::MidiMessage::noteOn (1, 55, 0.3f), 0);
    r.secs (secs * 0.35, o2, &out); r.secs (secs * 0.3, off ({ 55 }), &out);
    return out;
}
static double diffDb (const std::vector<float>& a, const std::vector<float>& b)
{ double d = 0, e = 1e-12; for (size_t i = 0; i < a.size(); ++i) { d += (a[i] - b[i]) * (a[i] - b[i]); e += a[i] * a[i]; } return 10.0 * std::log10 (d / e + 1e-15); }

static void everyParam (const juce::File& tone)
{
    std::map<juce::String, std::vector<float>> cache;
    K55Processor q; juce::StringArray dead;
    int n = 0;
    for (auto* ap : q.getParameters())
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (ap); if (rp == nullptr) continue;
        const auto id = rp->getParameterID();
        if (id == "inMode" || id == "inGain" || id == "inAuto" || id == "inMonitor") continue;      // Eingang: eigener Test
        juce::String ctx = "synth";
        if (id.startsWith ("real")) ctx = "real"; else if (id.startsWith ("keys")) ctx = "keys"; else if (id.startsWith ("harm")) ctx = "harm";
        else if (id.startsWith ("smp")) ctx = "smp"; else if (id.startsWith ("talk")) ctx = "talk"; else if (id.startsWith ("chorus") || id.startsWith ("delay") || id.startsWith ("rev")) ctx = "fx";
        else if (id == "lfo2Rate" || id == "lfo2Wave" || (id.startsWith ("mod") && ! id.startsWith ("mode"))) ctx = "matrix"; else if (id.endsWith ("Table") || id.endsWith ("Pos")) ctx = "wt";
        else if (id == "glide" ) ctx = "mono";
        auto setup = [ctx, &tone] (K55Processor& p)
        {
            p.loadFactoryPreset (0);
            for (auto* i : { "osc1Level", "osc2Level", "osc3Level" }) setP (p, i, 0.6f);
            setP (p, "osc1Wave", 3); setP (p, "noiseLevel", 0.05f); setP (p, "lfoPitch", 0.1f); setP (p, "lfoFilter", 0.2f); setP (p, "resonance", 0.4f); setP (p, "velFilter", 0.4f); setP (p, "uniVoices", 2); setP (p, "drift", 0.0f); setP (p, "voiceVar", 0.2f);
            setP (p, "mwCutoff", 0.2f); setP (p, "atVibrato", 0.3f); setP (p, "atCutoff", 0.2f); setP (p, "ampSustain", 0.6f); setP (p, "ampDecay", 0.2f); setP (p, "fltDecay", 0.15f); setP (p, "ampRelease", 0.3f);
            if (ctx == "mono") setP (p, "voiceMode", 0);
            if (ctx == "wt") { for (auto* i : { "osc1Wave", "osc2Wave", "osc3Wave" }) setP (p, i, 4); for (auto* i : { "osc1Pos", "osc2Pos", "osc3Pos" }) setP (p, i, 0.4f); setP (p, "mwPos", 0.2f); }
            if (ctx == "fx") { setP (p, "chorusMix", 0.5f); setP (p, "delayMix", 0.5f); setP (p, "delayTime", 2); setP (p, "revSend", 0.6f); }
            if (ctx == "talk") setP (p, "talkMix", 0.8f), setP (p, "talkSrc", 3);
            if (ctx == "harm") { setP (p, "harmOn", 1); setP (p, "harm3", 1); setP (p, "harm5", 1); }
            if (ctx == "smp") { juce::String e; p.importSample (tone, e); setP (p, "smpLoop", 1); setP (p, "smpLoopStart", 0.2f); setP (p, "smpEnd", 0.6f); }
            if (ctx == "keys") { setP (p, "synthOn", 0); setP (p, "keysOn", 1); setP (p, "keysFx", 1); setP (p, "keysWheel", 5); setP (p, "keysDrive", 0.3f); }
            if (ctx == "real") { setP (p, "synthOn", 0); setP (p, "realOn", 1); }
            if (ctx == "matrix") for (int k = 0; k < 8; ++k) { setP (p, ParamID::modSrc (k), (float) (k == 0 ? 2 : k == 1 ? 5 : 1 + k)); setP (p, ParamID::modDst (k), (float) (k == 0 ? 5 : k == 1 ? 1 : 5 + k)); setP (p, ParamID::modAmt (k), 0.3f); }
        };
        if (! cache.count (ctx)) { cache[ctx] = renderWith (setup); const double same = diffDb (cache[ctx], renderWith (setup)); const auto again = renderWith (setup); std::printf ("     Kontext %s, Wiederholung %.0f dB, noch mal %.0f dB\n", ctx.toRawUTF8(), same, diffDb (again, renderWith (setup))); if (ctx == "real") cache[ctx] = again; }
        double best = -200;
        for (float v : { 0.0f, 1.0f, 0.5f })
            best = juce::jmax (best, diffDb (cache[ctx], renderWith ([&] (K55Processor& p) { setup (p);
                if (id == "smpOneShot") { setP (p, "smpLoop", 0); }
                p.apvts.getParameter (id)->setValueNotifyingHost (v); })));
        ++n; if (best < -45.0) { dead.add (id + " (" + juce::String (best, 0) + " dB)"); }
    }
    say (dead.isEmpty(), juce::String (n) + " Parameter geprueft, ohne Wirkung: " + (dead.isEmpty() ? juce::String ("keiner") : dead.joinIntoString (", ")));
}

// 3) ---- Projektzustand
static void state (const juce::File& tone)
{
    juce::Random rnd (54); int wrong = 0; double worst = -200; juce::StringArray w;
    for (int t = 0; t < 12; ++t)
    {
        K55Processor a; juce::String e; a.importSample (tone, e); if (t % 2) a.sampleToWavetable();
        for (auto* x : a.getParameters()) if (! dynamic_cast<juce::AudioProcessorParameterWithID*> (x)->paramID.startsWith ("in")) { const float v = rnd.nextFloat(); x->setValueNotifyingHost (dynamic_cast<juce::AudioParameterBool*> (x) ? (v > 0.5f ? 1.0f : 0.0f) : v); }
        juce::MemoryBlock mb; a.getStateInformation (mb);
        K55Processor b; b.setStateInformation (mb.getData(), (int) mb.getSize()); pump (20);
        for (int i = 0; i < a.getParameters().size(); ++i) if (std::abs (a.getParameters()[i]->getValue() - b.getParameters()[i]->getValue()) > 1e-4f) { ++wrong; w.addIfNotAlreadyThere (a.getParameters()[i]->getName (40)); }
        if (a.getPresetName() != b.getPresetName()) { ++wrong; w.add ("Name"); }
        if (b.getSample() == nullptr || (t % 2 && b.getUserWavetable() == nullptr)) { ++wrong; w.add ("Sample/Wavetable fehlt"); }
        std::vector<float> x, y; { Rig r (a); r.secs (0.6, on ({ 50, 57 }), &x); } { Rig r (b); r.secs (0.6, on ({ 50, 57 }), &y); }
        double ex = 0, ey = 0; for (float f : x) ex += f * f; for (float f : y) ey += f * f;
        worst = juce::jmax (worst, std::abs (10 * std::log10 ((ex + 1e-9) / (ey + 1e-9))));
    }
    say (wrong == 0, "Projekt speichern und oeffnen: " + juce::String (wrong) + " Abweichungen " + w.joinIntoString (", "));
    say (worst < 3.0, "Projekt klingt nach dem Oeffnen gleich laut (max. " + juce::String (worst, 2) + " dB)");
}

// 4) ---- haengende Toene
static void hanging()
{
    struct Sw { const char* name; std::function<void (K55Processor&)> a, b; };
    std::vector<Sw> list {
        { "Synth aus", [] (K55Processor& p) { setP (p, "synthOn", 1); }, [] (K55Processor& p) { setP (p, "synthOn", 0); } },
        { "Synth aus und wieder an", [] (K55Processor& p) { setP (p, "synthOn", 1); }, [] (K55Processor& p) { setP (p, "synthOn", 0); Rig r (p); juce::ignoreUnused (r); setP (p, "synthOn", 1); } },
        { "Harmonie aus", [] (K55Processor& p) { setP (p, "harmOn", 1); setP (p, "harm3", 1); setP (p, "harm5", 1); }, [] (K55Processor& p) { setP (p, "harmOn", 0); } },
        { "Harmonie an", [] (K55Processor& p) { setP (p, "harmOn", 0); }, [] (K55Processor& p) { setP (p, "harmOn", 1); setP (p, "harm3", 1); setP (p, "harm7", 1); } },
        { "Harmonie Tonart", [] (K55Processor& p) { setP (p, "harmOn", 1); setP (p, "harm3", 1); }, [] (K55Processor& p) { setP (p, "harmKey", 5); setP (p, "harmScale", 4); setP (p, "harmVoicing", 2); } },
        { "Poly zu Mono", [] (K55Processor& p) { setP (p, "voiceMode", 2); }, [] (K55Processor& p) { setP (p, "voiceMode", 0); } },
        { "Mono zu Poly", [] (K55Processor& p) { setP (p, "voiceMode", 1); }, [] (K55Processor& p) { setP (p, "voiceMode", 2); } },
        { "Instrument wechseln", [] (K55Processor& p) { setP (p, "realOn", 1); setP (p, "realInst", 5); }, [] (K55Processor& p) { setP (p, "realInst", 0); } },
        { "Instrument Oktave", [] (K55Processor& p) { setP (p, "realOn", 1); setP (p, "realInst", 11); }, [] (K55Processor& p) { setP (p, "realOct", 4); } },
        { "Instrument aus", [] (K55Processor& p) { setP (p, "realOn", 1); setP (p, "realInst", 5); }, [] (K55Processor& p) { setP (p, "realOn", 0); } },
        { "Keys wechseln", [] (K55Processor& p) { setP (p, "keysOn", 1); setP (p, "keysModel", 3); }, [] (K55Processor& p) { setP (p, "keysModel", 1); } },
        { "Keys Oktave", [] (K55Processor& p) { setP (p, "keysOn", 1); setP (p, "keysModel", 2); }, [] (K55Processor& p) { setP (p, "keysOct", 0); } },
        { "Keys aus", [] (K55Processor& p) { setP (p, "keysOn", 1); setP (p, "keysModel", 3); }, [] (K55Processor& p) { setP (p, "keysOn", 0); } },
        { "Klang wechseln", [] (K55Processor& p) { p.loadFactoryPreset (prog (p, "Gospel Leslie")); }, [] (K55Processor& p) { p.loadFactoryPreset (prog (p, "Konzertfluegel")); } },
        { "Klang wechseln 2", [] (K55Processor& p) { p.loadFactoryPreset (prog (p, "Weiter Himmel")); }, [] (K55Processor& p) { p.loadFactoryPreset (prog (p, "Gospel Leslie")); } },
    };
    for (int pedal = 0; pedal < 2; ++pedal)
        for (auto& s : list)
        {
            K55Processor p; p.loadFactoryPreset (0); Rig r (p); s.a (p); r.secs (0.05);
            if (pedal) r.run (256, cc (64, 127));
            r.secs (0.4, on ({ 48, 60, 64, 67 })); s.b (p); r.secs (0.2); r.run (256, off ({ 48, 60, 64, 67 })); if (pedal) { r.secs (0.2); r.run (256, cc (64, 0)); }
            r.secs (14.0); r.takePeak(); r.secs (0.3);
            const int v = p.voicesActive.load(); const float pk = r.takePeak();
            if (v != 0 || pk > 0.0005f || r.nan) say (false, juce::String ("Ton haengt nach: ") + s.name + (pedal ? " (Pedal)" : "") + "  Stimmen " + juce::String (v) + " Pegel " + juce::String (pk, 5));
        }
    // Alle Noten aus (Stopp in der DAW)
    for (auto* n : { "Gospel Leslie", "Weiter Himmel", "Konzertfluegel" })
        for (int c : { 120, 123 })
        {
            K55Processor p; Rig r (p); p.loadFactoryPreset (prog (p, n)); r.secs (0.4, on ({ 48, 60, 64 })); r.secs (0.1, cc (c, 0)); r.secs (12.0);
            const int v = p.voicesActive.load(); if (v != 0) say (false, juce::String ("Alle Noten aus (CC ") + juce::String (c) + ") wirkt nicht bei " + n + ", Stimmen " + juce::String (v));
        }
    say (true, "Haengende Toene geprueft: " + juce::String ((int) list.size() * 2 + 6) + " Faelle");
}

// 5) ---- wildes Umschalten waehrend des Spielens, alle Blockgroessen und Abtastraten
static void torture()
{
    juce::Random rnd (1954);
    for (double sr : { 22050.0, 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        K55Processor p; p.setNonRealtime (true); p.setPlayConfigDetails (2, 2, sr, 512); p.prepareToPlay (sr, 512);
        bool nan = false; float pk = 0; std::set<int> held;
        for (int k = 0; k < (sr > 100000 ? 250 : 600); ++k)
        {
            const int n = k % 40 == 0 ? 8192 : k % 7 == 0 ? 1 : 1 + rnd.nextInt (1024);
            juce::AudioBuffer<float> b (2, n); b.clear(); juce::MidiBuffer m;
            for (int j = 0; j < 3; ++j)
            {
                const int note = rnd.nextInt (128), at = rnd.nextInt (n);
                if (rnd.nextBool() && held.size() < 14) { m.addEvent (juce::MidiMessage::noteOn (1, note, 0.1f + 0.9f * rnd.nextFloat()), at); held.insert (note); }
                else if (! held.empty()) { m.addEvent (juce::MidiMessage::noteOff (1, *held.begin()), at); held.erase (held.begin()); }
            }
            if (rnd.nextInt (6) == 0) m.addEvent (juce::MidiMessage::pitchWheel (1, rnd.nextInt (16384)), 0);
            if (rnd.nextInt (9) == 0) m.addEvent (juce::MidiMessage::controllerEvent (1, rnd.nextBool() ? 64 : 1, rnd.nextInt (128)), 0);
            if (rnd.nextInt (5) == 0) p.loadFactoryPreset (rnd.nextInt (p.getNumPrograms()));
            for (int j = 0; j < 3; ++j) { auto* x = p.getParameters()[rnd.nextInt (p.getParameters().size())]; if (! x->getName (30).startsWith ("Output") && ! x->getName (30).startsWith ("Rec")) x->setValueNotifyingHost (rnd.nextFloat()); }
            p.processBlock (b, m);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float x = b.getSample (c, i); if (! std::isfinite (x)) nan = true; else pk = juce::jmax (pk, std::abs (x)); }
        }
        say (! nan && pk <= 1.0f, "Wildes Umschalten bei " + juce::String (sr, 0) + " Hz, Spitze " + juce::String (pk, 3) + (nan ? "  NaN" : ""));
    }
}

// 6) ---- Oberflaeche
static void collect (juce::Component& c, std::vector<juce::Component*>& out) { for (auto* ch : c.getChildren()) if (ch->isVisible()) { out.push_back (ch); collect (*ch, out); } }
static juce::String pathOf (juce::Component* c) { if (auto* b = dynamic_cast<juce::Button*> (c)) return "\"" + b->getButtonText() + "\""; return c->getName() + c->getComponentID(); }
static void gui()
{
    K55Processor p; Rig r (p, 48000, 256, true);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); auto* k = dynamic_cast<K55Editor*> (ed.get());
    ed->setVisible (true); pump (100);
    int clicks = 0, combos = 0, sliders = 0;
    for (int page = 0; page < 8; ++page)
    {
        k->setPage (page); pump (60);
        std::vector<juce::Component*> all; collect (*ed, all);
        for (auto* c : all)
        {
            // Text abgeschnitten?
            if (auto* l = dynamic_cast<juce::Label*> (c)) if (l->getText().isNotEmpty() && ! l->isBeingEdited() && dynamic_cast<juce::Slider*> (l->getParentComponent()) == nullptr)
            { const float w = juce::GlyphArrangement::getStringWidth (l->getFont(), l->getText()); if (w > (float) l->getWidth() + 6) say (false, "Seite " + juce::String (page) + ": Beschriftung passt nicht: " + l->getText() + " " + juce::String (w, 0) + " > " + juce::String (l->getWidth())); }
            const auto t = [&] { if (auto* b = dynamic_cast<juce::Button*> (c)) return b->getButtonText() + b->getTooltip(); if (auto* l = dynamic_cast<juce::Label*> (c)) return l->getText(); return juce::String(); }();
            if (t.containsAnyOf (juce::String::fromUTF8 ("\xc3\x83\xc2\xa4\xc2\xb6\xc2\xbc")) ) say (false, "Seite " + juce::String (page) + ": Zeichensalat: " + t);
            if (c->getWidth() > 0 && c->getHeight() > 0) { const auto rr = ed->getLocalArea (c, c->getLocalBounds()); if (! ed->getLocalBounds().expanded (2).contains (rr) && dynamic_cast<juce::Viewport*> (c->getParentComponent()) == nullptr && (c->getParentComponent() == nullptr || dynamic_cast<juce::Viewport*> (c->getParentComponent()->getParentComponent()) == nullptr)) say (false, "Seite " + juce::String (page) + ": liegt ausserhalb: " + pathOf (c) + " " + rr.toString()); }
        }
        for (auto* c : all)
        {
            juce::Component::SafePointer<juce::Component> safe (c);
            if (auto* sl = dynamic_cast<juce::Slider*> (c)) { const double o = sl->getValue(); for (double v : { sl->getMinimum(), sl->getMaximum(), o }) sl->setValue (v, juce::sendNotificationSync); ++sliders; r.run (256); }
        }
        for (auto* c : all) if (auto* cb = dynamic_cast<juce::ComboBox*> (c))
        {
            if (cb->getNumItems() > 60) continue;
            const int o = cb->getSelectedId(); for (int i = 0; i < cb->getNumItems(); ++i) { cb->setSelectedId (cb->getItemId (i), juce::sendNotificationSync); if (i % 3 == 0) { pump (5); r.run (256); } }
            cb->setSelectedId (o, juce::sendNotificationSync); ++combos;
        }
        pump (30);
        for (auto* c : all) if (auto* b = dynamic_cast<juce::Button*> (c))
        {
            const auto t = b->getButtonText();
            static const juce::StringArray skip { "Laden", "Datei laden", "Speichern", "Update", "Ansicht", "+ Ordner", "Ordner" };
            if (skip.contains (t) || t.startsWith ("Laden") || t.startsWith ("Ordner") || t.startsWith ("+") || b->getWidth() == 0) continue;
            if (! b->isEnabled()) continue;
            b->triggerClick(); pump (25); r.run (512, on ({ 60 })); r.run (256, off ({ 60 })); ++clicks;
            if (p.getRecState() != K55Processor::recIdle) { p.stopRecording(); r.run (512); pump (150); }
            k->setPage (page); pump (15);
        }
    }
    say (! r.nan && r.pk <= 1.0f, "Oberflaeche: " + juce::String (clicks) + " Knoepfe, " + juce::String (combos) + " Auswahlfelder, " + juce::String (sliders) + " Regler bedient");
    ed.reset();
    // auf/zu waehrend gespielt wird (zweiter Thread rechnet Audio)
    std::atomic<bool> stop { false };
    std::thread audio ([&] { juce::Random q (3); while (! stop) { r.run (256, q.nextInt (20) == 0 ? on ({ 40 + q.nextInt (40) }) : juce::MidiBuffer()); std::this_thread::sleep_for (std::chrono::milliseconds (1)); } });
    for (int i = 0; i < 12; ++i) { std::unique_ptr<juce::AudioProcessorEditor> e2 (p.createEditor()); dynamic_cast<K55Editor*> (e2.get())->setPage (i % 8); pump (40); p.loadFactoryPreset ((i * 17) % p.getNumPrograms()); pump (40); }
    stop = true; audio.join();
    say (! r.nan, "Fenster 12x auf und zu waehrend des Spielens");
}

// 7) ---- eigene Klaenge, eigener Sound, Aufnahme
static void own (const juce::File& tone)
{
    K55Processor p; Rig r (p); juce::String e;
    for (double hz : { 65.41, 110.0, 261.63, 440.0, 880.0 })
    {
        const auto f = makeTone (tone.getSiblingFile ("t" + juce::String (hz, 0) + ".wav"), hz, 1.2, hz > 200 ? 2 : 1);
        const bool ok = p.importSample (f, e); const int want = juce::roundToInt (69 + 12 * std::log2 (hz / 440.0));
        r.takePeak(); r.secs (0.4, on ({ want })); r.secs (0.3, off ({ want }));
        say (ok && juce::roundToInt (getP (p, "smpRoot")) == want && r.pk > 0.05f, "Eigener Sound " + juce::String (hz, 0) + " Hz: Grundton " + juce::String (juce::roundToInt (getP (p, "smpRoot"))) + ", Pegel " + juce::String (r.pk, 2));
    }
    say (p.saveUserPreset ("Mein Testklang", "Sample"), "Eigenen Klang speichern");
    p.loadFactoryPreset (5); p.clearSample();
    juce::File pf; for (auto& f : p.getUserPresets()) if (f.getFileNameWithoutExtension() == "Mein Testklang") pf = f;
    const bool l = p.loadUserPreset (pf); r.takePeak(); r.secs (0.4, on ({ 69 }));
    say (l && p.getSample() != nullptr && r.pk > 0.05f && p.getPresetName() == "Mein Testklang", "Eigenen Klang laden, Sample ist wieder da");
    r.secs (1.0, off ({ 69 }));
    for (auto* bad1 : { "kaputt.wav", "leer.mp3" }) { auto f = tone.getSiblingFile (bad1); f.replaceWithText ("das ist keine Musik"); e = {}; const bool x = p.importSample (f, e); say (! x && e.isNotEmpty(), juce::String ("Kaputte Datei wird sauber abgelehnt: ") + e); }
    // umbenennen, doppelte Namen, fehlende Datei
    { p.saveUserPreset ("Zweiter", "Sample"); juce::File z; for (auto& f : p.getUserPresets()) if (f.getFileNameWithoutExtension() == "Zweiter") z = f;
      say (! p.renameUserPreset (z, "Mein Testklang") && z.existsAsFile(), "Umbenennen auf vorhandenen Namen wird abgelehnt");
      z.getSiblingFile ("Dritter.k54spreset").deleteFile();
      say (p.renameUserPreset (z, "Dritter") && z.getSiblingFile ("Dritter.k54spreset").existsAsFile() && p.getPresetName() == "Dritter", "Klang umbenennen"); }
    { juce::MemoryBlock mb; p.getStateInformation (mb); const auto f = p.getSample()->file, away = f.getSiblingFile ("weg.wav"); f.moveFileTo (away);
      K55Processor q; q.setStateInformation (mb.getData(), (int) mb.getSize()); say (q.getSample() == nullptr && q.missingSample == f.getFileName(), "Fehlende Datei wird gemeldet: " + q.missingSample);
      const auto inFolder = K55Processor::getSampleFolder().getChildFile (f.getFileName()); inFolder.getParentDirectory().createDirectory(); away.copyFileTo (inFolder);
      K55Processor q2; q2.setStateInformation (mb.getData(), (int) mb.getSize()); say (q2.getSample() != nullptr && q2.missingSample.isEmpty(), "Datei wird im Sample-Ordner wiedergefunden"); inFolder.deleteFile(); away.moveFileTo (f); }
    { // Projekt aus 1.x: die neuen Parameter fehlen, die Instrumente muessen aus bleiben
      K55Processor a; a.loadFactoryPreset (0); auto t = a.apvts.copyState(); for (int i = t.getNumChildren(); --i >= 0;) { const auto id = t.getChild (i)["id"].toString(); if (id.startsWith ("real") || id == "fltModel" || id == "envModel" || id == "voiceVar") t.removeChild (i, nullptr); }
      juce::MemoryBlock mb; juce::AudioProcessor::copyXmlToBinary (*t.createXml(), mb); K55Processor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
      say (getP (b, "realOn") < 0.5f && getP (b, "synthOn") > 0.5f && getP (b, "fltModel") < 0.5f && getP (b, "envModel") < 0.5f, "Altes Projekt (1.x): Synth an, Instrumente aus, Filter wie frueher"); }
    // Aufnahme
    setP (p, "inAuto", 0); p.startRecording(); juce::AudioBuffer<float> b (2, 256); double ph = 0;
    for (int k = 0; k < 190; ++k) { for (int i = 0; i < 256; ++i) { const float v = 0.3f * (float) (std::sin (ph) + 0.4 * std::sin (2 * ph)); ph += 6.283185307 * 220 / 48000; b.setSample (0, i, v); b.setSample (1, i, v); } juce::MidiBuffer m; p.processBlock (b, m); }
    p.stopRecording(); r.run (512); pump (300);
    say (p.getRecState() == K55Processor::recIdle && p.getSample() != nullptr && p.getSample()->name.startsWith ("Aufnahme") && juce::roundToInt (getP (p, "smpRoot")) == 57, "Einspielen: " + (p.getSample() ? p.getSample()->name : juce::String ("nichts")) + ", Grundton " + juce::String (juce::roundToInt (getP (p, "smpRoot"))));
}

// 8) ---- Klangwahl: alle Klaenge mit dem Pfeil durchgehen, denselben noch mal waehlen, Dialoge ansehen
static void png (juce::Component& c, const juce::File& f) { auto im = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (im, o); }
static void browse (const juce::File& dir)
{
    K55Processor p; Rig r (p); std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); pump (150);
    std::vector<juce::Component*> all; collect (*ed, all); juce::Button *next = nullptr, *save = nullptr, *upd = nullptr; juce::ComboBox* box = nullptr;
    for (auto* c : all) { if (auto* b = dynamic_cast<juce::Button*> (c)) { if (b->getTooltip().startsWith ("Aktuellen Klang")) save = b; if (b->getButtonText().startsWith ("Update")) upd = b; }
                          if (auto* b = dynamic_cast<juce::ComboBox*> (c)) if (b->getNumItems() > 60) box = b; }
    for (auto* c : all) if (auto* b = dynamic_cast<juce::Button*> (c)) if (box && c->getParentComponent() == box->getParentComponent() && c->getX() > box->getRight() && c->getX() < box->getRight() + 12) next = b;
    if (! next || ! save || ! box || ! upd) { say (false, "Klangwahl nicht gefunden"); return; }
    std::set<juce::String> names; juce::StringArray quiet; const int n = p.getNumPrograms() + p.getUserPresets().size();
    for (int i = 0; i < n; ++i)
    {
        const auto was = p.getPresetName(); next->triggerClick(); for (int w = 0; w < 40 && p.getPresetName() == was; ++w) pump (25); if (p.getPresetName() == was) say (false, "Pfeil bleibt stehen bei " + was); names.insert (p.getPresetName());
        r.takePeak(); r.secs (0.5, on ({ 48, 60 })); r.secs (0.15, off ({ 48, 60 })); if (r.takePeak() < 0.01f) quiet.add (p.getPresetName());
    }
    say ((int) names.size() >= p.getNumPrograms() - 4, "Pfeil weiter: " + juce::String ((int) names.size()) + " verschiedene Klaenge von " + juce::String (n));
    say (quiet.isEmpty() || (quiet.size() == 1 && quiet[0].startsWith ("Init")), "Stumme Klaenge: " + (quiet.isEmpty() ? juce::String ("keine") : quiet.joinIntoString (", ")));
    p.loadFactoryPreset (prog (p, "Weiter Himmel")); pump (100); const float c0 = getP (p, "cutoff"); setP (p, "cutoff", 300); const int id = box->getSelectedId();
    { juce::ComboBox* other = nullptr; for (auto* c : all) if (auto* b = dynamic_cast<juce::ComboBox*> (c)) if (b != box && b->isShowing()) other = b;
      auto windows = [] { int n = 0; for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i) n += juce::Desktop::getInstance().getComponent (i)->isVisible(); return n; };
      const int w0 = windows(); if (other) other->showPopup(); const int w1 = windows(); juce::PopupMenu::dismissAllActiveMenus(); pump (80); const int w2 = windows(); box->showPopup(); const int w3 = windows();
      std::printf ("     Fenster: vorher %d, normales Menue %d, danach %d, Klangmenue %d\n", w0, w1, w2, w3); say (w3 > w2, "Klangmenue geht auf"); juce::PopupMenu::dismissAllActiveMenus(); } pump (60); dynamic_cast<PresetCombo*> (box)->pick (id); pump (60);
    std::printf ("     id %d -> %d, cutoff %.0f -> %.0f, %s\n", id, box->getSelectedId(), c0, getP (p, "cutoff"), p.getPresetName().toRawUTF8());
    for (int i = 0; i < p.getNumPrograms(); ++i) if (! names.count (p.getProgramName (i))) std::printf ("     nicht erreicht: %s\n", p.getProgramName (i).toRawUTF8());
    say (std::abs (getP (p, "cutoff") - c0) < 1.0f && p.getPresetName() == "Weiter Himmel", "Denselben Klang noch mal waehlen stellt ihn zurueck");
    save->triggerClick(); pump (200); png (*ed, dir.getChildFile ("speichern.png"));
    say (juce::Component::getNumCurrentlyModalComponents() == 1, "Speichern-Dialog geht auf"); if (auto* m = juce::Component::getCurrentlyModalComponent()) { png (*m, dir.getChildFile ("dialog.png")); m->exitModalState (0); } pump (100);
    upd->triggerClick(); pump (400); png (*ed, dir.getChildFile ("update.png"));
}

// 9) ---- eigene Instrumente: SFZ, Decent Sampler, ZIP, Ordner
static double pitchOf (const std::vector<float>& x, double sr, double want)
{
    const int start = 6000, n = juce::jmin (32768, (int) x.size() - start); double best = -1, bf = 0;
    for (int h : { 1, 2 })                                       // tiefe Saiten: der 2. Teilton ist oft lauter
        for (int c = -90; c <= 90; c += 3)
        {
            const double f = h * want * std::exp2 (c / 1200.0), w = 6.283185307179586 * f / sr, k = 2 * std::cos (w); double a = 0, b = 0;
            for (int i = 0; i < n; ++i) { const double t = x[(size_t) (start + i)] * (0.5 - 0.5 * std::cos (6.283185307 * i / n)) + k * a - b; b = a; a = t; }
            const double e = a * a + b * b - k * a * b; if (e > best) { best = e; bf = f / h; }
        }
    return bf;
}
static bool waitInst (K55Processor& p) { for (int i = 0; i < 12000 && p.instrumentLoading.load(); ++i) pump (5); return ! p.instrumentLoading.load(); }
static void playCheck (K55Processor& p, const juce::String& what, std::vector<int> notes)
{
    Rig r (p); setP (p, "revSend", 0); setP (p, "realReso", 0); setP (p, "realMech", 0);
    for (int n : notes) { std::vector<float> x; r.takePeak(); r.secs (1.2, on ({ n }, 0.9f), &x); const float pk = r.takePeak(); r.secs (1.5, off ({ n })); const double want = 440 * std::exp2 ((n - 69) / 12.0), f = pitchOf (x, 48000, want);
        const double cents = 1200 * std::log2 (f / want); say (pk > 0.03f && pk <= 1.0f && std::abs (cents - 1200 * std::round (cents / 1200)) < 25, what + ": Taste " + juce::String (n) + " " + juce::String (f, 1) + " Hz, Pegel " + juce::String (pk, 2)); }
}
static void instruments (const juce::File& dir, const juce::File& realSfz)
{
    auto d = dir.getChildFile ("inst"); d.deleteRecursively(); auto smp = d.getChildFile ("Mein Fluegel Samples"); smp.createDirectory();
    juce::String sfz = "// Test\n#define $VOL 3\n<control> default_path=Mein Fluegel Samples/\n<global> ampeg_release=0.4\n<group> volume=$VOL lovel=1 hivel=80\n", ds = "<DecentSampler><groups><group>";
    const char* nm[] { "C2", "C3", "C4", "C5" }; const int mid[] { 48, 60, 72, 84 };          // hier zaehlt C3 = 60 (Yamaha/Logic)
    for (int L = 0; L < 2; ++L)
    {
        if (L == 1) sfz << "<group> lovel=81 hivel=127\n";
        for (int k = 0; k < 4; ++k)
        {
            const auto f = smp.getChildFile (juce::String ("Test Piano_") + nm[k] + "_v" + juce::String (L + 1) + ".wav"); makeTone (f, 440 * std::exp2 ((mid[k] - 69) / 12.0), 1.6, 2);
            const int lo = k == 0 ? 0 : mid[k] - 6, hi = k == 3 ? 127 : mid[k] + 5;
            sfz << "<region> sample=" << f.getFileName() << " lokey=" << lo << " hikey=" << hi << " pitch_keycenter=" << mid[k] << "\n";
            ds << "<sample path=\"Mein Fluegel Samples/" << f.getFileName() << "\" rootNote=\"" << mid[k] << "\" loNote=\"" << lo << "\" hiNote=\"" << hi << "\" loVel=\"" << (L ? 81 : 1) << "\" hiVel=\"" << (L ? 127 : 80) << "\"/>";
        }
    }
    sfz << "<region> sample=fehlt.wav key=40\n<region> trigger=release sample=" << "Test Piano_C3_v1.wav key=60\n"; ds << "</group></groups></DecentSampler>";
    const auto fs = d.getChildFile ("Schimmel Test.sfz"), fd = d.getChildFile ("Schimmel Test.dspreset"); fs.replaceWithText (sfz); fd.replaceWithText (ds);
    { K55Processor p; p.loadInstrument (fs, true); say (waitInst (p) && p.getInstrumentMessage().isEmpty() && p.getInstrumentName() == "Schimmel Test", "SFZ laden: " + p.getInstrumentName() + " " + p.getInstrumentMessage()); playCheck (p, "SFZ", { 41, 60, 64, 79 });
      juce::MemoryBlock mb; p.getStateInformation (mb); K55Processor q; q.setStateInformation (mb.getData(), (int) mb.getSize()); playCheck (q, "Projekt mit eigenem Instrument (Export wartet)", { 60 });
      p.saveUserPreset ("Mein Schimmel", "Klavier"); p.loadFactoryPreset (5); juce::File z; for (auto& f : p.getUserPresets()) if (f.getFileNameWithoutExtension() == "Mein Schimmel") z = f; p.loadUserPreset (z); waitInst (p); playCheck (p, "Eigener Klang mit eigenem Instrument", { 60 }); z.deleteFile();
      { Rig r (p); r.secs (0.3, on ({ 60, 64 })); p.loadInstrument (fd, true); r.secs (0.3); r.secs (4.0, off ({ 60, 64 })); say (! r.nan && p.voicesActive.load() == 0, "Instrument wechseln, waehrend Tasten klingen"); } }
    { K55Processor p; p.loadInstrument (fd, true); say (waitInst (p) && p.getInstrumentMessage().isEmpty(), "Decent Sampler laden " + p.getInstrumentMessage()); playCheck (p, "Decent Sampler", { 50, 72 }); }
    { K55Processor p; p.loadInstrument (smp, true); say (waitInst (p) && p.getInstrumentMessage().isEmpty(), "Ordner laden " + p.getInstrumentMessage()); playCheck (p, "Ordner", { 60, 65 }); std::vector<float> x; Rig r (p); r.secs (1.2, on ({ 60 }, 0.9f), &x); double lowE = 0, a = 0, b = 0; for (size_t i = 6000; i < 40000; ++i) { a += x[i] * std::cos (6.283185307 * 261.63 * (double) i / 48000); b += x[i] * std::sin (6.283185307 * 261.63 * (double) i / 48000); } lowE = std::sqrt (a * a + b * b) / 17000; say (lowE > 0.02, "Ordner: Oktave stimmt (Grundton " + juce::String (lowE, 3) + ")"); }
    { juce::ZipFile::Builder b; b.addFile (fs, 5, "Paket/Schimmel Test.sfz"); for (auto& f : smp.findChildFiles (juce::File::findFiles, false)) b.addFile (f, 0, "Paket/Mein Fluegel Samples/" + f.getFileName());
      const auto z = d.getChildFile ("Schimmel Paket.zip"); { juce::FileOutputStream o (z); b.writeToStream (o, nullptr); }
      K55Processor p; p.loadInstrument (z, true); say (waitInst (p) && p.getInstrumentMessage().isEmpty(), "ZIP laden " + p.getInstrumentMessage()); playCheck (p, "ZIP", { 60 }); }
    for (auto* n : { "leer.sfz", "kaputt.zip", "murks.dspreset" }) { const auto f = d.getChildFile ("x").getChildFile (n); f.getParentDirectory().createDirectory(); f.replaceWithText ("<region> sample=gibtsnicht.wav key=60"); K55Processor p; p.loadInstrument (f, true); waitInst (p); Rig r (p); r.secs (0.3, on ({ 60 })); say (p.getInstrumentMessage().isNotEmpty() && ! r.nan, juce::String (n) + " wird sauber abgelehnt: " + p.getInstrumentMessage()); }
    { auto k = d.getChildFile ("kontakt"); k.createDirectory(); k.getChildFile ("Piano.nki").replaceWithText ("x"); K55Processor p; p.loadInstrument (k, true); waitInst (p); say (p.getInstrumentMessage().contains ("Kontakt"), "Kontakt-Paket: " + p.getInstrumentMessage()); }
    if (realSfz.existsAsFile()) { const auto t0 = juce::Time::getMillisecondCounter(); K55Processor p; p.loadInstrument (realSfz, true); say (waitInst (p) && p.getInstrumentMessage().isEmpty(), "Echtes SFZ-Paket " + p.getInstrumentName() + " in " + juce::String ((int) (juce::Time::getMillisecondCounter() - t0)) + " ms " + p.getInstrumentMessage()); playCheck (p, p.getInstrumentName(), { 28, 45, 60, 76, 96 }); }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String what (argc > 1 ? argv[1] : "all");
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("k54stress"); dir.createDirectory();
    const auto tone = makeTone (dir.getChildFile ("Ton A3.wav"), 220.0, 1.5);
    auto want = [&] (const char* n) { return what == "all" || what == n; };
    if (want ("first")) firstNote();
    if (want ("own")) own (tone);
    if (want ("state")) state (tone);
    if (want ("hang")) hanging();
    if (want ("torture")) torture();
    if (want ("gui")) gui();
    if (want ("browse")) browse (dir);
    if (want ("inst")) instruments (dir, argc > 2 ? juce::File (argv[2]) : juce::File());
    if (want ("param")) everyParam (tone);
    std::printf ("%s: %d Fehler\n", bad ? "FEHLER" : "ALLES OK", bad);
    return bad ? 1 : 0;
}
