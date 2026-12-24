#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# The control tests, every carol at three depths of WONDER, and the tune alone against its MIDI file: all at once, a few
# seconds. Leaves build/check/*.wav and *.png. Needs numpy, scipy, mido and Pillow for the measurements.
cd "$(dirname "$0")/.." || exit 1
H=app/build/host/christmas-carols_host; O=$PWD/build/check; rm -rf "$O"; mkdir -p "$O/t"; J=${JOBS:-5}
one() { IFS=: read -r c n k1 k2 k3 lev <<< "$1"; d=$O/$c-$n; mkdir -p "$d"
  { echo "master 4096"; echo "wait 400"; [ "$c" -gt 0 ] && echo "turn SELECT $((c*2))"; [ "$k1" -gt 0 ] && printf "turn K1 $k1\nturn K2 $k2\nturn K3 $k3\n"
    [ -n "$lev" ] && printf "tap LFO\ntap EDIT\ntap GLO\nturn ALGO -60\ntap SEL\nturn K3 -60\n"
    printf "wait 2500\nwav $c-$n.wav\ntap PLAY\nwait 14000\nshot $c-$n.png\nwait 11000\nwavstop\n"; } > "$d/s.txt"
  $H "$d/s.txt" "$d" > "$d/log" 2>&1 || echo "FAIL $c-$n"; mv "$d/$c-$n".* "$O/"; }
export -f one; export H O
{ $H app/tests/basic.txt "$O/t" > "$O/t/log" 2>&1 || echo "FAIL controls"; grep -v "  ok" "$O/t/log"; echo "controls: $(grep -c '  ok' "$O/t/log") ok"; } &
for c in 0 1 2 3 4 5 6; do for w in plain:0:0:0 dreamy:30:8:10 wonder:64:22:30 tune:0:0:0:solo; do echo "$c:$w"; done; done | xargs -P "$J" -I{} bash -c 'one {}'
wait
python3 tools/measure.py "$O"
