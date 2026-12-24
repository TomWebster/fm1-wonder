# WONDER: Christmas carols for the M-VAVE FM-1

Seven carols, each with its own stained-glass window. They start as you remember them. Turn **WONDER** and the carol
opens into a slow, shimmering soundscape while its window ripples, turns and folds into a kaleidoscope. Press **HOME** and
it glides back.

![Silent Night](docs/screen-1.png) ![O Come Emmanuel, far out](docs/screen-wonder.png)

Silent Night, Hark! The Herald Angels Sing, Good King Wenceslas, God Rest Ye Merry, We Three Kings, O Come O Come Emmanuel,
In the Bleak Midwinter.

[Try it in the browser](https://tomwebster.github.io/fm1-wonder/emu/) or [install it](https://tomwebster.github.io/fm1-wonder/install/) from Chrome or Edge. Installing replaces the firmware on your FM-1: back up anything you want to keep first.

| Control | Does |
|---|---|
| PLAY | From the top, or stop |
| SELECT | The carol |
| **K1 WONDER** | From the plain carol to another world (also the mod wheel, CC 1) |
| K2 TIME | From the carol's own tempo to almost still |
| K3 SPACE | From a small room to an endless cathedral |
| K4 COLOUR | The instrument: as written, piano, organ, strings, choir, music box, glass, brass, flute |
| PRESETS | Ready-made looks: As Written, Music Box, Cathedral, Snowfall, Starlight, Heaven |
| ALGORITHM | Level |
| ENV LFO EDIT GLO | Choose what the knobs turn: melody, harmony, bass, bells. None lit: everything. SEL clears them. TIME is always for all |
| White keys, held | Bell shower, stutter, reverse, freeze, heaven, tape stop, under ice, echo; then the same eight again |
| Black keys | Bells that always fit the harmony |
| HOME | Glides back to the plain carol |
| REC | A surprise |
| SEQ | All the carols, one after another |
| ARP, OCT-/+ | Harmony broken into single notes; the key, down or up |
| FX | The words, on or off |
| SAVE | Keeps it all |

MIDI in (USB, TRS): notes play along with the tune's instrument, CC 1 and CC 20-23 are the knobs, program change picks the carol.

The words take the knobs' place on the screen after three seconds without a touch, each sung in gold as its note sounds.

## Your own carols
Edit the files in `midi/` in any sequencer (channel 1 melody, 2 harmony, 3 bass, 4 bells; lyric events on the tune's notes are the words, "/" starting each line), then `python3 tools/mid2c.py` and
build again. `tools/make_midi.py` writes the originals and overwrites your edits.

## Building
`git clone --recursive`, then `./build.sh` (hardware), `./build.sh --web` (browser) or `./build.sh --host` (simulator, for
`tools/check.sh`). See `base/README.md` for the toolchain.

## Credits and licence
MPL-2.0. Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and felucca-bsp by Leo Kuroshita.
The reverb's layout was learnt from [MONODRONE](https://github.com/monoeater/FM-1_Monodrone). The tunes are in the public domain
(`docs/SOURCES.md`); there are no samples.
