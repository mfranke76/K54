#pragma once
#include <map>
#include <memory>
#include <set>
#include "RealEngine.h"

// ============================================================================
//  Eigene Instrumente laden (ab 2.1): SFZ, Decent Sampler (.dspreset/.dslibrary),
//  ZIP oder ein Ordner mit Aufnahmen, deren Dateinamen den Ton nennen (C#3, 060 ...).
//  Damit laesst sich zum Beispiel ein selbst geladener Schimmel-Fluegel spielen.
// ============================================================================
class InstrumentImport
{
public:
    struct Region
    {
        juce::File file;
        int lo = 0, hi = 127, root = -1, loV = 1, hiV = 127, loopStart = 0, loopEnd = 0;
        double tune = 0.0;            // Halbtoene
        float volume = 0.0f;          // dB
    };

    static bool canOpen (const juce::File& f)
    {
        return f.isDirectory() || f.hasFileExtension ("sfz;dspreset;dslibrary;zip");
    }

    /** laeuft im Hintergrund-Thread; cancelled() bricht ab */
    static std::shared_ptr<CustomInstrument> load (juce::File source, const juce::File& unpackFolder, juce::String& error,
                                                   const std::function<bool()>& cancelled, std::atomic<float>& progress,
                                                   const std::function<double (const juce::AudioBuffer<float>&, double)>& detect)
    {
        progress = 0.0f;
        const auto original = source;
        if (source.hasFileExtension ("dslibrary;zip"))
        {
            source = unpack (source, unpackFolder, error, cancelled);
            if (source == juce::File()) return {};
        }
        if (source.isDirectory())
        {
            if (auto f = findDefinition (source); f != juce::File()) source = f;
        }
        std::vector<Region> regions;
        if (source.isDirectory())                          fromFolder (source, regions);
        else if (source.hasFileExtension ("sfz"))          fromSfz (source, regions);
        else if (source.hasFileExtension ("dspreset"))     fromDecent (source, regions);
        else { error = u ("Dieses Format kann ich nicht lesen. Es gehen SFZ, Decent Sampler, ZIP und Ordner mit WAV-Dateien."); return {}; }
        if (regions.empty())
        {
            error = containsKontakt (source) ? u ("Das ist ein Kontakt-Instrument, das nur Kontakt selbst öffnen kann. Nimm die SFZ- oder Decent-Sampler-Fassung.")
                                             : u ("Keine spielbaren Aufnahmen gefunden. In den Dateinamen muss der Ton stehen, zum Beispiel C3.");
            return {};
        }

        auto inst = std::make_shared<CustomInstrument>();
        inst->source = original;
        inst->name = (source.isDirectory() ? source.getFileName() : source.getFileNameWithoutExtension()).replaceCharacter ('_', ' ').trim();

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (source.isDirectory()) fixOctave (regions, fm, detect);
        // ---- Groesse abschaetzen; grosse Pakete werden ausgeduennt, damit der Speicher reicht
        std::map<juce::String, std::pair<juce::int64, double>> lengths;
        int missing = 0;
        for (auto& r : regions)
        {
            const auto key = r.file.getFullPathName();
            if (lengths.count (key)) continue;
            if (cancelled()) return {};
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (r.file));
            if (rd == nullptr || rd->lengthInSamples < 64) { lengths[key] = { 0, 44100.0 }; ++missing; }
            else lengths[key] = { rd->lengthInSamples * juce::jmin (2u, rd->numChannels), rd->sampleRate };
        }
        regions.erase (std::remove_if (regions.begin(), regions.end(), [&] (const Region& r) { return lengths[r.file.getFullPathName()].first == 0; }), regions.end());
        if (regions.empty()) { error = u ("Die Tonaufnahmen zu diesem Instrument fehlen oder sind beschädigt."); return {}; }
        double maxSecs = 30.0;
        auto bytes = [&]
        {
            std::set<juce::String> seen; double b = 0.0;
            for (auto& r : regions)
                if (seen.insert (r.file.getFullPathName()).second)
                {
                    const auto& l = lengths[r.file.getFullPathName()];
                    b += 2.0 * juce::jmin ((double) l.first, maxSecs * l.second * 2.0);
                }
            return b;
        };
        const double budget = 700.0e6;
        while (bytes() > budget)
        {
            if (maxSecs > 13.0)          maxSecs -= 5.0;
            else if (thinLayers (regions)) {}
            else if (maxSecs > 3.0)      maxSecs -= 2.0;
            else break;
        }

        // ---- laden (jede Datei nur einmal)
        std::map<juce::String, int> index;
        bool anyLoop = false;
        int done = 0;
        for (auto& r : regions)
        {
            if (cancelled()) return {};
            const auto key = r.file.getFullPathName();
            if (! index.count (key))
            {
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (r.file));
                auto z = std::make_unique<RealZone>();
                if (rd == nullptr || ! readZone (*rd, *z, maxSecs, r)) continue;
                index[key] = (int) inst->audio.size();
                inst->audio.push_back (std::move (z));
            }
            CustomInstrument::Map m;
            auto& z = *inst->audio[(size_t) index[key]];
            m.zone = &z;
            m.lo = r.lo; m.hi = r.hi; m.loV = r.loV; m.hiV = r.hiV;
            m.root = (double) (r.root >= 0 ? r.root : 60) - r.tune;
            m.gain = juce::Decibels::decibelsToGain (juce::jlimit (-40.0f, 24.0f, r.volume));
            anyLoop |= z.loopEnd > z.loopStart;
            inst->maps.push_back (m);
            progress = (float) ++done / (float) regions.size();
        }
        if (inst->maps.empty()) { error = u ("Die Aufnahmen konnten nicht gelesen werden."); return {}; }
        inst->finish (! anyLoop);
        juce::ignoreUnused (missing);
        return inst;
    }

    /** Ton aus dem Dateinamen: "Piano_C#3_v2.wav", "Eb4", "060-..."; -1 = keiner */
    static int noteFromName (const juce::String& nameIn)
    {
        const auto name = nameIn.replace (juce::String::fromUTF8 ("\xe2\x99\xaf"), "#");
        const auto isSep = [] (juce::juce_wchar c) { return ! juce::CharacterFunctions::isLetterOrDigit (c); };
        int found = -1;
        for (int i = 0; i < name.length(); ++i)
        {
            if (i > 0 && ! isSep (name[i - 1])) continue;
            const auto c = juce::CharacterFunctions::toUpperCase (name[i]);
            static const int pc[] { 9, 11, 0, 2, 4, 5, 7 };
            if (c < 'A' || c > 'G') continue;
            int k = i + 1, semi = pc[c - 'A'];
            if (name[k] == '#' || ((name[k] == 's' || name[k] == 'S') && (juce::CharacterFunctions::isDigit (name[k + 1]) || name[k + 1] == '-'))) { ++semi; ++k; }
            else if (name[k] == 'b' && (juce::CharacterFunctions::isDigit (name[k + 1]) || name[k + 1] == '-')) { --semi; ++k; }
            const bool neg = name[k] == '-' && juce::CharacterFunctions::isDigit (name[k + 1]);
            if (neg) ++k;
            if (! juce::CharacterFunctions::isDigit (name[k])) continue;
            const int octave = (name[k] - '0') * (neg ? -1 : 1);
            if (juce::CharacterFunctions::isLetterOrDigit (name[k + 1])) continue;
            found = semi + (octave + 1) * 12;                               // C4 = 60; Verschiebung wird spaeter geprueft
        }
        if (found >= 0) return found;
        for (auto& t : juce::StringArray::fromTokens (name, "_- .()[]", ""))      // MIDI-Nummer mit 2-3 Ziffern
            if (t.length() >= 2 && t.length() <= 3 && t.containsOnly ("0123456789") && t.getIntValue() >= 12 && t.getIntValue() <= 120) return t.getIntValue();
        return -1;
    }

private:
    static juce::String u (const char* s) { return juce::String::fromUTF8 (s); }

    static juce::File unpack (const juce::File& zipFile, const juce::File& folder, juce::String& error, const std::function<bool()>& cancelled)
    {
        const auto target = folder.getChildFile (juce::File::createLegalFileName (zipFile.getFileNameWithoutExtension()));
        const auto okMark = target.getChildFile (".fertig");
        if (okMark.existsAsFile() && okMark.loadFileAsString() == juce::String (zipFile.getSize())) return target;
        juce::ZipFile zip (zipFile);
        if (zip.getNumEntries() == 0) { error = u ("Das Archiv ist leer oder beschädigt."); return {}; }
        juce::int64 total = 0;
        for (int i = 0; i < zip.getNumEntries(); ++i) total += zip.getEntry (i)->uncompressedSize;
        if (! target.createDirectory()) { error = u ("Der Ordner Musik/Keller54 lässt sich nicht beschreiben."); return {}; }
        if (target.getBytesFreeOnVolume() < total + 200000000) { error = u ("Zum Entpacken ist zu wenig Platz auf der Festplatte."); return {}; }
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            if (cancelled()) return {};
            const auto name = zip.getEntry (i)->filename.replaceCharacter ('\\', '/');
            if (name.startsWith ("__MACOSX") || name.endsWith ("/")) continue;
            if (! target.getChildFile (name).isAChildOf (target)) continue;          // kein Pfad aus dem Zielordner heraus
            if (zip.uncompressEntry (i, target, true).failed()) { error = u ("Das Archiv lässt sich nicht entpacken."); return {}; }
        }
        okMark.replaceWithText (juce::String (zipFile.getSize()));
        return target;
    }

    static juce::File findDefinition (const juce::File& dir)
    {
        for (auto* ext : { "*.sfz", "*.dspreset" })
        {
            auto l = dir.findChildFiles (juce::File::findFiles, true, ext);
            l.removeIf ([] (const juce::File& f) { return f.getFileName().startsWith ("."); });
            // die groesste Beschreibung ist fast immer die Vollversion
            juce::File best;
            for (auto& f : l) if (best == juce::File() || f.getSize() > best.getSize()) best = f;
            if (best != juce::File()) return best;
        }
        return {};
    }
    static bool containsKontakt (const juce::File& f)
    {
        const auto dir = f.isDirectory() ? f : f.getParentDirectory();
        return ! dir.findChildFiles (juce::File::findFiles, true, "*.nki;*.nkx;*.ncw").isEmpty();
    }

    // ------------------------------------------------------------------ Ordner
    static void fromFolder (const juce::File& dir, std::vector<Region>& out)
    {
        std::map<int, std::vector<juce::File>> byNote;
        for (auto& f : dir.findChildFiles (juce::File::findFiles, true, "*.wav;*.aif;*.aiff;*.flac;*.ogg"))
        {
            const auto n = f.getFileNameWithoutExtension().toLowerCase();
            const auto parent = f.getParentDirectory().getFileName().toLowerCase();
            if (n.startsWith (".") || n.contains ("release") || n.contains ("_rel") || parent.startsWith ("rel") || n.contains ("rr2") || n.contains ("rr3") || n.contains ("rr4")) continue;
            const int note = noteFromName (f.getFileNameWithoutExtension());
            if (note >= 0) byNote[note].push_back (f);
        }
        if (byNote.empty()) return;
        std::vector<int> notes;
        for (auto& [n, l] : byNote) { juce::ignoreUnused (l); notes.push_back (n); }
        for (size_t i = 0; i < notes.size(); ++i)
        {
            auto files = byNote[notes[i]];
            std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { const int x = loudness (a), y = loudness (b); return x != y ? x < y : a.getFileName().compareNatural (b.getFileName()) < 0; });
            const int lo = i == 0 ? 0 : (notes[i - 1] + notes[i]) / 2 + 1, hi = i + 1 == notes.size() ? 127 : (notes[i] + notes[i + 1]) / 2;
            for (size_t k = 0; k < files.size(); ++k)
            {
                Region r;
                r.file = files[k]; r.root = notes[i];
                r.lo = lo; r.hi = hi;
                r.loV = 1 + (int) (127 * k / files.size()); r.hiV = (int) (127 * (k + 1) / files.size());
                out.push_back (r);
            }
        }
    }
    /** C3 oder C4 = 60? Hersteller zaehlen verschieden, also an den Aufnahmen selbst nachhoeren */
    static void fixOctave (std::vector<Region>& regions, juce::AudioFormatManager& fm, const std::function<double (const juce::AudioBuffer<float>&, double)>& detect)
    {
        auto order = regions;
        std::sort (order.begin(), order.end(), [] (const Region& a, const Region& b) { return std::abs (a.root - 57) + (127 - a.hiV) < std::abs (b.root - 57) + (127 - b.hiV); });
        std::vector<int> votes;
        for (size_t k = 0; k < order.size() && k < 12 && votes.size() < 5; ++k)
        {
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (order[k].file));
            if (rd == nullptr) continue;
            juce::AudioBuffer<float> b ((int) juce::jlimit (1u, 2u, rd->numChannels), (int) juce::jmin (rd->lengthInSamples, (juce::int64) (2.0 * rd->sampleRate)));
            if (! rd->read (&b, 0, b.getNumSamples(), 0, true, b.getNumChannels() > 1)) continue;
            const double n = detect (b, rd->sampleRate);
            if (n > 0.0) votes.push_back (juce::roundToInt ((n - order[k].root) / 12.0));
        }
        if (votes.empty()) return;
        std::sort (votes.begin(), votes.end());
        const int shift = 12 * juce::jlimit (-2, 2, votes[votes.size() / 2]);
        if (shift == 0) return;
        for (auto& r : regions)
        {
            r.root += shift;
            r.lo = r.lo <= 0 ? 0 : juce::jlimit (0, 127, r.lo + shift);
            r.hi = r.hi >= 127 ? 127 : juce::jlimit (0, 127, r.hi + shift);
        }
    }

    /** Anschlagstaerke aus dem Dateinamen, nur zum Sortieren */
    static int loudness (const juce::File& f)
    {
        auto tokens = juce::StringArray::fromTokens (f.getFileNameWithoutExtension().toLowerCase(), "_- .()[]", "");
        static const char* dyn[] { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff" };
        for (auto& t : tokens)
        {
            for (int i = 0; i < 8; ++i) if (t == dyn[i]) return i * 16;
            for (auto* pre : { "vel", "vl", "v" })
                if (t.startsWith (pre) && t.substring ((int) std::strlen (pre)).containsOnly ("0123456789") && t.length() > (int) std::strlen (pre)) return t.getTrailingIntValue();
            if (t == "soft") return 10;
            if (t == "med" || t == "medium") return 60;
            if (t == "hard" || t == "loud") return 110;
        }
        return 0;
    }

    // ------------------------------------------------------------------ SFZ
    using Ops = std::map<juce::String, juce::String>;
    static int keyValue (const juce::String& s)
    {
        const auto t = s.trim();
        if (t.containsOnly ("0123456789-") && t.isNotEmpty()) return t.getIntValue();
        return noteFromName (t);
    }
    static void readSfzText (const juce::File& f, juce::StringArray& lines, std::map<juce::String, juce::String>& defs, const juce::File& root, int depth)
    {
        for (auto line : juce::StringArray::fromLines (f.loadFileAsString()))
        {
            line = line.upToFirstOccurrenceOf ("//", false, false).trim();
            if (line.isEmpty()) continue;
            if (line.startsWith ("#define")) { auto t = juce::StringArray::fromTokens (line, " \t", ""); t.removeEmptyStrings(); if (t.size() >= 3) defs[t[1]] = t[2]; continue; }
            for (auto it = defs.rbegin(); it != defs.rend(); ++it) line = line.replace (it->first, it->second);
            if (line.startsWith ("#include"))
            {
                const auto inc = line.fromFirstOccurrenceOf ("\"", false, false).upToLastOccurrenceOf ("\"", false, false).replaceCharacter ('\\', '/');
                if (depth < 6 && inc.isNotEmpty()) readSfzText (root.getChildFile (inc), lines, defs, root, depth + 1);
                continue;
            }
            lines.add (line);
        }
    }
    static void parseOps (const juce::String& text, Ops& ops)
    {
        // "name=wert name2=wert mit leerzeichen.wav name3=..."
        int eq = text.indexOfChar ('=');
        while (eq > 0)
        {
            int s = eq; while (s > 0 && ! juce::CharacterFunctions::isWhitespace (text[s - 1])) --s;
            const auto name = text.substring (s, eq).toLowerCase();
            const int next = text.indexOfChar (eq + 1, '=');
            int e = text.length();
            if (next > 0) { e = next; while (e > eq && ! juce::CharacterFunctions::isWhitespace (text[e - 1])) --e; }
            ops[name] = text.substring (eq + 1, juce::jmax (eq + 1, e)).trim();
            eq = next;
        }
    }
    static void fromSfz (const juce::File& file, std::vector<Region>& out)
    {
        juce::StringArray lines; std::map<juce::String, juce::String> defs;
        const auto root = file.getParentDirectory();
        readSfzText (file, lines, defs, root, 0);
        Ops global, master, group, region; Ops* cur = &global;
        juce::String defaultPath; Ops control;
        bool open = false;
        auto flush = [&]
        {
            if (! open) return;
            open = false;
            Ops o = global; for (auto* m : { &master, &group, &region }) for (auto& [k, v] : *m) o[k] = v;
            if (! o.count ("sample") || o["sample"].startsWith ("*")) return;
            if (o.count ("trigger") && o["trigger"] != "attack") return;
            if (o.count ("seq_position") && o["seq_position"].getIntValue() > 1) return;
            if (o.count ("lorand") && o["lorand"].getFloatValue() > 0.0f) return;
            // Pedal-Varianten: die Fassung ohne getretenes Pedal nehmen
            if (o.count ("locc64") && o["locc64"].getIntValue() > 0) return;
            Region r;
            r.file = root.getChildFile ((defaultPath + o["sample"]).replaceCharacter ('\\', '/'));
            if (! r.file.existsAsFile()) return;
            if (o.count ("key")) r.lo = r.hi = r.root = keyValue (o["key"]);
            if (o.count ("lokey")) r.lo = keyValue (o["lokey"]);
            if (o.count ("hikey")) r.hi = keyValue (o["hikey"]);
            if (o.count ("pitch_keycenter") && o["pitch_keycenter"] != "sample") r.root = keyValue (o["pitch_keycenter"]);
            if (r.root < 0) r.root = o.count ("pitch_keycenter") ? juce::jmax (0, noteFromName (r.file.getFileNameWithoutExtension())) : 60;
            if (r.hi < 0 || r.lo > r.hi) return;
            if (o.count ("lovel")) r.loV = o["lovel"].getIntValue();
            if (o.count ("hivel")) r.hiV = o["hivel"].getIntValue();
            const auto tune = o.count ("tune") ? o["tune"] : o.count ("pitch") ? o["pitch"] : juce::String();
            r.tune = tune.getDoubleValue() / 100.0 + (o.count ("transpose") ? o["transpose"].getDoubleValue() : 0.0);
            r.volume = o.count ("volume") ? o["volume"].getFloatValue() : 0.0f;
            if (o.count ("loop_mode") && (o["loop_mode"] == "loop_continuous" || o["loop_mode"] == "loop_sustain"))
            {
                auto get = [&] (const char* a, const char* b) { return o.count (a) ? o[a].getIntValue() : o.count (b) ? o[b].getIntValue() : 0; };
                r.loopStart = get ("loop_start", "loopstart"); r.loopEnd = get ("loop_end", "loopend");
            }
            out.push_back (r);
        };
        for (auto line : lines)
            while (line.isNotEmpty())
            {
                if (line.startsWithChar ('<'))
                {
                    const auto h = line.substring (1).upToFirstOccurrenceOf (">", false, false).toLowerCase();
                    line = line.fromFirstOccurrenceOf (">", false, false).trim();
                    flush();
                    if (h == "global")       { global.clear(); master.clear(); group.clear(); cur = &global; }
                    else if (h == "master")  { master.clear(); group.clear(); cur = &master; }
                    else if (h == "group")   { group.clear(); cur = &group; }
                    else if (h == "region")  { region.clear(); cur = &region; open = true; }
                    else                     { control.clear(); cur = &control; }
                    continue;
                }
                const int lt = line.indexOfChar ('<');
                parseOps (lt > 0 ? line.substring (0, lt) : line, *cur);
                if (cur == &control && control.count ("default_path")) defaultPath = control["default_path"];
                line = lt > 0 ? line.substring (lt) : juce::String();
            }
        flush();
    }

    // ------------------------------------------------------------------ Decent Sampler
    static void fromDecent (const juce::File& file, std::vector<Region>& out)
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr) return;
        for (auto* groups : xml->getChildWithTagNameIterator ("groups"))
            for (auto* g : groups->getChildWithTagNameIterator ("group"))
            {
                if (g->getStringAttribute ("enabled") == "0" || g->getStringAttribute ("enabled") == "false") continue;
                for (auto* s : g->getChildWithTagNameIterator ("sample"))
                {
                    auto at = [&] (const char* n, const juce::String& d) { return s->getStringAttribute (n, g->getStringAttribute (n, groups->getStringAttribute (n, d))); };
                    if (at ("trigger", "attack") == "release" || at ("trigger", "attack") == "legato") continue;
                    if (at ("seqPosition", "1").getIntValue() > 1) continue;
                    if (at ("loCC64", "0").getIntValue() > 0) continue;
                    Region r;
                    r.file = file.getParentDirectory().getChildFile (s->getStringAttribute ("path").replaceCharacter ('\\', '/'));
                    if (! r.file.existsAsFile()) continue;
                    r.root = keyValue (at ("rootNote", "60"));
                    r.lo = keyValue (at ("loNote", "0")); r.hi = keyValue (at ("hiNote", "127"));
                    r.loV = at ("loVel", "0").getIntValue(); r.hiV = at ("hiVel", "127").getIntValue();
                    r.tune = at ("tuning", "0").getDoubleValue() + g->getStringAttribute ("groupTuning", "0").getDoubleValue();
                    const auto v = at ("volume", "1");
                    r.volume = v.containsIgnoreCase ("db") ? v.getFloatValue() : juce::Decibels::gainToDecibels (v.getFloatValue());
                    const auto lp = at ("loopEnabled", "false");
                    if (lp == "true" || lp == "1") { r.loopStart = at ("loopStart", "0").getIntValue(); r.loopEnd = at ("loopEnd", "0").getIntValue(); }
                    out.push_back (r);
                }
            }
    }

    // ------------------------------------------------------------------
    /** halbiert die Anschlagstaerken; false, wenn nichts mehr wegzulassen ist */
    static bool thinLayers (std::vector<Region>& regions)
    {
        std::set<int> tops;
        for (auto& r : regions) tops.insert (r.hiV);
        if (tops.size() <= 2) return false;
        std::map<int, int> next; std::vector<int> v (tops.begin(), tops.end());
        std::set<int> drop;
        for (size_t i = v.size() % 2; i + 1 < v.size(); i += 2) { drop.insert (v[i]); next[v[i + 1]] = i > 0 ? v[i - 1] + 1 : 0; }     // die lautere der beiden bleibt
        std::vector<Region> keep;
        for (auto r : regions) { if (drop.count (r.hiV)) continue; if (next.count (r.hiV)) r.loV = juce::jmin (r.loV, next[r.hiV]); keep.push_back (r); }
        if (keep.empty() || keep.size() == regions.size()) return false;
        regions.swap (keep);
        return true;
    }

    static bool readZone (juce::AudioFormatReader& rd, RealZone& z, double maxSecs, const Region& r)
    {
        z.sampleRate = rd.sampleRate;
        z.ch = (int) juce::jlimit (1u, 2u, rd.numChannels);
        int loopS = r.loopStart, loopE = r.loopEnd;
        z.len = (int) juce::jmin ((juce::int64) (maxSecs * rd.sampleRate), rd.lengthInSamples);
        const bool cut = z.len < rd.lengthInSamples;
        if (loopE <= loopS || loopE >= z.len) loopS = loopE = 0;
        juce::AudioBuffer<float> b (z.ch, z.len);
        if (! rd.read (&b, 0, z.len, 0, true, z.ch > 1)) return false;
        // Stille am Anfang weg, sonst spielt es sich traege
        const float peak = b.getMagnitude (0, z.len);
        if (peak < 1.0e-6f) return false;
        int start = 0;
        if (loopE == 0)
        {
            const int limit = juce::jmin (z.len / 2, (int) (0.5 * rd.sampleRate));
            while (start < limit) { bool loud = false; for (int c = 0; c < z.ch; ++c) loud |= std::abs (b.getSample (c, start)) > peak * 0.012f; if (loud) break; ++start; }
            start = juce::jmax (0, start - (int) (0.0015 * rd.sampleRate));
        }
        const int n = z.len - start;
        if (cut) for (int c = 0; c < z.ch; ++c) b.applyGainRamp (c, start + n / 2, n - n / 2, 1.0f, 0.0f);
        z.len = n; z.loopStart = loopS; z.loopEnd = loopE;
        z.gain = peak / 32700.0f;
        z.d.resize ((size_t) n * (size_t) z.ch);
        for (int c = 0; c < z.ch; ++c)
        {
            const float* s = b.getReadPointer (c, start);
            for (int i = 0; i < n; ++i) z.d[(size_t) (i * z.ch + c)] = (int16_t) juce::jlimit (-32767, 32767, juce::roundToInt (s[i] / peak * 32700.0f));
        }
        return true;
    }
};
