/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 the WONDER project */
/* WONDER's sound: a score player (carols.h, from midi/), eight synthesised instruments, and the chain that WONDER
 * opens: a second voice under each note, a canon, echo, grains, a phaser, and a reverb with an octave shimmer.
 * At WONDER 0 and TIME 0 the carol is exactly the MIDI file. */
#pragma once
#include <stdint.h>

enum { P_MEL, P_HAR, P_BASS, P_BELL, NPART };
enum { I_PIANO, I_ORGAN, I_STRINGS, I_CHOIR, I_BOX, I_GLASS, I_BRASS, I_FLUTE, NINST };
enum { FX_SHOWER, FX_STUTTER, FX_REVERSE, FX_FREEZE, FX_HEAVEN, FX_TAPE, FX_WATER, FX_DUB, NFX };

typedef struct {                         /* UI -> render: written any time, glided by the render */
    uint8_t wonder[NPART], space[NPART], level[NPART];   /* 0..127; level 100 is as written */
    uint8_t colour[NPART];               /* 0 as the MIDI file says, else 1 + I_* */
    uint8_t time;                        /* 0 the carol's own tempo .. 127 almost still */
    uint8_t carol, play, fx, arp;        /* fx: bit FX_*, while held */
    int8_t key;                          /* semitones */
    uint16_t ring;                       /* black keys held: each rings a note of the harmony */
} eng_ctl_t;
extern volatile eng_ctl_t eng_ctl;

extern volatile uint8_t eng_meter[NPART];    /* 0..255 */
extern volatile int8_t eng_note;             /* the tune's note now, -1 resting */
extern volatile uint8_t eng_hit;             /* counts the tune's notes */
extern volatile uint8_t eng_ends;            /* counts the times a carol has reached its end */
extern volatile uint8_t eng_pos;             /* 0..255 through the carol */

extern volatile int16_t eng_word;            /* the tune's note that sounded last, counted from the top; -1 before the first */

void eng_init(void);
void eng_render(float *lr, uint32_t n);
void eng_panic(void);
void eng_live(int note, int vel);            /* a MIDI note played along (vel 0: off); in the render */
const char *eng_carol_name(int i);
int eng_carol_count(void);
const char *eng_line(int c, int note, int next, int *sung);   /* the words at a note (next 1: the line after), 0 none */
