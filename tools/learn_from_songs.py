#!/usr/bin/env python3
"""
DRUMLAB - aprende el "pulso" ritmico de canciones y genera Source/LearnedGrooves.h

Uso (necesita Python 3, numpy, scipy y ffmpeg en el PATH):
    python learn_from_songs.py --folk a.flac b.mp3 --indie c.flac --lofi d.flac --out ../Source/LearnedGrooves.h

Que hace (solo estadisticas; NO copia ni guarda audio):
  1. Decodifica a mono 22.05 kHz y separa la parte percusiva (HPSS por filtros de mediana).
  2. Busca el tempo y la rejilla de 16 pasos; mide por semicorchea la probabilidad de transitorios graves/agudos.
  3. Mide el swing y la humanizacion (desviacion de tiempo) y la intensidad relativa de cada paso.
  4. Escribe una tabla C++ que la IA de DRUMLAB mezcla al generar su corpus de entrenamiento.
IMPORTANTE: el script avisa si el audio NO parece tener bateria (los graves no decaen como un bombo).
Despues de generar el .h, vuelve a compilar: la red se reentrena sola en el primer arranque (model_v2.bin nuevo).
"""
import argparse, subprocess, sys, os
import numpy as np
from scipy.ndimage import median_filter
from scipy.signal import find_peaks

SR, NFFT, HOP = 22050, 1024, 256
FPS = SR / HOP
WIN = np.hanning(NFFT).astype(np.float32)
GENRE_INDEX = {'indie': 1, 'folk': 5, 'lofi': 9}      # indices de dl::genreName
NAMES = {'indie': 'Indie Rock', 'folk': 'Folk', 'lofi': 'Lo-Fi'}


def load(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'],
                         capture_output=True).stdout
    if not raw:
        sys.exit(f'No pude decodificar {path} (esta ffmpeg instalado?)')
    return np.frombuffer(raw, dtype=np.float32)


def stft(x):
    n = 1 + (len(x) - NFFT) // HOP
    idx = np.arange(NFFT)[None, :] + HOP * np.arange(n)[:, None]
    return np.abs(np.fft.rfft(x[idx] * WIN, axis=1)).T.astype(np.float32)


def hpss(S):
    H = median_filter(S, size=(1, 17)); P = median_filter(S, size=(17, 1))
    return S * (P ** 2 / (H ** 2 + P ** 2 + 1e-12))


def band(S, lo, hi):
    return S[int(lo * NFFT / SR):int(hi * NFFT / SR)].sum(0)


def flux(env):
    l = np.log1p(100 * env / (env.max() + 1e-9) * 10)
    d = np.diff(l, prepend=l[0]); d[d < 0] = 0
    return d


def db(x): return 20 * np.log10(x + 1e-9)


def analyse(path):
    x = load(path)
    S = stft(x); P = hpss(S)
    bands = {'low': (40, 150), 'mid': (150, 2500), 'high': (5000, 10000)}
    fl = {k: flux(band(P, *v)) for k, v in bands.items()}
    allf = sum(f / (f.std() + 1e-9) for f in fl.values())
    ref = np.convolve(allf, np.ones(3) / 3, 'same'); n = len(ref)

    best = (-1, 0, 0)                                  # (puntaje, bpm, fase) sobre rejilla de corcheas
    for bpm in np.arange(60, 180.01, 0.5):
        t8 = 60 / bpm * FPS / 2
        k = np.arange(0, int((n - 2) / t8))
        for ph in np.linspace(0, t8, 16, endpoint=False):
            sc = np.interp(ph + k * t8, np.arange(n), ref).mean()
            if sc > best[0]: best = (sc, bpm, ph)
    sc, bpm, ph = best
    t8 = 60 / bpm * FPS / 2; k = np.arange(0, int((n - 2) / t8))
    rnd = [np.interp(r + k * t8 * 1.0013, np.arange(n), ref).mean() for r in np.linspace(0.1, t8, 16)]
    z = (sc - np.mean(rnd)) / (np.std(rnd) + 1e-9)       # confianza de la rejilla
    t16 = 60 / bpm * FPS / 4; ms16 = 1000 * t16 / FPS
    nbars = len(x) / SR / (60 / bpm * 4)

    # ---- comprobacion de bateria: un bombo real cae >12 dB en ~100 ms; una nota de guitarra/bajo no ----
    lowS = band(S, 40, 150)
    pk, _ = find_peaks(fl['low'], height=np.median(fl['low']) + 1.2 * fl['low'].std(), distance=int(0.05 * FPS))
    pk = pk[(pk > 3) & (pk < len(lowS) - 15)]
    kick_like = float(np.mean([db(lowS[p + 2]) - db(lowS[p + 10]) > 12 for p in pk])) if len(pk) else 0.0

    # ---- histogramas por semicorchea ----
    def hist(name):
        f = fl[name]
        pks, _ = find_peaks(f, height=np.median(f) + 1.2 * f.std(), distance=int(0.05 * FPS))
        pos = (pks - ph) / t16; st = np.round(pos); err = pos - st; ok = np.abs(err) < 0.45
        return st[ok].astype(int), err[ok] * ms16, f[pks][ok]
    lst, _, lv = hist('low')
    off = max((0, 4, 8, 12), key=lambda o: lv[((lst - o) % 16) == 0].sum())   # compas: el grave mas fuerte = tiempo 1
    out = {}
    for name in ('low', 'high'):
        st, e, a = hist(name)
        st = (st - off) % 16
        p = np.zeros(16); am = np.zeros(16); jit = []
        for s in range(16):
            m = st == s; p[s] = m.sum() / nbars
            if m.sum() > 3: am[s] = a[m].mean(); jit.append((e[m].std(), m.sum()))
        out[name] = {'p': p, 'amp': am / (am.max() + 1e-9), 'e': e, 'st': st}
    w = out['high']['p']
    jit_ms = float(np.average([j for j, _ in [(e, 1) for e in
              [out['high']['e'][out['high']['st'] == s].std() if (out['high']['st'] == s).sum() > 3 else 0 for s in range(16)]]],
              weights=w + 1e-9))
    odd = [s for s in range(1, 16, 2)]
    odd_off = float(np.mean([out['high']['e'][out['high']['st'] == s].mean() for s in odd if (out['high']['st'] == s).sum() > 3] or [0]))
    return dict(path=path, bpm=bpm, z=z, ms16=ms16, kick_like=kick_like, low=out['low'], high=out['high'],
                jit_ms=jit_ms, odd_off_ms=odd_off)


def aggregate(results):
    wts = np.array([float(np.clip(r['z'] / 10, 0.15, 1.0)) for r in results])      # menos peso si la rejilla es dudosa
    def wavg(f): return sum(w * f(r) for w, r in zip(wts, results)) / wts.sum()
    hat = np.clip(wavg(lambda r: r['high']['p']), 0, 1)
    low = wavg(lambda r: r['low']['p'])
    kick = np.clip((low - 0.6 * low.mean()) / (low.max() - 0.6 * low.mean() + 1e-9), 0, 1) ** 1.5 * 0.6
    vel = 55 + 55 * np.clip(wavg(lambda r: r['high']['amp']), 0, 1)
    jit = wavg(lambda r: r['jit_ms']); ms16 = wavg(lambda r: r['ms16'])
    humanize = int(round(np.clip(jit * 0.6 / (ms16 / 24) * 1.73, 1, 8)))     # std medida -> semiancho en ticks (1/24 de semicorchea)
    swing = float(np.clip(wavg(lambda r: r['odd_off_ms']) / (0.33 * ms16), 0, 0.3))
    return (np.round(hat * 100).astype(int), np.round(kick * 100).astype(int), np.round(vel).astype(int), humanize, round(swing, 2))


def arr(a): return '{ ' + ', '.join(str(int(v)) for v in a) + ' }'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for g in GENRE_INDEX: ap.add_argument('--' + g, nargs='*', default=[], help=f'canciones para {NAMES[g]}')
    ap.add_argument('--out', default='LearnedGrooves.h')
    a = ap.parse_args()

    rows = ''
    for g, gi in GENRE_INDEX.items():
        files = getattr(a, g)
        if not files: continue
        res = []
        for f in files:
            r = analyse(f); res.append(r)
            verdict = 'PARECE TENER BOMBO' if r['kick_like'] > 0.25 else 'sin bombo detectable (guitarra/voz?)'
            print(f"[{NAMES[g]}] {os.path.basename(f)[:34]:34s} bpm {r['bpm']:.0f} | confianza rejilla {r['z']:.1f} | bombo-like {100*r['kick_like']:.0f}% -> {verdict}")
        hat, kick, vel, hum, sw = aggregate(res)
        print(f"   hat  {hat.tolist()}\n   kick {kick.tolist()}\n   vel  {vel.tolist()}\n   humanize {hum} ticks, swing {sw}")
        rows += f"    // {NAMES[g]}\n    {{ {gi}, {arr(hat)},\n         {arr(kick)},\n         {arr(vel)},\n         {hum}, {sw}f }},\n"

    header = ('#pragma once\n#include "Common.h"\n\n// Generado por tools/learn_from_songs.py (solo estadisticas; no contiene audio)\nnamespace dl\n{\n'
              'struct LearnedGroove\n{\n    int genre;\n    uint8_t hat[16], kick[16], vel[16];\n    int humanize;        // ticks (1/24 de semicorchea)\n    float swing;\n};\n\n'
              f'inline const LearnedGroove kLearned[{rows.count("// ")}] = {{\n{rows}}};\n\n'
              'inline const LearnedGroove* learnedFor (int genre)\n{\n    for (const auto& l : kLearned) if (l.genre == genre) return &l;\n    return nullptr;\n}\n}\n')
    open(a.out, 'w').write(header)
    print('\nEscrito', a.out)


if __name__ == '__main__':
    main()
