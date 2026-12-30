#!/usr/bin/env python3
"""Baut Resources/bundle/Instrumente/klaviere.k54bank (weitere Fluegel und Klaviere, ab 2.1).
Quelle: Versilian Community Sample Library (VCSL), CC0 (github.com/sgossner/VCSL)
  Grand Piano Steinway B, Grand Piano Kawai, Upright Yamaha, Upright Knight (Simon Dalzell), Harpsichord French
Jede Taste wird in Lautheit an den vorhandenen Fluegel angeglichen, damit alle Klaviere gleich spielen.
Aufruf: build_pianos.py <VCSL> <instrumente.k54bank> <Ziel.k54bank>"""
import sys, os
VCSL, REFBANK, TARGET = sys.argv[1:4]
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'build_bank.py')).read().split('# ------------------------------------------------ Fluegel')[0]
sys.argv = ['x', '', '', TARGET]; exec(src)
import io
Z = VCSL + '/Chordophones/Zithers/'
# ---- Lautheit des vorhandenen Fluegels je Taste und Anschlag
b = open(REFBANK, 'rb').read(); n = struct.unpack('<I', b[4:8])[0]; idx = json.loads(b[8:8 + n]); data = b[8 + n:]
def loud(x): a = x[:int(.6 * SR)]; return 20 * np.log10(np.sqrt((a ** 2).mean()) + 1e-9)
refs = {}
for z in idx['zones']:
    if z['b'] == 'grand':
        x, _ = sf.read(io.BytesIO(data[z['o']:z['o'] + z['s']]), always_2d=True); refs.setdefault(z['l'], []).append((z['n'], loud(x * z['g'])))
curve = {}
for L, v in refs.items():
    v.sort(); k = np.array([a for a, _ in v]); y = np.array([c for _, c in v]); curve[L] = np.polyfit(k, y, 3)
centre = np.array([.18, .45, .71, .96])
def target(note, vel):                                       # wie laut der Fluegel bei diesem Anschlag ist
    ys = [np.polyval(curve[L], note) for L in range(4)]; L = int(np.searchsorted([.30, .58, .84], vel)); return ys[L] + (vel - centre[L]) * 18
def partials(x, note):
    """Stimmung ueber die Teiltoene (Autokorrelation irrt bei tiefen, unharmonischen Saiten)"""
    f0 = 440 * 2 ** ((note - 69) / 12); w = x.mean(1)[int(.15 * SR):int(2.6 * SR)]; N = 1 << 18
    s = np.abs(np.fft.rfft(w * np.hanning(len(w)), N)); fr = SR / N; best = (-1, 0)
    ks = np.arange(1, max(2, min(16, int(5000 / f0))) + 1)
    for B in (0, 5e-5, 1e-4, 2e-4, 3e-4, 5e-4, 8e-4, 1.5e-3, 3e-3, 6e-3):
        for t in np.arange(-1.2, 1.2, .02):
            i = np.round(ks * f0 * 2 ** (t / 12) * np.sqrt(1 + B * ks ** 2) / fr).astype(int); i = i[i < len(s) - 2]
            v = np.log(1e-4 * s.max() + np.maximum(s[i], np.maximum(s[i - 1], s[i + 1]))).sum()
            if v > best[0] or best[0] == -1: best = (v, t)
    return float(best[1])
def seconds(n): return float(np.interp(n, [21, 36, 48, 60, 72, 84, 96, 108], [8.5, 8, 7, 5.8, 4.2, 2.8, 1.6, 1.0]))
def piano(bank, files, step, vels, qs, lens):
    """files: Anschlag -> {Note: Datei}"""
    tun = {}
    for m in sorted(set().union(*files)):                    # je Taste eine Stimmung fuer alle Anschlaege
        e = []
        for f in files:
            if m in f:
                x = onset(load(f[m]), .02); t, c = fine_tune(x, m); e.append(t if c > .85 and abs(t) < .5 else partials(x, m) if m < 100 else 0.0)
        t = float(np.median(e)); tun[m] = t if abs(t) > .4 else t * (.3 if m < 45 else .5 if m > 80 else 1)     # die natuerliche Spreizung bleibt
    print(bank, 'Stimmung', {k: round(v, 2) for k, v in tun.items()})
    for L, (vel, q) in enumerate(zip(vels, qs)):
        notes = sorted(files[L]); keep = []
        for m in notes:
            if not keep or m - keep[-1] >= step or m == notes[-1]: keep.append(m)
        bad = 0
        for m in keep:
            x = onset(load(files[L][m]), .02 if L else .03); bad += abs(tun[m]) > .3
            x = sosfiltfilt(butter(2, max(20, 440 * 2 ** ((m - 69) / 12) * .5) / (SR / 2), 'high', output='sos'), x, axis=0)     # Rumpeln weg
            s = seconds(m) * lens[L]; x = fade(x[:int(s * SR)], s * .5)
            x *= 10 ** ((target(m, vel) - loud(x)) / 20)
            add(bank, m, x, L, tune=tun[m], q=q)
        print(bank, 'L', L, len(keep), 'Tasten, verdaechtige Stimmung:', bad)
    print('==', bank, round(len(blob) / 1e6, 2), 'MB gesamt')
def collect(folder, rx, off, lay, rr=None):
    out = {}
    for p in glob.glob(Z + folder + '/*.wav'):
        m = re.search(rx, os.path.basename(p))
        if m and m['v'] == str(lay): out[midi(m['n'], off)] = p
    return out
piano('steinb', [collect('Grand Piano, Steinway B/Sus', r'Close_(?P<n>[A-G]#?-?\d)_vl(?P<v>\d)_rr1', 0, v) for v in (2, 3, 4)], 2, (.20, .55, .92), (1.0, 1.6, 2.2), (.8, .95, 1))
piano('kawai', [collect('Grand Piano, Kawai/Sustains', r'sus_(?P<n>[A-G]#?-?\d)_v(?P<v>\d)_rr1', 12, v) for v in (2, 3, 4)], 2, (.20, .55, .92), (1.0, 1.6, 2.2), (.8, .95, 1))
piano('yamahaup', [collect('Upright Piano, Yamaha/Sustains', r'Sus_(?P<n>[A-G]#?-?\d)_vl(?P<v>\d)_rr1', 12, v) for v in (1, 2, 3)], 4, (.20, .55, .92), (1.0, 1.6, 2.0), (.7, .8, .85))
piano('knight', [collect('Upright Piano, Knight/Sustains', r'vl(?P<v>\d)_rr1_(?P<n>[A-G]#?-?\d)', 12, v) for v in (1, 2)], 4, (.35, .85), (1.2, 2.0), (.75, .85))
h = {}
for p in glob.glob(Z + 'Harpsichord, French/Sustains/*.wav'):
    m = re.search(r'Normal_([A-G]#?-?\d)_', os.path.basename(p)); h[midi(m[1], 12)] = p
last = -9
for m in sorted(h):
    if m - last < 3: continue
    last = m; x = onset(load(h[m]), .03); t, c = fine_tune(x, m); s = float(np.interp(m, [26, 60, 86], [5, 3.6, 2.0])); x = fade(x[:int(s * SR)], s * .5)
    x *= 10 ** ((target(60, .75) - loud(x)) / 20); add('harpsi', m, x, 0, tune=use(t, c), q=1.4); print(f'  harpsi {m} tune {t:+.2f} ({c:.2f})')
j = json.dumps(dict(sampleRate=SR, zones=zones), separators=(',', ':')).encode()
open(TARGET, 'wb').write(b'K54B' + struct.pack('<I', len(j)) + j + blob)
tot = {}
for z in zones: tot[z['b']] = tot.get(z['b'], 0) + z['s']
print({k: round(v / 1e6, 2) for k, v in tot.items()}, 'gesamt', round(len(blob) / 1e6, 2), 'MB', len(zones), 'Zonen')
