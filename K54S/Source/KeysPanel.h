#pragma once
#include "PanelKit.h"

// ---------------------------------------------------------------------------
//  Reiter KEYS: zweite Klangebene (Clav, Tine Piano, Tonewheel, Pfeifenorgel,
//  FM, Blues Harp) mit eigenem Effekt + Talkbox fuer die Synth-Ebene
// ---------------------------------------------------------------------------
class KeysPanel : public KitPanel, private juce::Timer
{
public:
    explicit KeysPanel (K55Processor& p) : KitPanel (p)
    {
        keysOn  = &toggle (ParamID::keysOn,  "Keys an",  "KEYS-Ebene ein-/ausschalten (spielt zusammen mit dem Synth)");
        synthOn = &toggle (ParamID::synthOn, "Synth an", "Synth-Ebene ein-/ausschalten (aus = nur die KEYS spielen)");
        model   = &choice (ParamID::keysModel, "Modell");
        oct     = &choice (ParamID::keysOct, "Oktave");
        level   = &knob (ParamID::keysLevel, ParamChoices::u8 ("Lautstärke"));
        tone    = &knob (ParamID::keysTone, "Tone");
        decay   = &knob (ParamID::keysDecay, "Decay");
        ctlA    = &knob (ParamID::keysA, "A");
        ctlB    = &knob (ParamID::keysB, "B");
        vel     = &knob (ParamID::keysVel, "Velocity");
        fx      = &choice (ParamID::keysFx, "Effekt");
        sec = "Effekt";
        drive   = &knob (ParamID::keysDrive, "Drive");
        fxAmt   = &knob (ParamID::keysFxAmt, "Amount");
        fxRate  = &knob (ParamID::keysFxRate, "Rate");
        wheel   = &choice (ParamID::keysWheel, "Mod-Rad");
        sec = "Talkbox";
        tMix    = &knob (ParamID::talkMix, "Mix");
        tShift  = &knob (ParamID::talkShift, "Formant", true);
        tRate   = &knob (ParamID::talkRate, "Rate");
        tSrc    = &choice (ParamID::talkSrc, "Vokal-Quelle");

        // Variante: Liste haengt vom Modell ab -> eigenes Feld, schreibt den Int-Parameter
        variant.setJustificationType (juce::Justification::centredLeft);
        variant.onChange = [this]
        {
            if (updating) return;
            const int idx = variant.getSelectedItemIndex();
            if (auto* prm = proc.apvts.getParameter (ParamID::keysVariant); prm != nullptr && idx >= 0)
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) idx));
                prm->endChangeGesture();
            }
        };
        addAndMakeVisible (variant);
        variantLabel.setText ("Variante", juce::dontSendNotification);
        variantLabel.setJustificationType (juce::Justification::centred);
        variantLabel.setFont (K54Fonts::text (12.5f));
        addAndMakeVisible (variantLabel);

        model->b.setTooltip ("Klangmodell der KEYS-Ebene - alles synthetisch nachgebaut, keine Aufnahmen");
        variant.setTooltip ("Clav: Tonschalter - Tine: Bauart - Tonewheel: Zugriegel - Orgel: Orgelwelt - FM: Patch - Harp: Mikrofon");
        fx->b.setTooltip (juce::String::fromUTF8 ("Effekt nur für die KEYS-Ebene (Leslie: Mod-Rad oder Rate > 50 % = schnell)"));
        wheel->b.setTooltip ("Was das Mod-Rad mit der KEYS-Ebene macht");
        tSrc->b.setTooltip ("Was den Vokal der Talkbox steuert (U - O - A - E - I)");
        refresh (true);
        startTimerHz (10);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        secKeys = r.removeFromLeft (590); r.removeFromLeft (12);
        secFx   = r.removeFromLeft (290); r.removeFromLeft (12);
        secTalk = r;
        const int cw = 76;
        {
            auto a = secKeys.reduced (12).withTrimmedTop (26);
            auto row = a.removeFromTop (cellH);
            auto tg = row.removeFromLeft (112);
            keysOn->b.setBounds (tg.removeFromTop (row.getHeight() / 2).reduced (2, 6));
            synthOn->b.setBounds (tg.reduced (2, 6));
            row.removeFromLeft (8);
            placeTight (*model, row.removeFromLeft (170).withTrimmedTop (12));
            {
                auto cell = row.removeFromLeft (200).withTrimmedTop (12);
                variantLabel.setBounds (cell.removeFromTop (17));
                variant.setBounds (cell.removeFromTop (26).reduced (3, 0));
            }
            placeTight (*oct, row.withTrimmedTop (12));
            a.removeFromTop (6);
            subSound = a.removeFromTop (16);
            a.removeFromTop (4);
            row = a.removeFromTop (cellH);
            for (auto* k : { level, tone, decay, ctlA, ctlB, vel }) place (*k, row.removeFromLeft (cw + 15));
            a.removeFromTop (8);
            hint = a.reduced (4, 0);
        }
        {
            auto a = secFx.reduced (12).withTrimmedTop (26);
            auto row = a.removeFromTop (cellH);
            placeTight (*fx, row.removeFromLeft (150).withTrimmedTop (12));
            place (*drive, row.removeFromLeft (cw));
            a.removeFromTop (6);
            row = a.removeFromTop (cellH);
            place (*fxAmt, row.removeFromLeft (cw));
            place (*fxRate, row.removeFromLeft (cw));
            placeTight (*wheel, row.withTrimmedTop (12));
            a.removeFromTop (8);
            fxHint = a.reduced (4, 0);
        }
        {
            auto a = secTalk.reduced (12).withTrimmedTop (26);
            auto row = a.removeFromTop (cellH);
            place (*tMix, row.removeFromLeft (cw));
            placeTight (*tSrc, row.withTrimmedTop (12));
            a.removeFromTop (6);
            row = a.removeFromTop (cellH);
            place (*tShift, row.removeFromLeft (cw));
            place (*tRate, row.removeFromLeft (cw));
            a.removeFromTop (8);
            talkHint = a.reduced (4, 0);
        }
    }

    void paint (juce::Graphics& g) override
    {
        drawSection (g, secKeys, "Keys");
        drawSection (g, secFx, "Keys-Effekt");
        drawSection (g, secTalk, "Talkbox");
        drawSubtitle (g, subSound, "Klang");
        drawHint (g, hint, modelHint (curModel));
        drawHint (g, fxHint, ParamChoices::u8 (
            "Leslie: Mod-Rad auf „Leslie Speed“ stellen, dann schaltest du langsam und schnell wie an der Orgel. "
            "Wah (Env) folgt dem Anschlag, der Klassiker für Funk Clav."));
        drawHint (g, talkHint, ParamChoices::u8 (
            "Lässt den Synth sprechen: Mix aufdrehen und mit dem Mod-Rad von U über O, A, E bis I fahren."));
    }

private:
    static juce::String modelHint (int m)
    {
        using namespace ParamChoices;
        switch (m)
        {
            case kClav:      return u8 ("Geschlagene Saite mit Tonabnehmer. Damper dämpft funky ab, Pickup geht von weich (Hals) bis spitz (Steg). Hart anschlagen gibt mehr Biss.");
            case kTine:      return u8 ("E-Piano mit Stimmzungen. Bark knurrt bei hartem Anschlag, Bell gibt Glocken dazu. Mit Phaser oder Auto-Pan klingt es nach 70er-Soul.");
            case kTonewheel: return u8 ("Zugriegel-Orgel. Die Variante ist die Registrierung, Percussion betont den Anschlag, Click ist das Tastenklicken. Dazu passen Leslie und Drive.");
            case kPipe:      return u8 ("Kirchenorgel mit 16 Orgelwelten. Register geht von leiser Flöte bis Tutti, Wind ist das Anblasen. Unter C2 kommt das Pedal von selbst. Hall gibt es bei den Effekten.");
            case kFmPiano:   return u8 ("Digitales E-Piano der 80er. Index macht heller, Attack gibt den metallischen Anschlag.");
            case kFmBell:    return u8 ("Glocken, Celesta, Marimba und Vibraphon. Index gibt mehr Obertöne, Decay lässt länger nachklingen.");
            case kFmBass:    return u8 ("Knackige 80er-Bässe. Index gibt Biss, Attack den Anschlag.");
            default:         return u8 ("Mundharmonika. Growl macht rau, Bend bläst den Ton von unten an. Aftertouch gibt Vibrato.");
        }
    }

    void refresh (bool force)
    {
        const int m = juce::roundToInt (proc.apvts.getRawParameterValue (ParamID::keysModel)->load());
        const int v = juce::roundToInt (proc.apvts.getRawParameterValue (ParamID::keysVariant)->load());
        if (force || m != curModel)
        {
            curModel = m;
            updating = true;
            variant.clear (juce::dontSendNotification);
            const auto& names = ParamChoices::keysVariantNames (m);
            for (int i = 0; i < names.size(); ++i) variant.addItem (names[i], i + 1);
            updating = false;
            ctlA->l.setText (ParamChoices::keysCtrlName (m, false), juce::dontSendNotification);
            ctlB->l.setText (ParamChoices::keysCtrlName (m, true), juce::dontSendNotification);
            const bool organ = m == ParamChoices::kTonewheel || m == ParamChoices::kPipe;
            vel->s.setEnabled (! organ);
            vel->s.setAlpha (organ ? 0.35f : 1.0f);
            curVariant = -1;
            repaint();
        }
        if (v != curVariant)
        {
            curVariant = v;
            updating = true;
            variant.setSelectedItemIndex (juce::jlimit (0, variant.getNumItems() - 1, v), juce::dontSendNotification);
            updating = false;
        }
    }

    void timerCallback() override { refresh (false); }

    Toggle *keysOn = nullptr, *synthOn = nullptr;
    Choice *model = nullptr, *oct = nullptr, *fx = nullptr, *wheel = nullptr, *tSrc = nullptr;
    Knob *level = nullptr, *tone = nullptr, *decay = nullptr, *ctlA = nullptr, *ctlB = nullptr, *vel = nullptr;
    Knob *drive = nullptr, *fxAmt = nullptr, *fxRate = nullptr, *tMix = nullptr, *tShift = nullptr, *tRate = nullptr;
    juce::ComboBox variant;
    juce::Label variantLabel;
    bool updating = false;
    int curModel = -1, curVariant = -1;
    juce::Rectangle<int> secKeys, secFx, secTalk, subSound, hint, fxHint, talkHint;
};
