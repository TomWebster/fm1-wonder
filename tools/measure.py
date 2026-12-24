#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""What tools/check.sh rendered: levels, clicks, and the tune's pitches against midi/*.mid."""
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import mido, numpy as np
from scipy.io import wavfile
O = Path(sys.argv[1]); MID = sorted((Path(__file__).resolve().parent.parent / "midi").glob("*.mid"))
db = lambda v: 20 * np.log10(v + 1e-9)


def one(f):
    sr, x = wavfile.read(f); x = x.astype(float) / 2 ** (8 * x.dtype.itemsize - 1); m = x.mean(1); c, kind = f.stem.split("-")
    s = f"{f.stem:9} peak {db(abs(x).max()):5.1f}  rms {db(np.sqrt((m ** 2).mean())):5.1f}"
    d = abs(np.diff(m)); s += f"  biggest step {d.max():.3f}"
    if kind == "tune":
        on = np.argmax(abs(m) > .01) / sr; good = n = 0; bad = []; t = 0.0
        ev = [(t := t + e.time, e) for e in mido.MidiFile(MID[int(c)]) if True]
        notes = [(a, e.note) for a, e in ev if e.type == "note_on" and e.channel == 0 and e.velocity]
        for (a, k), (b, _) in zip(notes, notes[1:]):
            i = int((on + a - notes[0][0] + .06) * sr); L = min(int((b - a) * sr) - int(.08 * sr), 8192)
            if i + L > len(m) or L < 3000: continue
            w = m[i:i + L] * np.hanning(L); F = abs(np.fft.rfft(w, 65536)); hz = lambda q: 440 * 2 ** ((q - 69) / 12) * 65536 / sr
            sc = [sum(F[max(0, int(hz(q) * h) - 6):int(hz(q) * h) + 7].max() * .8 ** h for h in (1, 2, 3)) for q in range(k - 11, k + 12)]
            n += 1; ok = int(np.argmax(sc)) == 11; good += ok
            if not ok: bad.append((round(a, 1), k, int(np.argmax(sc)) - 11))
        s += f"  tune {good}/{n} right {bad[:4] if bad else ''}"
    return s


if __name__ == "__main__":
    with ProcessPoolExecutor(5) as p:
        print("\n".join(p.map(one, sorted(O.glob("*.wav")))))
