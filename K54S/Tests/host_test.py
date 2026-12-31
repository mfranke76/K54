"""Laedt das fertige Plugin wie eine DAW und spielt darauf (Mac, Windows, Linux).
   python host_test.py <Pfad zu 'K-54 Synth.vst3' oder .component> [weitere ...]"""
import os, sys, time
import numpy as np
from mido import Message
from pedalboard import load_plugin

bad = 0
def say(ok, text):
    global bad
    bad += 0 if ok else 1
    print("OK  " if ok else "FAIL", text, flush=True)

def notes(ns, start=0.0, length=1.0, vel=100):
    return [Message("note_on", note=n, velocity=vel, time=start) for n in ns] + [Message("note_off", note=n, velocity=0, time=start + length) for n in ns]

def hz(x, sr):
    x = x - x.mean(); s = np.abs(np.fft.rfft(x * np.hanning(len(x)), 1 << 18)); f = np.fft.rfftfreq(1 << 18, 1 / sr)
    m = (f > 30) & (f < 1500); s, f = s[m], f[m]
    return f[np.argmax(s)]

SR = 48000
for path in map(os.path.abspath, sys.argv[1:]):
    inner = os.path.join(path, "Contents", "x86_64-win", os.path.basename(path))
    if os.name == "nt" and os.path.isdir(path) and os.path.isfile(inner): path = inner      # pedalboard will unter Windows die Datei im Bundle
    print("==", path)
    p = load_plugin(path, plugin_name="K-54 Synth") if path.endswith(".component") else load_plugin(path)
    say(p.is_instrument, "als Instrument erkannt")
    names = p.parameters.keys(); say(len(names) > 150, f"{len(names)} Parameter sichtbar")
    # Startklang: der Fluegel muss aus dem Bundle geladen werden und klingen
    a = p(notes([69]), duration=2.0, sample_rate=SR)
    pk = float(np.abs(a).max()); f = hz(a[0][SR // 4:SR], SR)
    say(pk > 0.03 and abs(f / 440 - round(f / 440)) < 0.02 and f > 200, f"Fluegel klingt: Pegel {pk:.2f}, {f:.0f} Hz")
    say(np.isfinite(a).all() and pk <= 1.0, "keine Fehlwerte, keine Uebersteuerung")
    inst = next(k for k in names if k in ("instrument", "instrument_type", "instrument_sound")) if any(k in names for k in ("instrument", "instrument_type", "instrument_sound")) else None
    if inst:
        par = p.parameters[inst]; silent = []; slow = (0, '')
        for v in list(par.valid_values):
            if str(v) == "Eigenes Instrument" or str(v).isdigit(): continue      # ohne geladene Datei still
            setattr(p, inst, v); t0 = time.time(); peak = 0
            while time.time() - t0 < 12:                     # wie live: umschalten, laden lassen, spielen; Ladezeit messen
                p([], duration=0.1, sample_rate=SR); time.sleep(0.25)
                peak = np.abs(p(notes([72, 60, 48]), duration=1.2, sample_rate=SR)).max()
                if peak >= 0.01: break
            slow = max(slow, (time.time() - t0, str(v)))
            if peak < 0.01: silent.append(str(v))
        say(not silent, f"{len(par.valid_values)} Instrumente gespielt, stumm: {silent or 'keins'}, laengstes Laden {slow[0]:.1f} s ({slow[1]})")
    else: print("     Parameter:", [k for k in names if "inst" in k])
    # Zustand speichern und in eine zweite Instanz laden
    if inst: setattr(p, inst, next(v for v in par.valid_values if 'Steinway' in str(v)))
    state = p.raw_state
    q = load_plugin(path, plugin_name="K-54 Synth") if path.endswith(".component") else load_plugin(path)
    q.raw_state = state; q([], duration=0.1, sample_rate=SR); time.sleep(0.8); b = q(notes([60]), duration=1.0, sample_rate=SR); say(np.abs(b).max() > 0.01, "zweite Instanz spielt mit uebernommenem Projekt")
    # nach dem Loslassen wird es still
    c = p(notes([60, 64, 67], length=0.5), duration=12.0, sample_rate=SR); say(np.abs(c[:, -SR // 2:]).max() < 0.002, "wird nach dem Loslassen still")
    t = time.time(); p(notes([36, 48, 55, 60, 64, 67, 72, 76], length=9), duration=10.0, sample_rate=SR); d = time.time() - t
    say(d < 5, f"10 s Musik mit 8 Tasten in {d:.2f} s gerechnet")
print("FEHLER" if bad else "ALLES OK", bad)
sys.exit(1 if bad else 0)
