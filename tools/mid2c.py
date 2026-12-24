#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""midi/*.mid -> app/carols.h. Channels 1-4 are melody, harmony, bass and bells; the track name is the carol's name; the
program of each channel picks the nearest of the firmware's eight instruments."""
from pathlib import Path
import mido
ROOT = Path(__file__).resolve().parent.parent
GM = {0: 0, 19: 1, 48: 2, 52: 3, 10: 4, 11: 5, 56: 6, 73: 7}


def inst(p):
    if p in GM: return GM[p]
    return 0 if p < 8 else 4 if p < 16 else 1 if p < 24 else 0 if p < 40 else 2 if p < 52 else 3 if p < 56 else 6 if p < 72 else 7 if p < 80 else 5


o = ["/* Written by tools/mid2c.py from midi/*.mid: do not edit */", "#pragma once",
     "typedef struct { uint16_t t, len; uint8_t note, vel; } ev_t;   /* 24 ticks a beat */",
     "typedef struct { const char *name; uint16_t bpm, end; uint8_t bar, prog[4]; uint16_t n[4]; const ev_t *ev[4]; const char *const *line; const uint8_t *in, *to; } carol_t;   /* the words: a tune note's line, and how far it has sung */"]
rows = []
for f in sorted((ROOT / "midi").glob("*.mid")):
    m = mido.MidiFile(f)
    sc = 24 / m.ticks_per_beat
    lyr = {}
    name, bpm, bar, end, prog, ev = f.stem.upper(), 100, 4, 0, [0] * 4, [[] for _ in range(4)]
    for ti, tr in enumerate(m.tracks):
        t, on = 0, {}
        for x in tr:
            t += x.time
            if x.type == "track_name" and ti == 0: name = x.name
            elif x.type == "set_tempo": bpm = round(mido.tempo2bpm(x.tempo))
            elif x.type == "time_signature": bar = x.numerator
            elif x.type == "lyrics": lyr[round(t * sc)] = lyr.get(round(t * sc), "") + x.text
            elif x.type == "program_change" and x.channel < 4: prog[x.channel] = inst(x.program)
            elif x.type in ("note_on", "note_off") and x.channel < 4:
                k = (x.channel, x.note)
                if k in on:
                    a, v = on.pop(k)
                    ev[x.channel].append((round(a * sc), max(1, round((t - a) * sc)), x.note, v))
                if x.type == "note_on" and x.velocity: on[k] = (t, x.velocity)
        end = max(end, round(t * sc))
    if not ev[0]: raise SystemExit(f"{f}: no melody on channel 1")
    i = len(rows)
    for p in range(4):
        e = sorted(ev[p]) or [(0, 1, 60, 0)]
        o.append(f"static const ev_t EV{i}_{p}[] = {{" + ",".join("{%d,%d,%d,%d}" % q for q in e) + "};")
        ev[p] = e
    lines, inn, to = [], [], []
    for a, *_ in ev[0]:                                # words on no note are left out
        s = lyr.get(a, "")
        if s[:1] in ("/", "\\", "\n", "\r") or not lines: lines.append(""); s = s.lstrip("/\\\n\r")
        lines[-1] += "".join(ch for ch in s.upper().replace("\u2019", "'") if " " <= ch <= "_" and ch not in '"\\')
        inn.append(len(lines) - 1); to.append(len(lines[-1].rstrip()))
    has = any(lines)
    if has:
        o.append(f"static const char *const LN{i}[] = {{" + ",".join('"%s"' % q.strip() for q in lines) + ", 0};")
        o.append(f"static const uint8_t IN{i}[] = {{{','.join(map(str, inn))}}}, TO{i}[] = {{{','.join(map(str, to))}}};")
    rows.append('    {"%s", %d, %d, %d, {%s}, {%s}, {%s}, %s},' % (name.replace('"', ""), bpm, end, bar, ",".join(map(str, prog)),
                ",".join(str(len(e)) for e in ev), ",".join(f"EV{i}_{p}" for p in range(4)), f"LN{i}, IN{i}, TO{i}" if has else "0, 0, 0"))
o += [f"#define NCAROL {len(rows)}", "static const carol_t CAROL[NCAROL] = {", *rows, "};", ""]
(ROOT / "app/carols.h").write_text("\n".join(o))
print(len(rows), "carols,", sum(len(x) for x in o), "bytes of source")
