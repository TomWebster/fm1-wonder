#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Writes midi/*.mid: seven carols, four parts each (ch 1 melody, 2 harmony, 3 bass, 4 bells).

The tunes are in the public domain (docs/SOURCES.md); the harmony, bass and bells are this project's own. Edit the
tables here, or edit the .mid files themselves in any sequencer; then tools/mid2c.py puts them in the firmware."""
import re, sys
from pathlib import Path
import mido

PC = dict(C=0, D=2, E=4, F=5, G=7, A=9, B=11)
KIND = {"": (0, 4, 7), "m": (0, 3, 7), "7": (0, 4, 7, 10), "m7": (0, 3, 7, 10), "sus": (0, 5, 7)}
# a melody: NOTE[#b]OCT:beats ; r = rest. Chords: SYMBOL[/BASS]:beats
CAROLS = [
 dict(id="silent", name="SILENT NIGHT", bpm=84, bar=3, transpose=-2, pat="arp3", prog=(0, 0, 0, 4),
  mel="G4:1.5 A4:.5 G4:1 E4:3 "*2 + "D5:2 D5:1 B4:3 C5:2 C5:1 G4:3 " + "A4:2 A4:1 C5:1.5 B4:.5 A4:1 G4:1.5 A4:.5 G4:1 E4:3 "*2
      + "D5:2 D5:1 F5:1.5 D5:.5 B4:1 C5:3 E5:3 C5:1.5 G4:.5 E4:1 G4:1.5 F4:.5 D4:1 C4:5 r:1",
  ch="C:12 G7:6 C:6 F:6 C:6 F:6 C:6 G7:6 C:3 Am:3 C/G:3 G7:3 C:6"),
 dict(id="hark", name="HARK THE HERALD", bpm=108, bar=4, transpose=0, pat="block", prog=(6, 1, 1, 4),
  mel="D4:1 G4:1 G4:1.5 F#4:.5 G4:1 B4:1 B4:1 A4:1 D5:1 D5:1 D5:1.5 C5:.5 B4:1 A4:1 B4:2 "
      "D4:1 G4:1 G4:1.5 F#4:.5 G4:1 B4:1 B4:1 A4:1 D5:1 A4:1 A4:1.5 F#4:.5 F#4:1 E4:1 D4:2 "
      + "D5:1 D5:1 D5:1 G4:1 C5:1 B4:1 B4:1 A4:1 "*2
      + "E5:1 E5:1 E5:1 D5:1 C5:1 B4:1 C5:2 A4:1 B4:.5 C5:.5 D5:1.5 G4:.5 G4:1 A4:1 B4:2 "
        "E5:1.5 E5:.5 E5:1 D5:1 C5:1 B4:1 C5:2 A4:1 B4:.5 C5:.5 D5:1.5 G4:.5 G4:1 A4:1 G4:2",
  ch="G:7 D:1 G:4 G:1 D:1 G:2 G:4 G:2 Em:1 A7:1 D:4 D:1 A7:1 D:2 G:4 C:1 G:2 D:1 G:4 C:1 G:2 D:1 "
     "C:3 E7:1 Am:1 E7:1 Am:2 D7:2 G:2 G/D:1 D7:1 G:2 C:3 E7:1 Am:1 E7:1 Am:2 D7:2 G:2 G/D:1 D7:1 G:2"),
 dict(id="wenceslas", name="GOOD KING WENCESLAS", bpm=126, bar=4, transpose=0, pat="oom", prog=(7, 0, 0, 4),
  mel="G4:1 G4:1 G4:1 A4:1 G4:1 G4:1 D4:2 E4:1 D4:1 E4:1 F#4:1 G4:2 G4:2 "*2
      + "D5:1 C5:1 B4:1 A4:1 B4:1 A4:1 G4:2 E4:1 D4:1 E4:1 F#4:1 G4:2 G4:2 "
        "D4:1 D4:1 E4:1 F#4:1 G4:1 G4:1 A4:2 D5:1 C5:1 B4:1 A4:1 G4:2 C5:2 G4:4",
  ch="G:3 D:1 G:2 G/B:2 C:1 G:1 C:1 D7:1 G:4 "*2 + "G:1 Am:1 G/B:1 D:1 G:1 D7:1 Em:2 C:1 G:1 Am:1 D7:1 G:4 "
     "G:2 C:1 D:1 Em:2 D:2 G:1 Am:1 G/B:1 D7:1 Em:2 C:2 G:4"),
 dict(id="godrest", name="GOD REST YE MERRY", bpm=116, bar=4, transpose=0, pat="oom", prog=(5, 0, 2, 4), pickup=1,
  mel="E4:1 E4:1 B4:1 B4:1 A4:1 G4:1 F#4:1 E4:1 D4:1 E4:1 F#4:1 G4:1 A4:1 B4:3 "*2
      + "B4:1 C5:1 A4:1 B4:1 C5:1 D5:1 E5:1 B4:1 A4:1 G4:1 E4:1 F#4:1 G4:1 A4:2 G4:1 A4:1 B4:2 C5:1 B4:1 B4:1 A4:1 G4:1 F#4:1 "
        "E4:2 G4:.5 F#4:.5 E4:1 A4:2 G4:1 A4:1 B4:1 C5:1 D5:1 E5:1 B4:1 A4:1 G4:1 F#4:1 E4:3",
  ch="r:1 Em:3 B7:1 Em:2 C:2 Em:2 Am:2 B7:3 r:1 Em:3 B7:1 Em:2 C:2 Em:2 Am:2 B7:4 "
     "Am:1 D7:1 G:2 G:2 B7:2 Em:1 A7:1 D:1 Em:1 D:2 G:2 G:2 C:1 G:1 G:2 Em:1 B7:1 Em:4 D:2 C:1 D:1 G:4 Em:2 Em:1 B7:1 Em:3"),
 dict(id="kings", name="WE THREE KINGS", bpm=126, bar=3, transpose=0, pat="waltz", prog=(5, 0, 0, 4),
  mel="B4:2 A4:1 G4:2 E4:1 F#4:1 G4:1 F#4:1 E4:3 "*2
      + "G4:2 G4:1 A4:2 A4:1 B4:2 B4:1 D5:1 C5:1 B4:1 A4:1 B4:1 A4:1 G4:2 F#4:1 E4:3 F#4:3.5 A4:2.5 "
        "G4:2 G4:1 G4:2 D4:1 G4:2 E4:1 G4:3 G4:2 G4:1 G4:2 D4:1 G4:2 E4:1 G4:3 G4:2 G4:1 A4:2 B4:1 C5:2 B4:1 A4:2 B4:1 "
        "G4:2 G4:1 G4:2 D4:1 G4:2 E4:1 G4:3",
  ch="Em:6 B7:3 Em:3 Em:6 B7:3 Em:3 Em:3 D:3 G:6 Am:3 Em:2 B7:1 Em:3 D7:6 G:6 C:3 G:3 G:6 C:3 G:3 Em:3 D:3 C:3 D:3 G:6 C:3 G:3"),
 dict(id="emmanuel", name="O COME EMMANUEL", bpm=92, bar=4, transpose=0, pat="block", prog=(3, 1, 1, 4), pickup=1,
  mel="E4:1 G4:1 B4:1 B4:1 B4:1 A4:1 C5:1 B4:1 A4:1 G4:3 A4:1 B4:1 G4:1 E4:1 G4:1 A4:1 F#4:1 E4:1 D4:1 E4:3 "
      "A4:1 A4:1 E4:1 E4:1 F#4:1 G4:2 F#4:1 E4:1 D4:3 G4:1 A4:1 B4:1 B4:1 B4:1 A4:1 C5:1 B4:1 A4:1 G4:3 "
      "D5:1 D5:3 B4:1 B4:3 B4:1 A4:1 C5:1 B4:1 A4:1 G4:3 A4:1 B4:1 G4:1 E4:1 G4:1 A4:1 F#4:1 E4:1 D4:1 E4:3",
  ch="Em:3 G:2 Am:2 Em:1 D:1 G:3 D:1 G:2 Em:2 D:2 Am:1 Bm:1 Em:3 Am:2 Em:2 Bm:1 Em:2 D:1 A:1 D:3 "
     "Em:1 D:1 G:2 Em:1 Am:2 Em:1 D:1 G:4 G:3 Bm:1 Em:4 Am:2 Em:1 D:1 G:3 D:1 G:2 Em:2 D:2 Am:1 Bm:1 Em:3"),
 dict(id="midwinter", name="BLEAK MIDWINTER", bpm=76, bar=4, transpose=0, pat="arp4", prog=(3, 2, 2, 4), pickup=0,
  mel="A4:1.5 Bb4:.5 C5:1 A4:1 G4:2 F4:2 G4:1.5 A4:.5 G4:1 D4:1 G4:3 r:1 A4:1.5 Bb4:.5 C5:1 A4:1 G4:2 F4:2 "
      "G4:1 A4:1 G4:1.5 F4:.5 F4:3 r:1 Bb4:1.5 A4:.5 Bb4:1 C5:1 D5:1 D5:1 A4:2 C5:1 A4:1 G4:1 F4:1 E4:3 r:1 "
      "A4:1.5 Bb4:.5 C5:1 A4:1 G4:2 F4:2 G4:1 A4:1 G4:1.5 F4:.5 F4:3 r:1",
  ch="F:4 Dm:4 Gm:4 C:4 F:4 Dm:4 Gm:2 C7:2 F:4 Bb:4 Bb:2 Dm:2 F/A:2 Bb:2 C:4 F:4 Dm:4 Gm:2 C7:2 F:4"),
]

# the words, a syllable a note: "-" joins it to the next, "_" is another note on the same syllable, "/" ends a line
WORDS = dict(
 silent="Si- _ lent night / Ho- _ ly night / All is calm / All is bright / Round yon Vir- _ gin / Mo- ther and Child / Ho- ly In- fant so / ten- der and mild / "
        "Sleep in hea- ven- ly / peace _ / Sleep _ in hea- ven- ly peace",
 hark="Hark! the her- ald an- gels sing _ / Glo- ry to the new- born King / Peace on earth and mer- cy mild _ / God and sin- ners re- con- ciled / "
      "Joy- ful all ye na- tions rise _ / Join the tri- umph of the skies _ / With the_an- gel- ic host pro- claim / Christ is _ born in Beth- le- hem / "
      "Hark! the her- ald an- gels sing / Glo- ry _ to the new- born King",
 wenceslas="Good King Wen- ces- las looked out / On the feast of Ste- phen / When the snow lay round a- bout / Deep and crisp and e- ven / "
           "Bright- ly shone the moon that night / Though the frost was cru- el / When a poor man came in sight / Gath'- ring win- ter fu- _ el",
 godrest="God rest ye mer- ry, gen- tle- men / Let no- thing you dis- may / Re- mem- ber Christ our Sa- _ viour / Was born on Christ- mas Day / "
         "To save us all from Sa- tan's power / When we were gone a- stray / O _ ti- dings of com- _ fort and joy / Com- fort and joy / "
         "O _ ti- _ dings of com- _ fort and joy",
 kings="We three kings of O- ri- ent are / Bear- ing gifts we tra- verse a- far / Field and foun- tain, moor and moun- _ tain / Fol- low- ing yon- der star / "
       "O _ / Star of won- der, star of night / Star with roy- al beau- ty bright / West- ward lead- ing, still pro- ceed- ing / Guide us to thy per- fect light",
 emmanuel="O come, O come, Em- man- _ _ u- el / And ran- som cap- tive Is- _ _ ra- el / That mourns in lone- ly ex- _ ile here / Un- til the Son of God _ _ ap- pear / "
          "Re- joice! Re- joice! / Em- man- _ _ u- el / Shall come to thee, O Is- _ _ ra- el",
 midwinter="In the bleak mid- win- ter / Fros- ty wind made moan / Earth stood hard as i- ron / Wa- ter like a stone / Snow had fall- en, snow on snow / "
           "Snow _ on _ snow / In the bleak mid- win- ter / Long _ a- _ go")
TPB = 24


def pitch(s):
    m = re.fullmatch(r"([A-G])([#b]?)(\d)", s)
    return PC[m[1]] + (m[2] == "#") - (m[2] == "b") + 12 * (int(m[3]) + 1)


def chord(s):
    m = re.fullmatch(r"([A-G][#b]?)(m7|m|7|sus)?(?:/([A-G][#b]?))?", s)
    f = lambda n: (PC[n[0]] + n.count("#") - n.count("b")) % 12
    return [(f(m[1]) + k) % 12 for k in KIND[m[2] or ""]], f(m[3] or m[1])


def voicing(pcs, prev, top):
    """three notes, the nearest to the last chord, under the tune"""
    import itertools
    want = pcs if len(pcs) == 3 else [pcs[0], pcs[1], pcs[3]]
    best = None
    for combo in itertools.product(range(4, 6), repeat=3):
        v = sorted(p + 12 * o for p, o in zip(want, combo))
        if v[2] - v[0] > 14 or v[0] < 50 or v[2] > 69:
            continue
        c = sum(abs(a - b) for a, b in zip(v, prev)) + 3 * max(0, v[2] - top) + abs(v[1] - 58) * .4
        if best is None or c < best[0]:
            best = (c, v)
    return best[1]


def build(c):
    parts, t, tr = [[] for _ in range(4)], 0.0, c["transpose"]
    mel = []
    for w in c["mel"].split():
        n, d = w.split(":")
        if n != "r":
            mel.append((t, float(d), pitch(n) + tr))
        t += float(d)
    end = round(t * TPB) / TPB
    pk, bar = c.get("pickup", 0), c["bar"]
    for a, d, n in mel:
        strong = abs((a - pk) % bar) < .01
        parts[0].append((a, d * .94, n, 104 if strong else 90))
    t, prev, lastbass = 0.0, [55, 59, 62], 43
    for w in c["ch"].split():
        s, d = w.split(":")
        d = float(d)
        if s != "r":
            pcs, b = chord(s)
            top = min([n - tr for a, l, n in mel if a < t + d and a + l > t] or [70])
            v = prev = voicing(pcs, prev, top)
            bn = min((b + 12 * o for o in range(2, 5) if 38 <= b + 12 * o <= 52), key=lambda n: abs(n - lastbass))
            lastbass = bn
            x = 0.0
            while x < d - .01:                    # a bar at a time, from the barline
                pos = (t + x - pk) % bar
                step = min(1.0, d - x)
                H = lambda n, a, l, vel: parts[1].append((a, l, n + tr, vel))
                p = c["pat"]
                if p == "block":
                    if x == 0 or pos < .01 or (bar == 4 and abs(pos - 2) < .01):
                        l = min(d - x, 2 - pos % 2 if bar == 4 else bar - pos)
                        for n in v: H(n, t + x, l * .95, 62)
                elif p in ("arp3", "arp4"):
                    for k in range(2):
                        i = int(pos * 2 + k) % 6
                        H([v[0], v[1], v[2], v[1] + 12 if v[1] + 12 < top + 3 else v[1], v[2], v[1]][i], t + x + k * .5, .9, 58 if i else 66)
                elif p == "waltz" or p == "oom":
                    if (pos > .5 if p == "waltz" else int(pos) % 2 == 1):
                        for n in v: H(n, t + x, .6, 56)
                    elif x == 0:
                        for n in v: H(n, t + x, .8, 44)
                if x == 0 or pos < .01 or (p == "oom" and int(pos) % 2 == 0):
                    l = min(d - x, bar - pos)
                    alt = p == "oom" and x and int(pos) == 2
                    parts[2].append((t + x, (min(l, 1.8) if p == "oom" else l) * .95, bn + (7 if alt and bn < 46 else 0) + tr, 84))
                if pos < .01:                     # bells: the chord's top, high up, on the barline, and an answer
                    parts[3].append((t + x, 1.0, v[2] + 24 + tr, 62))
                    if d - x > bar / 2:
                        parts[3].append((t + x + bar / 2, 1.0, v[1] + 24 + tr, 46))
                x += step
        t += d
    assert abs(t - end) < .02, (c["id"], "melody", end, "chords", t)
    return parts, end


def main(out):
    out.mkdir(exist_ok=True)
    for i, c in enumerate(CAROLS):
        parts, end = build(c)
        mf = mido.MidiFile(type=1, ticks_per_beat=TPB)
        head = mido.MidiTrack([mido.MetaMessage("track_name", name=c["name"]), mido.MetaMessage("set_tempo", tempo=mido.bpm2tempo(c["bpm"])),
                               mido.MetaMessage("time_signature", numerator=c["bar"], denominator=4),
                               mido.MetaMessage("end_of_track", time=round(end * TPB))])
        mf.tracks.append(head)
        for ch, (p, nm) in enumerate(zip(parts, ("Melody", "Harmony", "Bass", "Bells"))):
            GM = (0, 19, 48, 52, 10, 11, 56, 73)       # our eight instruments, as General MIDI programs
            ev = []
            for a, l, n, v in p:
                s = round(a * TPB)
                e = max(s + 1, min(round((a + l) * TPB), round(end * TPB)))
                ev += [(s, 1, n, v), (e, 0, n, 0)]
            if ch == 0:                                # each syllable on its note, as karaoke files do: "/" starts a line
                w, line = [], "/"
                for x in WORDS[c["id"]].split():
                    if x == "/": line = "/"; continue
                    w.append("" if x == "_" else line + (x[:-1] if x.endswith("-") else x + " ").replace("_", " ")); line = ""
                assert len(w) == len(p), (c["id"], "syllables", len(w), "notes", len(p))
                ev += [(round(a * TPB), .5, x, 0) for (a, *_), x in zip(p, w) if x]
            tr = mido.MidiTrack([mido.MetaMessage("track_name", name=nm), mido.Message("program_change", channel=ch, program=GM[c["prog"][ch]])])
            now = 0
            for tt, on, n, v in sorted(ev, key=lambda e: e[:2]):
                tr.append(mido.MetaMessage("lyrics", text=n, time=tt - now) if on == .5 else mido.Message("note_on" if on else "note_off", channel=ch, note=n, velocity=v, time=tt - now))
                now = tt
            mf.tracks.append(tr)
        mf.save(out / f"{i + 1}-{c['id']}.mid")
        print(f"{c['name']:22} {end:5.1f} beats  {[len(p) for p in parts]}")


if __name__ == "__main__":
    main(Path(__file__).resolve().parent.parent / "midi")
