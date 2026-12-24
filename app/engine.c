/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 the WONDER project */
/* The engine (engine.h). Single-precision float only, no 64-bit multiplies (base/bsp/docs/CPU.md). The reverb, the echo and
 * the grains come from EURODRONE's engine, by the same author; its layout was learnt from MONODRONE (monoeater, MPL-2.0). */
#include "plat.h"
#include "fastmath.h"
#include "engine.h"
#include "carols.h"

#define SR 44100.0f
#define MAXN 256u
#define NV 20
#define NGRAIN 8
volatile eng_ctl_t eng_ctl;
volatile uint8_t eng_meter[NPART], eng_hit, eng_ends, eng_pos;
volatile int8_t eng_note = -1;
volatile int16_t eng_word = -1;

static uint32_t rs = 0x2545F491u;
static uint32_t rnd(void) { uint32_t x = rs; x ^= x << 13; x ^= x >> 17; x ^= x << 5; rs = x; return x >> 3; }
static float rndu(void) { return (float)(rnd() & 0xFFFFu) * (1.0f / 65536.0f); }
static inline float cl(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static inline float sm(float a, float b, float x) { x = cl((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
static inline float wr(float p) { return p - fm_floorf(p); }
static inline float sn(float p)          /* sin(2 pi p), p in 0..1 */
{
    float t = p - 0.5f, y = 8.0f * t - 16.0f * t * (t < 0.0f ? -t : t);
    return -(y + 0.225f * (y * (y < 0.0f ? -y : y) - y));
}
static inline float soft(float x) { x = cl(x, -1.5f, 1.5f); return x - 0.148148148f * x * x * x; }
static inline float dn(float x) { return x > -1e-12f && x < 1e-12f ? 0.0f : x; }

/* ------------------------------------------------------------------------------------------ instruments --- */
#define TN 512u
#define REGS 5                           /* a table an octave: up to C3, C4, C5, C6, and above */
static int16_t tab[NINST][REGS][TN + 1u] PLAT_POOL;
typedef struct {
    float at, t60, sus, rel;             /* s; the fall's length (0: held), what it falls to, the release */
    float cut, env, ced;                 /* the low-pass: harmonics let through, how many more at first, how fast they go */
    float g2, r2, vib, gain;             /* the second oscillator: level, ratio; vibrato, cents */
} inst_t;
static const inst_t INST[NINST] = {
    /* PIANO     */ {0.002f, 7.0f, 0.0f, 0.18f, 3.0f, 14.0f, 3.5f, 0.35f, 1.0008f, 0.0f, 0.80f},
    /* ORGAN     */ {0.012f, 0.0f, 1.0f, 0.09f, 30.0f, 0.0f, 1.0f, 0.45f, 1.0015f, 3.0f, 0.42f},
    /* STRINGS   */ {0.090f, 0.0f, 1.0f, 0.30f, 14.0f, 0.0f, 1.0f, 0.90f, 1.0050f, 9.0f, 0.44f},
    /* CHOIR     */ {0.110f, 0.0f, 1.0f, 0.35f, 24.0f, 0.0f, 1.0f, 0.85f, 1.0060f, 16.0f, 0.56f},
    /* MUSIC BOX */ {0.001f, 3.2f, 0.0f, 0.60f, 8.0f, 12.0f, 9.0f, 0.22f, 5.404f, 0.0f, 0.66f},
    /* GLASS     */ {0.004f, 5.0f, 0.0f, 0.90f, 8.0f, 0.0f, 1.0f, 0.30f, 2.7565f, 0.0f, 0.62f},
    /* BRASS     */ {0.035f, 0.0f, 0.86f, 0.12f, 9.0f, 5.0f, 6.0f, 0.30f, 1.0020f, 7.0f, 0.46f},
    /* FLUTE     */ {0.045f, 0.0f, 1.0f, 0.12f, 12.0f, 0.0f, 1.0f, 0.18f, 1.0020f, 13.0f, 0.70f}};
/* what sounds under each instrument as WONDER opens */
static const uint8_t UNDER[NINST] = {I_CHOIR, I_CHOIR, I_CHOIR, I_STRINGS, I_GLASS, I_CHOIR, I_STRINGS, I_GLASS};

static float bump(float f, float c, float w) { f = (f - c) / w; return 1.0f / (1.0f + f * f); }
static float harm(int k, int h, float f)     /* harmonic h of instrument k, lying at f Hz */
{
    static const float DRAW[9] = {0.0f, 1.0f, 0.75f, 0.42f, 0.5f, 0.10f, 0.24f, 0.05f, 0.30f};
    static const float FL[6] = {0.0f, 1.0f, 0.34f, 0.12f, 0.05f, 0.02f};
    float x = (float)h;
    switch (k) {
    case I_PIANO: return fm_powf(x, -1.05f) * (h % 7 == 0 ? 0.3f : 1.0f) * (0.75f + 0.25f * bump(f, 400.0f, 500.0f));
    case I_ORGAN: return h < 9 ? DRAW[h] : h == 12 || h == 16 ? 0.10f : 0.0f;
    case I_STRINGS: return 1.0f / x * (0.5f + 0.9f * bump(f, 480.0f, 200.0f) + 0.8f * bump(f, 1300.0f, 700.0f) + 0.4f * bump(f, 2800.0f, 900.0f));
    case I_CHOIR: return fm_powf(x, -0.75f) * (0.07f + 1.3f * bump(f, 620.0f, 130.0f) + 0.75f * bump(f, 1080.0f, 150.0f) + 0.40f * bump(f, 2700.0f, 260.0f) + 0.12f * bump(f, 3300.0f, 300.0f)
                                        + (h == 1 ? 0.35f : 0.0f));
    case I_BOX: return h == 1 ? 1.0f : h == 2 ? 0.12f : h == 3 ? 0.20f : 0.0f;
    case I_GLASS: return h == 1 ? 1.0f : h == 2 ? 0.05f : 0.0f;
    case I_BRASS: return fm_powf(x, -0.55f) * (0.25f + 1.0f * bump(f, 1250.0f, 800.0f));
    default: return h < 6 ? FL[h] : 0.0f;
    }
}
static void tables(void)
{
    static float w[TN];
    uint32_t i;
    int k, r, h;
    for (k = 0; k < NINST; k++)
        for (r = 0; r < REGS; r++) {
            float top = 130.8f * (float)(1 << r), mid = top * 0.75f, e = 0.0f;
            int nh = (int)(13000.0f / top);
            nh = nh > 60 ? 60 : nh;
            for (i = 0; i < TN; i++) w[i] = 0.0f;
            for (h = 1; h <= nh; h++) {
                float a = harm(k, h, mid * (float)h);
                uint32_t p = (uint32_t)(h * h * 37) & (TN - 1u);     /* spread phases: a lower crest */
                if (a < 0.002f) continue;
                e += a * a;
                for (i = 0; i < TN; i++, p = (p + (uint32_t)h) & (TN - 1u))
                    w[i] += a * sn((float)p * (1.0f / (float)TN));
            }
            e = 7600.0f / fm_sqrtf(0.5f * e + 1e-9f);     /* equal loudness: rms 7600 */
            for (i = 0; i < TN; i++) tab[k][r][i] = (int16_t)cl(w[i] * e, -32700.0f, 32700.0f);
            tab[k][r][TN] = tab[k][r][0];
        }
}

/* ----------------------------------------------------------------------------------------------- voices --- */
typedef struct {
    const int16_t *t1, *t2;
    float p1, p2, inc, r2, g2, lpl, env, peak, left, age, vel, pan, drift, vph;   /* left: ticks to the release; 1e9 held */
    uint8_t on, rel, part, inst, note, live, up;
} vox_t;
static vox_t V[NV];
static float bus[NPART][2][MAXN];
static float W[NPART], S[NPART], L[NPART], TM, wavg, savg, blockdt = 256.0f / SR, tape, bpm = 90.0f, speed = 1.0f, adv, now_s;
static uint8_t chord[3] = {60, 64, 67}, chord_i;

static int inst_of(int part)
{
    int c = eng_ctl.colour[part];
    return c && c <= NINST ? c - 1 : CAROL[eng_ctl.carol % NCAROL].prog[part] % NINST;
}
static vox_t *note_on(int part, int inst, int note, float vel, float ticks)
{
    vox_t *v = 0;
    int i, r;
    float best = 1e9f, w = W[part], f;
    note += eng_ctl.key;
    if (note < 24 || note > 108) return 0;
    for (i = 0; i < NV; i++) {                   /* a free one, else the quietest that is let go */
        float s = !V[i].on ? -1.0f : V[i].env * (V[i].rel ? 0.3f : 1.0f) + (V[i].age < 0.05f ? 2.0f : 0.0f);
        if (s < best) { best = s; v = &V[i]; }
    }
    f = 440.0f * fm_exp2f(((float)note - 69.0f) / 12.0f);
    r = note < 48 ? 0 : note < 60 ? 1 : note < 72 ? 2 : note < 84 ? 3 : 4;
    v->on = 1; v->rel = 0; v->part = (uint8_t)part; v->inst = (uint8_t)inst; v->note = (uint8_t)note; v->live = 0;
    v->t1 = v->t2 = tab[inst][r];
    v->r2 = INST[inst].r2;
    v->g2 = INST[inst].g2;
    if (inst == I_BOX || inst == I_GLASS) v->t2 = tab[I_GLASS][4];   /* a pure partial, out of tune with the first */
    if (w > 0.10f) {                             /* the wonder underneath: another voice, sometimes an octave off */
        int o = w > 0.45f && part != P_BASS ? (int)(rnd() % 3u) : part == P_BASS ? 1 : 0, rr = r + (o == 1);
        v->t2 = tab[UNDER[inst]][rr > 4 ? 4 : rr];
        v->r2 = (o == 0 ? 1.004f : o == 1 ? 2.006f : 0.5012f);
        v->g2 = v->g2 + (1.0f - v->g2) * sm(0.10f, 0.7f, w);
    }
    v->inc = f / SR;
    v->p1 = v->p2 = 0.0f;
    v->lpl = v->env = 0.0f;
    v->peak = 0;
    v->up = 1;
    v->vel = vel * vel * INST[inst].gain * (note < 45 ? 1.15f : 1.0f);
    v->left = ticks;
    v->age = 0.0f;
    v->drift = 2.0f * rndu() - 1.0f;
    v->vph = rndu();
    v->pan = part == P_MEL ? 0.0f : part == P_HAR ? cl(((float)note - 60.0f) * 0.05f, -0.5f, 0.5f) : part == P_BASS ? 0.0f : cl(((float)(note % 7) - 3.0f) * 0.22f, -0.7f, 0.7f);
    return v;
}
static void vox(vox_t *v, uint32_t n)
{
    const inst_t *in = &INST[v->inst];
    float w = W[v->part], inc, inc2, c, k, to, a, gl, gr, pan, *l = bus[v->part][0], *r = bus[v->part][1], g1, g2, e = v->env, lp = v->lpl;
    float hold = cl(sm(0.15f, 0.9f, w) * 0.55f + sm(0.1f, 0.6f, TM) * 0.35f, 0.0f, 0.7f), stretch = 1.0f + 3.0f * w + 4.0f * TM;
    const int16_t *t1 = v->t1, *t2 = v->t2;
    uint32_t i;
    v->age += blockdt;
    if (!v->rel && v->left < 1e8f && (v->left -= adv) <= 0.0f) v->rel = 1;
    v->vph = wr(v->vph + 5.3f * blockdt);
    /* pitch: vibrato once settled, a slow drift as WONDER opens, the tape */
    k = in->vib * sm(0.2f, 0.9f, v->age) * sn(v->vph) + w * w * 24.0f * sn(wr(now_s * (0.11f + 0.05f * v->drift) + v->vph * 0.0f + v->drift)) + tape * 1200.0f;
    inc = v->inc * fm_exp2f(k * (1.0f / 1200.0f));
    inc2 = inc * v->r2;
    if (inc2 > 0.45f) inc2 = 0.0f;
    a = in->at + sm(0.2f, 1.0f, w) * (v->part == P_BELL ? 0.15f : 0.9f);
    if (v->rel) { to = 0.0f; k = in->rel * (1.0f + 9.0f * w * w + 3.0f * w) * 0.4f; }
    else if (v->up) { to = 1.25f; k = a * 0.6f; if (e >= 1.0f) v->up = 0; }
    else if (in->t60 > 0.0f) { to = hold; k = in->t60 * stretch * 0.145f * fm_exp2f((60.0f - (float)v->note) * (1.0f / 24.0f)); }
    else { to = in->sus; k = 0.12f; }
    k = 1.0f - fm_expf(-1.0f / (cl(k, 0.0006f, 30.0f) * SR));
    /* brightness: in harmonics, so every note keeps its instrument's character */
    c = in->cut + in->env * (0.3f + 0.9f * v->vel / in->gain) * fm_expf(-v->age * in->ced);
    if (w > 0.05f) c *= 1.0f + w * 0.55f * sn(wr(now_s * 0.07f + v->drift * 0.5f + 1.0f));
    c = 1.0f - fm_expf(-FM_TWO_PI * cl(c * inc, 0.0f, 0.4f));
    pan = cl(v->pan + w * 0.8f * sn(wr(now_s * 0.09f + 0.5f * v->drift + 1.0f)), -1.0f, 1.0f);
    gl = fm_sqrtf(0.5f - 0.5f * pan) * 1.414f; gr = fm_sqrtf(0.5f + 0.5f * pan) * 1.414f;
    g1 = v->vel * (1.0f / 32768.0f) * (1.0f - 0.35f * w);
    g2 = v->vel * (1.0f / 32768.0f) * v->g2 * (v->inst == I_BOX && w <= 0.10f ? fm_expf(-v->age * 7.0f) : 1.0f);
    for (i = 0; i < n; i++) {
        float x = v->p1 * (float)TN, y;
        uint32_t j = (uint32_t)x;
        x = (float)t1[j] + (float)(t1[j + 1u] - t1[j]) * (x - (float)j);
        y = v->p2 * (float)TN;
        j = (uint32_t)y;
        y = (float)t2[j] + (float)(t2[j + 1u] - t2[j]) * (y - (float)j);
        if ((v->p1 += inc) >= 1.0f) v->p1 -= 1.0f;
        if ((v->p2 += inc2) >= 1.0f) v->p2 -= 1.0f;
        lp += (x * g1 + y * g2 - lp) * c;
        e += (to - e) * k;
        x = lp * e;
        l[i] += x * gl;
        r[i] += x * gr;
    }
    v->env = e;
    v->lpl = dn(lp);
    if ((v->rel || !v->up) && e < 0.0006f) v->on = 0;
}

/* ------------------------------------------------------------------------------------------- the score --- */
static float pos = -12.0f;
static uint16_t cur[NPART];
static uint8_t cur_carol = 255, was_play, ended;
typedef struct { float left, vel; uint8_t note, part, inst; } later_t;
static later_t Q[12];
static float shower_t;
static uint16_t was_ring;
static uint8_t was_fx, shower_n;

static void later(float s, int part, int inst, int note, float vel)
{
    int i;
    for (i = 0; i < 12; i++)
        if (Q[i].left <= 0.0f) {
            Q[i].left = s; Q[i].vel = vel; Q[i].note = (uint8_t)note; Q[i].part = (uint8_t)part; Q[i].inst = (uint8_t)inst;
            return;
        }
}
static void rewind_score(void) { int p; for (p = 0; p < NPART; p++) cur[p] = 0; pos = -12.0f; ended = 0; eng_word = -1; }
static void let_go(void) { int i; for (i = 0; i < NV; i++) if (!V[i].live) V[i].rel = 1; }
static void step_score(void)
{
    const carol_t *c;
    int p, i;
    if (eng_ctl.carol != cur_carol) { cur_carol = eng_ctl.carol; let_go(); rewind_score(); }
    c = &CAROL[cur_carol % NCAROL];
    bpm = (float)c->bpm;
    if (eng_ctl.play && !was_play) rewind_score();
    if (!eng_ctl.play && was_play) { let_go(); for (i = 0; i < 12; i++) Q[i].left = 0.0f; eng_note = -1; }
    was_play = eng_ctl.play;
    speed = fm_exp2f(-5.5f * TM - 1.0f * wavg * wavg);
    adv = blockdt * bpm * (24.0f / 60.0f) * speed * fm_exp2f(tape);
    if (eng_ctl.fx >> FX_FREEZE & 1u) adv = 0.0f;
    if (!was_play) return;
    pos += adv;
    for (p = 0; p < NPART; p++)
        while (cur[p] < c->n[p] && (float)c->ev[p][cur[p]].t <= pos) {
            const ev_t *e = &c->ev[p][cur[p]++];
            float vel = (float)e->vel * (1.0f / 127.0f), len = (float)e->len, w = W[p];
            int note = e->note, in = inst_of(p);
            if (p == P_HAR) {
                chord[chord_i] = e->note;
                chord_i = (uint8_t)((chord_i + 1u) % 3u);
                if (w > 0.45f && rndu() < 0.5f * w) note += rnd() & 1u ? 12 : -12;
                len *= 1.0f + 1.5f * w;
                if (eng_ctl.arp) { later(0.001f + (float)(chord_i * 60) / bpm / speed * 0.25f, p, in, note, vel); continue; }
            }
            if (p == P_MEL) {
                eng_note = (int8_t)(note + eng_ctl.key);
                eng_hit++;
                eng_word = (int16_t)(cur[p] - 1);
                /* the canon: the tune answered by notes of the harmony, more and higher as WONDER opens */
                for (i = 0; i < 3; i++)
                    if (rndu() < sm(0.22f + 0.2f * (float)i, 0.8f + 0.1f * (float)i, w))
                        later((60.0f / bpm) * (0.75f + 0.75f * (float)i) / fm_sqrtf(speed), p, i == 1 ? I_GLASS : UNDER[in], i == 0 ? note + 12 : chord[rnd() % 3u] + 12 * i, vel * (0.62f - 0.12f * (float)i));
            }
            note_on(p, in, note, vel, len);
        }
    if (!ended && pos >= (float)c->end) { ended = 1; eng_ends++; eng_note = -1; }
    if (pos >= (float)(c->end + 24u * c->bar)) { rewind_score(); pos = 0.0f; }     /* a bar's breath, and again */
    eng_pos = (uint8_t)cl(pos * 255.0f / (float)c->end, 0.0f, 255.0f);
}
static void step_hands(void)                     /* the keys, the canon's notes, the shower */
{
    uint32_t i, ring = eng_ctl.ring, hit = ring & ~(uint32_t)was_ring;
    for (i = 0; i < 12; i++)
        if (Q[i].left > 0.0f && (Q[i].left -= blockdt) <= 0.0f)
            note_on(Q[i].part, Q[i].inst, Q[i].note, Q[i].vel, 14.0f);
    for (i = 0; i < 11; i++)
        if (hit >> i & 1u)
            note_on(P_BELL, eng_ctl.colour[P_BELL] ? inst_of(P_BELL) : I_BOX, chord[i % 3u] % 12 + 60 + 12 * (int)(i / 3u), 0.75f, 24.0f);
    was_ring = (uint16_t)ring;
    if (eng_ctl.fx >> FX_SHOWER & 1u) {
        if (!(was_fx >> FX_SHOWER & 1u)) { shower_t = 0.0f; shower_n = 0; }
        if ((shower_t -= blockdt) <= 0.0f) {
            shower_t += 0.085f;
            i = shower_n++;
            i = (i / 12u) & 1u ? 11u - i % 12u : i % 12u;
            note_on(P_BELL, i & 1u ? I_GLASS : I_BOX, chord[i % 3u] % 12 + 60 + 12 * (int)(i / 3u), 0.55f + 0.2f * rndu(), 10.0f);
        }
    }
}
void eng_live(int note, int vel)
{
    int i;
    vox_t *v;
    if (vel) {
        if ((v = note_on(P_MEL, inst_of(P_MEL), note, (float)vel * (1.0f / 127.0f), 1e9f)) != 0) v->live = 1;
        return;
    }
    for (i = 0; i < NV; i++)
        if (V[i].on && V[i].live && V[i].note == note + eng_ctl.key) { V[i].live = 0; V[i].rel = 1; }
}

/* ------------------------------------------------------------------------------------------ the effects --- */
#define REC_N 32768u                     /* what was just heard: 1.5 s at 22 kHz */
#define ECH_N 16384u
#define PRE_N 2048u
#define SHM_N 4096u
#define VLINES 8
static const uint16_t VLEN[VLINES] = {1433, 1601, 1867, 2053, 2251, 2399, 2617, 2903};
#define VSUM (1433 + 1601 + 1867 + 2053 + 2251 + 2399 + 2617 + 2903)
static const uint16_t DLEN[4] = {142, 107, 379, 277};
static int16_t rec_buf[REC_N] PLAT_POOL;
static int16_t ech_buf[2][ECH_N] PLAT_POOL;
static float verb_buf[VSUM] PLAT_POOL;
static float pre_buf[PRE_N] PLAT_POOL;
static float shm_buf[SHM_N] PLAT_POOL;
static float dif_buf[2][142 + 107 + 379 + 277];
static uint32_t rec_w, ech_w, pre_w, shm_w, vi[VLINES], di[2][4], odd;
static float ech_d[2] = {9000.0f, 12000.0f}, ech_lp[2], ech_hp[2], vlp[VLINES], vg[VLINES], vlfo[2], shm_ph, shm_lp, shm_hp, vlast[2];
typedef struct { float pos, inc, age, dage, gl, gr; int on; } grain_t;
static grain_t G[NGRAIN];
static float grain_t_, ap[2][4], ph_lfo, dcx[2], dcy[2], lim = 1.0f, sl_pos, sl_len = 1000.0f, sl_inc, sl_g, water[2][2], water_c = 1.0f, dry_g = 1.0f;
static uint32_t sl_at;
static float mixL[MAXN], mixR[MAXN], snd[MAXN], ech[MAXN];

static inline float allpass(float *buf, uint32_t *ix, uint32_t len, float x)
{
    float d = buf[*ix], y = d - 0.62f * x;
    buf[*ix] = dn(x + 0.62f * y);
    *ix = *ix + 1u >= len ? 0u : *ix + 1u;
    return y;
}
static void verb(float l, float r, float *ol, float *or_, float damp, uint32_t pre, float shim, float moda)
{                                                /* one step at 22.05 kHz */
    float o[VLINES], sum = 0.0f, in[2], x, y, a, b;
    uint32_t i, j, at = 0, p;
    pre_buf[pre_w] = 0.5f * (l + r);
    in[0] = 0.55f * pre_buf[(pre_w - pre) & (PRE_N - 1u)] + 0.45f * l;
    in[1] = 0.55f * pre_buf[(pre_w - pre - 211u) & (PRE_N - 1u)] + 0.45f * r;
    a = 0.30f * pre_buf[(pre_w - (pre >> 1) - 331u) & (PRE_N - 1u)] - 0.22f * pre_buf[(pre_w - (pre >> 1) - 787u) & (PRE_N - 1u)];
    b = 0.28f * pre_buf[(pre_w - (pre >> 1) - 467u) & (PRE_N - 1u)] - 0.24f * pre_buf[(pre_w - (pre >> 1) - 1013u) & (PRE_N - 1u)];
    pre_w = (pre_w + 1u) & (PRE_N - 1u);
    if (shim > 0.002f) {                         /* the reverb an octave up, back into itself */
        float ph2 = shm_ph + 0.5f, w, s0, s1;
        shm_buf[shm_w] = vlast[0] + vlast[1];
        if (ph2 >= 1.0f) ph2 -= 1.0f;
        s0 = shm_buf[(shm_w - 8u - (uint32_t)((1.0f - shm_ph) * (float)(SHM_N - 64u))) & (SHM_N - 1u)];
        s1 = shm_buf[(shm_w - 8u - (uint32_t)((1.0f - ph2) * (float)(SHM_N - 64u))) & (SHM_N - 1u)];
        w = 4.0f * shm_ph * (1.0f - shm_ph);
        x = s0 * w + s1 * (1.0f - w);
        shm_lp += (x - shm_lp) * 0.45f;
        shm_hp += (shm_lp - shm_hp) * 0.06f;
        x = (shm_lp - shm_hp) * shim;
        in[0] += x;
        in[1] -= x;
        shm_ph += 1.0f / (float)(SHM_N - 64u);
        if (shm_ph >= 1.0f) shm_ph -= 1.0f;
        shm_w = (shm_w + 1u) & (SHM_N - 1u);
    }
    for (j = 0; j < 2; j++) {
        x = in[j];
        p = 0;
        for (i = 0; i < 4; i++) { x = allpass(&dif_buf[j][p], &di[j][i], DLEN[i], x); p += DLEN[i]; }
        in[j] = x;
    }
    vlfo[0] += 0.53f / 22050.0f; if (vlfo[0] >= 1.0f) vlfo[0] -= 1.0f;
    vlfo[1] += 0.31f / 22050.0f; if (vlfo[1] >= 1.0f) vlfo[1] -= 1.0f;
    for (i = 0; i < VLINES; i++) {
        uint32_t len = VLEN[i], q = vi[i];
        float *bf = &verb_buf[at];
        if (i < 2u) {
            float d = 2.0f + moda * (1.0f + sn(vlfo[i]));
            uint32_t di_ = (uint32_t)d;
            float fr = d - (float)di_;
            p = q + di_; if (p >= len) p -= len;
            x = bf[p];
            p = p + 1u >= len ? 0u : p + 1u;
            x += (bf[p] - x) * fr;
        } else
            x = bf[q];
        vlp[i] += (x - vlp[i]) * damp;
        o[i] = vlp[i] * vg[i];
        sum += o[i];
        at += len;
    }
    sum *= 2.0f / (float)VLINES;
    at = 0;
    for (i = 0; i < VLINES; i++) {
        verb_buf[at + vi[i]] = dn(in[i & 1u] * (i & 2u ? -0.35f : 0.35f) + o[i] - sum);
        if (++vi[i] >= VLEN[i]) vi[i] = 0;
        at += VLEN[i];
    }
    y = o[0] - o[2] + o[4] - o[6];
    x = o[1] - o[3] + o[5] - o[7];
    vlast[0] = 0.5f * y;
    vlast[1] = 0.5f * x;
    *ol = 0.62f * y + a;
    *or_ = 0.62f * x + b;
}
static void grains(uint32_t n, float amt, int frozen)    /* into the reverb's send and the mix */
{
    static const float R0[4] = {1.0f, 2.0f, 1.0f, 0.5f}, R1[4] = {2.0f, -1.0f, 0.5f, 4.0f};
    uint32_t i, k;
    if ((grain_t_ -= blockdt) <= 0.0f && amt > 0.01f) {
        grain_t_ = frozen ? 0.045f : 0.22f - 0.15f * amt;
        for (k = 0; k < NGRAIN && G[k].on; k++) { }
        if (k < NGRAIN) {
            grain_t *g = &G[k];
            float r = (rndu() < amt * 0.6f && !frozen ? R1 : R0)[rnd() & 3u], len = frozen ? 0.32f : 0.28f + 0.35f * amt * rndu(), pan = rndu();
            float span = (r < 0.0f ? -r : r) * len * 22050.0f, back;
            if (r > 3.0f) { len *= 0.5f; span *= 0.5f; }
            back = r > 1.0f ? span + 300.0f + rndu() * 3000.0f : r < 0.0f ? 200.0f : 300.0f + rndu() * (frozen ? 5000.0f : 12000.0f) + (frozen ? span : 0.0f);
            if (back > 26000.0f) back = 26000.0f;
            g->pos = (float)((rec_w - (uint32_t)back) & (REC_N - 1u));
            g->inc = 0.5f * r;
            g->age = 0.0f;
            g->dage = 1.0f / (len * SR);
            g->gl = (1.0f - pan); g->gr = pan; g->on = 1;
        }
    }
    for (k = 0; k < NGRAIN; k++) {
        grain_t *g = &G[k];
        if (!g->on) continue;
        for (i = 0; i < n; i++) {
            uint32_t a = (uint32_t)g->pos;
            float fr = g->pos - (float)a, x, w = 4.0f * g->age * (1.0f - g->age);
            x = (float)rec_buf[a & (REC_N - 1u)];
            x += ((float)rec_buf[(a + 1u) & (REC_N - 1u)] - x) * fr;
            x *= w * w * (1.0f / 32768.0f) * (frozen ? 1.3f : 0.8f * amt);
            mixL[i] += x * g->gl; mixR[i] += x * g->gr;
            snd[i] += 0.5f * x;
            g->pos += g->inc;
            if (g->pos >= (float)REC_N) g->pos -= (float)REC_N;
            if (g->pos < 0.0f) g->pos += (float)REC_N;
            if ((g->age += g->dage) >= 1.0f) { g->on = 0; break; }
        }
    }
}

/* ------------------------------------------------------------------------------------------------ render --- */
void eng_init(void)
{
    int p;
    tables();
    for (p = 0; p < NPART; p++) {
        W[p] = (float)eng_ctl.wonder[p] / 127.0f; S[p] = (float)eng_ctl.space[p] / 127.0f; L[p] = (float)eng_ctl.level[p] / 100.0f;
    }
    TM = (float)eng_ctl.time / 127.0f;
}
void eng_panic(void) { int i; for (i = 0; i < NV; i++) V[i].on = 0; for (i = 0; i < 12; i++) Q[i].left = 0.0f; }
const char *eng_carol_name(int i) { return CAROL[i].name; }
int eng_carol_count(void) { return NCAROL; }
const char *eng_line(int c, int note, int next, int *sung)
{
    const carol_t *k = &CAROL[c];
    int l;
    *sung = 0;
    if (!k->line) return 0;
    if (note >= (int)k->n[P_MEL]) note = (int)k->n[P_MEL] - 1;
    l = note < 0 ? 0 : k->in[note];
    if (next) return k->line[l + 1];
    if (note >= 0) *sung = k->to[note];
    return k->line[l];
}

void eng_render(float *lr, uint32_t n)
{
    static float w0[2], w1[2], hs[4];
    static const float PG[NPART] = {1.0f, 0.62f, 0.78f, 0.60f};
    uint32_t i, p, fx = eng_ctl.fx, hit = fx & ~(uint32_t)was_fx, pre;
    float k, shim, moda, damp, fb, et[2], phm, phc[2], wat, dryt, esd, rt;
    if (n > MAXN) n = MAXN;
    blockdt = (float)n / SR;
    now_s += blockdt;
    if (now_s > 4000.0f) now_s -= 4000.0f;
    k = 1.0f - fm_expf(-blockdt / 0.07f);
    wavg = savg = 0.0f;
    for (p = 0; p < NPART; p++) {
        float l = (float)eng_ctl.level[p] / 100.0f;
        W[p] += ((float)eng_ctl.wonder[p] / 127.0f - W[p]) * k;
        S[p] += ((float)eng_ctl.space[p] / 127.0f - S[p]) * k;
        L[p] += (l * l - L[p]) * k;
        wavg += 0.25f * W[p];
        savg += 0.25f * S[p];
        for (i = 0; i < n; i++) bus[p][0][i] = bus[p][1][i] = 0.0f;
    }
    TM += ((float)eng_ctl.time / 127.0f - TM) * k;
    tape += (fx >> FX_TAPE & 1u ? -1.0f : 1.0f) * blockdt * (fx >> FX_TAPE & 1u ? 2.2f + 2.0f * -tape : 9.0f);
    tape = cl(tape, -6.0f, 0.0f);
    step_score();
    step_hands();
    for (i = 0; i < NV; i++) if (V[i].on) vox(&V[i], n);

    for (i = 0; i < n; i++) mixL[i] = mixR[i] = snd[i] = ech[i] = 0.0f;
    for (p = 0; p < NPART; p++) {
        float g = L[p] * PG[p], pk = 0.0f, near = g * (1.0f - 0.65f * S[p] * S[p]), far = g * (0.10f + 1.15f * S[p]), es = g * W[p] * 0.75f;
        float *l = bus[p][0], *r = bus[p][1];
        for (i = 0; i < n; i++) {
            float a = l[i] < 0.0f ? -l[i] : l[i];
            pk = a > pk ? a : pk;
            mixL[i] += l[i] * near; mixR[i] += r[i] * near;
            a = 0.5f * (l[i] + r[i]);
            snd[i] += a * far;
            ech[i] += a * es;
        }
        pk = cl(pk * g * 900.0f, 0.0f, 255.0f);
        eng_meter[p] = (uint8_t)(pk > (float)eng_meter[p] ? pk : (float)eng_meter[p] * 0.95f);
    }
    /* the phaser: four stages, the two sides half a turn apart */
    phm = 0.75f * sm(0.35f, 0.9f, wavg);
    ph_lfo = wr(ph_lfo + (0.06f + 0.1f * wavg) * blockdt);
    for (p = 0; p < 2; p++) {
        float f = 650.0f * fm_exp2f(1.6f * sn(wr(ph_lfo + 0.35f * (float)p))), t = fm_tanf(FM_PI * f / SR);
        phc[p] = (t - 1.0f) / (t + 1.0f);
    }
    if (phm > 0.001f)
        for (p = 0; p < 2; p++) {
            float *m = p ? mixR : mixL;
            for (i = 0; i < n; i++) {
                float x = m[i], y;
                uint32_t s;
                for (s = 0; s < 4; s++) { y = phc[p] * x + ap[p][s]; ap[p][s] = dn(x - phc[p] * y); x = y; }
                m[i] = m[i] * (1.0f - 0.4f * phm) + x * phm;
            }
        }
    /* what was just heard, kept: held still while a key plays with it */
    if (hit >> FX_STUTTER & 1u) { sl_len = cl(22050.0f * 15.0f / bpm, 1500.0f, 8000.0f); sl_inc = 0.5f; sl_pos = 0.0f; sl_at = rec_w - (uint32_t)sl_len - 2u; }
    if (hit >> FX_REVERSE & 1u) { sl_len = 26000.0f; sl_inc = -0.5f; sl_pos = sl_len - 1.0f; sl_at = rec_w - 26002u; }
    grains(n, cl(1.15f * wavg, 0.0f, 1.0f) * (fx >> FX_FREEZE & 1u ? 0.0f : 1.0f) + (fx >> FX_FREEZE & 1u ? 1.0f : 0.0f), (int)(fx >> FX_FREEZE & 1u));

    rt = 0.9f * fm_exp2f(4.0f * savg + 0.8f * wavg);
    if (fx & (1u << FX_FREEZE | 1u << FX_HEAVEN)) rt = 30.0f;
    for (i = 0; i < VLINES; i++) vg[i] = fm_exp2f(-9.97f * (float)VLEN[i] / (rt * 22050.0f));
    damp = 1.0f - fm_expf(-FM_TWO_PI * (5200.0f - 1700.0f * savg) / 22050.0f);
    pre = (uint32_t)(200.0f + 800.0f * savg);
    shim = 0.55f * sm(0.3f, 1.0f, wavg) + (fx >> FX_HEAVEN & 1u ? 0.75f : 0.0f);
    shim = cl(shim, 0.0f, 0.85f);
    moda = 3.0f + 16.0f * wavg;
    esd = fx >> FX_DUB & 1u ? 0.7f : 0.0f;
    fb = fx >> FX_DUB & 1u ? 0.86f : 0.25f + 0.42f * wavg;
    et[0] = cl(22050.0f * 45.0f / bpm, 2000.0f, 16000.0f);
    et[1] = cl(22050.0f * 60.0f / bpm, 2000.0f, 16000.0f);
    wat = fx >> FX_WATER & 1u ? 0.055f + 0.02f * sn(wr(now_s * 0.4f)) : 1.0f;
    dryt = fx >> FX_DUB & 1u ? 0.25f : fx >> FX_FREEZE & 1u ? 0.35f : 1.0f;
    for (i = 0; i < n; i++) {
        float l, r, x, e, wl, wr_;
        dry_g += (dryt - dry_g) * 0.002f;
        l = mixL[i] * dry_g; r = mixR[i] * dry_g;
        {                                        /* STUTTER and REVERSE: the last moment, round and round */
            float want = fx & (1u << FX_STUTTER | 1u << FX_REVERSE) ? 1.0f : 0.0f;
            sl_g += (want - sl_g) * 0.004f;
            if (sl_g > 0.001f) {
                float ed = sl_pos < sl_len - sl_pos ? sl_pos : sl_len - sl_pos, fr;
                uint32_t a = (uint32_t)sl_pos;
                fr = sl_pos - (float)a;
                x = (float)rec_buf[(sl_at + a) & (REC_N - 1u)];
                x += ((float)rec_buf[(sl_at + a + 1u) & (REC_N - 1u)] - x) * fr;
                x *= cl(ed * (1.0f / 120.0f), 0.0f, 1.0f) * (1.4f / 32768.0f) * sl_g;
                l = l * (1.0f - 0.92f * sl_g) + x; r = r * (1.0f - 0.92f * sl_g) + x;
                snd[i] = snd[i] * (1.0f - 0.8f * sl_g) + 0.25f * x;
                sl_pos += sl_inc;
                if (sl_pos >= sl_len) sl_pos -= sl_len;
                if (sl_pos < 0.0f) sl_pos += sl_len;
            }
        }
        hs[0] += snd[i]; hs[1] += ech[i] + esd * 0.5f * (mixL[i] + mixR[i]); hs[2] += mixL[i] + mixR[i];
        if (odd ^= 1u) {                         /* 22.05 kHz from here */
            float eo[2], es = 0.5f * hs[1], in = 0.5f * hs[0];
            uint32_t c;
            if (!(fx & (1u << FX_STUTTER | 1u << FX_REVERSE | 1u << FX_FREEZE)) && sl_g < 0.02f) {
                rec_buf[rec_w] = (int16_t)cl(0.25f * hs[2] * 26000.0f, -32000.0f, 32000.0f);
                rec_w = (rec_w + 1u) & (REC_N - 1u);
            }
            hs[0] = hs[1] = hs[2] = 0.0f;
            for (c = 0; c < 2; c++) {
                float d = ech_d[c] += (et[c] - ech_d[c]) * 0.0002f, fr;
                uint32_t di_ = (uint32_t)d, q = (ech_w - di_) & (ECH_N - 1u);
                fr = d - (float)di_;
                x = (float)ech_buf[c][q];
                x += ((float)ech_buf[c][(q - 1u) & (ECH_N - 1u)] - x) * fr;
                x *= 1.0f / 32768.0f;
                ech_lp[c] += (x - ech_lp[c]) * 0.45f;
                ech_hp[c] += (ech_lp[c] - ech_hp[c]) * 0.04f;
                eo[c] = ech_lp[c] - ech_hp[c];
            }
            ech_buf[0][ech_w] = (int16_t)(soft(es + eo[1] * fb) * 32000.0f);
            ech_buf[1][ech_w] = (int16_t)(soft(0.4f * es + eo[0] * fb) * 32000.0f);
            ech_w = (ech_w + 1u) & (ECH_N - 1u);
            w0[0] = w1[0]; w0[1] = w1[1];
            verb(in + 0.5f * eo[0], in + 0.5f * eo[1], &w1[0], &w1[1], damp, pre, shim, moda);
            w1[0] = 0.85f * w1[0] + 0.7f * eo[0];
            w1[1] = 0.85f * w1[1] + 0.7f * eo[1];
            wl = 0.5f * (w0[0] + w1[0]); wr_ = 0.5f * (w0[1] + w1[1]);
        } else { wl = w1[0]; wr_ = w1[1]; }
        l += wl; r += wr_;
        water_c += (wat - water_c) * 0.0008f;
        if (water_c < 0.98f) {
            water[0][0] += (l - water[0][0]) * water_c; water[0][1] += (water[0][0] - water[0][1]) * water_c; l = water[0][1];
            water[1][0] += (r - water[1][0]) * water_c; water[1][1] += (water[1][0] - water[1][1]) * water_c; r = water[1][1];
        } else { water[0][0] = water[0][1] = l; water[1][0] = water[1][1] = r; }
        x = l - dcx[0] + 0.9985f * dcy[0]; dcx[0] = l; dcy[0] = dn(x); l = x * 1.7f;
        x = r - dcx[1] + 0.9985f * dcy[1]; dcx[1] = r; dcy[1] = dn(x); r = x * 1.7f;
        x = l < 0.0f ? -l : l; e = r < 0.0f ? -r : r; x = x > e ? x : e;
        e = x > 0.75f ? 0.75f / x : 1.0f;
        lim += (e - lim) * (e < lim ? 0.02f : 0.00008f);
        lr[2u * i] = soft(l * lim);
        lr[2u * i + 1u] = soft(r * lim);
    }
    was_fx = (uint8_t)fx;
}
