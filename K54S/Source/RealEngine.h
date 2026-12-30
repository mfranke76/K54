#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <thread>
#include <vector>
#include "BinaryData.h"

// ============================================================================
//  Echte Instrumente (Ebene INSTRUMENTE, ab 2.0)
//    Fluegel: Salamander Grand Piano V3, Alexander Holm, CC BY 3.0 (4 Anschlagstaerken,
//             Daempfer-Geraeusch, Pedal) - Orchester: VSCO 2 CE, CC0
//  Alle Aufnahmen stecken in Resources/instrumente.k54bank (gebaut mit Tools/build_bank.py)
//  und werden erst beim ersten Gebrauch entpackt; alle Instanzen teilen sich den Speicher.
// ============================================================================
struct RealZone
{
    std::vector<int16_t> d;           // verschachtelt, 1 oder 2 Kanaele
    int len = 0, ch = 2, note = 60, layer = 0, loopStart = 0, loopEnd = 0;
    double root = 60.0;               // Tonhoehe der Aufnahme inkl. Feinstimmung
    double sampleRate = 44100.0;
    float gain = 1.0f;

    int length() const noexcept { return len; }
    bool isStereo() const noexcept { return true; }
    float read (int c, double pos) const noexcept
    {
        const int i = (int) pos;
        const float t = (float) (pos - i);
        const int cc = ch == 1 ? 0 : c;
        auto at = [&] (int k) noexcept { return (float) d[(size_t) (juce::jlimit (0, len - 1, k) * ch + cc)]; };
        const float xm1 = at (i - 1), x0 = at (i), x1 = at (i + 1), x2 = at (i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return (((c3 * t + c2) * t + c1) * t + x0) * gain;
    }
};

namespace RealInst
{
    enum Bank { bNone = -1, bGrand = 0, bUpright, bStrings, bPizz, bViolin, bCello, bBass, bHarp, bFlute, bClarinet, bOboe,
                bTrumpet, bHorn, bTrombone, bMarimba, bGlock, bRelease, bPedal, bSteinB, bKawai, bYamahaUp, bKnight, bHarpsi, numBanks };
    inline const char* bankName (int b)
    {
        static const char* n[] { "grand", "upright", "strings", "pizz", "violin", "cello", "bass", "harp", "flute", "clarinet", "oboe",
                                 "trumpet", "horn", "trombone", "marimba", "glock", "release", "pedal",
                                 "steinb", "kawai", "yamahaup", "knight", "harpsi" };
        return n[b];
    }

    struct Info
    {
        const char* name;        // UTF-8
        const char* group;
        int bankA, bankB;        // B: zweite Klangfarbe dazu
        float gainA, gainB;
        bool piano, sustained;   // Pedal/Daempfer-Verhalten; gehalten (Loop) oder ausklingend
        float attack, release;   // Sekunden bei Reglerstellung Mitte
        float bright;            // Grundfarbe in dB (Hoehen)
        int lo, hi;              // sinnvoller Tonumfang (fuer die Anzeige)
    };
    inline const std::vector<Info>& list()
    {
        static const std::vector<Info> l {
            { "Konzertfl\xc3\xbcgel",       "Klavier",     bGrand,   bNone,     1.0f, 0.0f,  true,  false, 0.0f,  0.16f, 0.0f, 21, 108 },
            { "Pop-Fl\xc3\xbcgel",          "Klavier",     bGrand,   bNone,     1.0f, 0.0f,  true,  false, 0.0f,  0.13f, 4.5f, 21, 108 },
            { "Filz-Klavier",               "Klavier",     bGrand,   bNone,     1.0f, 0.0f,  true,  false, 0.0f,  0.22f, -9.0f, 21, 108 },
            { "Altes Klavier",              "Klavier",     bUpright, bNone,     1.0f, 0.0f,  true,  false, 0.0f,  0.14f, 0.0f, 24, 106 },
            { "Klavier + Streicher",        "Klavier",     bGrand,   bStrings,  0.9f, 0.55f, true,  false, 0.0f,  0.20f, 0.0f, 24, 96 },
            { "Streicher",                  "Streicher",   bStrings, bNone,     1.0f, 0.0f,  false, true,  0.03f, 0.35f, 0.0f, 31, 91 },
            { "Pizzicato",                  "Streicher",   bPizz,    bNone,     1.0f, 0.0f,  false, false, 0.0f,  0.80f, 0.0f, 31, 91 },
            { "Violine",                    "Streicher",   bViolin,  bNone,     1.0f, 0.0f,  false, true,  0.01f, 0.18f, 0.0f, 53, 96 },
            { "Celli",                      "Streicher",   bCello,   bNone,     1.0f, 0.0f,  false, true,  0.02f, 0.25f, 0.0f, 31, 80 },
            { "Kontrabass gezupft",         "Bass",        bBass,    bNone,     1.0f, 0.0f,  false, false, 0.0f,  0.12f, 0.0f, 24, 64 },
            { "Harfe",                      "Zupf & Mallet", bHarp,  bNone,     1.0f, 0.0f,  false, false, 0.0f,  1.60f, 0.0f, 24, 103 },
            { "Fl\xc3\xb6te",               "Bl\xc3\xa4ser", bFlute, bNone,     1.0f, 0.0f,  false, true,  0.01f, 0.12f, 0.0f, 58, 98 },
            { "Klarinette",                 "Bl\xc3\xa4ser", bClarinet, bNone,  1.0f, 0.0f,  false, true,  0.01f, 0.10f, 0.0f, 48, 91 },
            { "Oboe",                       "Bl\xc3\xa4ser", bOboe,  bNone,     0.85f, 0.0f, false, true,  0.01f, 0.10f, 0.0f, 56, 90 },
            { "Trompete",                   "Bl\xc3\xa4ser", bTrumpet, bNone,   0.95f, 0.0f, false, true,  0.0f,  0.10f, 0.0f, 51, 86 },
            { "Waldhorn",                   "Bl\xc3\xa4ser", bHorn,  bNone,     1.0f, 0.0f,  false, true,  0.01f, 0.16f, 0.0f, 34, 79 },
            { "Posaune",                    "Bl\xc3\xa4ser", bTrombone, bNone,  0.95f, 0.0f, false, true,  0.0f,  0.12f, 0.0f, 34, 67 },
            { "Bl\xc3\xa4sersatz",          "Bl\xc3\xa4ser", bTrumpet, bTrombone, 0.75f, 0.7f, false, true, 0.0f, 0.12f, 0.0f, 36, 84 },
            { "Orchester",                  "Streicher",   bStrings, bHorn,     0.9f, 0.45f, false, true,  0.03f, 0.40f, 0.0f, 31, 88 },
            { "Marimba",                    "Zupf & Mallet", bMarimba, bNone,   1.0f, 0.0f,  false, false, 0.0f,  0.70f, 0.0f, 36, 98 },
            { "Glockenspiel",               "Zupf & Mallet", bGlock, bNone,     0.7f, 0.0f,  false, false, 0.0f,  1.80f, 0.0f, 72, 108 },
            // ab 2.1 (hinten angehaengt, damit alte Projekte ihr Instrument behalten)
            { "Fl\xc3\xbcgel Steinway B",   "Klavier",     bSteinB,  bNone,     1.0f, 0.0f,  true,  false, 0.0f,  0.16f, 0.0f, 21, 108 },
            { "Fl\xc3\xbcgel Kawai",        "Klavier",     bKawai,   bNone,     1.0f, 0.0f,  true,  false, 0.0f,  0.16f, 0.0f, 21, 108 },
            { "Brillanter Fl\xc3\xbcgel",   "Klavier",     bSteinB,  bNone,     1.0f, 0.0f,  true,  false, 0.0f,  0.15f, 4.0f, 21, 108 },
            { "Klavier Yamaha",             "Klavier",     bYamahaUp, bNone,    1.0f, 0.0f,  true,  false, 0.0f,  0.13f, 0.0f, 24, 100 },
            { "Klavier Knight",             "Klavier",     bKnight,  bNone,     1.0f, 0.0f,  true,  false, 0.0f,  0.13f, 0.0f, 21, 108 },
            { "Cembalo",                    "Klavier",     bHarpsi,  bNone,     1.0f, 0.0f,  false, false, 0.0f,  0.14f, 0.0f, 26, 88 },
            { "Eigenes Instrument",         "Klavier",     bNone,    bNone,     1.0f, 0.0f,  true,  false, 0.0f,  0.16f, 0.0f, 21, 108 },
        };
        return l;
    }
    enum { iGrand = 0, iPop, iFelt, iUpright, iPianoStrings, iStrings, iPizz, iViolin, iCello, iBass, iHarp, iFlute, iClarinet, iOboe,
           iTrumpet, iHorn, iTrombone, iBrass, iOrchestra, iMarimba, iGlock,
           iSteinB, iKawai, iBrilliant, iYamahaUp, iKnight, iHarpsi, iCustom };
    inline juce::String nameOf (int i) { const auto& l = list(); return juce::String (juce::CharPointer_UTF8 (l[(size_t) juce::jlimit (0, (int) l.size() - 1, i)].name)); }
}

// ---------------------------------------------------------------------------
/** Selbst geladenes Instrument (InstrumentImport.h); nach finish() unveraenderlich */
struct CustomInstrument
{
    struct Map { const RealZone* zone = nullptr; int lo = 0, hi = 127, loV = 0, hiV = 127; double root = 60.0; float gain = 1.0f; };
    juce::String name;
    juce::File source;
    std::vector<std::unique_ptr<RealZone>> audio;
    std::vector<Map> maps;
    RealInst::Info info { "Eigenes Instrument", "Klavier", RealInst::bNone, RealInst::bNone, 1.0f, 0.0f, true, false, 0.0f, 0.16f, 0.0f, 21, 108 };
    int numLayers = 1;

    void finish (bool dampers)
    {
        info.piano = dampers;                                    // mit Loops: gehaltener Klang, Loslassen beendet ihn immer
        info.sustained = ! dampers;
        std::vector<int> tops;
        int lo = 127, hi = 0;
        for (auto& m : maps)
        {
            if (std::find (tops.begin(), tops.end(), m.hiV) == tops.end()) tops.push_back (m.hiV);
            lo = juce::jmin (lo, juce::jmax (m.lo, (int) m.root - 6)); hi = juce::jmax (hi, juce::jmin (m.hi, (int) m.root + 6));
        }
        numLayers = juce::jmax (1, (int) tops.size());
        info.lo = juce::jlimit (0, 127, lo); info.hi = juce::jlimit (info.lo, 127, hi);
        // Lautstaerke angleichen: lauteste Aufnahme um C4 so laut wie der Konzertfluegel bei kraeftigem Anschlag
        const Map* ref = nullptr;
        for (auto& m : maps) if (ref == nullptr || std::abs (m.root - 60) + (127 - m.hiV) * 0.5 < std::abs (ref->root - 60) + (127 - ref->hiV) * 0.5) ref = &m;
        if (ref != nullptr)
        {
            const auto& z = *ref->zone; double e = 0.0;
            const int n = juce::jmin (z.len, (int) (0.6 * z.sampleRate));
            for (int i = 0; i < n; ++i) { const double x = z.d[(size_t) (i * z.ch)] * (double) z.gain; e += x * x; }
            const float rms = (float) std::sqrt (e / juce::jmax (1, n)) * ref->gain;
            const float g = juce::jlimit (0.02f, 60.0f, 0.13f / juce::jmax (1.0e-5f, rms));
            for (auto& m : maps) m.gain *= g;
        }
    }
    const Map* find (int note, float vel) const noexcept
    {
        const int v = juce::jlimit (1, 127, juce::roundToInt (vel * 127.0f));
        const Map* best = nullptr; double bestD = 1.0e9;
        for (auto& m : maps)
        {
            if (note < m.lo || note > m.hi) continue;
            const int out = v < m.loV ? m.loV - v : v > m.hiV ? v - m.hiV : 0;
            const double d = out * 10.0 + std::abs (m.root - note);
            if (d < bestD) { bestD = d; best = &m; }
        }
        return best;
    }
};

// ---------------------------------------------------------------------------
class RealBank : private juce::Thread
{
public:
    static constexpr int maxLayers = 4;
    RealBank() : juce::Thread ("K-54 Synth Instrumente") { for (auto& b : banks) for (auto& m : b.map) m.fill (-1); startThread (juce::Thread::Priority::normal); }
    ~RealBank() override { stopThread (8000); }

    /** laedt eine Bank im Hintergrund. Setzt nur eine Marke, darf also auch aus dem Audio-Thread kommen -
        manche Hosts (Audio Unit ohne offenes Fenster) lassen den Message-Thread nicht laufen */
    void ensureLoaded (int bank)
    {
        if (juce::isPositiveAndBelow (bank, (int) RealInst::numBanks) && ! banks[(size_t) bank].wanted.load (std::memory_order_relaxed))
            banks[(size_t) bank].wanted.store (true);
    }
    void ensureInstrument (int inst)
    {
        const auto& in = RealInst::list()[(size_t) juce::jlimit (0, (int) RealInst::list().size() - 1, inst)];
        ensureLoaded (in.bankA);
        ensureLoaded (in.bankB);
        if (in.piano) { ensureLoaded (RealInst::bRelease); ensureLoaded (RealInst::bPedal); }
    }
    bool isReady (int bank) const noexcept { return bank < 0 || banks[(size_t) bank].ready.load (std::memory_order_acquire); }
    bool instrumentReady (int inst) const noexcept
    {
        const auto& in = RealInst::list()[(size_t) juce::jlimit (0, (int) RealInst::list().size() - 1, inst)];
        return isReady (in.bankA) && isReady (in.bankB);
    }
    bool waitFor (int bank, int ms)
    {
        ensureLoaded (bank);
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        while (! isReady (bank) && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (5);
        return isReady (bank);
    }
    bool waitForInstrument (int inst, int ms)
    {
        ensureInstrument (inst);
        const auto& in = RealInst::list()[(size_t) inst];
        bool ok = waitFor (in.bankA, ms) && (in.bankB < 0 || waitFor (in.bankB, ms));
        if (in.piano) ok = waitFor (RealInst::bRelease, ms) && waitFor (RealInst::bPedal, ms) && ok;
        return ok;
    }
    int layers (int bank) const noexcept { return bank < 0 ? 1 : banks[(size_t) bank].numLayers; }
    const RealZone* zone (int bank, int note, int layer) const noexcept
    {
        if (bank < 0 || ! isReady (bank)) return nullptr;
        const auto& b = banks[(size_t) bank];
        const int z = b.map[(size_t) juce::jlimit (0, b.numLayers - 1, layer)][(size_t) juce::jlimit (0, 127, note)];
        return z >= 0 ? &b.zones[(size_t) z] : nullptr;
    }

private:
    struct Bank
    {
        std::vector<RealZone> zones;
        std::array<std::array<int, 128>, maxLayers> map;
        int numLayers = 1;
        std::atomic<bool> wanted { false }, ready { false };
    };

    static void decode (juce::OggVorbisAudioFormat& ogg, const juce::var& z, const char* blob, RealZone& r)
    {
        std::unique_ptr<juce::AudioFormatReader> rd (ogg.createReaderFor (
            new juce::MemoryInputStream (blob + (int) z["o"], (size_t) (int) z["s"], false), true));
        if (rd == nullptr) return;
        r.note = (int) z["n"]; r.layer = (int) z["l"];
        r.root = (double) r.note + (double) z["t"];
        r.gain = (float) (double) z["g"] / 32767.0f;
        r.sampleRate = rd->sampleRate;
        r.len = (int) rd->lengthInSamples;
        r.ch = (int) juce::jlimit (1u, 2u, rd->numChannels);
        r.loopStart = (int) z["ls"]; r.loopEnd = juce::jmin ((int) z["le"], r.len - 1);
        juce::AudioBuffer<float> buf (r.ch, r.len);
        rd->read (&buf, 0, r.len, 0, true, r.ch > 1);
        r.d.resize ((size_t) r.len * (size_t) r.ch);
        for (int c = 0; c < r.ch; ++c)
        {
            const float* src = buf.getReadPointer (c);
            for (int s = 0; s < r.len; ++s)
                r.d[(size_t) (s * r.ch + c)] = (int16_t) juce::jlimit (-32767, 32767, juce::roundToInt (src[s] * 32767.0f));
        }
    }

    void run() override
    {
       #if JUCE_MAC
        // liegt im Bundle: Contents/MacOS/<Programm> -> Contents/Resources/Instrumente
        const auto dir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getSiblingFile ("Resources").getChildFile ("Instrumente");
        juce::MemoryMappedFile f1 (dir.getChildFile ("instrumente.k54bank"), juce::MemoryMappedFile::readOnly),
                               f2 (dir.getChildFile ("klaviere.k54bank"), juce::MemoryMappedFile::readOnly);
        const char* files[] { f1.getSize() > 16 ? static_cast<const char*> (f1.getData()) : nullptr, f2.getSize() > 16 ? static_cast<const char*> (f2.getData()) : nullptr };
       #else
        const char* files[] { BinaryData::instrumente_k54bank, BinaryData::klaviere_k54bank };
       #endif
        struct Source { juce::var info; const char* blob = nullptr; };
        std::array<Source, 2> sources;
        for (int k = 0; k < 2; ++k)
            if (auto* data = files[k])
            {
                const auto headLen = juce::ByteOrder::littleEndianInt (data + 4);
                sources[(size_t) k].info = juce::JSON::parse (juce::String::fromUTF8 (data + 8, (int) headLen));
                sources[(size_t) k].blob = data + 8 + headLen;
            }
        while (! threadShouldExit())
        {
            int todo = -1;
            for (int b = 0; b < RealInst::numBanks && todo < 0; ++b)
                if (banks[(size_t) b].wanted && ! banks[(size_t) b].ready) todo = b;
            if (todo < 0) { wait (30); continue; }
            auto& bank = banks[(size_t) todo];
            std::vector<std::pair<const juce::var*, const char*>> jobs;
            for (auto& src : sources)
                if (auto* list = src.info["zones"].getArray())
                    for (auto& z : *list)
                        if (z["b"].toString() == RealInst::bankName (todo)) jobs.push_back ({ &z, src.blob });
            std::vector<RealZone> done (jobs.size());
            std::atomic<size_t> next { 0 };
            auto work = [&]
            {
                juce::OggVorbisAudioFormat ogg;
                for (size_t j = next++; j < jobs.size() && ! threadShouldExit(); j = next++) decode (ogg, *jobs[j].first, jobs[j].second, done[j]);
            };
            {
                std::vector<std::thread> helpers;                                  // hoechstens 4 Kerne, damit die DAW Luft hat
                const int extra = juce::jlimit (0, 3, juce::jmin (juce::SystemStats::getNumCpus() - 1, (int) jobs.size() - 1));
                for (int t = 0; t < extra; ++t) helpers.emplace_back (work);
                work();
                for (auto& t : helpers) t.join();
            }
            if (threadShouldExit()) return;
            for (auto& zone : done)
            {
                if (zone.len <= 0) continue;
                bank.numLayers = juce::jmax (bank.numLayers, juce::jmin (maxLayers, zone.layer + 1));
                bank.zones.push_back (std::move (zone));
            }
            for (int L = 0; L < maxLayers; ++L)
                for (int n = 0; n < 128; ++n)
                {
                    double best = 1.0e9; int idx = -1;
                    for (int z = 0; z < (int) bank.zones.size(); ++z)
                    {
                        const double d = std::abs (bank.zones[(size_t) z].root - n) + 100.0 * std::abs (bank.zones[(size_t) z].layer - L);
                        if (d < best) { best = d; idx = z; }
                    }
                    bank.map[(size_t) L][(size_t) n] = idx;
                }
            bank.ready.store (true, std::memory_order_release);
        }
    }

    std::array<Bank, RealInst::numBanks> banks;
};

// ---------------------------------------------------------------------------
struct RealParams
{
    bool  on = false;
    int   inst = 0, octave = 0;
    float level = 0.5f, bright = 0.0f, dyn = 0.6f, attack = 0.0f, release = 0.5f, reso = 0.3f, mech = 0.4f, width = 0.6f;
    float bendUp = 2.0f, bendDown = 2.0f;
};

class RealEngine
{
public:
    static constexpr int numVoices = 64;

    explicit RealEngine (RealBank& b) : bank (b) {}

    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        for (auto& v : voices) v = {};
        mono.assign ((size_t) juce::jmax (64, maxBlock), 0.0f);
        bufL.assign (mono.size(), 0.0f);
        bufR.assign (mono.size(), 0.0f);
        for (int k = 0; k < numCombs; ++k)
        {
            const double hz = 440.0 * std::exp2 ((36.0 + k - 69.0) / 12.0);           // C2 .. H2, alle Obertoene darueber schwingen mit
            combs[(size_t) k].buf.assign ((size_t) juce::jmax (8, juce::roundToInt (sr / hz)), 0.0f);
            combs[(size_t) k].pos = 0; combs[(size_t) k].lp = 0.0f;
        }
        resoGain = 0.0f; tiltL = tiltR = 0.0f; pedal = false; vibPhase = 0.0;
        bend = wheel = aftertouch = 0.0f; expression = 1.0f;
        held.fill (false);
        clearWaiting();
    }

    void setParams (const RealParams& q) { p = q; }
    /** nur unter Sperre gegen render() aufrufen (siehe K55Processor::setCustomInstrument) */
    void setCustom (const CustomInstrument* c, bool stillLoading)
    {
        if (c != custom) for (auto& v : voices) if (v.active && v.fromCustom) v.active = false;
        custom = c; customLoading = stillLoading;
    }
    int activeVoices() const noexcept { int c = 0; for (auto& v : voices) c += v.active && ! v.noise ? 1 : 0; return c; }
    void allOff (bool hard)
    {
        for (auto& v : voices) if (v.active) { if (hard) v.active = false; else release (v, 0.08f); }
        held.fill (false);
        pedal = false;
        clearWaiting();
    }

    /** addiert auf L/R */
    void render (float* L, float* R, int total, const juce::MidiBuffer& midi)
    {
        if (! p.on && wasOn) allOff (false);
        wasOn = p.on;
        if (! p.on) clearWaiting();
        else if (numWaiting > 0 && loaded())                          // Aufnahmen sind jetzt da: gehaltene Tasten nachholen
        {
            for (int k = 0; k < 128; ++k)
                if (waiting[(size_t) k] > 0.0f) { const float v = waiting[(size_t) k]; waiting[(size_t) k] = 0.0f; noteOn (k, v); }
            numWaiting = 0;
        }
        bool any = numWaiting > 0;
        for (auto& v : voices) any |= v.active;
        if (! p.on && ! any && resoGain < 1.0e-4f)
        {
            for (const auto meta : midi) controllers (meta.getMessage());     // Rad/Pedal trotzdem mitlesen
            return;
        }
        if ((int) bufL.size() < total) { bufL.resize ((size_t) total); bufR.resize ((size_t) total); mono.resize ((size_t) total); }
        std::fill (bufL.begin(), bufL.begin() + total, 0.0f);
        std::fill (bufR.begin(), bufR.begin() + total, 0.0f);
        int pos = 0;
        for (const auto meta : midi)
        {
            const int at = juce::jlimit (0, total, meta.samplePosition);
            renderRange (pos, at - pos);
            handle (meta.getMessage());
            pos = at;
        }
        renderRange (pos, total - pos);
        finish (L, R, total);
    }

private:
    struct Slot { const RealZone* z = nullptr; double pos = 0.0; float gain = 0.0f; double root = 60.0; };
    struct Voice
    {
        Slot s[2];
        bool active = false, gate = false, piano = false, noise = false, sustained = false, pedalHeld = false, fromCustom = false;
        int note = 0, key = 0;
        float vel = 0.0f, env = 0.0f, atkCoef = 1.0f, relCoef = 0.0f, lpL = 0.0f, lpR = 0.0f, lpCoef = 1.0f, relScale = 1.0f;
        bool attacking = false;
        double played = 0.0;
        juce::uint64 age = 0;
    };

    const RealInst::Info& info() const noexcept { return p.inst == RealInst::iCustom && custom != nullptr ? custom->info : RealInst::list()[(size_t) juce::jlimit (0, (int) RealInst::list().size() - 1, p.inst)]; }

    bool loaded() const noexcept { return p.inst == RealInst::iCustom ? ! customLoading : bank.instrumentReady (p.inst); }
    void clearWaiting() noexcept { waiting.fill (0.0f); numWaiting = 0; }

    void release (Voice& v, float seconds) { v.gate = false; v.attacking = false; v.relCoef = (float) std::exp (-1.0 / (juce::jmax (0.004f, seconds) * 0.33 * sr)); }

    void controllers (const juce::MidiMessage& m)
    {
        if (m.isPitchWheel()) bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        else if (m.isChannelPressure()) aftertouch = (float) m.getChannelPressureValue() / 127.0f;
        else if (m.isController())
        {
            const float x = (float) m.getControllerValue() / 127.0f;
            switch (m.getControllerNumber())
            {
                case 1:  wheel = x; break;
                case 11: expression = x; break;
                case 64: setPedal (m.getControllerValue() >= 64); break;
                case 120: allOff (true); break;
                case 123: allOff (false); break;
                default: break;
            }
        }
    }

    void setPedal (bool down)
    {
        if (down == pedal) return;
        pedal = down;
        if (p.on && info().piano && p.mech > 0.01f)
            startNoise (RealInst::bPedal, (down ? 0 : 2) + (rng.nextBool() ? 1 : 0), 0.9f * p.mech);
        if (! down)
            for (auto& v : voices)
                if (v.active && v.pedalHeld) { v.pedalHeld = false; noteEnds (v); }
    }

    void noteEnds (Voice& v)
    {
        const auto& in = info();
        float secs = in.release * std::pow (6.0f, (p.release - 0.5f) * 2.0f);
        if (v.piano)
        {
            if (v.note >= 90 && p.release > 0.05f) { v.gate = false; return; }          // oberste Saiten haben keine Daempfer
            secs *= juce::jmap ((float) v.note, 21.0f, 90.0f, 1.9f, 0.8f);
            if (p.mech > 0.01f)
            {
                const float left = (float) std::exp (-v.played * 0.5);                     // je laenger gehalten, desto leiser
                startNoise (RealInst::bRelease, v.note, p.mech * (0.5f + 1.1f * v.vel * left));
            }
        }
        release (v, secs);
    }

    void startNoise (int b, int note, float gain)
    {
        if (auto* z = bank.zone (b, note, 0))
        {
            auto& v = freeVoice();
            v = {};
            v.active = v.noise = v.gate = true;
            v.s[0] = { z, 0.0, gain, z->root };
            v.env = 1.0f; v.age = ++stamp; v.note = v.key = -1;
        }
    }

    Voice& freeVoice()
    {
        for (auto& v : voices) if (! v.active) return v;
        Voice* t = &voices[0];
        for (auto& v : voices)
            if ((v.gate ? 1 : 0) < (t->gate ? 1 : 0) || (v.gate == t->gate && v.age < t->age)) t = &v;
        return *t;
    }

    void noteOn (int key, float velIn)
    {
        const auto& in = info();
        if (! loaded())                                               // laedt noch: Taste merken, sie klingt, sobald alles da ist
        {
            if (waiting[(size_t) key] <= 0.0f) ++numWaiting;
            waiting[(size_t) key] = juce::jmax (0.01f, velIn);
            return;
        }
        const int note = key + p.octave * 12;
        if (note < 0 || note > 127) return;
        // gleiche Taste nochmal: alte Stimme klingt schnell ab
        int sounding = 0;
        for (auto& v : voices)
            if (v.active && ! v.noise) { ++sounding; if (v.key == key) { v.pedalHeld = false; release (v, v.piano ? 0.25f : 0.06f); } }
        if (sounding > numVoices - 12)                                         // rechtzeitig Platz schaffen, ohne Knacken
        {
            Voice* old = nullptr;
            for (auto& v : voices) if (v.active && ! v.noise && (old == nullptr || v.age < old->age)) old = &v;
            if (old != nullptr) { old->pedalHeld = false; release (*old, 0.03f); }
        }
        const float vel = juce::jlimit (0.02f, 1.0f, 0.72f + (velIn - 0.72f) * p.dyn / 0.6f);
        auto& v = freeVoice();
        v = {};
        v.note = note; v.key = key; v.vel = vel; v.age = ++stamp;
        v.piano = in.piano; v.sustained = in.sustained;
        v.active = v.gate = true;
        const float detune = 1.0f + (rng.nextFloat() - 0.5f) * 0.02f;
        if (p.inst == RealInst::iCustom)
        {
            v.fromCustom = true;
            if (custom != nullptr)
                if (auto* m = custom->find (note, vel))
                    v.s[0] = { m->zone, 0.0, m->gain * detune * juce::Decibels::decibelsToGain ((vel - 0.92f) * (custom->numLayers > 2 ? 14.0f : 24.0f)), m->root };
            if (v.s[0].z == nullptr) { v = {}; return; }
        }
        const int bk[2] { in.bankA, in.bankB };
        const float gn[2] { in.gainA, in.gainB };
        for (int k = 0; k < 2; ++k)
        {
            if (bk[k] < 0) continue;
            const int nl = bank.layers (bk[k]);
            float g;
            int layer = 0;
            if (nl > 1)
            {
                // Anschlagstaerke waehlt die Aufnahme, dazwischen wird die Lautstaerke angeglichen
                float x = vel;
                if (p.inst == RealInst::iFelt) x = 0.05f + vel * 0.42f;
                static const float edge4[] { 0.30f, 0.58f, 0.84f }, centre4[] { 0.18f, 0.45f, 0.71f, 0.96f };
                static const float edge3[] { 0.36f, 0.72f, 9.0f },  centre3[] { 0.2f, 0.55f, 0.92f, 0.92f };
                static const float edge2[] { 0.60f, 9.0f },         centre2[] { 0.35f, 0.85f };
                const float* e = nl >= 4 ? edge4 : nl == 3 ? edge3 : edge2;
                const float* c = nl >= 4 ? centre4 : nl == 3 ? centre3 : centre2;
                while (layer < nl - 1 && x > e[layer]) ++layer;
                g = juce::Decibels::decibelsToGain ((x - c[layer]) * 18.0f);
                if (p.inst == RealInst::iFelt) g *= 2.6f;
            }
            else
            {
                g = juce::Decibels::decibelsToGain ((vel - 0.8f) * (in.sustained ? 16.0f : 22.0f));
                if (k == 1 && in.piano) g *= 0.8f;
            }
            v.s[k].z = bank.zone (bk[k], note, layer);
            v.s[k].gain = g * gn[k] * detune;
            if (v.s[k].z != nullptr) v.s[k].root = v.s[k].z->root;
        }
        // leiser Anschlag klingt runder (nur bei Instrumenten mit einer Aufnahme je Ton)
        const float bright = (v.fromCustom ? custom->numLayers : bank.layers (in.bankA)) > 1 ? 1.0f : juce::jlimit (0.0f, 1.0f, 0.25f + 0.85f * vel);
        const float fc = juce::jmin (0.45f * (float) sr, 1500.0f * std::pow (14.0f, bright) + 6.0f * 440.0f * std::exp2 (((float) note - 69.0f) / 12.0f));
        v.lpCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * fc / (float) sr);
        const float atk = in.attack * (0.4f + 1.2f * (1.0f - vel)) + p.attack * p.attack * 3.0f;
        v.attacking = atk > 0.0015f;
        v.env = v.attacking ? 0.0f : 1.0f;
        v.atkCoef = v.attacking ? 1.0f - (float) std::exp (-1.0 / (atk * 0.4 * sr)) : 1.0f;
        held[(size_t) key] = true;
    }

    void noteOff (int key)
    {
        held[(size_t) key] = false;
        if (waiting[(size_t) key] > 0.0f) { waiting[(size_t) key] = 0.0f; --numWaiting; }
        for (auto& v : voices)
            if (v.active && v.gate && ! v.noise && v.key == key && ! v.pedalHeld)
            {
                if (pedal) v.pedalHeld = true;
                else       noteEnds (v);
            }
    }

    void handle (const juce::MidiMessage& m)
    {
        if (m.isNoteOn())       { if (p.on) noteOn (m.getNoteNumber(), m.getFloatVelocity()); }
        else if (m.isNoteOff()) noteOff (m.getNoteNumber());
        else                    controllers (m);
    }

    void renderRange (int start, int num)
    {
        while (num > 0)
        {
            const int n = juce::jmin (num, 32);
            vibPhase += 5.3 * n / sr;
            if (vibPhase >= 1.0) vibPhase -= 1.0;
            const float vib = (float) std::sin (juce::MathConstants<double>::twoPi * vibPhase) * juce::jmin (1.0f, wheel + aftertouch) * 0.3f;
            const float bendSemis = bend >= 0.0f ? bend * p.bendUp : bend * p.bendDown;
            float* L = bufL.data() + start;
            float* R = bufR.data() + start;
            for (auto& v : voices)
                if (v.active) renderVoice (v, L, R, n, bendSemis + (v.sustained ? vib : 0.0f));
            start += n; num -= n;
        }
    }

    void renderVoice (Voice& v, float* L, float* R, int n, float modSemis)
    {
        double inc[2] {};
        for (int k = 0; k < 2; ++k)
            if (auto* z = v.s[k].z)
                inc[k] = z->sampleRate / sr * (v.noise ? 1.0 : std::exp2 (((double) v.note + modSemis - v.s[k].root) / 12.0));
        v.played += n / sr;
        for (int s = 0; s < n; ++s)
        {
            float l = 0.0f, r = 0.0f;
            bool alive = false;
            for (int k = 0; k < 2; ++k)
            {
                auto& sl = v.s[k];
                if (sl.z == nullptr) continue;
                const auto& z = *sl.z;
                l += z.read (0, sl.pos) * sl.gain;
                r += (z.ch > 1 ? z.read (1, sl.pos) : z.read (0, sl.pos)) * sl.gain;
                sl.pos += inc[k];
                if (z.loopEnd > z.loopStart) { while (sl.pos >= z.loopEnd) sl.pos -= z.loopEnd - z.loopStart; }
                else if (sl.pos >= z.len - 3) { sl.z = nullptr; continue; }
                alive = true;
            }
            if (v.attacking)
            {
                v.env += (1.05f - v.env) * v.atkCoef;
                if (v.env >= 1.0f) { v.env = 1.0f; v.attacking = false; }
            }
            else if (! v.gate && v.relCoef > 0.0f)
            {
                v.env *= v.relCoef;
                if (v.env < 0.0002f) alive = false;
            }
            v.lpL += (l - v.lpL) * v.lpCoef;
            v.lpR += (r - v.lpR) * v.lpCoef;
            L[s] += v.lpL * v.env;
            R[s] += v.lpR * v.env;
            if (! alive) { v.active = false; return; }
        }
    }

    void finish (float* L, float* R, int n)
    {
        const auto& in = info();
        // ---- mitschwingende Saiten (Pedal): 12 Kammfilter, je Halbton einer
        const float target = in.piano ? p.reso * p.reso * (pedal ? 0.9f : 0.12f) : 0.0f;
        const float smooth = 1.0f - (float) std::exp (-1.0 / (0.06 * sr));
        const bool doReso = target > 1.0e-4f || resoGain > 1.0e-4f;
        const float tiltCoef = 1.0f - (float) std::exp (-juce::MathConstants<double>::twoPi * 1900.0 / sr);
        const float high = juce::Decibels::decibelsToGain (in.bright + p.bright * 11.0f);
        const float g = p.level * juce::jmin (1.0f, expression) * 0.88f;
        const float side = p.width / 0.6f;
        for (int s = 0; s < n; ++s)
        {
            float l = bufL[(size_t) s], r = bufR[(size_t) s];
            if (doReso)
            {
                resoGain += (target - resoGain) * smooth;
                const float x = (l + r) * 0.02f;
                float a = 0.0f, b = 0.0f;
                for (int k = 0; k < numCombs; ++k)
                {
                    auto& c = combs[(size_t) k];
                    const float y = c.buf[(size_t) c.pos];
                    c.lp += (y - c.lp) * 0.45f;
                    c.buf[(size_t) c.pos] = x + c.lp * (pedal ? 0.985f : 0.93f);
                    if (++c.pos >= (int) c.buf.size()) c.pos = 0;
                    (k & 1 ? a : b) += y - x;
                }
                l += (a + 0.4f * b) * resoGain;
                r += (b + 0.4f * a) * resoGain;
            }
            const float m = 0.5f * (l + r), sd = 0.5f * (l - r) * side;
            l = m + sd; r = m - sd;
            tiltL += (l - tiltL) * tiltCoef;
            tiltR += (r - tiltR) * tiltCoef;
            l = tiltL + (l - tiltL) * high;
            r = tiltR + (r - tiltR) * high;
            if (p.inst == RealInst::iPop) { l = std::tanh (l * 1.7f) * 0.72f; r = std::tanh (r * 1.7f) * 0.72f; }
            L[s] += l * g;
            R[s] += r * g;
        }
    }

    RealBank& bank;
    const CustomInstrument* custom = nullptr;
    bool customLoading = false;
    RealParams p;
    double sr = 44100.0, vibPhase = 0.0;
    std::array<Voice, numVoices> voices;
    std::vector<float> bufL, bufR, mono;
    std::array<bool, 128> held {};
    std::array<float, 128> waiting {};                                // Tasten, die waehrend des Ladens gedrueckt wurden
    int numWaiting = 0;
    static constexpr int numCombs = 12;
    struct Comb { std::vector<float> buf; int pos = 0; float lp = 0.0f; };
    std::array<Comb, numCombs> combs;
    float resoGain = 0.0f, tiltL = 0.0f, tiltR = 0.0f;
    float bend = 0.0f, wheel = 0.0f, aftertouch = 0.0f, expression = 1.0f;
    bool pedal = false, wasOn = false;
    juce::uint64 stamp = 0;
    juce::Random rng { 1954 };
};
