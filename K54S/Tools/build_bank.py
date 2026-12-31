#!/usr/bin/env python3
"""Baut Resources/instrumente.k54bank (alle echten Instrumente des K-54 Synth).
Quellen:
  Salamander Grand Piano V3, Alexander Holm, CC BY 3.0  (npm: @audio-samples/piano-velocity3/7/11/15, -release, -pedals)
  VSCO 2 Community Edition, Versilian Studios, CC0       (github.com/sgossner/VSCO-2-CE)
Aufruf: build_bank.py <Ordner mit velocity3 ...> <VSCO-2-CE> <Ziel.k54bank>
Format: "K54B" | uint32 Laenge | JSON-Verzeichnis | OGG-Dateien hintereinander"""
import sys, os, re, json, struct, subprocess, tempfile, glob
import numpy as np, soundfile as sf
from scipy.signal import resample_poly, fftconvolve, butter, sosfiltfilt, sosfilt, stft, istft
from scipy.ndimage import median_filter
SAL, VSCO, OUT = sys.argv[1:4]
SR = 44100
PC = dict(C=0, D=2, E=4, F=5, G=7, A=9, B=11)
def midi(n, off=0):
    m = re.fullmatch(r'([A-G])(#?)(-?\d)', n); return PC[m[1]] + (1 if m[2] else 0) + (int(m[3]) + 1) * 12 + off
def load(p):
    x, sr = sf.read(p, always_2d=True, dtype='float64')
    if x.shape[1] == 1: x = np.repeat(x, 2, 1)
    if sr != SR:
        g = np.gcd(sr, SR); x = resample_poly(x, SR // g, sr // g, axis=0)
    return x
def onset(x, rel=0.02, pre=0.0015):
    e = np.abs(x).max(1); i = int(np.argmax(e > rel * e.max())); return x[max(0, i - int(pre * SR)):]
def fine_tune(x, note):
    """Abweichung in Halbtoenen vom Sollton (Autokorrelation um die Sollperiode)"""
    m = x.mean(1); a = int(0.25 * SR); w = m[a:a + int(0.7 * SR)]
    if len(w) < 4000: w = m
    f = 440 * 2 ** ((note - 69) / 12); w = w - w.mean()
    n = 1 << int(np.ceil(np.log2(len(w) * 2)))
    r = np.fft.irfft(np.abs(np.fft.rfft(w, n)) ** 2); r = r[:len(w)] / np.maximum(1, np.arange(len(w), 0, -1)); r /= r[0] + 1e-12
    est = []
    for k in (4, 8, 12):                               # mehrere Perioden = genauer
        P = k * SR / f; lo, hi = int(P * 2 ** (-0.7 / 12 / 1)), int(P * 2 ** (0.7 / 12)) + 2
        if k > 4 and est: c = k * SR / (f * 2 ** (est[-1][0] / 12)); lo, hi = int(c - SR / f * .45), int(c + SR / f * .45) + 2
        if hi >= len(r) - 1: break
        i = lo + int(np.argmax(r[lo:hi]))
        d = 0.5 * (r[i - 1] - r[i + 1]) / (r[i - 1] - 2 * r[i] + r[i + 1] + 1e-15)
        d = float(np.clip(np.nan_to_num(d), -.5, .5))
        est.append((12 * np.log2(k * SR / (i + d) / f), r[i]))
    return est[-1] if est else (0, 0)
def use(t, c): return t if (abs(t) < .6 and c > .5) or (abs(t) < 1.1 and c > .9) else 0
def find_loop(x, lo=0.9, xf=0.18):
    """Loop mit bester Aehnlichkeit; Ueberblendung wird fest eingerechnet"""
    m = x.mean(1); n = len(m); W = int(0.06 * SR); X = int(xf * SR)
    s0 = max(int(lo * SR), X + W); eMax = n - W - 10
    if eMax - s0 < int(1.0 * SR): s0 = max(X + W, int(0.45 * SR))
    env = np.sqrt(np.convolve(m ** 2, np.ones(2048) / 2048, 'same')) + 1e-9
    best = (-9, 0, 0)
    for e in np.linspace(eMax - int(0.5 * SR), eMax, 9).astype(int):
        ref = m[e - W:e + W]; er = np.sqrt((ref ** 2).sum()) + 1e-9
        hay = m[s0 - W:e - int(1.1 * SR) + W]
        if len(hay) < 2 * W + 10: continue
        c = fftconvolve(hay, ref[::-1], 'valid')
        p = np.sqrt(np.maximum(1e-12, np.convolve(hay ** 2, np.ones(2 * W), 'valid')))
        q = c / (p * er); lv = np.abs(20 * np.log10(p / er)); q = q - 0.03 * lv
        q -= 0.15 * np.linspace(0, 1, len(q))          # laengere Loops bevorzugen
        i = int(np.argmax(q))
        if q[i] > best[0]: best = (q[i], s0 + i, e)
    q, s, e = best
    y = x[:e + 8].copy(); t = np.linspace(0, 1, X)[:, None]
    corr = max(0, min(1, q)); fi, fo = t, 1 - t
    norm = 1 / np.sqrt(fi ** 2 + fo ** 2 + 2 * corr * fi * fo)     # je nach Aehnlichkeit linear .. gleiche Leistung
    y[e - X:e] = (x[e - X:e] * fo + x[s - X:s] * fi) * norm
    y[e:e + 8] = y[s:s + 8]
    return y, s, e, q
def fade(x, sec):
    n = min(len(x), int(sec * SR)); x = x.copy(); x[-n:] *= (np.cos(np.linspace(0, np.pi, n)) * .5 + .5)[:, None]; return x
def quiet(x, note):
    """Stoergeraeusche aus angeschlagenen Toenen nehmen (ab 2.1.1):
    1. alles deutlich unter dem Grundton weg (Klopfen von Taste, Pedal und Boden, Raumrumpeln)
    2. Stoesse im ausklingenden Ton: was ploetzlich lauter ist als kurz davor und danach, wird auf den Verlauf der Saite zurueckgenommen"""
    f0 = 440 * 2 ** ((note - 69) / 12)
    x = sosfilt(butter(4, min(1500, max(22, .7 * f0)) / (SR / 2), 'high', output='sos'), x, axis=0)
    N, H = 4096, 512
    if len(x) < N * 3: return x
    f, t, S = stft(x.T, SR, nperseg=N, noverlap=N - H, boundary='even')
    M = np.abs(S).mean(0) + 1e-9
    G = np.minimum(1, 1.25 * median_filter(M, size=(1, 61), mode='nearest') / M)     # Mitte ueber 0,7 s
    G = np.maximum(G, .02)
    m = np.clip((t - .22) / .12, 0, 1)                      # der Anschlag bleibt unberuehrt
    G = 1 + (G - 1) * m
    _, y = istft(S * G, SR, nperseg=N, noverlap=N - H, boundary=True)
    y = y.T[:len(x)]; return np.pad(y, ((0, len(x) - len(y)), (0, 0)))
blob, zones = bytearray(), []
def add(bank, note, x, layer=0, loop=None, tune=0.0, q=2.0, mono=False, peak=None):
    if mono: x = x.mean(1, keepdims=True)
    pk = np.abs(x).max(); store = 0.9 / pk
    with tempfile.TemporaryDirectory() as d:
        sf.write(d + '/a.wav', x * store, SR, subtype='FLOAT')
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', d + '/a.wav', '-c:a', 'libvorbis', '-q:a', str(q), '-map_metadata', '-1', d + '/a.ogg'], check=True)
        b = open(d + '/a.ogg', 'rb').read(); assert sf.info(d + '/a.ogg').frames >= len(x)
    z = dict(b=bank, n=note, l=layer, t=round(float(tune), 4), g=round(float(1 / store), 6), o=len(blob), s=len(b))
    if loop: z['ls'], z['le'] = int(loop[0]), int(loop[1])
    zones.append(z); blob.extend(b)
# ------------------------------------------------ Fluegel, 4 Anschlagstaerken
ref = None
for li, v in enumerate((15, 11, 7, 3)):
    L = 3 - li
    for p in sorted(glob.glob(f'{SAL}/velocity{v}/package/audio/*.ogg')):
        n = midi(re.sub(r'v\d+\.ogg', '', os.path.basename(p)))
        x = onset(load(p), 0.01 if v > 5 else 0.02)
        x = quiet(x, n)
        sec = np.interp(n, [21, 36, 48, 60, 72, 84, 96, 108], [11, 10.5, 9, 7.5, 5.5, 3.6, 2.0, 1.2]) * (1, .95, .85, .7)[li]
        x = fade(x[:int(sec * SR)], sec * .45)
        add('grand', n, x, L, q=(2.2, 2.0, 1.4, 1.0)[li])
print('grand', len(blob))
for k in range(1, 89, 4):                                                          # Daempfer/Mechanik beim Loslassen
    x = load(f'{SAL}/release/package/audio/rel{k}.ogg'); add('release', 20 + k, fade(x[:int(.35 * SR)], .15), q=0, mono=True)
for i, f in enumerate(('pedalD1', 'pedalD2', 'pedalU1', 'pedalU2')):
    x = load(f'{SAL}/pedals/package/audio/{f}.ogg'); add('pedal', i, fade(x[:int(1.0 * SR)], .5), q=0, mono=True)
# ------------------------------------------------ VSCO 2 CE
def vs(folder, rx, off): 
    for p in sorted(glob.glob(f'{VSCO}/{folder}/*.wav')):
        m = re.search(rx, os.path.basename(p))
        if m: yield p, midi(m[1], off)
def clean(x, n, r=.72):                                   # Rumpeln und mitschwingende Leersaiten unter dem Grundton weg
    return sosfiltfilt(butter(4, 440 * 2 ** ((n - 69) / 12) * r / (SR / 2), 'high', output='sos'), x, axis=0)
def steady(x, sec=.45, amt=.75):                          # langsames An- und Abschwellen im gehaltenen Teil glaetten
    n = int(sec * SR); w = np.hanning(n); w /= w.sum(); e = np.sqrt(np.maximum(1e-12, fftconvolve((x ** 2).mean(1), w, 'same')))
    ref = np.median(e[int(.5 * SR):-int(.3 * SR)]); g = np.clip((ref / e) ** amt, .5, 2.2); t = np.arange(len(x)) / SR
    m = np.clip((t - .25) / .35, 0, 1); return x * (1 + (g - 1) * m)[:, None]
def level(x, sec=1.0, start=.3):
    a = x[int(start * SR):int((start + sec) * SR)]; return np.sqrt((a ** 2).mean()) if len(a) > 1000 else np.sqrt((x ** 2).mean())
def sustained(bank, folder, rx, off, keep=lambda n: True, secs=4.2, mono=True, q=2.0, lo=.9):
    for p, n in vs(folder, rx, off):
        if not keep(n): continue
        x = onset(load(p), 0.03, .004); t, c = fine_tune(x, n)
        e = np.abs(x).max(1); w = np.convolve(e, np.ones(4410) / 4410, 'same'); last = np.nonzero(w > .3 * w[int(.3 * SR):int(1.2 * SR)].max())[0][-1]   # vor dem Ausklang enden
        x = steady(clean(x[:min(last, int(secs * SR))], n))
        y, s, e2, qq = find_loop(x, lo); y *= 0.12 / level(y, .8, .4)
        print(f'  {bank} {n} tune {t:+.2f} ({c:.2f}) loop {s/SR:.2f}-{e2/SR:.2f}s q={qq:.2f}')
        add(bank, n, y, loop=(s, e2), tune=use(t, c), mono=mono, q=q)
def struck(bank, folder, rx, off, secs, mono=False, q=1.5, keep=lambda n: True, layer=0, ref=.55):
    for p, n in vs(folder, rx, off):
        if not keep(n): continue
        x = onset(load(p), 0.02); t, c = fine_tune(x, n)
        x = clean(x, n) if bank in ('bass', 'pizz') else quiet(x, n)
        x = fade(x[:int(secs(n) * SR)], secs(n) * .5)
        x *= ref / np.abs(x).max()
        print(f'  {bank} {n} L{layer} tune {t:+.2f} ({c:.2f}) {len(x)/SR:.1f}s')
        add(bank, n, x, layer, tune=use(t, c), mono=mono, q=q)
sustained('strings', 'Strings/Cello Section/susvib', r'susvib_([A-G]#?\d)_v3', 12, lambda n: n <= 54, mono=False, secs=4.8)
sustained('strings', 'Strings/Violin Section/susVib', r'susVib_([A-G]#?\d)_v2', 12, mono=False, secs=4.8)
sustained('violin', 'Strings/Solo Violin/Arco Vib', r'Vib_([A-G]#?\d)_f', 0, lambda n: n <= 93)
sustained('cello', 'Strings/Cello Section/susvib', r'susvib_([A-G]#?\d)_v1_1', 12)
sustained('flute', 'Woodwinds/Flute/susvib', r'susvib_([A-G]#?\d)_v1_1', 12)
sustained('clarinet', 'Woodwinds/Clarinet/susLong', r'susLong_([A-G]#?\d)_v2', 12)
sustained('oboe', 'Woodwinds/Oboe/Vib', r'Vib_([A-G]#?\d)_v3', 12)
sustained('trumpet', 'Brass/Trumpet/susvib', r'susvib_([A-G]#?\d)_v2', 12, lo=.7)
sustained('horn', 'Brass/F Horn/sus', r'sus_([A-G]#?\d)_v2', 12, lo=.7)
for n4 in ('F4', 'D4'): sustained('horn', 'Brass/F Horn/sus', rf'sus_({n4})_v1', 12, lo=.7)
sustained('trombone', 'Brass/Tenor Trombone/sus', r'sus_([A-G]#?\d)_v3', 12, lo=.7)
struck('pizz', 'Strings/Cello Section/pizzT', r'pizzT_([A-G]#?\d)_v2_RR1', 12, lambda n: 1.4, keep=lambda n: n <= 54)
struck('pizz', 'Strings/Violin Section/Pizz', r'Pizz_([A-G]#?\d)_v2_rr1', 12, lambda n: 1.0)
struck('bass', 'Strings/Solo Contrabass/Pizz', r'Pizz_([A-G]#?\d)_v3_rr1', 12, lambda n: 2.6, mono=True, keep=lambda n: n in (31, 34, 36, 38, 40))
struck('bass', 'Strings/Solo Contrabass/Pizz', r'Pizz_([A-G]#?\d)_v1_rr1', 12, lambda n: 2.0, mono=True, keep=lambda n: 40 < n < 58)
struck('harp', 'Strings/Harp', r'KSHarp_([A-G]#?\d)_', 0, lambda n: np.interp(n, [28, 60, 101], [4.5, 3.2, 1.2]), keep=lambda n: n != 31)
struck('marimba', 'Percussion/Marimba', r'_([A-G]#?\d)_loud', 12, lambda n: np.interp(n, [41, 96], [2.0, .6]), mono=True)
struck('glock', 'Percussion/Glock', r'medium_([A-G]#?\d)', 12, lambda n: 3.0, mono=True)
for L, d in enumerate(('pp', 'mf', 'f')):
    struck('upright', 'Keys/Upright Nr1', rf'UR1_([A-G]#?\d)_{d}_RR1', 0, lambda n: np.interp(n, [24, 60, 103], [6, 4.5, 1.2]) * (.75, .9, 1)[L], q=1.0, layer=L, keep=lambda n: L or n < 96, ref=(.17, .32, .6)[L])
j = json.dumps(dict(sampleRate=SR, zones=zones), separators=(',', ':')).encode()
open(OUT, 'wb').write(b'K54B' + struct.pack('<I', len(j)) + j + blob)
tot = {}
for z in zones: tot[z['b']] = tot.get(z['b'], 0) + z['s']
print({k: round(v / 1e6, 2) for k, v in tot.items()}, 'gesamt', round(len(blob) / 1e6, 2), 'MB', len(zones), 'Zonen')
