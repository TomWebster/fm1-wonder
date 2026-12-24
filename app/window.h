/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 the Christmas Carols project */
/* The stained-glass window. A picture (art.h) is unpacked to RAM; every frame a coarse grid of points says where in the
 * picture each 8 x 8 cell of the screen looks, so the glass can ripple, turn, fold into a kaleidoscope or fall away
 * down a tunnel, all for the price of a table lookup a pixel. At wonder 0 it is the picture itself, lit by the tune.
 * Brightness moves slowly on purpose: nothing flashes. Part of app.c's unity build. */
#include "art.h"
#define GX (ART_W / 8 + 1)
#define GY (ART_H / 8 + 1)
#define STRIP 24
typedef struct { uint8_t cx, cy, fold; float ripple, swirl, wave, zoom, spin; uint8_t snow; } warp_t;
static const warp_t WARP[NWIN] = {
    /* SILENT     halo rings */ {120, 112, 16, 6.0f, 0.10f, 0.0f, 0.00f, 0.10f, 1},
    /* HARK       feathers   */ {120, 60, 24, 3.0f, 0.45f, 0.0f, 0.05f, 0.30f, 0},
    /* WENCESLAS  spirals    */ {120, 84, 10, 3.0f, 1.10f, 4.0f, 0.18f, 0.16f, 1},
    /* GOD REST   kaleido    */ {120, 60, 12, 4.0f, 0.12f, 0.0f, 0.00f, 0.24f, 0},
    /* KINGS      dunes      */ {166, 40, 16, 2.0f, 0.45f, 11.0f, 0.06f, 0.12f, 0},
    /* EMMANUEL   the tunnel */ {120, 80, 8, 3.0f, 0.25f, 0.0f, 0.55f, 0.05f, 0},
    /* MIDWINTER  afloat     */ {120, 90, 12, 2.0f, 0.35f, 9.0f, 0.10f, 0.08f, 1}};
static uint8_t win_px[ART_W * ART_H] PLAT_POOL;
static float g_r[GY][GX], g_a[GY][GX], g_l[GY][GX];
static int32_t g_u[GY][GX], g_v[GY][GX], g_b[GY][GX];
static uint16_t win_pal[4][64];
static int win_is = -1;
static float wt, w_spin, w_zoom, w_hue, w_glow, w_e;
typedef struct { float x, y, vx, vy, life; } mote_t;
static mote_t mote[44];
static uint8_t mote_i, hit_was;
static uint32_t wrs = 7u;
static float wrnd(void) { wrs = wrs * 1664525u + 1013904223u; return (float)(wrs >> 16) * (1.0f / 65536.0f); }

static float atan2t(float y, float x)            /* in turns */
{
    float ax = fm_fabsf(x), ay = fm_fabsf(y), a, s;
    if (ax + ay < 1e-6f) return 0.0f;
    a = ax > ay ? ay / ax : ax / ay;
    s = a * a;
    a = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) a = 1.57079637f - a;
    if (x < 0.0f) a = FM_PI - a;
    return (y < 0.0f ? -a : a) * (1.0f / FM_TWO_PI);
}
static float s1(float t) { return fm_sinf(FM_TWO_PI * (t - fm_floorf(t))); }
static float smooth(float a, float b, float x) { x = fm_clampf((x - a) / (b - a), 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }

static void win_load(int k)
{
    const uint8_t *s = ART_LZ[k], *e = s + ART_LEN[k];
    uint32_t o = 0, n, x, y;
    while (s < e) {                              /* LZ4, one block */
        uint32_t t = *s++, off;
        n = t >> 4;
        if (n == 15u) do n += *s; while (*s++ == 255u);
        while (n-- && o < sizeof win_px) win_px[o++] = *s++;
        if (s >= e) break;
        off = s[0] | (uint32_t)s[1] << 8;
        s += 2;
        n = (t & 15u) + 4u;
        if (n == 19u) do n += *s; while (*s++ == 255u);
        while (n-- && o < sizeof win_px) { win_px[o] = win_px[o - off]; o++; }
    }
    for (y = 0; y < GY; y++)
        for (x = 0; x < GX; x++) {
            float dx = (float)(x * 8u) - (float)WARP[k].cx, dy = (float)(y * 8u) - (float)WARP[k].cy;
            g_r[y][x] = fm_sqrtf(dx * dx + dy * dy + 0.01f);
            g_a[y][x] = atan2t(dy, dx);
            g_l[y][x] = fm_log2f(g_r[y][x] * 0.125f + 0.05f);
        }
    win_is = k;
}
static void win_palette(void)                    /* four palettes, a little further round the colours each */
{
    const uint8_t *p = ART_PAL[win_is];
    uint32_t k, i;
    for (k = 0; k < 4u; k++) {
        float a = (0.10f + 0.22f * w_e) * (0.5f - 0.5f * s1(w_hue + 0.25f)) * smooth(0.10f, 0.8f, w_e) + 0.05f * ((float)k - 1.5f) * smooth(0.15f, 0.9f, w_e), c = fm_cosf(FM_TWO_PI * (a - fm_floorf(a))), s = s1(a), sat = 1.0f + 0.15f * w_e;
        for (i = 0; i < 64u; i++) {
            float r = p[3u * i], g = p[3u * i + 1u], b = p[3u * i + 2u], y = 0.299f * r + 0.587f * g + 0.114f * b, I, Q, j, lift;
            I = (0.596f * r - 0.274f * g - 0.322f * b) * sat; Q = (0.211f * r - 0.523f * g + 0.312f * b) * sat;
            j = I * c - Q * s; Q = I * s + Q * c; I = j;
            lift = (1.0f - 0.22f * w_e) * (1.0f + w_glow * (I > 0.0f && y < 200.0f ? 0.34f : 0.08f));     /* the warm glass takes the light */
            r = (y + 0.956f * I + 0.621f * Q) * lift; g = (y - 0.272f * I - 0.647f * Q) * lift; b = (y - 1.106f * I + 1.703f * Q) * lift;
            r = fm_clampf(r, 0.0f, 255.0f); g = fm_clampf(g, 0.0f, 255.0f); b = fm_clampf(b, 0.0f, 255.0f);
            win_pal[k][i] = swap16(RGB((uint32_t)r, (uint32_t)g, (uint32_t)b));
        }
    }
}
static void win_step(int k, float e, float glow, float still, float dt)   /* once a frame. e: how far from plain, 0..1 */
{
    const warp_t *w;
    float mix, amp, turn = 1.0f / 6.0f, z;
    uint32_t x, y, i;
    if (k != win_is) win_load(k);
    w = &WARP[k];
    w_e += (e - w_e) * fm_minf(1.0f, dt * 4.0f);
    w_glow += (glow - w_glow) * fm_minf(1.0f, dt * (glow > w_glow ? 7.0f : 2.0f));
    wt += dt * still * (0.25f + 0.45f * w_e);
    w_spin += dt * still * w->spin * 0.25f * w_e;
    w_zoom += dt * still * (w->zoom + 0.05f) * 1.3f * w_e;
    w_hue += dt * still * 0.045f * w_e;
    if (wt > 1000.0f) wt -= 1000.0f;
    if (w_spin > 1.0f) w_spin -= 1.0f;
    if (w_zoom > 5.0f) w_zoom -= 5.0f;
    if (w_hue > 1.0f) w_hue -= 1.0f;
    turn = 1.0f / (float)w->fold;
    mix = smooth(0.38f, 0.95f, w_e);
    amp = smooth(0.04f, 0.95f, w_e);
    for (y = 0; y < GY; y++)
        for (x = 0; x < GX; x++) {
            float r = g_r[y][x], a = g_a[y][x], px, py, q, f, rr, c, s;
            /* the picture, moved: rings, a swirl that is strongest in the middle, waves */
            rr = r + amp * w->ripple * s1(r * 0.022f - wt * 0.7f);
            a += amp * w->swirl * 0.16f * s1(wt * 0.21f) * (1.0f - fm_minf(1.0f, r * 0.006f));
            c = s1(a + 0.25f); s = s1(a);
            px = (float)w->cx + rr * c; py = (float)w->cy + rr * s;
            if (w->wave > 0.0f) {
                q = amp * w->wave * (0.35f + 0.65f * (float)y / (float)GY);
                py += q * s1((float)x * 0.055f + wt * 0.45f);
                px += 0.6f * q * s1((float)y * 0.07f - wt * 0.33f);
            }
            if (mix > 0.001f) {                  /* the picture, folded: a kaleidoscope, and a fall inwards */
                f = (g_a[y][x] + w_spin + 0.06f * s1(g_l[y][x] * 0.2f - wt * 0.17f) * w->swirl) * (float)w->fold;
                f = fm_fabsf(f - 2.0f * fm_floorf(f * 0.5f) - 1.0f) * turn;             /* across a sector, there and back */
                z = g_l[y][x] - w_zoom + 0.25f * s1(wt * 0.23f + f * 2.0f);
                z = (z + 50.0f) * (1.0f / 5.0f);   /* 2.5 octaves out, and back */
                z = fm_fabsf((z - fm_floorf(z)) * 2.0f - 1.0f) * 2.5f;   /* (the glass keeps its proportions) */
                rr = 19.0f * fm_exp2f(z);
                f += w_spin * 0.7f - 0.25f;
                c = s1(f + 0.25f); s = s1(f);
                px += ((float)w->cx + rr * c - px) * mix;
                py += ((float)w->cy + rr * s - py) * mix;
            }
            g_u[y][x] = (int32_t)(fm_clampf(px, -230.0f, 470.0f) * 65536.0f);
            g_v[y][x] = (int32_t)(fm_clampf(py, -160.0f, 328.0f) * 65536.0f);
            g_b[y][x] = (int32_t)((1.5f + 1.45f * s1(r * 0.008f - wt * 0.4f + 0.12f * s1(g_a[y][x] * 3.0f + wt * 0.2f))) * 65536.0f);
        }
    win_palette();
    if (eng_hit != hit_was) {                    /* a note of the tune: sparks from the lamp */
        hit_was = eng_hit;
        for (i = 0; i < 5u; i++) {
            mote_t *m = &mote[mote_i = (uint8_t)((mote_i + 1u) % 24u)];
            float a = wrnd(), v = 14.0f + 26.0f * wrnd();
            m->x = (float)w->cx; m->y = (float)w->cy; m->vx = v * s1(a); m->vy = v * s1(a + 0.25f); m->life = 1.0f;
        }
    }
    for (i = 0; i < 44u; i++) {
        mote_t *m = &mote[i];
        if (i >= 24u) {                          /* snow; with WONDER it forgets to fall */
            if (!w->snow) { m->life = 0.0f; continue; }
            if (m->life <= 0.0f || m->y > (float)ART_H || m->y < -4.0f) { m->x = wrnd() * (float)ART_W; m->y = m->life <= 0.0f ? wrnd() * (float)ART_H : w_e > 0.6f ? (float)ART_H - 1.0f : 0.0f; m->vy = 9.0f + 12.0f * wrnd(); m->life = 1.0f; }
            m->y += m->vy * dt * still * (1.0f - 1.6f * smooth(0.3f, 0.9f, w_e));
            m->x += dt * still * (5.0f + 16.0f * w_e) * s1(wt * 0.3f + (float)i * 0.13f);
        } else if (m->life > 0.0f) {
            m->x += m->vx * dt * still; m->y += m->vy * dt * still;
            m->life -= dt * (0.75f - 0.45f * w_e);
        }
    }
}
static void win_strip(uint32_t st, uint32_t top) /* one of the seven strips, drawn and sent */
{
    static const int32_t BAY[2][2] = {{-24576, 8192}, {24576, -8192}};
    uint32_t c, x, y, y0 = st * STRIP, i;
    cv_begin(ART_W, STRIP, C_BLACK);
    for (c = 0; c < STRIP / 8u; c++) {
        uint32_t gy = y0 / 8u + c;
        for (x = 0; x + 1u < GX; x++) {
            int32_t ul = g_u[gy][x], ur = g_u[gy][x + 1u], vl = g_v[gy][x], vr = g_v[gy][x + 1u], bl = g_b[gy][x], br = g_b[gy][x + 1u];
            int32_t dul = (g_u[gy + 1u][x] - ul) >> 3, dur = (g_u[gy + 1u][x + 1u] - ur) >> 3, dvl = (g_v[gy + 1u][x] - vl) >> 3, dvr = (g_v[gy + 1u][x + 1u] - vr) >> 3;
            int32_t dbl = (g_b[gy + 1u][x] - bl) >> 3, dbr = (g_b[gy + 1u][x + 1u] - br) >> 3;
            for (y = 0; y < 8u; y++) {
                uint16_t *d = &cv_px[(c * 8u + y) * ART_W + x * 8u];
                int32_t u = ul + 32768, v = vl + 32768, b = bl, du = (ur - ul) >> 3, dv = (vr - vl) >> 3, db = (br - bl) >> 3;
                for (i = 0; i < 8u; i++) {
                    int32_t iu = u >> 16, iv = v >> 16, ib = (b + 32768 + BAY[y & 1u][i & 1u]) >> 16;
                    if ((uint32_t)iu >= ART_W) iu = iu < 0 ? -iu : 2 * ART_W - 2 - iu;      /* past the edge: mirrored */
                    if ((uint32_t)iv >= ART_H) iv = iv < 0 ? -iv : 2 * ART_H - 2 - iv;
                    if ((uint32_t)iu >= ART_W) iu = ART_W - 1;
                    if ((uint32_t)iv >= ART_H) iv = ART_H - 1;
                    ib = ib < 0 ? 0 : ib > 3 ? 3 : ib;
                    d[i] = win_pal[ib][win_px[iv * ART_W + iu] & 63u];
                    u += du; v += dv; b += db;
                }
                ul += dul; ur += dur; vl += dvl; vr += dvr; bl += dbl; br += dbr;
            }
        }
    }
    for (i = 0; i < 44u; i++)
        if (mote[i].life > 0.0f) {
            int32_t mx = (int32_t)mote[i].x, my = (int32_t)mote[i].y - (int32_t)y0;
            uint16_t col = i >= 24u ? RGB(236, 242, 255) : mote[i].life > 0.5f ? RGB(255, 236, 170) : RGB(210, 150, 60);
            if (my < -1 || my > STRIP) continue;
            cv_pset(mx, my, col);
            if (i & 1u) { cv_pset(mx + 1, my, col); cv_pset(mx, my + 1, col); cv_pset(mx + 1, my + 1, col); }
        }
    cv_blit(0, top + y0);
}
