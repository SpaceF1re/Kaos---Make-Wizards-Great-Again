#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Cuts loops out of recordings for tools/mkbreaks.c:  tools/cutbreaks.py RECORDINGS_DIR [breaks]

The table says where each break is, roughly; the drummer's own hits settle the rest: the tempo and the downbeat are fitted
to them, and each slice marker is put on the hit nearest its eighth note. Writes breaks/NAME.wav (22,050 Hz mono, exactly
that many bars) and breaks/NAME.cut (tempo, then the 16 slices' starts in seconds). Needs numpy."""
import os, sys, wave
import numpy as np

#  name        file (its end)                               start  bars  BPM    turn: a one-bar loop that starts early, in sixteenths
CUTS = [
    ("AMEN",     "the_winstons_amen_brother.wav",             1.83,  4, 142.0, 0),
    ("FUNKY",    "james_brown_funky_drummer.wav",             5.24,  2, 97.6,  0),
    ("THINK",    "lyn_collins_think_about_it_break_1.wav",    0.03,  1, 113.6, 0),
    ("APACHE",   "incredible_bongo_band_apache.wav",          6.36,  2, 117.3, 0),
    ("IMPEACH",  "the_honey_drippers_impeach_the_president.wav", 0.0, 1, 96.9, 2),
    ("HOTPANTS", "20th_century_steel_band_hot_pants.wav",     0.0,   1, 121.2, 0),
    ("SYNTHSUB", "melvin_bliss_synthetic_substitution.wav",   0.0,   2, 93.8,  0),
    ("HIHACHE",  "lafayette_afro_rock_band_hihache.wav",      4.86,  2, 105.8, 0),
]
SR = 22050


def read(path):
    with wave.open(path) as w:
        n, sr = w.getnchannels(), w.getframerate()
        assert w.getsampwidth() == 2, path + ": 16-bit WAV, please"
        x = np.frombuffer(w.readframes(-1), np.int16).astype(float).reshape(-1, n).mean(1) / 32768
    F = np.fft.rfft(x)                                      # to 22,050 Hz, in the frequency domain
    m = int(round(len(x) * SR / sr))
    G = np.zeros(m // 2 + 1, complex)
    k = min(len(F), len(G) - 1)
    G[:k] = F[:k]
    return np.fft.irfft(G, m) * m / len(x)


def hits(x):
    """times and strengths of the attacks, to about a millisecond"""
    h, w = 22, 110
    y = np.diff(x, prepend=0) + 0.3 * x                     # the top counts more
    c = np.concatenate([[0], np.cumsum(y * y)])
    n = (len(x) - 2 * w) // h
    i = np.arange(n) * h + w
    after, before = c[i + w] - c[i], c[i] - c[i - w]
    d = np.log((after + 1e-5) / (before + 1e-5)) * np.sqrt(after / (after.max() + 1e-9)) ** .5
    t = [j for j in range(n) if d[j] > .5 and d[j] == d[max(0, j - 30):j + 31].max()]
    return np.array([i[j] / SR for j in t]), np.array([d[j] for j in t])


def main():
    src, out = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "breaks"
    os.makedirs(out, exist_ok=True)
    for name, f, start, bars, bpm, turn in CUTS:
        path = [os.path.join(src, p) for p in sorted(os.listdir(src)) if p.endswith(f)]
        if not path:
            print(name, "- no", f)
            continue
        x = read(path[0])
        t, w = hits(x)
        exact = bars * 240 / bpm
        whole = abs(len(x) / SR - exact) < .012 and start == 0     # the file is the loop: its length is the tempo
        if whole:
            six, s0 = len(x) / SR / bars / 16, 0.0
        else:
            six, s0 = 15 / bpm, start
            for tol in (.45, .3, .2, .2):                   # hits near a sixteenth pull the grid on to themselves
                k = np.round((t - s0) / six)
                m = (abs((t - s0) / six - k) < tol) & (k >= 0) & (k <= bars * 16)
                A = np.stack([np.ones(m.sum()), k[m]], 1) * w[m, None]
                s0, six = np.linalg.lstsq(A, t[m] * w[m], rcond=None)[0]
            s0 -= .004                                      # a hair early, so that no attack is cut
        n = int(round(six * 16 * bars * SR))
        a = int(round(s0 * SR))
        y = np.zeros(n)
        q = x[max(a, 0):max(a, 0) + n]
        y[:len(q)] = q
        if turn:
            y = np.roll(y, -int(round(turn * six * SR)))
        th, wh = hits(np.concatenate([y, y[:2000]]))
        cut, off = [], []
        for i in range(16):
            g = (i % (bars * 8)) * 2 * six
            near = [(wj * (1 - abs(tj - g) / .05), tj) for tj, wj in zip(th, wh) if abs(tj - g) < .035]
            v = max(near)[1] - .003 if near and i % (bars * 8) else g
            off.append(1000 * (v - g))
            cut.append(max(v, 0))
        y *= .95 / abs(y).max()
        with wave.open(os.path.join(out, name + ".wav"), "wb") as o:
            o.setnchannels(1); o.setsampwidth(2); o.setframerate(SR)
            o.writeframes((y * 32767).astype("<i2").tobytes())
        with open(os.path.join(out, name + ".cut"), "w") as o:
            o.write("%.3f\n" % (15 / six) + "".join("%.5f\n" % v for v in cut))
        print("%-9s %d bar%s at %6.2f BPM from %.3f s%s; hits off the grid by (ms): %s"
              % (name, bars, "s" if bars > 1 else " ", 15 / six, s0, " turned" if turn else "", " ".join("%.0f" % v for v in off)))


main()
