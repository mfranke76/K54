#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetTrim.h"

K55Processor::K55Processor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)    // Mikrofon / Interface / Sidechain
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "K55", createParameterLayout())
{
    formats.registerBasicFormats();
    // Startklang: der Konzertfluegel, damit es beim ersten Oeffnen gleich nach etwas klingt
    int first = 0;
    for (size_t i = 0; i < getFactoryPresets().size(); ++i) if (juce::String (getFactoryPresets()[i].name) == "Konzertfluegel") first = (int) i;
    loadFactoryPreset (first);
    startTimerHz (10);
}

K55Processor::~K55Processor()
{
    stopTimer();
    ++customJob;                                         // laufendes Laden abbrechen
    loaderPool.removeAllJobs (true, 3000);
}

bool K55Processor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    for (auto& in : layouts.inputBuses)
        if (! in.isDisabled() && in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return true;
}

void K55Processor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const bool srChanged = std::abs (sampleRate - currentSr) > 1.0 || recBuf.getNumSamples() == 0;
    currentSr = sampleRate;
    readParams();
    engine.setParams (sp);
    engine.prepare (sampleRate, samplesPerBlock);
    readKeysParams();
    keys.setParams (kp);
    keys.prepare (sampleRate, juce::jmax (samplesPerBlock, 4096));
    readRealParams();
    real.setParams (rp);
    real.prepare (sampleRate, juce::jmax (samplesPerBlock, 4096));
    talk.prepare (sampleRate);
    harmonizer.reset();
    reverb.prepare (sampleRate);
    revHp[0] = revHp[1] = 0.0f;
    const int n = juce::jmax (samplesPerBlock, 4096);
    synthBuf.setSize (2, n, false, true, false);
    revBuf.setSize (2, n, false, true, false);
    inputBuf.setSize (2, n, false, true, false);
    if (srChanged && recState.load() == recIdle)
        recBuf.setSize (2, (int) (sampleRate * maxRecSeconds) + 16, false, true, false);
    sourcesDirty = true;
}

// ---------------------------------------------------------------- Parameter
void K55Processor::readParams()
{
    auto f = [this] (const char* id) { return raw (id)->load(); };
    auto i = [this] (const char* id) { return juce::roundToInt (raw (id)->load()); };

    sp.cutoff     = f (ParamID::cutoff);
    sp.resonance  = f (ParamID::resonance);
    sp.envAmount  = f (ParamID::envAmount);
    sp.drive      = f (ParamID::drive);
    sp.ampA       = f (ParamID::ampAttack);
    sp.ampD       = f (ParamID::ampDecay);
    sp.ampS       = f (ParamID::ampSustain);
    sp.ampR       = f (ParamID::ampRelease);
    sp.fltA       = f (ParamID::fltAttack);
    sp.fltD       = f (ParamID::fltDecay);
    sp.fltS       = f (ParamID::fltSustain);
    sp.fltR       = f (ParamID::fltRelease);
    sp.glide      = f (ParamID::glide);
    sp.keyTrack   = f (ParamID::keyTrack);
    sp.velFilter  = f (ParamID::velFilter);
    sp.velAmp     = f (ParamID::velAmp);
    sp.masterGain = juce::Decibels::decibelsToGain (f (ParamID::master));

    const char* w[] { ParamID::osc1Wave, ParamID::osc2Wave, ParamID::osc3Wave };
    const char* o[] { ParamID::osc1Oct, ParamID::osc2Oct, ParamID::osc3Oct };
    const char* t[] { ParamID::osc1Tune, ParamID::osc2Tune, ParamID::osc3Tune };
    const char* l[] { ParamID::osc1Level, ParamID::osc2Level, ParamID::osc3Level };
    const char* tb[] { ParamID::osc1Table, ParamID::osc2Table, ParamID::osc3Table };
    const char* ps[] { ParamID::osc1Pos, ParamID::osc2Pos, ParamID::osc3Pos };
    for (int k = 0; k < 3; ++k)
    {
        sp.wave[k]   = i (w[k]);
        sp.octave[k] = i (o[k]);
        sp.tune[k]   = f (t[k]);
        sp.level[k]  = f (l[k]);
        sp.table[k]  = i (tb[k]);
        sp.pos[k]    = f (ps[k]);
    }
    sp.noise      = f (ParamID::noiseLevel);
    sp.pulseWidth = f (ParamID::pulseWidth);
    sp.lfoRate    = f (ParamID::lfoRate);
    sp.lfoPitch   = f (ParamID::lfoPitch);
    sp.lfoFilter  = f (ParamID::lfoFilter);
    sp.lfoWave    = i (ParamID::lfoWave);
    sp.voiceMode  = i (ParamID::voiceMode);
    sp.bendRange  = f (ParamID::bendRange);
    sp.bendDown   = f (ParamID::bendDown);
    sp.mwVibrato  = f (ParamID::mwVibrato);
    sp.mwCutoff   = f (ParamID::mwCutoff);
    sp.mwPos      = f (ParamID::mwPos);
    sp.atVibrato  = f (ParamID::atVibrato);
    sp.atCutoff   = f (ParamID::atCutoff);
    sp.modA       = f (ParamID::modAttack);
    sp.modD       = f (ParamID::modDecay);
    sp.modS       = f (ParamID::modSustain);
    sp.modR       = f (ParamID::modRelease);
    sp.eco        = i (ParamID::quality) == 1;
    sp.drift      = f (ParamID::drift);

    sp.unison     = ParamChoices::unisonValues[juce::jlimit (0, 5, i (ParamID::uniVoices))];
    sp.uniDetune  = f (ParamID::uniDetune);
    sp.uniSpread  = f (ParamID::uniSpread);
    sp.subLevel   = f (ParamID::subLevel);
    sp.fltType    = i (ParamID::fltType);
    sp.heat       = f (ParamID::heat);
    sp.lfo2Rate   = f (ParamID::lfo2Rate);
    sp.lfo2Wave   = i (ParamID::lfo2Wave);
    for (int k = 0; k < SynthParams::slots; ++k)
    {
        sp.modSrc[k] = juce::roundToInt (apvts.getRawParameterValue (ParamID::modSrc (k))->load());
        sp.modDst[k] = juce::roundToInt (apvts.getRawParameterValue (ParamID::modDst (k))->load());
        sp.modAmt[k] = apvts.getRawParameterValue (ParamID::modAmt (k))->load();
    }
    sp.chorusMix   = f (ParamID::chorusMix);
    sp.chorusRate  = f (ParamID::chorusRate);
    sp.chorusDepth = f (ParamID::chorusDepth);
    sp.delayMix    = f (ParamID::delayMix);
    sp.delayBeats  = ParamChoices::delayBeats[juce::jlimit (0, 11, i (ParamID::delayTime))];
    sp.delayFb     = f (ParamID::delayFb);

    sp.smpRoot      = i (ParamID::smpRoot);
    sp.smpStart     = f (ParamID::smpStart);
    sp.smpEnd       = f (ParamID::smpEnd);
    sp.smpLoop      = i (ParamID::smpLoop);
    sp.smpLoopStart = f (ParamID::smpLoopStart);
    sp.smpKeyTrack  = f (ParamID::smpKeyTrack) > 0.5f;
    sp.smpOneShot   = f (ParamID::smpOneShot) > 0.5f;
    sp.smpGain      = juce::Decibels::decibelsToGain (f (ParamID::smpGain), -60.0f);
    sp.layerOn      = f (ParamID::synthOn) > 0.5f;
    sp.fltModel     = i (ParamID::fltModel);
    sp.envModel     = i (ParamID::envModel);
    sp.voiceVar     = f (ParamID::voiceVar);
}

void K55Processor::readRealParams()
{
    auto f = [this] (const char* id) { return raw (id)->load(); };
    rp.on      = f (ParamID::realOn) > 0.5f;
    rp.inst    = juce::jlimit (0, (int) RealInst::list().size() - 1, juce::roundToInt (f (ParamID::realInst)));
    rp.octave  = juce::roundToInt (f (ParamID::realOct)) - 2;
    rp.level   = juce::Decibels::decibelsToGain (f (ParamID::realLevel), -60.0f);
    rp.bright  = f (ParamID::realBright);
    rp.dyn     = f (ParamID::realDyn);
    rp.attack  = f (ParamID::realAttack);
    rp.release = f (ParamID::realRelease);
    rp.reso    = f (ParamID::realReso);
    rp.mech    = f (ParamID::realMech);
    rp.width   = f (ParamID::realWidth);
    rp.bendUp  = f (ParamID::bendRange);
    rp.bendDown= f (ParamID::bendDown);
}

/** Laedt nur, was gebraucht wird (spart Speicher und Startzeit) */
void K55Processor::ensureInstruments()
{
    bool loading = false;
    for (auto* id : { ParamID::osc1Wave, ParamID::osc2Wave, ParamID::osc3Wave })
        if (juce::roundToInt (raw (id)->load()) == ParamChoices::wPiano)
        {
            realBank->ensureLoaded (RealInst::bGrand);
            loading |= ! realBank->isReady (RealInst::bGrand);
        }
    if (raw (ParamID::realOn)->load() > 0.5f)
    {
        const int inst = juce::jlimit (0, (int) RealInst::list().size() - 1, juce::roundToInt (raw (ParamID::realInst)->load()));
        realBank->ensureInstrument (inst);
        loading |= ! realBank->instrumentReady (inst);
    }
    if (instrumentLoading.load() && raw (ParamID::realOn)->load() > 0.5f && juce::roundToInt (raw (ParamID::realInst)->load()) == RealInst::iCustom) loading = true;
    loadingNow = loading;
}

juce::File K55Processor::getInstrumentFolder() { return getSampleFolder().getSiblingFile ("K-54 Synth Instrumente"); }

void K55Processor::setCustomInstrument (std::shared_ptr<CustomInstrument> next, bool stillLoading)
{
    std::shared_ptr<CustomInstrument> old;
    {
        const juce::SpinLock::ScopedLockType sl (customLock);
        old = customInst;                                // Freigabe erst nach der Sperre
        customInst = std::move (next);
        real.setCustom (customInst.get(), stillLoading);
    }
}

juce::String K55Processor::getInstrumentName() const { const juce::ScopedLock sl (sourceTextLock); return instrumentName; }
juce::String K55Processor::getInstrumentMessage() const { const juce::ScopedLock sl (sourceTextLock); return instrumentMessage; }

/** laedt im Hintergrund; Tasten, die waehrenddessen gedrueckt werden, klingen danach */
void K55Processor::loadInstrument (const juce::File& source, bool selectIt)
{
    const int job = ++customJob;
    { const juce::ScopedLock sl (sourceTextLock); instrumentPath = source.getFullPathName(); instrumentMessage = {}; instrumentName = source.getFileNameWithoutExtension(); }
    instrumentProgress = 0.0f;
    instrumentLoading = true;
    setCustomInstrument (nullptr, true);
    if (selectIt)
    {
        auto set = [this] (const char* id, float v) { if (auto* q = apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        set (ParamID::synthOn, 0.0f); set (ParamID::keysOn, 0.0f); set (ParamID::realOn, 1.0f);
        set (ParamID::realInst, (float) RealInst::iCustom); set (ParamID::realOct, 2.0f);
        presetTrim = 0.0f;
        presetName = getInstrumentName();
    }
    ++presetVersion;
    loaderPool.addJob ([this, job, source]
    {
        juce::String err;
        auto inst = InstrumentImport::load (source, getInstrumentFolder(), err, [this, job] { return customJob.load() != job; }, instrumentProgress, detectNote);
        if (customJob.load() != job) return;
        { const juce::ScopedLock sl (sourceTextLock); instrumentMessage = err; if (inst != nullptr) instrumentName = inst->name; else instrumentName = {}; }
        setCustomInstrument (inst, false);
        instrumentLoading = false;
        ++presetVersion;
    });
}

void K55Processor::readKeysParams()
{
    auto f = [this] (const char* id) { return raw (id)->load(); };
    auto i = [this] (const char* id) { return juce::roundToInt (raw (id)->load()); };
    kp.on      = f (ParamID::keysOn) > 0.5f;
    kp.model   = juce::jlimit (0, ParamChoices::numKeysModels - 1, i (ParamID::keysModel));
    kp.variant = juce::jlimit (0, ParamChoices::keysVariantNames (kp.model).size() - 1, i (ParamID::keysVariant));
    kp.level   = juce::Decibels::decibelsToGain (f (ParamID::keysLevel), -60.0f);
    kp.octave  = i (ParamID::keysOct) - 2;
    kp.tone    = f (ParamID::keysTone);
    kp.decay   = f (ParamID::keysDecay);
    kp.a       = f (ParamID::keysA);
    kp.b       = f (ParamID::keysB);
    kp.vel     = f (ParamID::keysVel);
    kp.drive   = f (ParamID::keysDrive);
    kp.fx      = i (ParamID::keysFx);
    kp.fxAmt   = f (ParamID::keysFxAmt);
    kp.fxRate  = f (ParamID::keysFxRate);
    kp.wheel   = i (ParamID::keysWheel);
    kp.bendUp  = f (ParamID::bendRange);
    kp.bendDown= f (ParamID::bendDown);
}

// ---------------------------------------------------------------- Audio
void K55Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    midiLearn.process (midi);                      // zugewiesene Hardware-Regler (MIDI-Learn)
    keyboardState.processNextMidiBuffer (midi, 0, n, true);
    // Bildschirm-Wheels wie echte Wheels einspeisen
    if (uiBendDirty.exchange (false))
        midi.addEvent (juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, juce::roundToInt ((uiBend.load() + 1.0f) * 8192.0f))), 0);
    if (uiModDirty.exchange (false))
        midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, juce::jlimit (0, 127, juce::roundToInt (uiMod.load() * 127.0f))), 0);

    // Harmonizer: aus einer Taste wird ein Akkord
    {
        Harmonizer::Settings hs;
        auto on = [this] (const char* id) { return raw (id)->load() > 0.5f; };
        hs.on      = on (ParamID::harmOn);
        hs.key     = juce::roundToInt (raw (ParamID::harmKey)->load());
        hs.scale   = juce::roundToInt (raw (ParamID::harmScale)->load());
        hs.voicing = juce::roundToInt (raw (ParamID::harmVoicing)->load());
        hs.third = on (ParamID::harm3); hs.fifth = on (ParamID::harm5); hs.seventh = on (ParamID::harm7);
        hs.ninth = on (ParamID::harm9); hs.octUp = on (ParamID::harmOctUp); hs.octDown = on (ParamID::harmOctDn);
        hs.level = raw (ParamID::harmLevel)->load();
        harmonizer.process (midi, hs);
    }

    // ---- 1) Audio-Eingang sichern, bevor der Synth den Puffer ueberschreibt
    const int numIn = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels());
    if (inputBuf.getNumSamples() < n) inputBuf.setSize (2, n, false, false, true);
    if (synthBuf.getNumSamples() < n) synthBuf.setSize (2, n, false, false, true);
    if (revBuf.getNumSamples() < n)   revBuf.setSize (2, n, false, false, true);
    inputBuf.clear (0, n);
    if (numIn > 0)
    {
        const int mode = juce::roundToInt (raw (ParamID::inMode)->load());
        const float g  = juce::Decibels::decibelsToGain (raw (ParamID::inGain)->load());
        const float* i0 = buffer.getReadPointer (0);
        const float* i1 = buffer.getReadPointer (numIn > 1 ? 1 : 0);
        float* l = inputBuf.getWritePointer (0);
        float* r = inputBuf.getWritePointer (1);
        for (int s = 0; s < n; ++s)
        {
            float a, b;
            switch (mode)
            {
                case 1:  a = b = i0[s]; break;
                case 2:  a = b = i1[s]; break;
                case 3:  a = b = 0.5f * (i0[s] + i1[s]); break;
                default: a = i0[s]; b = i1[s]; break;
            }
            l[s] = a * g;
            r[s] = b * g;
        }
    }
    float inPk = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
    {
        const float pk = numIn > 0 ? inputBuf.getMagnitude (ch, 0, n) : 0.0f;
        inPk = juce::jmax (inPk, pk);
        inPeak[ch].store (juce::jmax (pk, inPeak[ch].load()));
    }

    // ---- 2) Aufnahme
    {
        int st = recState.load();
        if (st == recStopping) { recState = recFinished; st = recFinished; }
        if (st == recArmed && inPk > 0.03f) { recState = recRunning; st = recRunning; }   // Auto-Start bei Signal (~ -30 dB)
        if (st == recRunning && recBuf.getNumSamples() > 0)
        {
            const int pos = recPos.load();
            const int todo = juce::jmin (n, recBuf.getNumSamples() - pos);
            for (int ch = 0; ch < 2; ++ch)
                recBuf.copyFrom (ch, pos, inputBuf, ch, 0, todo);
            recPos = pos + todo;
            if (todo < n) recState = recFinished;
        }
    }

    // ---- 3) neue Samples / Wavetables vom Message-Thread uebernehmen
    if (sourcesDirty.load())
    {
        const juce::SpinLock::ScopedTryLockType tl (sourceLock);
        if (tl.isLocked())
        {
            audioSample = pendingSample;     // alte Objekte haelt der ReleasePool -> keine Freigabe hier
            audioWT = pendingWT;
            sourcesDirty = false;
        }
    }
    SourceSet src;
    for (int k = 0; k < ParamChoices::numTables; ++k)
        src.tables[k] = k < (int) factory->tables.size() ? factory->tables[(size_t) k].get() : nullptr;
    src.tables[ParamChoices::userTable] = audioWT != nullptr ? audioWT.get() : factory->tables[0].get();
    src.sample = audioSample.get();
    src.piano = &realBank.get();
    ensureInstruments();                              // nur Marken setzen, geladen wird im eigenen Thread
    if (isNonRealtime())                              // beim Export darf nichts fehlen: kurz auf die Aufnahmen warten
    {
        for (int w = 0; w < (instrumentLoading.load() ? 12000 : 1500) && loadingNow.load(); ++w) { juce::Thread::sleep (10); ensureInstruments(); }
    }

    readParams();
    engine.setParams (sp);
    engine.setSources (src);
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                engine.setTempo (*bpm);

    // ---- 4) Synth
    juce::AudioBuffer<float> synthView (synthBuf.getArrayOfWritePointers(), 2, n);
    engine.render (synthView, midi);

    // ---- 4a) Talkbox auf der Synth-Ebene
    talk.process (synthView.getWritePointer (0), synthView.getWritePointer (1), n, raw (ParamID::talkMix)->load(),
                  juce::roundToInt (raw (ParamID::talkSrc)->load()), raw (ParamID::talkShift)->load(), raw (ParamID::talkRate)->load(),
                  engine.getModWheel(), keys.getAftertouch());

    // ---- 4b) KEYS-Ebene (Clav, Tine, Orgeln, FM, Harp) dazu
    readKeysParams();
    keys.setParams (kp);
    keys.render (synthView.getWritePointer (0), synthView.getWritePointer (1), n, midi);

    // ---- 4c) Echte Instrumente (Fluegel, Streicher, Blaeser ...) dazu
    readRealParams();
    real.setParams (rp);
    {
        const juce::SpinLock::ScopedTryLockType sl (customLock);          // nur waehrend das eigene Instrument getauscht wird kurz belegt
        if (sl.isLocked()) real.render (synthView.getWritePointer (0), synthView.getWritePointer (1), n, midi);
    }
    voicesActive = engine.activeVoices() + keys.activeVoices() + real.activeVoices();
    bendOut = engine.getBend();
    modOut = engine.getModWheel();

    // ---- 5) Hall (Send mit Hochpass, damit der Bass sauber bleibt)
    const float send = raw (ParamID::revSend)->load();
    if (send > 0.0001f)
    {
        juce::AudioBuffer<float> rv (revBuf.getArrayOfWritePointers(), 2, n);
        const float a = std::exp (-juce::MathConstants<float>::twoPi * 150.0f / (float) currentSr);
        for (int ch = 0; ch < 2; ++ch)
        {
            rv.clear (ch, 0, n);
            rv.addFrom (ch, 0, synthView, ch, 0, n, send);
            auto* d = rv.getWritePointer (ch);
            float lp = revHp[ch];
            for (int s = 0; s < n; ++s) { lp = d[s] + (lp - d[s]) * a; d[s] -= lp; }
            revHp[ch] = lp;
        }
        const float rs = raw (ParamID::revSize)->load(), rd = raw (ParamID::revDamp)->load();
        if (rs != revSizeNow || rd != revDampNow) { revSizeNow = rs; revDampNow = rd; reverb.set (rs, rd); }
        reverb.process (rv.getWritePointer (0), rv.getWritePointer (1), n);
        const float ret = raw (ParamID::revLevel)->load();
        for (int ch = 0; ch < 2; ++ch) synthView.addFrom (ch, 0, rv, ch, 0, n, ret);
    }

    // ---- 5a) Lautheits-Angleich des Werks-Klangs
    {
        const float t = juce::Decibels::decibelsToGain (presetTrim.load());
        if (t != 1.0f || trimNow != 1.0f)
            for (int ch = 0; ch < 2; ++ch) synthView.applyGainRamp (ch, 0, n, trimNow, t);
        trimNow = t;
    }

    // ---- 5b) Browser-Vorhoeren
    if (previewDirty.load())
    {
        const juce::SpinLock::ScopedTryLockType tl (sourceLock);
        if (tl.isLocked()) { audioPreview = pendingPreview; previewPos = 0.0; previewDirty = false; }
    }
    if (audioPreview != nullptr)
    {
        const auto& pv = *audioPreview;
        const double inc = pv.sampleRate / currentSr;
        const double end = (double) pv.length() - 3.0;
        auto* L = synthView.getWritePointer (0);
        auto* R = synthView.getWritePointer (1);
        for (int s = 0; s < n && previewPos < end; ++s)
        {
            const float g = previewPos > end - 256.0 ? (float) ((end - previewPos) / 256.0) * 0.8f : 0.8f;
            L[s] += pv.read (0, previewPos) * g;
            R[s] += pv.read (1, previewPos) * g;
            previewPos += inc;
        }
        if (previewPos >= end) { audioPreview.reset(); previewPlaying = false; }   // Pool haelt eine Kopie -> keine Freigabe hier
    }

    // ---- 6) Mithoeren des Eingangs
    if (numIn > 0 && raw (ParamID::inMonitor)->load() > 0.5f)
        for (int ch = 0; ch < 2; ++ch) synthView.addFrom (ch, 0, inputBuf, ch, 0, n);

    // ---- 7) Ausgang: Gain, weiche Begrenzung, Pegel
    const float og = juce::Decibels::decibelsToGain (raw (ParamID::outGain)->load());
    buffer.clear();
    const int outCh = getTotalNumOutputChannels();
    for (int ch = 0; ch < 2; ++ch)
    {
        auto* d = synthView.getWritePointer (ch);
        float pk = 0.0f;
        for (int s = 0; s < n; ++s)
        {
            float x = d[s] * og;
            const float ax = std::abs (x);
            if (ax > 0.95f) x = std::copysign (0.95f + 0.05f * std::tanh ((ax - 0.95f) * 20.0f), x);
            d[s] = x;
            pk = juce::jmax (pk, ax);                       // vor dem Begrenzer: Anzeige zeigt echte Uebersteuerung
        }
        outPeak[ch].store (juce::jmax (pk, outPeak[ch].load()));
    }
    {
        const float* l = synthView.getReadPointer (0); const float* r = synthView.getReadPointer (1);
        int w = scopePos.load (std::memory_order_relaxed);
        for (int k = 0; k < n; ++k) { scope[(size_t) w].store (0.5f * (l[k] + r[k]), std::memory_order_relaxed); w = (w + 1) & (scopeSize - 1); }
        scopePos.store (w);
    }
    if (outCh == 1)
    {
        buffer.addFrom  (0, 0, synthView, 0, 0, n, 0.5f);
        buffer.addFrom  (0, 0, synthView, 1, 0, n, 0.5f);
    }
    else
        for (int ch = 0; ch < juce::jmin (2, outCh); ++ch)
            buffer.copyFrom (ch, 0, synthView, ch, 0, n);
}

// ---------------------------------------------------------------- Samples / Wavetables
void K55Processor::publishSources()
{
    pool.add (sample);
    pool.add (userWT);
    {
        const juce::SpinLock::ScopedLockType sl (sourceLock);
        pendingSample = sample;
        pendingWT = userWT;
    }
    sourcesDirty = true;
    ++sourceVersion;
}

double K55Processor::detectNote (const juce::AudioBuffer<float>& audio, double sampleRate)
{
    // lautestes Stueck suchen, dann normierte Autokorrelation (45 Hz .. 1,6 kHz)
    const int len = audio.getNumSamples(), win = (int) (sampleRate * 0.09), maxLag = (int) (sampleRate / 45.0), minLag = (int) (sampleRate / 1600.0);
    if (len < win + maxLag + 8) return -1.0;
    std::vector<float> m ((size_t) len, 0.0f);
    for (int c = 0; c < audio.getNumChannels(); ++c)
        for (int s = 0; s < len; ++s) m[(size_t) s] += audio.getSample (c, s);
    int at = 0; double top = 0.0;
    const int step = juce::jmax (256, win / 4);
    for (int s = 0; s + win + maxLag < len; s += step)
    {
        double e = 0.0;
        for (int i = 0; i < win; i += 4) e += (double) m[(size_t) (s + i)] * m[(size_t) (s + i)];
        if (e > top) { top = e; at = s; }
    }
    if (top < 1.0e-6) return -1.0;
    at = juce::jmin (len - win - maxLag - 2, at + (int) (sampleRate * 0.04));             // Anschlag ueberspringen
    std::vector<double> notes;
    for (int k = 0; k < 3; ++k)
    {
        const int from = juce::jmin (len - win - maxLag - 2, at + k * win / 2);
        if (from < 0) return -1.0;
        std::vector<double> r ((size_t) maxLag + 2, 0.0);
        double best = 0.0;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double xy = 0, xx = 1.0e-9, yy = 1.0e-9;
            for (int i = 0; i < win; i += 2)
            {
                const double x = m[(size_t) (from + i)], y = m[(size_t) (from + i + lag)];
                xy += x * y; xx += x * x; yy += y * y;
            }
            r[(size_t) lag] = xy / std::sqrt (xx * yy);
            best = juce::jmax (best, r[(size_t) lag]);
        }
        if (best < 0.82) return -1.0;                                                      // Geraeusch, Drums, Akkord
        // erstes klares Maximum nach dem ersten Nulldurchgang (keine Oktavfehler)
        int lag = minLag;
        while (lag < maxLag && r[(size_t) lag] > 0.5 * best) ++lag;
        for (; lag < maxLag; ++lag)
            if (r[(size_t) lag] > 0.9 * best && r[(size_t) lag] >= r[(size_t) lag - 1] && r[(size_t) lag] >= r[(size_t) lag + 1]) break;
        if (lag >= maxLag) return -1.0;
        const double a = r[(size_t) lag - 1], b = r[(size_t) lag], c = r[(size_t) lag + 1];
        const double d = juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / (a - 2.0 * b + c - 1.0e-12));
        notes.push_back (69.0 + 12.0 * std::log2 (sampleRate / (lag + d) / 440.0));
    }
    std::sort (notes.begin(), notes.end());
    return notes[2] - notes[0] < 0.8 ? notes[1] : -1.0;
}

/** nach Laden/Aufnehmen: Grundton setzen und einen Oszillator auf das Sample stellen, damit es sofort spielt */
void K55Processor::makeSamplePlayable()
{
    if (sample == nullptr) return;
    const double note = detectNote (sample->audio, sample->sampleRate);
    lastDetected = (float) note;
    if (note > 0.0) setParam (ParamID::smpRoot, (float) juce::jlimit (0, 127, juce::roundToInt (note)));
    setParam (ParamID::smpStart, 0.0f);
    setParam (ParamID::smpEnd, 1.0f);
    for (auto* id : { ParamID::osc1Wave, ParamID::osc2Wave, ParamID::osc3Wave })
        if (juce::roundToInt (raw (id)->load()) == ParamChoices::wSample && raw (ParamID::synthOn)->load() > 0.5f) return;   // spielt schon
    // sauberer Ausgangspunkt: nur das Sample, Filter offen
    for (auto& [id, v] : std::initializer_list<std::pair<const char*, float>> {
             { ParamID::synthOn, 1.0f }, { ParamID::keysOn, 0.0f }, { ParamID::realOn, 0.0f },
             { ParamID::osc1Wave, (float) ParamChoices::wSample }, { ParamID::osc1Oct, 2.0f }, { ParamID::osc1Tune, 0.0f }, { ParamID::osc1Level, 0.9f },
             { ParamID::osc2Level, 0.0f }, { ParamID::osc3Level, 0.0f }, { ParamID::noiseLevel, 0.0f }, { ParamID::subLevel, 0.0f },
             { ParamID::cutoff, 20000.0f }, { ParamID::resonance, 0.0f }, { ParamID::envAmount, 0.0f }, { ParamID::drive, 0.0f }, { ParamID::drift, 0.0f },
             { ParamID::uniVoices, 0.0f }, { ParamID::voiceMode, 2.0f }, { ParamID::ampAttack, 0.002f }, { ParamID::ampSustain, 1.0f }, { ParamID::ampRelease, 0.15f } })
        setParam (id, v);
    presetTrim = 0.0f;
    presetName = "Eigener Sound";
    ++presetVersion;
}

bool K55Processor::importSample (const juce::File& f, juce::String& error)
{
    if (! loadSampleFile (f, error)) return false;
    makeSamplePlayable();
    return true;
}

bool K55Processor::loadSampleFile (const juce::File& f, juce::String& error)
{
    auto s = SampleData::load (f, formats, error);
    if (s == nullptr) return false;
    sample = s;
    missingSample = {};
    undoStack.clear();
    redoStack.clear();
    editFile = juce::File();
    publishSources();
    return true;
}

bool K55Processor::loadWavetableFile (const juce::File& f, juce::String& error)
{
    auto s = SampleData::load (f, formats, error);
    if (s == nullptr) return false;
    auto wt = Wavetable::fromAudio (s->audio, s->name);
    if (wt == nullptr) { error = juce::String::fromUTF8 ("Daraus lässt sich keine Wavetable bauen."); return false; }
    userWT = wt;
    userWTFile = f;
    userWTFromSample = false;
    publishSources();
    return true;
}

void K55Processor::sampleToWavetable()
{
    if (sample == nullptr) return;
    if (auto wt = Wavetable::fromAudio (sample->audio, sample->name))
    {
        userWT = wt;
        userWTFile = sample->file;
        userWTFromSample = true;
        publishSources();
    }
}

void K55Processor::previewFile (const juce::File& f)
{
    const int gen = ++previewGen;
    previewPlaying = true;
    loaderPool.addJob ([this, f, gen]
    {
        juce::String err;
        auto s = SampleData::load (f, formats, err, 30.0);     // hoechstens 30 s vorhoeren
        if (gen != previewGen.load()) return;
        if (s == nullptr) { previewPlaying = false; return; }
        pool.add (s);
        {
            const juce::SpinLock::ScopedLockType sl (sourceLock);
            pendingPreview = s;
        }
        previewDirty = true;
    });
}

void K55Processor::stopPreview()
{
    ++previewGen;
    {
        const juce::SpinLock::ScopedLockType sl (sourceLock);
        pendingPreview.reset();
    }
    previewDirty = true;
    previewPlaying = false;
}

void K55Processor::clearSample()
{
    sample.reset();
    undoStack.clear();
    redoStack.clear();
    editFile = juce::File();
    publishSources();
}

// ---------------------------------------------------------------- Sample-Editor
namespace
{
    /** naechster Nulldurchgang (Kanal 0) im Umkreis von ~4 ms – Schnitte knacken dann nicht */
    int nearestZeroCrossing (const juce::AudioBuffer<float>& a, int pos, double sr)
    {
        const int len = a.getNumSamples();
        if (pos <= 0 || pos >= len) return juce::jlimit (0, len, pos);
        const float* d = a.getReadPointer (0);
        const int range = juce::jmax (8, (int) (sr * 0.004));
        for (int k = 0; k <= range; ++k)
        {
            for (int sgn : { -1, 1 })
            {
                const int i = pos + sgn * k;
                if (i <= 0 || i >= len) continue;
                if ((d[i - 1] <= 0.0f && d[i] >= 0.0f) || (d[i - 1] >= 0.0f && d[i] <= 0.0f)) return i;
            }
        }
        return pos;
    }

    void ramp (juce::AudioBuffer<float>& a, int start, int num, float from, float to)
    {
        start = juce::jlimit (0, a.getNumSamples(), start);
        num = juce::jlimit (0, a.getNumSamples() - start, num);
        if (num > 0)
            for (int ch = 0; ch < a.getNumChannels(); ++ch)
                a.applyGainRamp (ch, start, num, from, to);
    }
}

bool K55Processor::isEditFile (const juce::File& f)
{
    return f.getParentDirectory() == getSampleFolder() && f.getFileNameWithoutExtension().contains ("(bearbeitet)");
}

bool K55Processor::writeWavFile (const juce::File& f, const juce::AudioBuffer<float>& audio, double sr)
{
    f.getParentDirectory().createDirectory();
    juce::TemporaryFile tmp (f);
    {
        std::unique_ptr<juce::FileOutputStream> os (tmp.getFile().createOutputStream());
        if (os == nullptr) return false;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, (unsigned) audio.getNumChannels(), 24, {}, 0));
        if (w == nullptr) return false;
        os.release();
        if (! w->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples())) return false;
    }
    return tmp.overwriteTargetFileWithTemporary();
}

bool K55Processor::editSample (SampleEdit op, double selA, double selB)
{
    if (sample == nullptr || sample->length() < 32) return false;
    const auto& src = sample->audio;
    const int len = src.getNumSamples(), chs = src.getNumChannels();
    const double sr = sample->sampleRate;
    if (selA > selB) std::swap (selA, selB);
    int a = juce::jlimit (0, len, (int) std::llround (selA * len));
    int b = juce::jlimit (0, len, (int) std::llround (selB * len));
    const bool hasSel = b - a >= 16;
    if (editNeedsSelection (op) && ! hasSel) return false;
    if (! hasSel) { a = 0; b = len; }                        // Normalisieren / Umkehren: ganzes Sample

    const int fade = juce::jmax (8, (int) (sr * 0.0015));    // 1,5 ms gegen Knacken
    auto s = std::make_shared<SampleData>();
    s->sampleRate = sr;
    bool resetMarkers = false;

    switch (op)
    {
        case SampleEdit::trim:
        {
            a = nearestZeroCrossing (src, a, sr);
            b = juce::jmax (a + 16, nearestZeroCrossing (src, b, sr));
            b = juce::jmin (b, len);
            s->audio.setSize (chs, b - a);
            for (int ch = 0; ch < chs; ++ch) s->audio.copyFrom (ch, 0, src, ch, a, b - a);
            ramp (s->audio, 0, juce::jmin (fade, (b - a) / 4), 0.0f, 1.0f);
            ramp (s->audio, s->audio.getNumSamples() - juce::jmin (fade, (b - a) / 4), juce::jmin (fade, (b - a) / 4), 1.0f, 0.0f);
            resetMarkers = true;
            break;
        }
        case SampleEdit::cut:
        {
            a = nearestZeroCrossing (src, a, sr);
            b = juce::jmax (a, nearestZeroCrossing (src, b, sr));
            const int rest = len - (b - a);
            if (rest < 32) return false;                      // alles loeschen = LEEREN
            s->audio.setSize (chs, rest);
            for (int ch = 0; ch < chs; ++ch)
            {
                if (a > 0)       s->audio.copyFrom (ch, 0, src, ch, 0, a);
                if (len - b > 0) s->audio.copyFrom (ch, a, src, ch, b, len - b);
            }
            const int f = juce::jmin (fade, a, len - b);
            if (f > 0) { ramp (s->audio, a - f, f, 1.0f, 0.0f); ramp (s->audio, a, f, 0.0f, 1.0f); }
            resetMarkers = true;
            break;
        }
        default:
        {
            s->audio.makeCopyOf (src);
            const int n = b - a;
            if (op == SampleEdit::silence)
            {
                const int f = juce::jmin (fade, n / 4);
                ramp (s->audio, a, f, 1.0f, 0.0f);
                for (int ch = 0; ch < chs; ++ch) s->audio.clear (ch, a + f, n - 2 * f);
                ramp (s->audio, b - f, f, 0.0f, 1.0f);
            }
            else if (op == SampleEdit::fadeIn)   ramp (s->audio, a, n, 0.0f, 1.0f);
            else if (op == SampleEdit::fadeOut)  ramp (s->audio, a, n, 1.0f, 0.0f);
            else if (op == SampleEdit::normalize)
            {
                float pk = 0.0f;
                for (int ch = 0; ch < chs; ++ch) pk = juce::jmax (pk, src.getMagnitude (ch, a, n));
                if (pk < 1.0e-5f) return false;
                const float g = juce::Decibels::decibelsToGain (-0.3f) / pk;
                for (int ch = 0; ch < chs; ++ch) s->audio.applyGain (ch, a, n, g);
            }
            else if (op == SampleEdit::reverse)
            {
                for (int ch = 0; ch < chs; ++ch)
                {
                    auto* d = s->audio.getWritePointer (ch, a);
                    std::reverse (d, d + n);
                }
                if (hasSel)
                {
                    const int f = juce::jmin (fade, n / 4);
                    ramp (s->audio, a, f, 0.0f, 1.0f);
                    ramp (s->audio, b - f, f, 1.0f, 0.0f);
                }
                else resetMarkers = false;
            }
            break;
        }
    }

    // Bearbeitete Fassung als eigene WAV-Datei (das Original bleibt unangetastet)
    if (isEditFile (sample->file))
        editFile = sample->file;
    else if (editFile == juce::File())
        editFile = getSampleFolder().getChildFile (juce::File::createLegalFileName (sample->name + " (bearbeitet)") + ".wav").getNonexistentSibling (false);
    s->file = editFile;
    s->name = editFile.getFileNameWithoutExtension();

    undoStack.push_back (sample);
    if (undoStack.size() > maxUndo) undoStack.erase (undoStack.begin());
    redoStack.clear();
    applyEditedSample (s, resetMarkers);
    return true;
}

void K55Processor::applyEditedSample (std::shared_ptr<SampleData> s, bool resetMarkers)
{
    if (s->peaks.empty()) s->buildPeaks();
    if (isEditFile (s->file)) writeWavFile (s->file, s->audio, s->sampleRate);
    sample = s;
    if (resetMarkers)
    {
        setParam (ParamID::smpStart, 0.0f);
        setParam (ParamID::smpEnd, 1.0f);
        setParam (ParamID::smpLoopStart, 0.0f);
    }
    ++editVersion;
    publishSources();
}

bool K55Processor::undoSampleEdit()
{
    if (undoStack.empty() || sample == nullptr) return false;
    auto prev = undoStack.back();
    undoStack.pop_back();
    redoStack.push_back (sample);
    applyEditedSample (prev, prev->length() != sample->length());
    return true;
}

bool K55Processor::redoSampleEdit()
{
    if (redoStack.empty() || sample == nullptr) return false;
    auto next = redoStack.back();
    redoStack.pop_back();
    undoStack.push_back (sample);
    applyEditedSample (next, next->length() != sample->length());
    return true;
}

const Wavetable* K55Processor::getTableForDisplay (int index) const
{
    if (index == ParamChoices::userTable)
        return userWT != nullptr ? userWT.get() : factory->tables[0].get();
    if (juce::isPositiveAndBelow (index, (int) factory->tables.size()))
        return factory->tables[(size_t) index].get();
    return nullptr;
}

// ---------------------------------------------------------------- Aufnahme
void K55Processor::startRecording()
{
    if (recBuf.getNumSamples() == 0) return;
    recPos = 0;
    recState = raw (ParamID::inAuto)->load() > 0.5f ? recArmed : recRunning;
}

void K55Processor::stopRecording()
{
    int expected = recArmed;
    if (recState.compare_exchange_strong (expected, recIdle)) return;     // noch nichts aufgenommen
    expected = recRunning;
    if (recState.compare_exchange_strong (expected, recStopping))
        stopRequestedAt = juce::Time::getMillisecondCounter();
}

void K55Processor::timerCallback()
{
    ensureInstruments();
    // Falls der Host gerade kein Audio rechnet, beendet der Message-Thread die Aufnahme selbst
    if (recState.load() == recStopping && juce::Time::getMillisecondCounter() - stopRequestedAt > 600)
    {
        int expected = recStopping;
        recState.compare_exchange_strong (expected, recFinished);
    }
    if (recState.load() == recFinished)
        finishRecording();
}

void K55Processor::finishRecording()
{
    const int len = recPos.load();
    recState = recIdle;
    if (len < (int) (currentSr * 0.05)) return;           // kuerzer als 50 ms: verwerfen

    auto s = std::make_shared<SampleData>();
    s->audio.setSize (2, len);
    for (int ch = 0; ch < 2; ++ch) s->audio.copyFrom (ch, 0, recBuf, ch, 0, len);
    const float pk = s->audio.getMagnitude (0, len);
    if (pk > 0.0001f) s->audio.applyGain (0.89f / pk);    // auf -1 dB normalisieren
    // Mono-Eingang? -> als Mono speichern
    bool same = true;
    for (int i = 0; i < len && same; i += 64) same = std::abs (s->audio.getSample (0, i) - s->audio.getSample (1, i)) < 1.0e-6f;
    if (same) s->audio.setSize (1, len, true);
    s->sampleRate = currentSr;
    s->name = "Aufnahme " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");

    // als WAV sichern, damit Projekt und Presets das Sample wiederfinden
    auto folder = getSampleFolder();
    folder.createDirectory();
    auto file = folder.getChildFile (s->name + ".wav");
    writeWavFile (file, s->audio, currentSr);
    s->file = file;
    s->buildPeaks();
    sample = s;
    undoStack.clear();
    redoStack.clear();
    editFile = juce::File();
    publishSources();
    makeSamplePlayable();
}

// ---------------------------------------------------------------- Presets
int K55Processor::getNumPrograms() { return (int) getFactoryPresets().size(); }

void K55Processor::setCurrentProgram (int index)
{
    if (juce::isPositiveAndBelow (index, getNumPrograms())) loadFactoryPreset (index);
}

const juce::String K55Processor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, getNumPrograms())) return getFactoryPresets()[(size_t) index].name;
    return {};
}

void K55Processor::setParam (const juce::String& id, float plainValue)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
}

void K55Processor::resetToDefaults()
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (! ParamID::isGlobalParam (rp->getParameterID()))
                rp->setValueNotifyingHost (rp->getDefaultValue());
}

void K55Processor::loadFactoryPreset (int index)
{
    const auto& list = getFactoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) list.size())) return;
    const auto& preset = list[(size_t) index];
    resetToDefaults();
    // Die analogen Werks-Klaenge aus 1.x laufen auf den neuen Filtern und Huellkurven (eigene Presets und Projekte bleiben, wie sie sind)
    {
        const juce::String cat (preset.category), nm (preset.name);
        if (cat == "Vintage Mono" || cat == "Analog Poly" || cat == "Poly Legenden")
        {
            setParam (ParamID::envModel, 1.0f);
            setParam (ParamID::voiceVar, cat == "Vintage Mono" ? 0.15f : 0.7f);
            setParam (ParamID::fltModel, nm.contains ("Acid") ? 3.0f : (nm.contains ("Bite") || nm.contains ("Screamer")) ? 4.0f
                                       : (nm.contains ("Pad") || nm.contains ("Strings") || nm.startsWith ("Eight")) ? 2.0f : 1.0f);
        }
    }
    for (const auto& [id, value] : preset.values)
        setParam (id, value);
    presetTrim = presetTrimFor (preset.name);
    ensureInstruments();
    currentProgram = index;
    presetName = preset.name;
    ++presetVersion;
}

juce::File K55Processor::getUserPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Keller54").getChildFile ("K-54 S Presets");
}

juce::File K55Processor::getSampleFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Keller54").getChildFile ("K-54 S Samples");
}

juce::Array<juce::File> K55Processor::getUserPresets() const
{
    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, true, "*.k54spreset");
    struct Cmp
    {
        static int compareElements (const juce::File& a, const juce::File& b)
        {
            const int c = a.getParentDirectory().getFileName().compareIgnoreCase (b.getParentDirectory().getFileName());
            return c != 0 ? c : a.getFileName().compareIgnoreCase (b.getFileName());
        }
    } cmp;
    files.sort (cmp);
    return files;
}

void K55Processor::writeSourceInfo (juce::ValueTree& tree) const
{
    tree.setProperty ("samplePath", sample != nullptr ? sample->file.getFullPathName() : juce::String(), nullptr);
    tree.setProperty ("wtPath", userWT != nullptr ? userWTFile.getFullPathName() : juce::String(), nullptr);
    tree.setProperty ("wtFromSample", userWTFromSample, nullptr);
    tree.setProperty ("cleanKeys", 1, nullptr);
    { const juce::ScopedLock sl (sourceTextLock); if (instrumentPath.isNotEmpty()) tree.setProperty ("instPath", instrumentPath, nullptr); }
}

void K55Processor::restoreSources (const juce::ValueTree& tree)
{
    juce::String err;
    const auto storedPath = tree.getProperty ("samplePath", "").toString();
    juce::File sf (storedPath);
    missingSample = {};
    if (tree.hasProperty ("samplePath"))
    {
        if (storedPath.isNotEmpty() && ! sf.existsAsFile())            // Projekt von einem anderen Rechner: im eigenen Sample-Ordner suchen
        {
            const auto fileName = storedPath.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
            sf = getSampleFolder().getChildFile (fileName);
            if (! sf.existsAsFile()) { missingSample = fileName; sample.reset(); }
        }
        if (tree.getProperty ("samplePath", "").toString().isEmpty()) sample.reset();
        else if (sf.existsAsFile() && (sample == nullptr || sample->file != sf)) loadSampleFile (sf, err);
    }
    const auto instPath = tree.getProperty ("instPath", "").toString();
    juce::String currentInst;
    { const juce::ScopedLock sl (sourceTextLock); currentInst = instrumentPath; }
    if (instPath.isNotEmpty() && (instPath != currentInst || (customInst == nullptr && ! instrumentLoading.load())))
    {
        juce::File f (instPath);
        if (! f.exists())                                              // anderer Rechner: im eigenen Instrumente-Ordner suchen
        {
            const auto n = instPath.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
            f = getInstrumentFolder().getChildFile (n);
            if (! f.exists()) f = getInstrumentFolder().getChildFile (n.upToLastOccurrenceOf (".", false, false));
        }
        if (f.exists()) loadInstrument (f, false);
        else
        {
            const juce::ScopedLock sl (sourceTextLock);
            instrumentPath = instPath; instrumentName = {};
            instrumentMessage = ParamChoices::u8 ("Instrument nicht gefunden: ") + instPath.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false);
        }
    }
    const juce::File wf (tree.getProperty ("wtPath", "").toString());
    if (wf.existsAsFile() && (userWT == nullptr || userWTFile != wf))
    {
        if ((bool) tree.getProperty ("wtFromSample", false) && sample != nullptr && sample->file == wf) sampleToWavetable();
        else loadWavetableFile (wf, err);
    }
    publishSources();
}

bool K55Processor::saveUserPreset (const juce::String& name, const juce::String& category)
{
    auto folder = getUserPresetFolder().getChildFile (juce::File::createLegalFileName (category.isEmpty() ? "User" : category));
    if (! folder.createDirectory()) return false;
    auto state = apvts.copyState();
    state.setProperty ("presetName", name, nullptr);
    state.setProperty ("presetTrim", presetTrim.load(), nullptr);
    writeSourceInfo (state);
    if (auto xml = state.createXml())
    {
        auto file = folder.getChildFile (juce::File::createLegalFileName (name)).withFileExtension ("k54spreset");
        if (xml->writeTo (file))
        {
            presetName = name;
            ++presetVersion;
            return true;
        }
    }
    return false;
}

bool K55Processor::renameUserPreset (const juce::File& file, const juce::String& newName)
{
    const auto target = file.getSiblingFile (juce::File::createLegalFileName (newName)).withFileExtension ("k54spreset");
    if (target == file) return true;
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || (target.existsAsFile() && ! target.getFileName().equalsIgnoreCase (file.getFileName()))) return false;
    const auto oldName = xml->getStringAttribute ("presetName");
    xml->setAttribute ("presetName", newName);
    if (! xml->writeTo (file) || ! file.moveFileTo (target)) return false;
    if (presetName == oldName) { presetName = newName; ++presetVersion; }
    return true;
}

bool K55Processor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    auto tree = juce::ValueTree::fromXml (*xml);
    resetToDefaults();
    for (const auto& child : tree)
        if (child.hasType ("PARAM") && ! ParamID::isGlobalParam (child["id"].toString()))
            if (auto* p = apvts.getParameter (child["id"].toString()))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) child["value"]));
    if (! tree.hasProperty ("cleanKeys"))                        // vor 2.1.1 war das Tasten- und Pedalgeraeusch ab Werk an
        if (auto* p = apvts.getParameter (ParamID::realMech)) p->setValueNotifyingHost (0.0f);
    restoreSources (tree);
    presetTrim = (float) tree.getProperty ("presetTrim", 0.0f);
    presetName = tree.getProperty ("presetName", file.getFileNameWithoutExtension()).toString();
    ++presetVersion;
    return true;
}

// ---------------------------------------------------------------- Zustand im Projekt
void K55Processor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("presetTrim", presetTrim.load(), nullptr);
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("uiScale", uiScale, nullptr);
    writeSourceInfo (state);
    state.appendChild (midiLearn.toValueTree(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void K55Processor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            presetName = tree.getProperty ("presetName", "").toString();
            presetTrim = (float) tree.getProperty ("presetTrim", 0.0f);       // Projekte aus 1.x: 0 dB, also unveraendert
            currentProgram = (int) tree.getProperty ("program", 0);
            uiScale = juce::jlimit (0.7f, 1.6f, (float) tree.getProperty ("uiScale", 1.0f));
            // MIDI-Zuweisungen aus dem Projekt (fehlen sie, bleiben die Standard-Zuweisungen)
            auto learn = tree.getChildWithName ("MIDILEARN");
            if (learn.isValid())
            {
                auto copyLearn = learn.createCopy();
                tree.removeChild (learn, nullptr);
                if (juce::MessageManager::getInstance()->isThisTheMessageThread())
                    midiLearn.fromValueTree (copyLearn, false);
                else
                    juce::MessageManager::callAsync ([safe = juce::WeakReference<K55Processor> (this), copyLearn]
                    {
                        if (auto* p = safe.get()) p->midiLearn.fromValueTree (copyLearn, false);
                    });
            }
            if (! tree.hasProperty ("cleanKeys"))                // vor 2.1.1 war das Tasten- und Pedalgeraeusch ab Werk an
                if (auto mech = tree.getChildWithProperty ("id", ParamID::realMech); mech.isValid()) mech.setProperty ("value", 0.0f, nullptr);
            apvts.replaceState (tree);
            auto copy = tree.createCopy();
            if (juce::MessageManager::getInstance()->isThisTheMessageThread())
                restoreSources (copy);
            else
                juce::MessageManager::callAsync ([safe = juce::WeakReference<K55Processor> (this), copy]
                {
                    if (auto* p = safe.get()) p->restoreSources (copy);
                });
            ++presetVersion;
        }
}

juce::AudioProcessorEditor* K55Processor::createEditor() { return new K55Editor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new K55Processor(); }
