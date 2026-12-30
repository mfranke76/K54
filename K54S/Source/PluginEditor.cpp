#include "PluginEditor.h"
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

namespace
{
    constexpr int W = K55Main::W, H = K55Main::H;
    constexpr int headerH = 66, tabH = 30, bodyTop = 108, bodyH = 472, pegelH = 28, keyboardH = 74, footerH = 24;
    constexpr int cellH = 86, oscRowH = 112;

    const char* waveIds[]  { ParamID::osc1Wave,  ParamID::osc2Wave,  ParamID::osc3Wave };
    const char* tableIds[] { ParamID::osc1Table, ParamID::osc2Table, ParamID::osc3Table };
    const char* posIds[]   { ParamID::osc1Pos,   ParamID::osc2Pos,   ParamID::osc3Pos };
    const char* octIds[]   { ParamID::osc1Oct,   ParamID::osc2Oct,   ParamID::osc3Oct };
    const char* tuneIds[]  { ParamID::osc1Tune,  ParamID::osc2Tune,  ParamID::osc3Tune };
    const char* levelIds[] { ParamID::osc1Level, ParamID::osc2Level, ParamID::osc3Level };

    /** Name, wie er in der Klangwahl steht (muss ueberall gleich gebildet werden, sonst findet der Pfeil den Klang nicht) */
    juce::String menuName (const juce::String& presetName)
    {
        return presetName == getFactoryPresets()[0].name ? juce::String ("Init (leerer Synth)") : SoundGroups::pretty (presetName);
    }

    bool isAudioFile (const juce::String& f)
    {
        return juce::File (f).hasFileExtension ("wav;wave;aif;aiff;flac;mp3;ogg;m4a;caf;aac");
    }
}

K55Main::K55Main (K55Processor& p)
    : proc (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard),
      pitchWheel (true,  [&p] (float v) { p.setScreenBend (v); }),
      modWheel   (false, [&p] (float v) { p.setScreenWheel (v); }),
      modPanel (p), harmPanel (p), samplePanel (p), fxPanel (p), keysPanel (p), realPanel (p), startPanel (p),
      thumb1 (p, ParamID::osc1Wave, ParamID::osc1Table, ParamID::osc1Pos),
      thumb2 (p, ParamID::osc2Wave, ParamID::osc2Table, ParamID::osc2Pos),
      thumb3 (p, ParamID::osc3Wave, ParamID::osc3Table, ParamID::osc3Pos),
      filterView (p),
      fltEnvView (p, ParamID::fltAttack, ParamID::fltDecay, ParamID::fltSustain, ParamID::fltRelease),
      ampEnvView (p, ParamID::ampAttack, ParamID::ampDecay, ParamID::ampSustain, ParamID::ampRelease),
      pegel (p)
{
    setLookAndFeel (&lnf);
    setOpaque (true);

    // Reiter
    int idx = 0;                                       // Seiten-Nummern: 0-5 wie in 1.x, 6 Start, 7 Instrumente
    for (auto* t : { &synthTab, &modTab, &sampleTab, &fxTab, &harmTab, &keysTab, &startTab, &realTab })
    {
        t->getProperties().set ("tab", true);
        t->getProperties().set ("fontSize", 12.9f);
        t->setClickingTogglesState (true);
        t->setRadioGroupId (55);
        addAndMakeVisible (t);
        t->onClick = [this, t, idx] { if (t->getToggleState()) setPage (idx); };
        ++idx;
    }
    synthTab.setTooltip (juce::String::fromUTF8 ("Oszillatoren (Analog / Wavetable / Sample / Piano), Ladder-Filter, Hüllkurven"));
    modTab.setTooltip (juce::String::fromUTF8 ("Modulations-Matrix (8 Plätze), LFO 2, Mod-Hüllkurve, Pitch-/Mod-Wheel, Aftertouch"));
    sampleTab.setTooltip ("Samples laden, aufnehmen, bearbeiten - und eigene Wavetables");
    fxTab.setTooltip ("Unison, Sub, Saettigung, ECO-Modus, Chorus, Delay, Hall");
    addChildComponent (modPanel);
    addChildComponent (harmPanel);
    harmTab.setTooltip (ParamChoices::u8 ("Automatische Akkorde: Tonart, Skala und welche Stimmen dazukommen"));
    addAndMakeVisible (harmButton);
    harmButton.setClickingTogglesState (true);
    harmButton.setTooltip ("Automatische Akkorde an/aus (Einstellungen im Reiter Harmonie)");
    harmAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ParamID::harmOn, harmButton);
    harmButton.setParamID (ParamID::harmOn);
    portrait = juce::ImageCache::getFromMemory (BinaryData::frank_portrait_png, BinaryData::frank_portrait_pngSize);
    addChildComponent (samplePanel);
    addChildComponent (fxPanel);
    addChildComponent (keysPanel);
    addChildComponent (realPanel);
    addChildComponent (startPanel);
    startPanel.onOpenPage = [this] (int pg) { setPage (pg); };
    startPanel.onOwnSoundMenu = [this] (const juce::File& f) { ownSoundMenu (f); };
    startPanel.onLoadFile = [this] { setPage (2); samplePanel.startLoad(); };
    startPanel.onRecord   = [this] { setPage (2); samplePanel.setRightPage (1); if (proc.hasAudioInput()) proc.startRecording(); };
    for (auto* v : synthViews()) addAndMakeVisible (*v);
    addAndMakeVisible (pegel);
    startTab.setTooltip (ParamChoices::u8 ("Klang aussuchen, Ebenen mischen, die wichtigsten Regler"));
    realTab.setTooltip (ParamChoices::u8 ("Echter Flügel, Streicher, Bläser und mehr"));
    keysTab.setTooltip ("KEYS-Ebene: Funk Clav, Tine Piano, Tonewheel + Leslie, Kirchenorgeln der Welt, FM, Blues Harp - und Talkbox");
    // UPDATE-Knopf (rechts in der Reiterzeile) + Update-Fenster
    addAndMakeVisible (updateButton);
    updateButton.setTooltip ("Neue Version von keller54.de laden - deine Einstellungen, Presets und Samples bleiben erhalten");
    updateButton.onClick = [this] { updatePanel.setVisible (true); updatePanel.toFront (true); };
    updatePanel.onClose = [this] { updatePanel.setVisible (false); };
    addChildComponent (updatePanel);
    updater->checkNow (false);   // leise im Hintergrund, hoechstens alle 6 Stunden
    addAndMakeVisible (pitchWheel);
    addAndMakeVisible (modWheel);
    pitchWheel.setTooltip ("Pitch-Wheel (folgt deinem Keyboard, mit der Maus ziehbar)");
    modWheel.setTooltip ("Mod-Wheel (CC1) - Ziele im Reiter MOD");

    // Fenstergroesse
    addAndMakeVisible (sizeBox);
    for (int pct : { 70, 85, 100, 115, 130, 150 }) sizeBox.addItem (juce::String (pct) + " %", pct);
    sizeBox.setText (juce::String (juce::roundToInt (proc.uiScale * 100.0f)) + " %", juce::dontSendNotification);
    sizeBox.setTooltip (juce::String::fromUTF8 ("Fenstergröße (oder unten rechts an der Ecke ziehen)"));
    sizeBox.onChange = [this] { if (onScaleChosen && sizeBox.getSelectedId() > 0) onScaleChosen ((float) sizeBox.getSelectedId() / 100.0f); };

    // Oszillatoren
    using ParamChoices::u8;
    sec = "Oszillatoren";
    for (int i = 0; i < 3; ++i)
    {
        makeChoice (waveIds[i], {});
        makeChoice (tableIds[i], {});
        makeKnob (posIds[i], "Position");
        makeChoice (octIds[i], "Lage");
        makeKnob (tuneIds[i], "Stimmung", true);
        makeKnob (levelIds[i], "Pegel");
    }
    makeKnob (ParamID::pulseWidth, "Pulsbreite");
    makeKnob (ParamID::drift, "Drift");
    makeKnob (ParamID::subLevel, "Sub");
    makeKnob (ParamID::noiseLevel, "Rauschen");
    makeChoice (ParamID::uniVoices, "Unison");
    makeKnob (ParamID::uniDetune, "Schwebung");
    makeKnob (ParamID::uniSpread, "Breite");

    // Filter
    sec = "Filter";
    makeChoice (ParamID::fltModel, "Charakter");
    choice (ParamID::fltModel).box.setTooltip (u8 ("Klassik: wie in Version 1. Fett: warm, der Bass bleibt stehen. Samt: weich und rund. Acid: schmatzt. Biss: rau und kreischend."));
    makeChoice (ParamID::fltType, "Typ");
    makeKnob (ParamID::cutoff, "Cutoff");
    makeKnob (ParamID::resonance, "Resonanz");
    makeKnob (ParamID::envAmount, u8 ("Hüllkurve"));
    makeKnob (ParamID::drive, "Drive");
    makeKnob (ParamID::keyTrack, "Tasten");
    makeKnob (ParamID::velFilter, "Anschlag");

    // Huellkurven
    sec = "Kurve";
    makeChoice (ParamID::envModel, {});
    choice (ParamID::envModel).box.setTooltip (u8 ("Analog: knackiger Verlauf wie bei alten Synthesizern. Digital: gerade Linien wie in Version 1."));
    makeKnob (ParamID::fltAttack, "Attack");  makeKnob (ParamID::fltDecay, "Decay");
    makeKnob (ParamID::fltSustain, "Sustain"); makeKnob (ParamID::fltRelease, "Release");
    makeKnob (ParamID::ampAttack, "Attack");  makeKnob (ParamID::ampDecay, "Decay");
    makeKnob (ParamID::ampSustain, "Sustain"); makeKnob (ParamID::ampRelease, "Release");
    makeKnob (ParamID::velAmp, "Anschlag");
    makeKnob (ParamID::voiceVar, "Streuung");
    knob (ParamID::voiceVar).slider.setTooltip (u8 ("Jede Stimme klingt ein wenig anders und verteilt sich im Stereobild, wie bei einem analogen Poly-Synth"));
    makeKnob (ParamID::heat, "Hitze");
    makeKnob (ParamID::master, u8 ("Lautstärke"));

    // Modulation / Spielweise
    sec = "LFO";
    makeKnob (ParamID::lfoRate, "Tempo");
    makeChoice (ParamID::lfoWave, "Form");
    makeKnob (ParamID::lfoPitch, u8 ("Tonhöhe"));
    makeKnob (ParamID::lfoFilter, "Filter");
    sec = "Spielweise";
    makeKnob (ParamID::glide, "Gleiten");
    makeChoice (ParamID::voiceMode, "Stimmen");
    makeKnob (ParamID::bendRange, "Pitch-Rad");

    // Presets
    for (auto* b : { &prevButton, &nextButton, &saveButton })
        addAndMakeVisible (b);
    prevButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (+1); };
    saveButton.onClick = [this] { savePresetDialog(); };
    saveButton.setTooltip ("Aktuellen Klang als eigenes Preset speichern (mit Sample/Wavetable)");
    addAndMakeVisible (presetBox);
    presetBox.setJustificationType (juce::Justification::centredLeft);
    presetBox.onChange = [this] { presetSelected(); };
    rebuildPresetMenu();

    // Ausgangspegel + Gain neben dem Logo
    addAndMakeVisible (outMeter);
    outMeter.setTooltip (juce::String::fromUTF8 ("Main-Ausgang L/R  -  Klick setzt die Clip-Anzeige zurück"));
    outGain.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    outGain.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 13);
    outGain.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    outGain.setRotaryParameters (juce::MathConstants<float>::pi * 1.22f, juce::MathConstants<float>::pi * 2.78f, true);
    outGain.setMouseDragSensitivity (220);
    outGain.getProperties().set ("bipolar", true);
    outGain.setTooltip ("Output Gain (Main)");
    addAndMakeVisible (outGain);
    outGainAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, ParamID::outGain, outGain);
    outGain.setParamID (ParamID::outGain);
    outGain.setDoubleClickReturnValue (true, 0.0);

    // Tastatur
    keyboard.setAvailableRange (24, 108);
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, K54Colours::cream);
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff111113));
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff8A8478));
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, K54Colours::gold);
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, K54Colours::gold.withAlpha (0.3f));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, K54Colours::panelHi);
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, K54Colours::gold);
    keyboard.setWantsKeyboardFocus (false);
    addAndMakeVisible (keyboard);

    // ANSICHT
    viewSettings = SynthStyle::openSettings();
    viewStyle.loadFrom (*viewSettings);
    viewPanel = std::make_unique<SynthViewPanel> (*viewSettings);
    viewPanel->onChange = [this] (const SynthStyle& s) { applyView (s, true); };
    addChildComponent (*viewPanel);
    viewButton.setTooltip (juce::String::fromUTF8 ("Farbschema, eigene Farben, farbige oder schlichte Oberfläche, Ansichten speichern"));
    viewButton.onClick = [this] { showViewPanel (true); };
    addAndMakeVisible (viewButton);

    proc.preloadPiano();                                   // damit der Fluegel beim ersten Klick bereit ist
    setSize (W, H);
    setPage (6);
    applyView (viewStyle, false);
    startTimerHz (25);
}

void K55Main::applyView (const SynthStyle& s, bool save)
{
    viewStyle = s;
    s.apply();
    if (save)
    {
        viewStyle.saveTo (*viewSettings);
        viewSettings->saveIfNeeded();
    }
    lnf.refreshColours();
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, K54Colours::gold);
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, K54Colours::gold.withAlpha (0.3f));
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, K54Colours::gold);
    if (viewPanel != nullptr && viewPanel->isVisible()) viewPanel->setStyle (s);
    sendLookAndFeelChange();
    repaint();
}

K55Main::~K55Main()
{
    setLookAndFeel (nullptr);
}

// --------------------------------------------------------------- Bausteine
K55Main::Knob& K55Main::makeKnob (const char* id, const juce::String& caption, bool bipolar)
{
    auto k = std::make_unique<Knob>();
    auto& s = k->slider;
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 66, 15);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.22f, juce::MathConstants<float>::pi * 2.78f, true);
    s.setMouseDragSensitivity (220);
    s.getProperties().set ("bipolar", bipolar);
    s.getProperties().set ("sec", sec);
    addAndMakeVisible (s);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, s);
    s.setParamID (id);
    if (auto* param = proc.apvts.getParameter (id))
        s.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    k->label.setText (caption, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (K54Fonts::text (12.5f));
    addAndMakeVisible (k->label);
    auto& ref = *k;
    knobs[id] = std::move (k);
    return ref;
}

K55Main::Choice& K55Main::makeChoice (const char* id, const juce::String& caption)
{
    auto c = std::make_unique<Choice>();
    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)))
        for (int i = 0; i < param->choices.size(); ++i)
            c->box.addItem (param->choices[i], i + 1);
    c->box.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (c->box);
    c->attachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, c->box);
    c->box.setParamID (id);
    c->label.setText (caption, juce::dontSendNotification);
    c->label.setJustificationType (juce::Justification::centred);
    c->label.setFont (K54Fonts::text (12.5f));
    addAndMakeVisible (c->label);
    auto& ref = *c;
    choices[id] = std::move (c);
    return ref;
}

void K55Main::placeKnob (const char* id, juce::Rectangle<int> cell)
{
    auto& k = knob (id);
    k.label.setBounds (cell.removeFromTop (16));
    k.slider.setBounds (cell);
}

void K55Main::placeChoice (const char* id, juce::Rectangle<int> cell)
{
    auto& c = choice (id);
    c.label.setBounds (cell.removeFromTop (16));
    c.box.setBounds (cell.removeFromTop (40).withSizeKeepingCentre (cell.getWidth(), 28));
}

// --------------------------------------------------------------- Layout
std::vector<ParamView*> K55Main::synthViews() { return { &thumb1, &thumb2, &thumb3, &filterView, &fltEnvView, &ampEnvView }; }

void K55Main::resized()
{
    {
        auto r = juce::Rectangle<int> (398, 18, 428, 32);
        prevButton.setBounds (r.removeFromLeft (32));  r.removeFromLeft (6);
        saveButton.setBounds (r.removeFromRight (92)); r.removeFromRight (6);
        nextButton.setBounds (r.removeFromRight (32)); r.removeFromRight (6);
        presetBox.setBounds (r);
    }
    outMeter.setBounds (858, 17, 148, 38);
    outGain.setBounds (1018, 4, 56, 60);

    {
        int x = 14;
        const std::pair<juce::TextButton*, int> tabs[] { { &startTab, 62 }, { &synthTab, 66 }, { &realTab, 106 }, { &keysTab, 58 }, { &sampleTab, 122 }, { &modTab, 102 }, { &fxTab, 78 }, { &harmTab, 90 } };
        for (auto& [t, w] : tabs) { t->setBounds (x, headerH + 5, w, tabH); x += w + 2; }
        x = W - 14;
        auto right = [&] (juce::Component& c, int w) { c.setBounds (x - w, headerH + 6, w, 26); x -= w + 6; };
        right (sizeBox, 80); right (updateButton, 104); right (viewButton, 74); right (harmButton, 106);
    }
    statusArea = { 330, H - footerH, 240, footerH };
    updatePanel.setBounds (getLocalBounds());
    if (viewPanel != nullptr) viewPanel->setBounds (getLocalBounds());

    const int top = bodyTop;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &modPanel, &harmPanel, &samplePanel, &fxPanel, &keysPanel, &realPanel, &startPanel })
        c->setBounds (14, top, W - 28, bodyH);
    secOsc    = { 14,  top, 474, bodyH };
    secFilter = { 500, top, 232, bodyH };
    secEnv    = { 744, top, 236, bodyH };
    secMod    = { 992, top, 154, bodyH };

    // OSZILLATOREN: Bild | Welle + Tabelle | Position | Lage | Stimmung | Pegel
    {
        auto area = secOsc.reduced (12, 0).withTrimmedTop (36);
        ParamView* th[] { &thumb1, &thumb2, &thumb3 };
        for (int i = 0; i < 3; ++i)
        {
            auto row = area.removeFromTop (oscRowH).withTrimmedBottom (10);
            oscRows[i] = row.removeFromTop (16);
            th[i]->setBounds (row.removeFromLeft (90).withTrimmedBottom (8));
            row.removeFromLeft (8);
            auto col = row.removeFromLeft (112);
            choice (waveIds[i]).label.setBounds ({});
            choice (tableIds[i]).label.setBounds ({});
            choice (waveIds[i]).box.setBounds (col.removeFromTop (34).withTrimmedBottom (1).withTrimmedTop (1));
            col.removeFromTop (6);
            choice (tableIds[i]).box.setBounds (col.removeFromTop (34).withTrimmedBottom (1).withTrimmedTop (1));
            row.removeFromLeft (6);
            row = row.withTop (row.getY() - 6);
            placeKnob (posIds[i], row.removeFromLeft (58));
            placeChoice (octIds[i], row.removeFromLeft (58).reduced (2, 0));
            placeKnob (tuneIds[i], row.removeFromLeft (60));
            placeKnob (levelIds[i], row.removeFromLeft (58));
        }
        auto row = area.removeFromTop (cellH + 8).withTrimmedTop (4);
        const int w7 = row.getWidth() / 7;
        placeKnob (ParamID::pulseWidth, row.removeFromLeft (w7));
        placeKnob (ParamID::drift,      row.removeFromLeft (w7));
        placeKnob (ParamID::subLevel,   row.removeFromLeft (w7));
        placeKnob (ParamID::noiseLevel, row.removeFromLeft (w7));
        placeChoice (ParamID::uniVoices, row.removeFromLeft (w7).reduced (4, 0));
        placeKnob (ParamID::uniDetune,  row.removeFromLeft (w7 + 2));
        placeKnob (ParamID::uniSpread,  row);
    }

    // FILTER
    {
        auto area = secFilter.reduced (12, 0).withTrimmedTop (36);
        auto row = area.removeFromTop (46);
        placeChoice (ParamID::fltModel, row.removeFromLeft (row.getWidth() / 2).withTrimmedRight (4));
        placeChoice (ParamID::fltType, row.withTrimmedLeft (4));
        area.removeFromTop (10);
        filterView.setBounds (area.removeFromTop (108));
        area.removeFromTop (8);
        row = area.removeFromTop (124);
        placeKnob (ParamID::cutoff, row.removeFromLeft (118));
        placeKnob (ParamID::resonance, row.withSizeKeepingCentre (86, 104).translated (0, 10));
        area.removeFromTop (12);
        row = area.removeFromTop (cellH);
        const int w4 = row.getWidth() / 4;
        placeKnob (ParamID::envAmount, row.removeFromLeft (w4 + 6));
        placeKnob (ParamID::drive, row.removeFromLeft (w4 - 4));
        placeKnob (ParamID::keyTrack, row.removeFromLeft (w4 - 4));
        placeKnob (ParamID::velFilter, row);
    }

    // HUELLKURVEN
    {
        auto area = secEnv.reduced (12, 0).withTrimmedTop (36);
        choice (ParamID::envModel).label.setBounds ({});
        choice (ParamID::envModel).box.setBounds (secEnv.getRight() - 12 - 92, secEnv.getY() + 8, 92, 24);
        const int w4 = area.getWidth() / 4;
        auto env = [&] (juce::Rectangle<int>& sub, EnvView& v, const char* a, const char* d, const char* st, const char* rl)
        {
            sub = area.removeFromTop (18);
            v.setBounds (area.removeFromTop (58));
            area.removeFromTop (4);
            auto row = area.removeFromTop (cellH - 6);
            placeKnob (a, row.removeFromLeft (w4)); placeKnob (d, row.removeFromLeft (w4)); placeKnob (st, row.removeFromLeft (w4)); placeKnob (rl, row);
            area.removeFromTop (6);
        };
        env (subFEnv, fltEnvView, ParamID::fltAttack, ParamID::fltDecay, ParamID::fltSustain, ParamID::fltRelease);
        env (subAEnv, ampEnvView, ParamID::ampAttack, ParamID::ampDecay, ParamID::ampSustain, ParamID::ampRelease);
        subOut = area.removeFromTop (18);
        auto row = area.removeFromTop (cellH - 2);
        placeKnob (ParamID::velAmp, row.removeFromLeft (w4));
        placeKnob (ParamID::voiceVar, row.removeFromLeft (w4));
        placeKnob (ParamID::heat, row.removeFromLeft (w4 - 6));
        placeKnob (ParamID::master, row);
    }

    // BEWEGUNG / SPIELWEISE
    {
        auto area = secMod.reduced (10, 0).withTrimmedTop (36);
        const int half = area.getWidth() / 2;
        subLfo = area.removeFromTop (18);
        auto row = area.removeFromTop (cellH + 6);
        placeKnob (ParamID::lfoRate, row.removeFromLeft (half));
        placeChoice (ParamID::lfoWave, row.reduced (1, 0));
        row = area.removeFromTop (cellH + 6);
        placeKnob (ParamID::lfoPitch, row.removeFromLeft (half));
        placeKnob (ParamID::lfoFilter, row);
        area.removeFromTop (14);
        subPlay = area.removeFromTop (18);
        row = area.removeFromTop (cellH + 6);
        placeKnob (ParamID::glide, row.removeFromLeft (half));
        placeChoice (ParamID::voiceMode, row.reduced (1, 0));
        row = area.removeFromTop (cellH + 6);
        placeKnob (ParamID::bendRange, row.removeFromLeft (half));
    }

    const int ky = H - footerH - keyboardH;
    pegel.setBounds (94, ky - pegelH - 3, W - 108, pegelH);
    pitchWheel.setBounds (14, ky - pegelH - 3, 34, keyboardH + pegelH + 3);
    modWheel.setBounds (52, ky - pegelH - 3, 34, keyboardH + pegelH + 3);
    keyboard.setBounds (94, ky, W - 108, keyboardH);
    keyboard.setKeyWidth ((float) (W - 108) / 50.0f);   // 24..108 = 50 weisse Tasten
    keyboard.setLowestVisibleKey (24);
}

// --------------------------------------------------------------- Zeichnen
void K55Main::drawSubtitle (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text)
{
    g.setColour (K54Colours::creamDim);
    g.setFont (K54Fonts::text (13.0f, true));
    g.drawText (text, r, juce::Justification::centredLeft);
}

void K55Main::paint (juce::Graphics& g)
{
    using namespace K54Colours;
    g.fillAll (black);

    // ----- Kopfzeile: Logo | Name | Klang | Pegel | Frank E.
    drawKellerMeter (g, { 14.0f, 12.0f, 40.0f, 40.0f }, cream, gold);
    g.setColour (cream);
    g.setFont (K54Fonts::make (K54Fonts::logo(), 15.0f, 0.1f));
    g.drawText ("KELLER", 60, 17, 100, 32, juce::Justification::centredLeft);
    const int kellerW = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "KELLER");
    g.setColour (gold);
    g.setFont (K54Fonts::make (K54Fonts::monoton(), 28.0f));
    g.drawText ("54", 60 + kellerW + 5, 15, 60, 34, juce::Justification::centredLeft);

    g.setColour (cream);
    g.setFont (K54Fonts::text (25.0f, true));
    g.drawText ("K-54 Synth", juce::Rectangle<int> (222, 8, 170, 32), juce::Justification::centredLeft);
    g.setColour (creamDim);
    g.setFont (K54Fonts::text (13.0f));
    g.drawText ("by Frank E.", juce::Rectangle<int> (223, 38, 170, 16), juce::Justification::centredLeft);

    if (portrait.isValid())
    {
        juce::Graphics::ScopedSaveState ss (g);
        const juce::Rectangle<float> pr ((float) W - 14.0f - 48.0f, 9.0f, 48.0f, 48.0f);
        juce::Path clip; clip.addRoundedRectangle (pr, 8.0f);
        g.reduceClipRegion (clip);
        g.drawImage (portrait, pr, juce::RectanglePlacement::centred | juce::RectanglePlacement::fillDestination);
    }

    if (currentPage == 0)
    {
        drawK55Section (g, secOsc,    "Oszillatoren");
        drawK55Section (g, secFilter, "Filter");
        drawK55Section (g, secEnv,    ParamChoices::u8 ("Hüllkurven"));
        drawK55Section (g, secMod,    "Bewegung");
        drawSubtitle (g, subFEnv, "Filter");
        drawSubtitle (g, subAEnv, ParamChoices::u8 ("Lautstärke"));
        drawSubtitle (g, subOut,  "Ausgang");
        drawSubtitle (g, subLfo,  "LFO");
        drawSubtitle (g, subPlay, "Spielweise");
        for (int i = 0; i < 3; ++i) drawSubtitle (g, oscRows[i], "Oszillator " + juce::String (i + 1));
    }

    // ----- Fusszeile
    auto f = juce::Rectangle<int> (16, H - footerH, W - 32, footerH);
    g.setFont (K54Fonts::text (11.5f));
    g.setColour (creamDim.withAlpha (0.75f));
    g.drawText (ParamChoices::u8 ("Version ") + JucePlugin_VersionString + (pianoLoading ? ParamChoices::u8 ("     Instrumente werden geladen …") : juce::String()), f, juce::Justification::centredLeft);
    g.drawText (juce::String (voices) + (voices == 1 ? " Stimme" : " Stimmen"), statusArea, juce::Justification::centredLeft);
    g.drawText (ParamChoices::u8 ("Flügel: Salamander Grand V3, A. Holm, CC BY 3.0     Weitere: VCSL und VSCO 2 CE, CC0"), f.withTrimmedRight (14), juce::Justification::centredRight);
}

// --------------------------------------------------------------- Drag & Drop (Finder / DAW)
bool K55Main::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (isAudioFile (f) || InstrumentImport::canOpen (juce::File (f))) return true;
    return false;
}

int K55Main::dropTarget (int x, int y) const
{
    if (currentPage == 2 && samplePanel.isOverWavetable ({ x - samplePanel.getX(), y - samplePanel.getY() })) return 2;
    return 1;
}

void K55Main::fileDragMove (const juce::StringArray&, int x, int y)
{
    samplePanel.setDragHighlight (dropTarget (x, y));
}

void K55Main::fileDragExit (const juce::StringArray&)
{
    samplePanel.setDragHighlight (0);
}

void K55Main::filesDropped (const juce::StringArray& files, int x, int y)
{
    samplePanel.setDragHighlight (0);
    for (auto& f : files)
        if (InstrumentImport::canOpen (juce::File (f)))                 // ganzes Instrument
        {
            proc.loadInstrument (juce::File (f), true);
            setPage (7);
            return;
        }
    for (auto& f : files)
        if (isAudioFile (f))
        {
            const bool wt = dropTarget (x, y) == 2;
            samplePanel.loadFile (juce::File (f), wt);
            setPage (2);
            return;
        }
}

// --------------------------------------------------------------- Presets
void K55Main::rebuildPresetMenu()
{
    // uebersichtlich: je Kategorie ein Untermenue
    presetBox.clear (juce::dontSendNotification);
    auto* root = presetBox.getRootMenu();
    const auto& list = getFactoryPresets();
    root->addItem (1, menuName (getFactoryPresets()[0].name));
    root->addSeparator();
    for (int gr = 0; gr < SoundGroups::names().size(); ++gr)
    {
        juce::PopupMenu sub;
        for (int pass = 0; pass < 2; ++pass)                       // neue Klaenge zuerst
            for (size_t i = 1; i < list.size(); ++i)
                if (SoundGroups::groupOf (list[i]) == gr && SoundGroups::playable (list[i], proc) && StartPanel::isNewSound (list[i]) == (pass == 0))
                    sub.addItem ((int) i + 1, SoundGroups::pretty (list[i].name));
        if (sub.getNumItems() > 0) root->addSubMenu (gr == SoundGroups::gOwn ? juce::String ("Mit eigenem Sample") : SoundGroups::names()[gr], sub);
    }

    userPresets = proc.getUserPresets();
    if (! userPresets.isEmpty())
    {
        root->addSeparator();
        juce::PopupMenu mine, sub;
        juce::String lastCat;
        auto flush = [&] { if (lastCat.isNotEmpty()) mine.addSubMenu (lastCat, sub); sub = {}; };
        for (int i = 0; i < userPresets.size(); ++i)
        {
            auto dir = userPresets[i].getParentDirectory();
            const auto cat = dir == K55Processor::getUserPresetFolder() ? juce::String ("User") : dir.getFileName();
            if (cat != lastCat) { flush(); lastCat = cat; }
            sub.addItem (1000 + i, userPresets[i].getFileNameWithoutExtension());
        }
        flush();
        root->addSubMenu (ParamChoices::u8 ("Eigene Klänge"), mine);
    }
    presetBox.setText (menuName (proc.getPresetName()), juce::dontSendNotification);
}

void K55Main::presetSelected()
{
    const int id = presetBox.getSelectedId();
    if (id >= 1000)
    {
        if (juce::isPositiveAndBelow (id - 1000, userPresets.size()))
            proc.loadUserPreset (userPresets[id - 1000]);
    }
    else if (id > 0)
        proc.loadFactoryPreset (id - 1);
}

void K55Main::stepPreset (int delta)
{
    juce::Array<int> ids;
    for (int i = 0; i < presetBox.getNumItems(); ++i) ids.add (presetBox.getItemId (i));
    if (ids.isEmpty()) return;
    int idx = ids.indexOf (presetBox.getSelectedId());
    if (idx < 0)
        for (int i = 0; i < presetBox.getNumItems(); ++i)
            if (presetBox.getItemText (i).equalsIgnoreCase (menuName (proc.getPresetName()))) { idx = i; break; }
    idx = (idx < 0) ? 0 : (idx + delta + ids.size()) % ids.size();
    presetBox.setSelectedId (ids[idx], juce::sendNotificationSync);
}

void K55Main::savePresetDialog()
{
    static const juce::StringArray cats { "Bass", "Lead", "Pad", "Keys", "Pluck", "Brass", "FX", "Sample", "User" };
    auto* w = new juce::AlertWindow ("Klang speichern", ParamChoices::u8 ("Name und Kategorie für deinen Klang:"), juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&lnf);
    // Werks-Klang veraendert? Dann einen eigenen Namen vorschlagen, damit beide auffindbar bleiben
    auto suggestion = SoundGroups::pretty (proc.getPresetName());
    for (auto& f : getFactoryPresets()) if (proc.getPresetName() == f.name) { suggestion << " (eigen)"; break; }
    w->addTextEditor ("name", suggestion);
    w->addComboBox ("cat", cats, "Kategorie");
    w->addButton ("Speichern", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<K55Main> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result != 1 || safe == nullptr) return;
        const auto name = w->getTextEditorContents ("name").trim();
        auto* cb = w->getComboBoxComponent ("cat");
        const auto cat = cb != nullptr ? cb->getText() : juce::String ("User");
        if (name.isEmpty()) return;
        const auto target = K55Processor::getUserPresetFolder().getChildFile (juce::File::createLegalFileName (cat))
                                .getChildFile (juce::File::createLegalFileName (name)).withFileExtension ("k54spreset");
        if (! target.existsAsFile()) { safe->storePreset (name, cat); return; }
        safe->ask (ParamChoices::u8 ("Klang ersetzen?"), "\"" + name + ParamChoices::u8 ("\" gibt es schon. Soll der neue Klang ihn ersetzen?"), "Ersetzen",
                   [safe, name, cat] { if (safe != nullptr) safe->storePreset (name, cat); });
    }), true);
}

void K55Main::ask (const juce::String& title, const juce::String& text, const juce::String& yes, std::function<void()> then)
{
    auto* w = new juce::AlertWindow (title, text, juce::MessageBoxIconType::NoIcon, this);
    w->setLookAndFeel (&lnf);
    w->addButton (yes, 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([then] (int result) { if (result == 1) then(); }), true);
}

void K55Main::storePreset (const juce::String& name, const juce::String& cat)
{
    {
        auto* safe = this;
        if (! proc.saveUserPreset (name, cat))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Klang speichern",
                                                    ParamChoices::u8 ("Der Klang konnte nicht gespeichert werden. Bitte prüfe, ob im Ordner Musik/Keller54 geschrieben werden darf."), "OK", this);
        else
        {
            safe->rebuildPresetMenu();
            startPanel.refreshList();
            for (int i = 0; i < safe->userPresets.size(); ++i)
                if (safe->userPresets[i].getFileNameWithoutExtension() == juce::File::createLegalFileName (name)
                    && safe->userPresets[i].getParentDirectory().getFileName() == juce::File::createLegalFileName (cat))
                    safe->presetBox.setSelectedId (1000 + i, juce::dontSendNotification);
        }
    }
}

/** Rechtsklick auf einen eigenen Klang: umbenennen, loeschen, im Finder zeigen */
void K55Main::ownSoundMenu (const juce::File& file)
{
    juce::Component::SafePointer<K55Main> safe (this);
    juce::PopupMenu m;
    m.setLookAndFeel (&lnf);
    m.addSectionHeader (file.getFileNameWithoutExtension());
    m.addItem (1, "Umbenennen");
    m.addItem (2, ParamChoices::u8 ("Löschen"));
    m.addItem (3, "Ordner zeigen");
    m.showMenuAsync (juce::PopupMenu::Options().withParentComponent (this), [safe, file] (int what)
    {
        if (safe == nullptr) return;
        if (what == 3) file.revealToUser();
        if (what == 2)
            safe->ask (ParamChoices::u8 ("Klang löschen?"), "\"" + file.getFileNameWithoutExtension() + ParamChoices::u8 ("\" kommt in den Papierkorb."), ParamChoices::u8 ("Löschen"),
                       [safe, file] { if (! file.moveToTrash()) return; if (safe != nullptr) { safe->rebuildPresetMenu(); safe->startPanel.refreshList(); } });
        if (what == 1)
        {
            auto* w = new juce::AlertWindow ("Klang umbenennen", "Neuer Name:", juce::MessageBoxIconType::NoIcon, safe.getComponent());
            w->setLookAndFeel (&safe->lnf);
            w->addTextEditor ("name", file.getFileNameWithoutExtension());
            w->addButton ("Umbenennen", 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton ("Abbrechen", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, file] (int ok)
            {
                if (ok != 1 || safe == nullptr) return;
                const auto name = w->getTextEditorContents ("name").trim();
                if (name.isEmpty()) return;
                if (safe->proc.renameUserPreset (file, name)) { safe->rebuildPresetMenu(); safe->startPanel.refreshList(); }
                else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Klang umbenennen", ParamChoices::u8 ("Diesen Namen gibt es schon."), "OK", safe.getComponent());
            }), true);
        }
    });
}

void K55Main::setPage (int page)
{
    currentPage = page;
    synthTab.setToggleState (page == 0, juce::dontSendNotification);
    modTab.setToggleState (page == 1, juce::dontSendNotification);
    sampleTab.setToggleState (page == 2, juce::dontSendNotification);
    fxTab.setToggleState (page == 3, juce::dontSendNotification);
    harmTab.setToggleState (page == 4, juce::dontSendNotification);
    keysTab.setToggleState (page == 5, juce::dontSendNotification);
    startTab.setToggleState (page == 6, juce::dontSendNotification);
    realTab.setToggleState (page == 7, juce::dontSendNotification);
    keysPanel.setVisible (page == 5);
    startPanel.setVisible (page == 6);
    realPanel.setVisible (page == 7);
    for (auto* v : synthViews()) v->setVisible (page == 0);
    harmPanel.setVisible (page == 4);
    for (auto& [id, k] : knobs)   { k->slider.setVisible (page == 0); k->label.setVisible (page == 0); }
    for (auto& [id, c] : choices) { c->box.setVisible (page == 0);    c->label.setVisible (page == 0); }
    modPanel.setVisible (page == 1);
    samplePanel.setVisible (page == 2);
    fxPanel.setVisible (page == 3);
    repaint();
}

void K55Main::timerCallback()
{
    pegel.update();
    if (currentPage == 0) for (auto* v : synthViews()) v->refresh();
    outMeter.setLevels (proc.outPeak[0].exchange (0.0f), proc.outPeak[1].exchange (0.0f));

    pitchWheel.setValue (proc.bendOut.load());
    modWheel.setValue (proc.modOut.load());

    const int v = proc.voicesActive.load();
    const bool pl = proc.isPianoLoading();
    if (v != voices || pl != pianoLoading) { voices = v; pianoLoading = pl; repaint (0, H - footerH, W, footerH); }

    // UPDATE-Knopf: gold, sobald eine neue Version bereitsteht
    {
        const auto st = updater->get();
        const juce::String label = st.updateAvailable ? "Update " + st.latest : juce::String ("Update");
        if (label != lastUpdateLabel)
        {
            lastUpdateLabel = label;
            updateButton.setButtonText (label);
            updateButton.setClickingTogglesState (false);
            updateButton.setToggleState (st.updateAvailable, juce::dontSendNotification);
        }
    }

    // Table / Pos nur aktiv, wenn der Oszillator auf WAVETABLE steht (nur bei Aenderung anfassen)
    for (int i = 0; i < 3; ++i)
    {
        const int w = juce::roundToInt (proc.apvts.getRawParameterValue (waveIds[i])->load());
        const bool emptyNow = w == ParamChoices::wSample && proc.getSample() == nullptr;
        if (w == lastWave[i] && emptyNow == lastEmpty[i]) continue;
        lastWave[i] = w;
        lastEmpty[i] = emptyNow;
        const bool wt = w == ParamChoices::wTable;
        choice (tableIds[i]).box.setEnabled (wt);
        choice (tableIds[i]).box.setAlpha (wt ? 1.0f : 0.35f);
        knob (posIds[i]).slider.setEnabled (wt);
        knob (posIds[i]).slider.setAlpha (wt ? 1.0f : 0.35f);
        const bool smp = w == ParamChoices::wSample;
        const bool empty = smp && proc.getSample() == nullptr;
        choice (waveIds[i]).box.setColour (juce::ComboBox::textColourId, empty ? juce::Colour (0xffE0503A) : K54Colours::cream);
        choice (waveIds[i]).box.setTooltip (empty ? "Noch kein Sound geladen, siehe Reiter Eigene Sounds" : juce::String());
    }

    if ((proc.getSample() != nullptr) != menuHasSample) { menuHasSample = ! menuHasSample; rebuildPresetMenu(); lastPresetVersion = -1; }
    const int pv = proc.presetVersion.load();
    if (pv != lastPresetVersion)
    {
        lastPresetVersion = pv;
        const auto name = menuName (proc.getPresetName());
        int found = 0;
        for (int i = 0; i < presetBox.getNumItems(); ++i)
            if (presetBox.getItemText (i).equalsIgnoreCase (name)) { found = presetBox.getItemId (i); break; }
        if (found != 0) presetBox.setSelectedId (found, juce::dontSendNotification);
        else            presetBox.setText (name, juce::dontSendNotification);
    }
}

// ---------------------------------------------------------------- Fenster (skalierbar)
K55Editor::K55Editor (K55Processor& p) : AudioProcessorEditor (&p), proc (p), main (p)
{
    const float startScale = juce::jlimit (0.7f, 1.6f, proc.uiScale);   // vor setResizeLimits merken
    addAndMakeVisible (main);
    main.onScaleChosen = [this] (float sc) { setSize (juce::roundToInt (K55Main::W * sc), juce::roundToInt (K55Main::H * sc)); };
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (K55Main::W * 0.7f), juce::roundToInt (K55Main::H * 0.7f),
                     juce::roundToInt (K55Main::W * 1.6f), juce::roundToInt (K55Main::H * 1.6f));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) K55Main::W / K55Main::H);
    setSize (juce::roundToInt (K55Main::W * startScale), juce::roundToInt (K55Main::H * startScale));
    ready = true;
    proc.uiScale = startScale;
    // App: JUCE schaltet den Eingang stumm (Rueckkopplung) - dann blieben Aufnahmen leer. Der Eingang geht
    // hier nur mit "Mithoeren" auf den Lautsprecher, deshalb darf er offen sein.
    if (proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone)
        juce::MessageManager::callAsync ([]
        {
            if (auto* h = juce::StandalonePluginHolder::getInstance()) h->getMuteInputValue().setValue (false);
        });
}

void K55Editor::resized()
{
    const float sc = (float) getWidth() / (float) K55Main::W;
    main.setBounds (0, 0, K55Main::W, K55Main::H);
    main.setTransform (juce::AffineTransform::scale (sc));
    if (ready) proc.uiScale = sc;
}
