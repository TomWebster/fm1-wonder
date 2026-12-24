/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 the WONDER project */
/* WONDER: the panel, the screen, the saved settings. The sound is engine.c, the picture window.h. Part of the unity
 * build (gfx.c and announce.c are in scope); its shape is fm1-base's template/app.c (Copyright (C) 2026 Charles Vestal).
 *
 *   the words of the carol take the knobs' place on the screen when nothing is touched for 3 s (FX: on, off)
 *   SELECT    the carol                      PRESETS   a ready-made look, glided to
 *   K1..K4    WONDER TIME SPACE COLOUR       ALGORITHM level
 *   ENV LFO EDIT GLO   the parts the knobs turn: MELODY HARMONY BASS BELLS (none lit: all of them)     SEL  none
 *   HOME      glides back to the plain carol         REC   a surprise
 *   PLAY      from the top, or stop                  SEQ   all the carols, one after another
 *   ARP       the harmony, broken                    OCT-/+ the key     SAVE  keeps it all
 *   white keys: eight effects, while held            black keys: bells, always in the harmony */
#include "fastmath.h"
#include "engine.h"
#define NWIN 7
#include "window.h"

#define SET_MAGIC 0x43433031u            /* "CC01" */
enum { K_WONDER, K_TIME, K_SPACE, K_COLOUR, K_LEVEL };
typedef struct {
    uint32_t magic;
    uint8_t wonder[NPART], space[NPART], colour[NPART], level[NPART], time, carol, parts, arp, all;
    int8_t key;
} settings_t;
static settings_t set;
static const settings_t DEF = {SET_MAGIC, {0, 0, 0, 0}, {40, 40, 24, 52}, {0, 0, 0, 0}, {100, 100, 100, 100}, 0, 0, 0, 0, 0, 0};

#define AS 0
#define IN(x) (1 + I_##x)
typedef struct { const char *name; uint8_t wonder, time, space, colour[NPART]; } look_t;
static const look_t LOOK[] = {
    {"AS WRITTEN", 0, 0, 40, {AS, AS, AS, AS}},
    {"MUSIC BOX", 14, 12, 56, {IN(BOX), IN(BOX), IN(GLASS), IN(BOX)}},
    {"CATHEDRAL", 18, 8, 96, {IN(CHOIR), IN(ORGAN), IN(ORGAN), IN(BOX)}},
    {"SNOWFALL", 52, 26, 84, {IN(BOX), IN(GLASS), IN(STRINGS), IN(GLASS)}},
    {"STARLIGHT", 84, 44, 104, {IN(GLASS), IN(CHOIR), IN(STRINGS), IN(GLASS)}},
    {"HEAVEN", 127, 72, 124, {IN(CHOIR), IN(STRINGS), IN(CHOIR), IN(GLASS)}}};
#define NLOOK ((int)(sizeof LOOK / sizeof LOOK[0]))
static const char *const PART[NPART] = {"MELODY", "HARMONY", "BASS", "BELLS"};
static const char *const COLOUR[NINST + 1] = {"WRITTEN", "PIANO", "ORGAN", "STRINGS", "CHOIR", "MUSIC BOX", "GLASS", "BRASS", "FLUTE"};
static const char *const FXN[NFX] = {"BELL SHOWER", "STUTTER", "REVERSE", "FREEZE", "HEAVEN", "TAPE STOP", "UNDER ICE", "ECHO"};
static const uint8_t PART_BTN[NPART] = {B_ENV, B_LFO, B_EDIT, B_GLO}, WHITE[16] = PLAT_WHITE_KEYS, BLACK[11] = PLAT_BLACK_KEYS;

static struct {
    char msg[2][24];
    uint32_t msg_until, keys, btn, glide_at, touched;
    float from[2 * NPART + 1], to[2 * NPART + 1];        /* a glide: wonder, space, time */
    uint8_t gliding, redraw, dirty, look, ends;
    int8_t acc, sel_acc, pre_acc;
} ui;
static volatile uint8_t midi_cc[5], midi_new, midi_pc;   /* render -> UI */

static void push(void)
{
    uint32_t i;
    for (i = 0; i < NPART; i++) {
        eng_ctl.wonder[i] = set.wonder[i]; eng_ctl.space[i] = set.space[i];
        eng_ctl.colour[i] = set.colour[i]; eng_ctl.level[i] = set.level[i];
    }
    eng_ctl.time = set.time; eng_ctl.carol = set.carol; eng_ctl.arp = set.arp; eng_ctl.key = set.key;
}

/* ------------------------------------------------------------------------------------------------- sound --- */
static float gain_now, mixbuf[2u * APP_BLOCK];
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    uint32_t i, pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {          /* any channel: notes play along, CC1 is WONDER, 20-23 the knobs, PC the carol */
        uint32_t st = (pkt >> 8) & 0xF0u, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        if (st == 0x90u && d2) eng_live((int)d1, (int)d2);
        else if (st == 0x80u || st == 0x90u) eng_live((int)d1, 0);
        else if (st == 0xB0u && (d1 == 120u || d1 == 123u)) eng_panic();
        else if (st == 0xB0u && (d1 == 1u || (d1 >= 20u && d1 <= 23u))) { i = d1 == 1u ? 0u : d1 - 20u; midi_cc[i] = (uint8_t)d2; midi_new |= (uint8_t)(1u << i); }
        else if (st == 0xC0u) { midi_pc = (uint8_t)d1; midi_new |= 16u; }
    }
    if (n > APP_BLOCK) n = APP_BLOCK;
    eng_render(mixbuf, n);
    for (i = 0; i < n; i++) {
        gain_now += (gain - gain_now) * 0.004f;
        lr[2u * i] = (int32_t)(mixbuf[2u * i] * gain_now);
        lr[2u * i + 1u] = (int32_t)(mixbuf[2u * i + 1u] * gain_now);
    }
}
void app_panic(void) { eng_ctl.play = 0; eng_panic(); }

/* ---------------------------------------------------------------------------------------------- settings --- */
static void settings_load(void)
{
    uint32_t i;
    int bad = plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC
              || set.time > 127u || set.carol >= NWIN || set.parts > 15u || set.key < -6 || set.key > 6;
    for (i = 0; !bad && i < NPART; i++)
        bad = set.wonder[i] > 127u || set.space[i] > 127u || set.colour[i] > NINST || set.level[i] > 127u;
    if (bad) set = DEF;
}
void app_init(void) { settings_load(); push(); eng_init(); }

/* ------------------------------------------------------------------------------------------------- words --- */
static void cat(char *d, const char *s) { while (*d) d++; while ((*d++ = *s++)) { } }
static void num(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    if (v < 0) *b++ = '-';
    while (n) *b++ = t[--n];
    *b = 0;
}
static uint32_t scope(void) { return set.parts ? set.parts : 15u; }
static uint8_t *knob_arr(int k) { return k == K_WONDER ? set.wonder : k == K_SPACE ? set.space : k == K_COLOUR ? set.colour : set.level; }
static int knob_get(int k)                       /* the average of the parts it turns; COLOUR: the first's, -1 when they differ */
{
    uint32_t i, m = scope();
    int s = 0, n = 0, first = -1;
    if (k == K_TIME) return set.time;
    for (i = 0; i < NPART; i++)
        if (m >> i & 1u) {
            int v = knob_arr(k)[i];
            if (k == K_COLOUR) { if (first < 0) first = v; else if (v != first) return -1; }
            s += v; n++;
        }
    return k == K_COLOUR ? first : s / n;
}
static void value(int k, char *t)
{
    static const char *const WW[6] = {"PLAIN", "GENTLE", "DREAMY", "FLOATING", "OTHERLY", "HEAVEN"};
    int v = knob_get(k);
    t[0] = 0;
    if (k == K_WONDER) cat(t, WW[v < 4 ? 0 : v < 34 ? 1 : v < 62 ? 2 : v < 90 ? 3 : v < 120 ? 4 : 5]);
    else if (k == K_TIME) {
        if (v >= 124) cat(t, "STILL");
        else { num((int32_t)(100.0f * fm_exp2f(-5.5f / 127.0f * (float)v) + 0.5f), t); cat(t, "%"); }
    } else if (k == K_COLOUR) cat(t, v < 0 ? "MIXED" : COLOUR[v]);
    else num(v * 100 / 127, t);
}
void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1400u;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        cat(t, ui.msg[0]);
        if (ui.msg[1][0]) { cat(t, " "); cat(t, ui.msg[1]); }
        ann_say(t, 0, ANN_NOW);
    }
}
static void speak(void)
{
    static const char *const KN[4] = {"WONDER ", "TIME ", "SPACE ", "COLOUR "};
    char t[128], v[12];
    int i;
    if (ann_on() && ann_where()) {
        t[0] = 0;
        cat(t, eng_carol_name(set.carol));
        for (i = 0; i < 4; i++) { value(i, v); cat(t, ". "); cat(t, KN[i]); cat(t, v); }
        cat(t, eng_ctl.play ? ". PLAYING" : ". STOPPED");
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* ------------------------------------------------------------------------------------------------ screen --- */
#define WIN_Y 20
#define GOLD RGB(255, 200, 92)
#define DIMGOLD RGB(116, 88, 44)
static void draw_head(void)
{
    int32_t x;
    cv_begin(240, WIN_Y, C_BLACK);
    if (plat_ms() < ui.msg_until) {
        x = cv_text(6, 2, &FONT_B, ui.msg[0], C_WHITE);
        cv_text(x + 8, 2, &FONT_B, ui.msg[1], GOLD);
    } else {
        const char *n = eng_carol_name(set.carol);
        cv_text(6, 2, &FONT_B, n, GOLD);
        if (!eng_ctl.play) cv_text(234 - text_w(&FONT_XS, "PLAY"), 3, &FONT_XS, "PLAY", C_WHITE);
        else cv_rect(194, 9, 1 + (int32_t)eng_pos * 40 / 255, 2, DIMGOLD);
        if ((set.all & 1u) && !eng_ctl.play) cv_text(200 - text_w(&FONT_XS, "ALL"), 3, &FONT_XS, "ALL", C_GRAY);
    }
    cv_blit(0, 0);
}
static void draw_foot(void)
{
    static const char *const KN[4] = {"WONDER", "TIME", "SPACE", "COLOUR"};
    uint32_t i;
    char t[16];
    cv_begin(240, 52, C_BLACK);
    for (i = 0; i < 4u; i++) {
        int32_t x = 6 + (int32_t)i * 59, v = knob_get((int)i), lit = (int32_t)(scope() >> i & 1u), w;
        cv_text(x, 0, &FONT_XS, KN[i], C_GRAY);
        value((int)i, t);
        cv_text(x, 13, &FONT_XS, t, i ? C_WHITE : GOLD);
        w = i == K_COLOUR ? (v < 0 ? 0 : v * 52 / NINST) : v * 52 / 127;
        cv_rect(x, 29, 52, 4, C_LINE);
        cv_rect(x, 29, w, 4, GOLD);
        cv_text(x, 37, &FONT_XS, PART[i], set.parts ? (lit ? GOLD : C_DIM) : C_GRAY);     /* the part, and its sound */
        cv_rect(x, 50, (int32_t)eng_meter[i] * 52 / 255, 2, lit ? GOLD : C_DIM);
    }
    cv_blit(0, 188);
}

/* the words, big: what is sung in gold; a long line on two rows, a short one with the next beneath it */
static int32_t words_part(int32_t x, int32_t y, const char *s, int n, int from, int sung)
{
    char t[48];
    int cutat = clamp(sung - from, 0, n), i;
    for (i = 0; i < cutat && i < 47; i++) t[i] = s[i];
    t[i] = 0;
    x = cv_text(x, y, &FONT_M, t, GOLD);
    for (i = 0; cutat + i < n && i < 47; i++) t[i] = s[cutat + i];
    t[i] = 0;
    return cv_text(x, y, &FONT_M, t, C_WHITE);
}
static int32_t words_w(const char *s, int n)
{
    char t[48];
    int i;
    for (i = 0; i < n && i < 47; i++) t[i] = s[i];
    t[i] = 0;
    return text_w(&FONT_M, t);
}
static int draw_words(void)
{
    int sung, none, n = 0, i, best = -1;
    const char *s = eng_line(set.carol, eng_word, 0, &sung), *nx = eng_line(set.carol, eng_word, 1, &none);
    if (!s) return 0;
    while (s[n]) n++;
    cv_begin(240, 52, C_BLACK);
    if (words_w(s, n) <= 234) {
        words_part(120 - words_w(s, n) / 2, 3, s, n, 0, sung);
        if (nx) cv_text(120 - text_w(&FONT_XS, nx) / 2, 33, &FONT_XS, nx, C_GRAY);
    } else {
        int32_t bw = 1000;
        for (i = 1; i < n; i++)                  /* broken at the space that leaves the two rows most alike */
            if (s[i] == ' ') {
                int32_t a = words_w(s, i), b = words_w(s + i + 1, n - i - 1), m = a > b ? a : b;
                if (m < bw) { bw = m; best = i; }
            }
        if (best < 0) best = n;
        words_part(120 - words_w(s, best) / 2, 0, s, best, 0, sung);
        if (best < n) words_part(120 - words_w(s + best + 1, n - best - 1) / 2, 26, s + best + 1, n - best - 1, best + 1, sung);
    }
    cv_blit(0, 188);
    return 1;
}

/* ------------------------------------------------------------------------------------------------- input --- */
static void glide(const uint8_t *wonder, const uint8_t *space, int time)
{
    uint32_t i;
    for (i = 0; i < NPART; i++) {
        ui.from[i] = set.wonder[i]; ui.to[i] = wonder[i];
        ui.from[NPART + i] = set.space[i]; ui.to[NPART + i] = space[i];
    }
    ui.from[2 * NPART] = set.time; ui.to[2 * NPART] = (float)time;
    ui.glide_at = plat_ms();
    ui.gliding = 1;
}
static void glide_step(void)
{
    uint32_t i, dt = plat_ms() - ui.glide_at;
    float x = (float)dt * (1.0f / 2500.0f);
    if (!ui.gliding) return;
    if (x >= 1.0f) { x = 1.0f; ui.gliding = 0; }
    x = x * x * (3.0f - 2.0f * x);
#define GL(k) (uint8_t)(ui.from[k] + (ui.to[k] - ui.from[k]) * x + 0.5f)
    for (i = 0; i < NPART; i++) { set.wonder[i] = GL(i); set.space[i] = GL(NPART + i); }
    set.time = GL(2 * NPART);
}
static void look(int k)
{
    uint8_t w[NPART], s[NPART];
    uint32_t i;
    for (i = 0; i < NPART; i++) {
        w[i] = i == P_BASS ? (uint8_t)(LOOK[k].wonder * 3u / 4u) : LOOK[k].wonder;
        s[i] = k ? (i == P_BASS ? (uint8_t)(LOOK[k].space * 3u / 4u) : LOOK[k].space) : DEF.space[i];
        set.colour[i] = LOOK[k].colour[i];
        set.level[i] = 100;
    }
    if (!k) { set.arp = 0; set.key = 0; set.parts = 0; }
    ui.look = (uint8_t)k;
    glide(w, s, LOOK[k].time);
}
static void carol(int c)
{
    set.carol = (uint8_t)((c + NWIN) % NWIN);
    app_say(eng_carol_name(set.carol), "");
}
static void turn(int k, int e)
{
    static const char *const KN[5] = {"WONDER", "TIME", "SPACE", "COLOUR", "LEVEL"};
    uint32_t i, m = scope();
    char t[16];
    ui.gliding = 0;
    if (k == K_TIME) set.time = (uint8_t)clamp(set.time + 2 * e, 0, 127);
    else if (k == K_COLOUR) {                    /* one colour every two clicks */
        int v = knob_get(k);
        ui.acc = (int8_t)(ui.acc + e); e = ui.acc / 2; ui.acc = (int8_t)(ui.acc - 2 * e);
        if (!e) return;
        v = clamp((v < 0 ? 0 : v) + e, 0, NINST);
        for (i = 0; i < NPART; i++) if (m >> i & 1u) set.colour[i] = (uint8_t)v;
    } else
        for (i = 0; i < NPART; i++) if (m >> i & 1u) knob_arr(k)[i] = (uint8_t)clamp(knob_arr(k)[i] + 2 * e, 0, 127);
    value(k, t);
    app_say(KN[k], t);
}
static void input(void)
{
    static const uint8_t KB[12] = {7, 8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6};   /* a pitch class, on the keys from F */
    uint32_t keys = plat_keys(), btn = plat_buttons(), hit = btn & ~ui.btn, i, lit, fx = 0, ring = 0, show = 0;
    char t[24];
    int32_t e;
    settings_t was = set;
    if (hit >> B_PLAY & 1u) { eng_ctl.play = !eng_ctl.play; app_say(eng_ctl.play ? "PLAYING" : "STOPPED", ""); }
    for (i = 0; i < NPART; i++)
        if (hit >> PART_BTN[i] & 1u) { set.parts ^= (uint8_t)(1u << i); if (set.parts == 15u) set.parts = 0; app_say("KNOBS", !set.parts ? "ALL PARTS" : set.parts >> i & 1u ? PART[i] : "CHANGED"); }
    if (hit >> B_SEL & 1u) { set.parts = 0; app_say("KNOBS", "ALL PARTS"); }
    if (hit >> B_HOME & 1u) { look(0); app_say("BACK", "HOME"); }
    if (hit >> B_REC & 1u) {                     /* a surprise: never dull, never the same */
        uint8_t w[NPART], s[NPART];
        uint32_t r = plat_ms() * 2654435761u, b = 24u + (r >> 24) * 90u / 255u;
        for (i = 0; i < NPART; i++) {
            r = r * 1664525u + 1013904223u;
            w[i] = (uint8_t)clamp((int32_t)b + (int32_t)(r >> 27) - 16, 0, 127);
            s[i] = (uint8_t)(50u + (r >> 16 & 63u));
            set.colour[i] = (uint8_t)(1u + (r >> 8 & 0xFFu) % NINST);
        }
        glide(w, s, (int)((r >> 20 & 63u)));
        app_say("SURPRISE", "");
    }
    if (hit >> B_SEQ & 1u) { set.all ^= 1u; app_say(set.all & 1u ? "ALL CAROLS" : "ONE CAROL", set.all & 1u ? "IN TURN" : ""); }
    if (hit >> B_ARP & 1u) { set.arp ^= 1u; app_say("HARMONY", set.arp ? "BROKEN" : "AS WRITTEN"); }
    if (hit >> B_FX & 1u) { set.all ^= 2u; app_say("WORDS", set.all & 2u ? "OFF" : "ON"); }     /* (bit 1 of all: hidden) */
    if ((hit >> B_OCTDN & 1u) || (hit >> B_OCTUP & 1u)) {
        set.key = (int8_t)clamp(set.key + (hit >> B_OCTUP & 1u ? 1 : -1), -6, 6);
        t[0] = 0; if (set.key > 0) cat(t, "+"); num(set.key, t + (set.key > 0));
        app_say("KEY", t);
    }
    if ((e = plat_enc(EN_SELECT)) != 0) { ui.sel_acc = (int8_t)(ui.sel_acc + e); e = ui.sel_acc / 2; ui.sel_acc = (int8_t)(ui.sel_acc - 2 * e); if (e) carol(set.carol + (e > 0 ? 1 : -1)); }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        ui.pre_acc = (int8_t)(ui.pre_acc + e); e = ui.pre_acc / 2; ui.pre_acc = (int8_t)(ui.pre_acc - 2 * e);
        if (e) { look(clamp(ui.look + (e > 0 ? 1 : -1), 0, NLOOK - 1)); app_say("LOOK", LOOK[ui.look].name); }
    }
    for (i = 0; i < 4u; i++) if ((e = plat_enc(EN_K1 + (int)i)) != 0) turn((int)i, e);
    if ((e = plat_enc(EN_ALGO)) != 0) turn(K_LEVEL, e);
    if (midi_new) {
        uint32_t m = midi_new, k;
        midi_new = 0;
        for (k = 0; k < 4u; k++)
            if (m >> k & 1u) {
                ui.gliding = 0;
                if (k == K_TIME) set.time = midi_cc[k];
                else for (i = 0; i < NPART; i++) if (scope() >> i & 1u) knob_arr((int)k)[i] = k == K_COLOUR ? (uint8_t)(midi_cc[k] * (NINST + 1) / 128) : midi_cc[k];
            }
        if (m >> 4 & 1u) carol(midi_pc % NWIN);
    }
    if (eng_ends != ui.ends) { ui.ends = eng_ends; if ((set.all & 1u) && eng_ctl.play && !(ui.ends & 1u)) carol(set.carol + 1); }   /* each carol twice */
    glide_step();
    for (i = 0; i < 16u; i++) if (keys >> WHITE[i] & 1u) { fx |= 1u << (i & 7u); if (!(ui.keys >> WHITE[i] & 1u)) app_say(FXN[i & 7u], ""); }
    for (i = 0; i < 11u; i++) if (keys >> BLACK[i] & 1u) ring |= 1u << i;
    eng_ctl.fx = (uint8_t)fx;
    eng_ctl.ring = (uint16_t)ring;
    push();
    if (memcmp(&was, &set, sizeof set)) { ui.dirty = 1; ui.touched = plat_ms(); }
    if (btn || !eng_ctl.play) ui.touched = plat_ms();
    if (hit >> B_SAVE & 1u) {
        set.magic = SET_MAGIC;
        if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) { ui.dirty = 0; app_say("SAVED", ""); }
        else app_say("SAVE", "FAILED");
    }
    ui.keys = keys;
    ui.btn = btn;
    lit = (ui.dirty ? 1u << B_SAVE : 0u) | (eng_ctl.play ? 1u << B_PLAY : 0u) | (set.arp ? 1u << B_ARP : 0u) | (set.all & 1u ? 1u << B_SEQ : 0u) | (set.all & 2u ? 0u : 1u << B_FX)
        | (ui.gliding ? 1u << B_HOME : 0u);
    for (i = 0; i < NPART; i++) lit |= set.parts >> i & 1u ? 1u << PART_BTN[i] : 0u;
    if (eng_note >= 0) show = 1u << (KB[eng_note % 12] + (eng_note >= 65 + 12 && KB[eng_note % 12] < 15 ? 12 : 0));   /* the tune, on the keys */
    plat_glow(1);
    plat_leds(btn | lit, keys | show);
}
void app_input_only(void) { input(); }

void app_ui_init(void)
{
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.redraw = 1;
    ui.ends = eng_ends;
}
void app_frame(void)                             /* a strip of the window at a time: the panel is never kept waiting */
{
    static uint32_t strip, last;
    input();
    speak();
    if (strip == 0) {
        uint32_t now = plat_ms(), i, fx = eng_ctl.fx;
        float e = 0.0f, dt = fm_clampf((float)(now - last) * 0.001f, 0.001f, 0.1f);
        last = now;
        for (i = 0; i < NPART; i++) e += (float)set.wonder[i] * (1.0f / (127.0f * NPART));
        if (fx & ~(1u << FX_SHOWER | 1u << FX_FREEZE)) e = fm_minf(1.0f, e + 0.35f);       /* the effects reach the glass too */
        win_step(set.carol, e, eng_ctl.play ? (float)eng_meter[P_MEL] * (1.0f / 255.0f) : 0.0f, fx >> FX_FREEZE & 1u ? 0.04f : fx >> FX_TAPE & 1u ? 0.3f : 1.0f, dt);
        draw_head();
    }
    win_strip(strip, WIN_Y);
    if (++strip == ART_H / STRIP) {
        strip = 0;
        if ((set.all & 2u) || plat_ms() - ui.touched < 3000u || !draw_words()) draw_foot();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "play")) *got = eng_ctl.play;
    else if (!strcmp(what, "carol")) *got = set.carol;
    else if (!strcmp(what, "time")) *got = set.time;
    else if (!strcmp(what, "parts")) *got = set.parts;
    else if (!strcmp(what, "note")) *got = eng_note;
    else if (!strcmp(what, "word")) *got = eng_word;
    else if (!strcmp(what, "dirty")) *got = ui.dirty;
    else if (!strcmp(what, "fx")) *got = eng_ctl.fx;
    else if (!strncmp(what, "wonder", 6)) *got = set.wonder[atoi(what + 6) & 3];
    else if (!strncmp(what, "space", 5)) *got = set.space[atoi(what + 5) & 3];
    else if (!strncmp(what, "colour", 6)) *got = set.colour[atoi(what + 6) & 3];
    else if (!strncmp(what, "meter", 5)) *got = eng_meter[atoi(what + 5) & 3];
    else return 0;
    return 1;
}
#endif
