/* SPDX-License-Identifier: MPL-2.0
 * KAOS LOOPS: the screens, the panel, MIDI and the store, on fm1-base's platform (cv_* its canvas, plat_* its calls). */
#include "engine.h"

/* ------------------------------------------------------------- drawing --- */
/* 5 x 7 capitals, a byte a column, bit 0 the top; from the space to '_' */
static const uint8_t F57[64][5] = {
    {0,0,0,0,0},{0,0,0x5F,0,0},{0,7,0,7,0},{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,8,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0,5,3,0,0},
    {0,0x1C,0x22,0x41,0},{0,0x41,0x22,0x1C,0},{0x14,8,0x3E,8,0x14},{8,8,0x3E,8,8},{0,0x50,0x30,0,0},{8,8,8,8,8},{0,0x60,0x60,0,0},{0x20,0x10,8,4,2},
    {0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30},{1,0x71,9,5,3},{0x36,0x49,0x49,0x49,0x36},{6,0x49,0x49,0x29,0x1E},{0,0x36,0x36,0,0},{0,0x56,0x36,0,0},{8,0x14,0x22,0x41,0},
    {0x14,0x14,0x14,0x14,0x14},{0,0x41,0x22,0x14,8},{2,1,0x51,9,6},{0x32,0x49,0x79,0x41,0x3E},{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,9,9,9,1},{0x3E,0x41,0x49,0x49,0x7A},{0x7F,8,8,8,0x7F},
    {0,0x41,0x7F,0x41,0},{0x20,0x40,0x41,0x3F,1},{0x7F,8,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},{0x7F,2,0x0C,2,0x7F},{0x7F,4,8,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E},{0x7F,9,9,9,6},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,9,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{1,1,0x7F,1,1},
    {0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,8,0x14,0x63},{7,8,0x70,8,7},{0x61,0x51,0x49,0x45,0x43},
    {0,0x7F,0x41,0x41,0},{2,4,8,0x10,0x20},{0,0x41,0x41,0x7F,0},{4,2,1,2,4},{0x40,0x40,0x40,0x40,0x40}};
#define STRIP 60
static int32_t oy;                       /* the strip's first row: everything draws in the screen's own rows */
static void bx(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    if (w > 0 && h > 0 && y < oy + STRIP && y + h > oy)
        cv_rect(x, y - oy, w, h, c);
}
static int32_t tx(int32_t x, int32_t y, const char *s, uint16_t c, int32_t z)   /* text, z times 5 x 7; the pen after it */
{
    for (; *s; s++, x += 6 * z) {
        uint32_t k = (uint8_t)*s, i, j;
        if (k >= 'a' && k <= 'z')
            k -= 32u;
        k = k < 32u || k > 95u ? 31u : k - 32u;
        if (y >= oy + STRIP || y + 7 * z <= oy)
            continue;
        for (i = 0; i < 5u; i++)
            for (j = 0; j < 7u; j++)
                if (F57[k][i] >> j & 1u)
                    cv_rect(x + (int32_t)i * z, y + (int32_t)j * z - oy, z, z, c);
    }
    return x;
}
static int32_t slen(const char *s) { int32_t n = 0; while (s[n]) n++; return n; }
static void txc(int32_t x, int32_t w, int32_t y, const char *s, uint16_t c) { tx(x + (w - slen(s) * 6 + 1) / 2, y, s, c, 1); }
static char *cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; return d; }
static char *num(char *b, int32_t v)
{
    char t[12];
    int n = 0, k = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) != 0u);
    if (v < 0)
        b[k++] = '-';
    while (n)
        b[k++] = t[--n];
    b[k] = 0;
    return b;
}
static void nname(int32_t n, char *b)
{
    static const char NN[12][3] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[12];
    b[0] = 0;
    cat(b, NN[n % 12]);
    cat(b, num(o, n / 12 - 1));
}

#define K_BG RGB(38, 44, 50)
#define K_PANEL RGB(56, 64, 72)
#define K_DARK RGB(22, 26, 30)
#define K_LINE RGB(80, 90, 98)
#define K_TEXT RGB(214, 222, 226)
#define K_MUTE RGB(130, 142, 150)
#define K_ORANGE RGB(255, 140, 20)
#define K_GREEN RGB(130, 230, 70)
#define K_RED RGB(240, 70, 60)
/* the channels, orange to pink: equal steps of hue as the eye has them (OKLCH, 40 degrees each) */
static const uint16_t CC[NCH] = {RGB(255, 132, 94), RGB(248, 173, 6), RGB(191, 214, 13), RGB(2, 208, 127),
                                 RGB(1, 195, 197), RGB(26, 184, 255), RGB(148, 162, 255), RGB(215, 129, 250),
                                 RGB(255, 116, 176)};
static uint16_t dimc(uint16_t c) { return (uint16_t)((c >> 1) & 0x7BEFu); }
static uint16_t dim2(uint16_t c) { return (uint16_t)((c >> 2) & 0x39E7u); }

/* ----------------------------------------------------------------- state --- */
enum { P_RACK, P_ROLL, P_SOUND, P_MIX, P_FX, P_SONG, P_GRAPH, P_303, P_WAVE, P_CHAN, NPAGE };   /* from P_GRAPH on: a second press */
static const char *const PG[NPAGE] = {"RACK", "ROLL", "SOUND", "MIXER", "FX", "SONG", "GRAPH", "PROG", "WAVE", "CHAN"};
static const uint8_t PGB[NPAGE] = {B_SEQ, B_EDIT, B_ENV, B_GLO, B_FX, B_ARP, B_EDIT, B_EDIT, B_ENV, B_GLO};
enum { L_VEL, L_PAN, L_SHIFT, L_MOD, L_CHANCE, L_REPT, L_LEN, L_NOTE, NLANE };   /* the graph's lanes */
static const uint8_t WK[16] = PLAT_WHITE_KEYS, BK[11] = PLAT_BLACK_KEYS;
static struct {
    uint8_t page, ch, row, half, keys_play, rec, cursor, scur, dirty, redraw, note[NKEYS], onch[NKEYS], solo;
    int8_t oct;
    uint8_t ln, lv, ll, lm;              /* the last note put in: a new one takes after it */
    uint32_t keys, btn, save_t, home_t;
    uint32_t ovl_t;
    char msg[28];
    uint32_t msg_t;
    step_t clip[NSTEP];
    uint8_t have, lane, trk, sl, zoom, link, time, tp, undo_p, undo_ok, sdirty, wundo;
    uint32_t undo_t, auto_t;             /* the last change; the knob that is being recorded */
    uint8_t auto_c, auto_i, auto_s;
    int16_t auto_v;
} u;
static pattern_t undo_ ENG_POOL, now_p ENG_POOL;     /* the pattern before the last change; before this one */
static slice_t wundo_[NSL];
static uint8_t wundo_n;
#define SONG_MAGIC 0x32504C4Bu           /* "KLP2" */
#define USR_MAGIC 0x31534C4Bu            /* "KLS1" */
static struct { uint32_t magic; set_t s; } rec_;

void app_say(const char *a, const char *b)
{
    char t[64];
    uint32_t i, on = 1;
    t[0] = 0;
    cat(t, a ? a : "");
    if (b && *b) {
        cat(t, " ");
        cat(t, b);
    }
    t[27] = 0;
    for (i = 0; i < 28u; i++) {
        on = on && t[i];
        u.msg[i] = on ? t[i] : 0;
    }
    u.msg_t = plat_ms() + 1200u;
    u.redraw = 1;
}
static void say_n(const char *a, int32_t v)
{
    char t[12];
    app_say(a, num(t, v));
}

/* the pattern on the screen: the one chosen; in song mode, while it plays, the one that plays */
static uint32_t epat(void) { return (eng.s.songmode && eng.playing ? eng.cur : eng.s.pat) % NPAT; }
static step_t *stp(uint32_t i) { return &eng.p[epat()].s[u.ch][i % NSTEP]; }
static uint32_t plen(void) { return eng.s.plen[epat()] == 32 ? 32u : 16u; }
static int32_t nslice(void) { return eng.s.ns[eng.s.par[C_BREAK][0] % NBK]; }
static uint32_t brk(void) { return eng.s.par[C_BREAK][0] % NBK; }
static int32_t base_note(int c) { return c <= C_HAT ? 60 : c == C_BREAK ? 36 : c <= C_202 ? 36 : 60; }

/* ----------------------------------------------------------------- store --- */
static void save(void)
{
    uint32_t i, bad = 0;
    rec_.magic = SONG_MAGIC;
    rec_.s = eng.s;
    if (plat_store_save(OBJ_SONG, &rec_, sizeof rec_))
        bad = 1;
    for (i = 0; i < NPAT / 2u; i++)
        if (plat_store_save(OBJ_P0 + i, &eng.p[2u * i], 2u * sizeof(pattern_t)))
            bad = 1;
    if (u.sdirty) {                          /* the samples, as far as they go */
        uint32_t n = (uint32_t)((const uint8_t *)usr.blk[NUB - eng_usr_free()] - (const uint8_t *)&usr), k;
        usr.magic = USR_MAGIC;
        for (i = 0; i * 3840u < n; i++) {
            k = n - i * 3840u;
            if (plat_store_save(OBJ_S0 + i, (const uint8_t *)&usr + i * 3840u, k > 3840u ? 3840u : k))
                bad = 1;
        }
        u.sdirty = (uint8_t)bad;
    }
    u.dirty = (uint8_t)bad;
    app_say("SAVE", bad ? "FAILED" : "DONE");
}
static void load(void)
{
    uint32_t i, k, c;
    uint8_t *b;
    if (plat_store_load(OBJ_SONG, &rec_, sizeof rec_) != (int)sizeof rec_ || rec_.magic != SONG_MAGIC)
        return;                              /* never saved: the factory song */
    b = (uint8_t *)rec_.s.par;
    for (i = 0; i < sizeof rec_.s.par + sizeof rec_.s.mix + sizeof rec_.s.fx; i++)
        b[i] &= 127u;
    for (c = 0; c < NCH; c++) {
        rec_.s.preset[c] = (uint8_t)(rec_.s.preset[c] % (uint32_t)eng_npreset((int)c));
        rec_.s.mute[c] = rec_.s.mute[c] != 0;
    }
    rec_.s.bpm = (uint8_t)clamp(rec_.s.bpm, 40, 240);
    rec_.s.swing = (uint8_t)clamp(rec_.s.swing, 0, 100);
    rec_.s.pat %= NPAT;
    rec_.s.songmode = rec_.s.songmode != 0;
    eng.s = rec_.s;
    for (i = 0; i < NSOBJ; i++) {            /* the samples first: the slices are checked against them */
        uint32_t n = sizeof usr - i * 3840u;
        int got = plat_store_load(OBJ_S0 + i, (uint8_t *)&usr + i * 3840u, n > 3840u ? 3840u : n);
        if (i == 0u && (got < 0 || usr.magic != USR_MAGIC)) {
            for (k = 0; k < NUSR; k++)
                usr.u[k].n = usr.u[k].nb = usr.u[k].at = 0;
            break;
        }
        if (got < 3840)
            break;
    }
    eng_fix();
    for (i = 0; i < NPAT / 2u; i++) {
        step_t *s = &eng.p[2u * i].s[0][0];
        const uint32_t n = 2u * NCH * NSTEP;
        if (plat_store_load(OBJ_P0 + i, s, 2u * sizeof(pattern_t)) != (int)(2u * sizeof(pattern_t))) {
            for (k = 0; k < n; k++)
                s[k].note = s[k].ps = 0, s[k].mx = 0;
            continue;
        }
        for (k = 0; k < n; k++) {
            s[k].note &= 127u;
            s[k].vel &= 127u;
        }
    }
}

void app_init(void)
{
    eng_init();
    load();
    u.ln = 60;
    u.lv = 96;
    u.ll = 1;
    u.link = 1;
}

/* a sound control to a value. With REC on and the pattern playing it is recorded instead: the steps get what it is above
 * or below the knob (their MOD), and MODTO is that control */
static step_t *here(uint32_t c)
{
    uint32_t lp = eng.s.cs[c][A_LOOP];
    return &eng.p[eng.cur % NPAT].s[c][lp ? eng.tick % lp : eng.step % NSTEP];
}
static void tweak(uint32_t c, uint32_t i, int32_t v, int rel)
{
    uint8_t *p = &eng.s.par[c][i];
    uint32_t now = plat_ms();
    if (u.rec && eng.playing && (c != C_BREAK || i)) {
        if (now - u.auto_t > 1500u || u.auto_c != c + 1u || u.auto_i != i)
            u.auto_v = *p;
        u.auto_v = (int16_t)clamp(rel ? u.auto_v + v : v, 0, 127);
        u.auto_c = (uint8_t)(c + 1u);
        u.auto_i = (uint8_t)i;
        u.auto_t = now;
        eng.s.cs[c][A_MODTO] = (uint8_t)i;
        here(c)->mx = (int8_t)(u.auto_v - *p);
    } else {
        *p = (uint8_t)clamp(rel ? *p + v : v, 0, 127);
    }
    u.dirty = u.redraw = 1;
}
static void auto_run(void)               /* the knob let be: its value goes on for a while */
{
    if (!u.auto_c || !u.rec || !eng.playing || plat_ms() - u.auto_t > 1500u)
        u.auto_c = 0;
    else if (u.auto_s != eng.step)
        here(u.auto_c - 1u)->mx = (int8_t)(u.auto_v - eng.s.par[u.auto_c - 1u][u.auto_i]);
    u.auto_s = eng.step;
}

/* ----------------------------------------------------------------- audio --- */
/* MIDI in: channels 1 to 9 play the rack's nine, any other the one on the screen; CC 20 to 40 are that channel's 21
 * sound controls, so a controller moves all of them at once; CC 7, 10, 91, 93 its volume, pan, room and delay */
static volatile uint32_t mq[64], mqw, mqr;   /* notes and controls for the main loop: eng_note has one writer */
static float gnow;
static void midi_in(void)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = pkt >> 8 & 0xFFu, d1 = pkt >> 16 & 127u, d2 = pkt >> 24 & 127u, c = (st & 15u) < NCH ? st & 15u : u.ch;
        if (st >= 0xF8u) {
            eng_ext((int)st);
        } else if ((st & 0xF0u) == 0x90u || (st & 0xF0u) == 0x80u) {
            if (mqw - mqr < 64u) {
                mq[mqw & 63u] = c | d1 << 8 | ((st & 0xF0u) == 0x90u ? d2 : 0u) << 16;
                mqw = mqw + 1u;
            }
        } else if ((st & 0xF0u) == 0xB0u) {
            if (d1 >= 20u && d1 < 20u + NP) {
                if (mqw - mqr < 64u) {
                    mq[mqw & 63u] = c | (d1 - 20u) << 8 | d2 << 16 | 1u << 24;
                    mqw = mqw + 1u;
                }
            }
            else if (d1 == 7u)
                eng.s.mix[c][M_VOL] = (uint8_t)d2;
            else if (d1 == 10u)
                eng.s.mix[c][M_PAN] = (uint8_t)d2;
            else if (d1 == 91u)
                eng.s.mix[c][M_REV] = (uint8_t)d2;
            else if (d1 == 93u)
                eng.s.mix[c][M_DLY] = (uint8_t)d2;
            u.redraw = 1;
        }
    }
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    float l[CK], r[CK], g = (float)master_q12 * (8300000.0f / 4096.0f);
    uint32_t i, k;
    midi_in();
    for (i = 0; i + CK <= n; i += CK) {
        eng_process(l, r);
        for (k = 0; k < CK; k++) {
            gnow += (g - gnow) * 0.004f;
            lr[2u * (i + k)] = (int32_t)(l[k] * gnow);
            lr[2u * (i + k) + 1u] = (int32_t)(r[k] * gnow);
        }
        if (eng.ev_start) {
            eng.ev_start = 0;
            plat_midi_send(0xFA0Fu, TO_USB);
        }
        if (eng.ev_clk) {
            eng.ev_clk = 0;
            plat_midi_send(0xF80Fu, TO_USB);
        }
        if (eng.ev_stop) {
            eng.ev_stop = 0;
            plat_midi_send(0xFC0Fu, TO_USB);
        }
    }
    for (i *= 2u; i < 2u * n; i++)
        lr[i] = 0;
}
void app_panic(void) { eng_panic(); }
void app_overload(void)                  /* the render nearly ran out of time: the chord synths give a voice each */
{
    if (eng.polymax > 2u)
        eng.polymax--;
    u.ovl_t = plat_ms();
}

/* ----------------------------------------------------------------- input --- */
static void bump(uint8_t *v, int32_t d, int32_t lo, int32_t hi)
{
    *v = (uint8_t)clamp((int32_t)*v + d, lo, hi);
    u.dirty = 1;
    u.redraw = 1;
}
static int32_t fast(int32_t d) { return d * d > 1 ? d * 3 : d * 2; }   /* 0..127 in about sixty detents, quicker turned fast */

static void put_note(uint32_t i, int32_t note)
{
    step_t *s = stp(i);
    s->vel = u.lv;
    s->len = u.ll;
    s->mod = u.lm;
    s->ps = 0;
    s->note = (uint8_t)clamp(note, 1, 126);
    u.ln = s->note;
    u.dirty = 1;
}
static void hear(uint32_t i)             /* a step just made is heard, if nothing plays */
{
    const step_t *s = stp(i);
    if (!eng.playing && s->note) {
        eng_note(u.ch, s->note, s->vel);
        eng_note(u.ch, s->note, 0);
    }
}
static int32_t slice_for(uint32_t i)     /* the slice that belongs at step i of the loop, as a note */
{
    uint32_t b = brk();
    const slice_t *w = &eng.s.sl[b][16];
    int32_t n = eng_bk_beats((int)b) * 4, k, best = 0, at;
    if (!n)
        return 36;
    at = w->st + (int32_t)((float)(w->en - w->st) * ((float)((int32_t)i % n) + 0.4f) / (float)n);
    for (k = 0; k < eng.s.ns[b]; k++)
        if (eng.s.sl[b][k].st <= at && eng.s.sl[b][k].st >= eng.s.sl[b][best].st)
            best = k;
    return 36 + best;
}
/* the slices laid into the pattern where they were played (Slicex's dump): 0 as they are, 1 backwards, 2 shuffled */
static void dump(int how)
{
    uint32_t b = brk(), i, n = eng.s.ns[b];
    const slice_t *w = &eng.s.sl[b][16];
    int32_t beats = eng_bk_beats((int)b), len = w->en - w->st;
    u.ch = C_BREAK;
    eng.s.plen[epat()] = beats > 4 ? 32 : 16;
    for (i = 0; i < NSTEP; i++)
        stp(i)->note = 0;
    for (i = 0; i < n && len > 0; i++) {
        const slice_t *q = &eng.s.sl[b][i];
        float at = (float)(q->st - w->st) * (float)beats * 4.0f / (float)len, to = (float)(q->en - q->st) * (float)beats * 4.0f / (float)len;
        int32_t st = (int32_t)(at + 0.12f), late = (int32_t)((at - (float)st) * 16.0f + 0.5f), l = (int32_t)(to + 0.9f);
        step_t *s;
        if (q->st < w->st || st >= NSTEP)
            continue;
        s = stp((uint32_t)st);
        s->note = (uint8_t)(36u + (how == 1 ? n - 1u - i : how == 2 ? (plat_ms() * 7u + i * i * 31u + i * 5u) % n : i));
        s->vel = 100;
        s->len = (uint8_t)clamp(l, 1, 32);
        s->mod = 0;
        s->ps = (uint8_t)clamp(late, 0, 15);
    }
    u.dirty = 1;
}
static void toggle(uint32_t i)
{
    step_t *s = stp(i);
    if (s->note) {
        s->note = 0;
        u.dirty = 1;
    } else {
        int32_t n = u.ch <= C_HAT ? 60 : u.ln;
        if (u.ch == C_BREAK)
            n = slice_for(i);
        put_note(i, n);
        if (u.ch == C_BREAK)
            s->len = 2;
        hear(i);
    }
    u.cursor = (uint8_t)i;
    u.redraw = 1;
}
static void set_ch(uint32_t c)
{
    uint32_t i;
    if (c == u.ch)
        return;
    u.ch = (uint8_t)c;
    if (u.page == P_303)
        u.page = P_ROLL;
    if (u.page == P_WAVE)
        u.page = P_SOUND;
    u.ln = (uint8_t)base_note((int)c);
    u.ll = c == C_BREAK ? 2 : 1;
    u.lm = 0;
    u.lv = 96;
    for (i = 0; i < NSTEP; i++)              /* its first note, to go on from */
        if (stp(i)->note) {
            u.ln = stp(i)->note;
            break;
        }
    app_say(CH_NAME[c], eng_preset_name((int)c, eng.s.preset[c]));
}

static const char *const TOOL[16] = {"FILL 2", "FILL 4", "FILL 8", "SHIFT <", "SHIFT >", "RANDOM", "CLEAR", "COPY",
                                     "PASTE", "CLONE", "LEN 16", "LEN 32", "TRANS -", "TRANS +", "NEW SONG", "FACTORY"};
static uint32_t rnd_(void)
{
    static uint32_t r = 1;
    r = (r ^ plat_ms()) * 1664525u + 1013904223u;
    return r >> 8;
}
static uint32_t sure_t, sure;
/* the sample page's tools */
static const char *const WTOOL[16] = {"FIND: BIG", "FIND: MID", "FIND: ALL", "GRID 4", "GRID 8", "GRID 16", "CUT", "JOIN",
                                      "TO STEPS", "BACKWARD", "SHUFFLE", "EVEN OUT", "REVERSE", "CROP LOOP", "RESET", "DELETE"};
static void wtool(uint32_t k)
{
    uint32_t b = brk(), i;
    slice_t *z = eng.s.sl[b];
    char t[12];
    if (eng_bk_n((int)b) < 256)
        return;
    if (k < 8u || (k > 10u && k < 15u)) {
        for (i = 0; i < NSL; i++)
            wundo_[i] = z[i];
        wundo_n = eng.s.ns[b];
        u.wundo = (uint8_t)(b + 1u);
    }
    if (k <= 2u) {
        i = (uint32_t)eng_slice_auto((int)b, (int)k);
        u.sl = 0;
        u.dirty = 1;
        app_say(num(t, (int32_t)i), "HITS FOUND");
        return;
    }
    if (k <= 5u) {
        eng_slice_grid((int)b, 4 << (k - 3u));
        u.sl = 0;
    } else if (k == 6u && u.sl < 16u && eng.s.ns[b] < 16u) {     /* in two, at the playhead if it is in it, else the middle */
        slice_t *q = &z[u.sl];
        int32_t at = eng.bkpos / 4;
        if (eng.bkpos < 0 || at < q->st + 16 || at > q->en - 16)
            at = (q->st + q->en) / 2;
        if (q->en - q->st < 40)
            return;
        for (i = 15; i > u.sl + 1u; i--)
            z[i] = z[i - 1u];
        z[u.sl + 1u] = *q;
        z[u.sl + 1u].st = z[u.sl + 1u].lp = (uint16_t)at;
        q->en = (uint16_t)at;
        if (q->lp > at - 16)
            q->lp = q->st;
        eng.s.ns[b]++;
    } else if (k == 7u && u.sl + 1u < eng.s.ns[b]) {             /* with the next one */
        z[u.sl].en = z[u.sl + 1u].en;
        for (i = u.sl + 1u; i < 15u; i++)
            z[i] = z[i + 1u];
        eng.s.ns[b]--;
    } else if (k >= 8u && k <= 10u) {
        dump((int)k - 8);
    } else if (k == 11u) {
        eng_slice_norm((int)b);
    } else if (k == 12u) {
        for (i = 0; i < 16u; i++)
            z[i].flag ^= 4u;
    } else if (k == 13u) {                   /* the whole loop's points to this slice's */
        z[16].st = z[16].lp = z[u.sl].st;
        z[16].en = z[u.sl].en;
        eng.s.beats[b] = 0;
    } else if (k == 14u) {
        eng_slice_reset((int)b);
        u.sl = 0;
    } else if (k == 15u) {
        if (b < NBREAKS) {
            app_say("BUILT IN:", "IT STAYS");
            return;
        }
        if (!(sure == 99u && plat_ms() < sure_t)) {
            sure = 99;
            sure_t = plat_ms() + 2000u;
            app_say(WTOOL[k], "- AGAIN = YES");
            return;
        }
        sure = 0;
        (void)eng_usr_begin((int)(b - NBREAKS), 0, 0, "");
        eng_usr_end((int)(b - NBREAKS));
        u.sdirty = 1;
    }
    u.dirty = 1;
    app_say(WTOOL[k], "");
}
static void tool(uint32_t k)             /* SEL held and a white key: what a right click does on the PC */
{
    uint32_t i, n = plen();
    step_t t;
    if (u.page == P_WAVE) {
        wtool(k);
        return;
    }
    if (k >= 14u && !(sure == k && plat_ms() < sure_t)) {    /* these two throw work away: twice */
        sure = k;
        sure_t = plat_ms() + 2000u;
        app_say(TOOL[k], "- AGAIN = YES");
        return;
    }
    sure = 0;
    if (k <= 2u) {
        for (i = 0; i < n; i++) {
            if (i % (2u << k))
                stp(i)->note = 0;
            else if (!stp(i)->note)
                put_note(i, u.ch <= C_HAT ? 60 : u.ch == C_BREAK ? slice_for(i) : u.ln);
        }
    } else if (k == 3u) {
        t = *stp(0);
        for (i = 0; i + 1u < n; i++)
            *stp(i) = *stp(i + 1u);
        *stp(n - 1u) = t;
    } else if (k == 4u) {
        t = *stp(n - 1u);
        for (i = n - 1u; i > 0u; i--)
            *stp(i) = *stp(i - 1u);
        *stp(0) = t;
    } else if (k == 5u) {
        static const uint8_t SC[8] = {0, 0, 3, 5, 7, 10, 12, 15};
        int32_t b = u.ch <= C_202 && u.ch >= C_303 ? 36 : 57;
        for (i = 0; i < n; i++) {
            uint32_t r = rnd_();
            if (u.ch == C_303 ? r % 10u > 6u : u.ch == C_BREAK ? i & 1u : r % 10u > 3u) {
                stp(i)->note = 0;
                continue;
            }
            u.lv = r >> 4 & 3u ? 92 : 122;
            u.ll = u.ch == C_BREAK ? 2 : u.ch == C_303 && (r >> 6 & 3u) == 0u ? 129 : 1;
            put_note(i, u.ch <= C_HAT ? 60 : u.ch == C_BREAK ? ((r >> 9 & 3u) ? slice_for(i) : 36 + (int32_t)((r >> 11 & 15u) % (uint32_t)nslice())) : b + SC[r >> 9 & 7u]);
        }
        u.lv = 96;
        u.ll = u.ch == C_BREAK ? 2 : 1;
    } else if (k == 6u) {
        for (i = 0; i < NSTEP; i++)
            stp(i)->note = stp(i)->ps = 0, stp(i)->mx = 0;
    } else if (k == 7u) {
        for (i = 0; i < NSTEP; i++)
            u.clip[i] = *stp(i);
        u.have = 1;
    } else if (k == 8u) {
        for (i = 0; u.have && i < NSTEP; i++)
            *stp(i) = u.clip[i];
    } else if (k == 9u) {                    /* the pattern into the next one, and on to it */
        uint32_t a = epat(), b = (a + 1u) % NPAT;
        eng.p[b] = eng.p[a];
        eng.s.plen[b] = eng.s.plen[a];
        eng.s.pat = (uint8_t)b;
    } else if (k <= 11u) {
        eng.s.plen[epat()] = k == 10u ? 16 : 32;
    } else if (k <= 13u) {
        for (i = 0; i < NSTEP; i++)
            if (stp(i)->note)
                stp(i)->note = (uint8_t)clamp(stp(i)->note + (k == 12u ? -1 : 1), u.ch == C_BREAK ? 36 : 1, u.ch == C_BREAK ? 52 : 126);
    } else {
        eng.want_play = 0;
        if (k == 15u) {
            eng_demo();
        } else {
            step_t *z = &eng.p[0].s[0][0];
            for (i = 0; i < NPAT * NCH * NSTEP; i++)
                z[i].note = z[i].ps = 0, z[i].mx = 0;
            for (i = 0; i < NSONG * NTRK; i++)
                eng.s.song[i / NSONG][i % NSONG] = SONG_END;
            eng.s.la = eng.s.lb = 0;
            eng.s.songmode = eng.s.pat = 0;
        }
    }
    u.dirty = 1;
    app_say(TOOL[k], "");
}

static int32_t key_note(uint32_t k)      /* what key k plays on the channel chosen */
{
    uint32_t i;
    if (u.ch == C_BREAK) {
        for (i = 0; i < 16u; i++)
            if (WK[i] == k)
                return (int32_t)i < nslice() ? 36 + (int32_t)i : -1;
        return k == BK[0] ? 52 : -1;         /* the first black key: the whole loop */
    }
    return clamp((u.ch == C_303 || u.ch == C_202 ? 29 : 53) + (int32_t)k + 12 * u.oct, 1, 126);
}
/* the playlist: a pattern into the cursor's bar and track; one of two bars holds the next bar as well */
static void song_put(int32_t p)          /* -1: out */
{
    uint8_t *t = eng.s.song[u.trk];
    uint32_t i = u.scur;
    if (t[i] != SONG_HOLD)
        while (++i < NSONG && t[i] == SONG_HOLD)
            t[i] = SONG_END;
    i = u.scur;
    if (p < 0) {
        t[i] = SONG_END;
    } else {
        t[i] = (uint8_t)p;
        if (eng.s.plen[p] == 32 && i + 1u < NSONG) {
            if (t[i + 1u] < NPAT)            /* over another: what that held goes too */
                for (uint32_t k = i + 2u; k < NSONG && t[k] == SONG_HOLD; k++)
                    t[k] = SONG_END;
            t[i + 1u] = SONG_HOLD;
        }
    }
    u.dirty = u.redraw = 1;
}
static void loop_pt(int end, uint32_t v)
{
    if (end)
        eng.s.lb = (uint8_t)v;
    else
        eng.s.la = (uint8_t)v;
    if (eng.s.lb && eng.s.la >= eng.s.lb) {
        if (end)
            eng.s.la = (uint8_t)(v ? v - 1u : 0u);
        else
            eng.s.lb = (uint8_t)clamp((int32_t)v + 1, 1, NSONG);
    }
    u.dirty = u.redraw = 1;
}

/* ---- the TB-303's own way to program: the pitches in one list, the times in another. In PITCH mode the keys C to C
 * enter the notes one after the other, whatever their timing; DOWN, UP, ACCENT and SLIDE (the four white keys under
 * them) belong to the note just entered. In TIME mode the same places say NOTE, TIE or REST for each step, and the
 * pitches fall on the NOTEs in order. The pattern's own steps are what is kept; the list here also keeps the pitches
 * that no NOTE uses yet. */
static struct { step_t s[NSTEP]; uint8_t t[NSTEP], pat, ok; } pg;
enum { T_REST, T_NOTE, T_TIE };
static step_t *p303(uint32_t i) { return &eng.p[epat()].s[C_303][i]; }
static void prog_read(void)
{
    uint32_t i, k = 0, n = plen(), hold = 0;
    if (!pg.ok || pg.pat != epat())
        for (i = 0; i < NSTEP; i++) {
            pg.s[i].note = 36;
            pg.s[i].vel = 90;
            pg.s[i].len = 1;
            pg.s[i].mod = pg.s[i].ps = 0;
            pg.s[i].mx = 0;
        }
    pg.ok = 1;
    pg.pat = (uint8_t)epat();
    for (i = 0; i < n; i++) {
        const step_t *s = p303(i);
        if (s->note) {
            pg.t[i] = T_NOTE;
            pg.s[k++] = *s;
            hold = (s->len & 63u) - 1u;
        } else if (hold) {
            pg.t[i] = T_TIE;
            hold--;
        } else {
            pg.t[i] = T_REST;
        }
    }
}
static void prog_write(void)
{
    uint32_t i, j, k = 0, n = plen();
    for (i = 0; i < n; i++) {
        step_t *s = p303(i);
        int8_t mx = s->mx;
        s->note = 0;
        if (pg.t[i] != T_NOTE)
            continue;
        *s = pg.s[k++];
        s->mx = mx;                          /* (the automation stays where it is) */
        for (j = i + 1u; j < n && pg.t[j] == T_TIE; j++)
            ;
        s->len = (uint8_t)((s->len & 128u) | (j - i));
    }
    u.dirty = u.redraw = 1;
}
static uint32_t prog_notes(void) { uint32_t i, k = 0; for (i = 0; i < plen(); i++) k += pg.t[i] == T_NOTE; return k; }
static void prog_say(const step_t *s)
{
    if (!eng.playing) {
        eng_note(C_303, s->note, s->vel);
        eng_note(C_303, s->note, 0);
    }
}
static void prog_flag(uint32_t f)        /* 0 down, 1 up, 2 accent, 3 slide: on the note under the cursor */
{
    step_t *s = &pg.s[u.tp];
    if (f == 0u)
        s->note = (uint8_t)(s->note < 36 ? s->note + 12 : s->note - 12);
    else if (f == 1u)
        s->note = (uint8_t)(s->note > 48 ? s->note - 12 : s->note + 12);
    else if (f == 2u)
        s->vel = s->vel >= 110 ? 90 : 122;
    else
        s->len ^= 128u;
    prog_write();
    prog_say(s);
}
static void prog_key(uint32_t k)
{
    static uint8_t fresh = 1;                /* the next pitch goes at the cursor, not after it */
    uint32_t n = plen();
    prog_read();
    if (k == 26u || k == 24u) {              /* the last two white keys: BACK, and PITCH or TIME */
        if (k == 26u) {
            u.tp = (uint8_t)(u.tp ? u.tp - 1u : 0u);
        } else {
            u.time ^= 1u;
            u.tp = 0;
        }
        fresh = 1;
        u.redraw = 1;
        return;
    }
    if (u.time) {
        uint32_t t = k == 0u ? T_NOTE : k == 2u ? T_TIE : k == 4u ? T_REST : 99u;
        if (t == 99u)
            return;
        pg.t[u.tp] = (uint8_t)t;
        prog_write();
        u.tp = (uint8_t)((u.tp + 1u) % n);
        return;
    }
    if (k >= 7u && k <= 19u) {
        if (!fresh)
            u.tp = (uint8_t)((u.tp + 1u) % n);
        fresh = 0;
        pg.s[u.tp].note = (uint8_t)(36u + k - 7u);
        pg.s[u.tp].vel = 90;
        pg.s[u.tp].len &= 127u;
        prog_write();
        prog_say(&pg.s[u.tp]);
    } else if (k == 0u || k == 2u || k == 4u || k == 6u) {
        prog_flag(k / 2u);
    }
}

/* ---- the graph: one thing of every step, as bars */
static const char *const LANE[NLANE] = {"VELOC", "PAN", "SHIFT", "MOD", "CHNCE", "REPT", "LENGTH", "NOTE"};
static const int16_t LLO[NLANE] = {1, -8, 0, -127, 0, 1, 1, 24}, LHI[NLANE] = {127, 7, 15, 127, 3, 4, 32, 96}, LDEF[NLANE] = {96, 0, 0, 0, 3, 1, 1, 60};
static int32_t lane_get(uint32_t i)
{
    const step_t *s = stp(i);
    switch (u.lane) {
    case L_VEL: return s->vel;
    case L_PAN: return (s->ps >> 4) > 7 ? (s->ps >> 4) - 16 : s->ps >> 4;
    case L_SHIFT: return s->ps & 15;
    case L_MOD: return s->mx;
    case L_CHANCE: return 3 - (s->mod >> 6);
    case L_REPT: return (s->mod >> 4 & 3) + 1;
    case L_LEN: return s->len & 63;
    default: return s->note;
    }
}
static void lane_set(uint32_t i, int32_t v)
{
    step_t *s = stp(i);
    if (!s->note && u.lane != L_MOD)
        return;
    v = clamp(v, LLO[u.lane], LHI[u.lane]);
    switch (u.lane) {
    case L_VEL: s->vel = (uint8_t)v; break;
    case L_PAN: s->ps = (uint8_t)((s->ps & 15) | (v & 15) << 4); break;
    case L_SHIFT: s->ps = (uint8_t)((s->ps & 0xF0) | v); break;
    case L_MOD: s->mx = (int8_t)v; break;
    case L_CHANCE: s->mod = (uint8_t)((s->mod & 63) | (3 - v) << 6); break;
    case L_REPT: s->mod = (uint8_t)((s->mod & 0xCF) | (v - 1) << 4); break;
    case L_LEN: s->len = (uint8_t)((s->len & 128) | v); break;
    default: s->note = (uint8_t)(u.ch == C_BREAK ? clamp(v, 36, 52) : v); break;
    }
    u.dirty = 1;
}
static void graph_enc(uint32_t e, int32_t d)
{
    uint32_t i, n = plen(), o = u.cursor & 16u, any = 0;
    int32_t span = LHI[u.lane] - LLO[u.lane], q = span > 60 ? fast(d) : d;
    if (e == EN_SELECT) {
        u.cursor = (uint8_t)clamp((int32_t)u.cursor + d, 0, (int32_t)n - 1);
    } else if (e == EN_ALGO) {
        u.lane = (uint8_t)clamp((int32_t)u.lane + d, 0, NLANE - 1);
    } else if (e == EN_PRESET) {             /* the steps whose keys are held, or the cursor's */
        for (i = 0; i < 16u; i++)
            if (u.keys >> WK[i] & 1u) {
                any = 1;
                lane_set(o + i, lane_get(o + i) + q);
            }
        if (!any)
            lane_set(u.cursor, lane_get(u.cursor) + q);
    } else if (e == EN_K1) {                 /* a slope from the cursor to the end */
        for (i = u.cursor; i < n; i++)
            lane_set(i, lane_get(i) + (span > 60 ? d * 6 : d) * (int32_t)(i - u.cursor) / (int32_t)(n - u.cursor));
    } else if (e == EN_K2) {
        for (i = 0; i < n; i++)
            lane_set(i, lane_get(i) + q);
    } else if (e == EN_K3) {                 /* right: at random, more and more; left: back to plain */
        for (i = 0; i < n; i++) {
            int32_t v = lane_get(i), z = LDEF[u.lane];
            if (d > 0)
                lane_set(i, v + (int32_t)(rnd_() % (uint32_t)(span / 5 + 3)) - (span / 5 + 3) / 2);
            else
                lane_set(i, v == z ? v : v + (z - v) / 2 + (z > v ? (z - v == 1) : -(v - z == 1)));
        }
    } else {
        int32_t v = eng.s.cs[u.ch][A_MODTO] + d;
        while (v >= 0 && v < NP && !PAR_NAME[u.ch][v])
            v += d > 0 ? 1 : -1;
        if (v >= 0 && v < NP)
            bump(&eng.s.cs[u.ch][A_MODTO], v - eng.s.cs[u.ch][A_MODTO], 0, NP - 1);
    }
}

/* ---- the sample's page */
static void wave_view(int32_t *a, int32_t *b)    /* the part of it on the screen, in fours of samples */
{
    const slice_t *w = &eng.s.sl[brk()][16], *q = &eng.s.sl[brk()][u.sl];
    int32_t n = eng_bk_n((int)brk()) / 4, m;
    *a = 0;
    *b = n;
    if (u.zoom == 1u) {
        *a = w->st;
        *b = w->en;
    } else if (u.zoom == 2u) {
        m = (q->en - q->st) / 4;
        *a = q->st - m;
        *b = q->en + m;
    } else if (u.zoom >= 3u) {
        m = u.zoom == 3u ? q->st : q->en;
        *a = m - 232;                        /* a dot is two of them: 0.36 ms */
        *b = m + 232;
    }
    *a = clamp(*a, 0, n);
    *b = clamp(*b, 0, n);
}
static void wave_enc(uint32_t e, int32_t d)
{
    uint32_t b = brk();
    slice_t *z = eng.s.sl[b], *q = &z[u.sl];
    int32_t va, vb, n = eng_bk_n((int)b) / 4, v, was, ns = eng.s.ns[b];
    if (u.btn >> B_LFO & 1u) {
        if (e == EN_SELECT) {
            bump(&eng.s.par[C_BREAK][0], d, 0, NBK - 1);
            u.sl = 0;
            app_say("SAMPLE:", eng_bk_name((int)brk()));
        } else if (e == EN_ALGO) {
            q->flag = (uint8_t)((q->flag & 3u) | (d > 0 ? 4u : 0u));
        } else if (e == EN_PRESET) {
            q->fade = (uint8_t)((q->fade & 0xF0) | clamp((q->fade & 15) + d, 0, 15));
        } else if (e == EN_K1) {
            q->fade = (uint8_t)((q->fade & 15) | clamp((q->fade >> 4) + d, 0, 15) << 4);
        } else if (e == EN_K2) {
            u.zoom = (uint8_t)clamp((int32_t)u.zoom + d, 0, 4);
        } else if (e == EN_K3) {
            v = clamp(eng_bk_beats((int)b) + d, 1, 64);
            eng.s.beats[b] = (uint8_t)v;
        } else {
            u.link = d > 0;
        }
        u.dirty = 1;
        return;
    }
    wave_view(&va, &vb);
    v = (vb - va) / 232;
    v = clamp(v, 1, 40) * d * (d < 0 ? -d : d);      /* a dot a click, 7 ms at the most; quicker turned fast */
    if (n < 64)
        return;
    if (e == EN_SELECT) {                    /* the slices, and after the last the whole loop */
        int32_t k = u.sl == 16u ? ns : u.sl;
        k = clamp(k + d, 0, ns);
        u.sl = (uint8_t)(k == ns ? 16 : k);
        return;
    }
    if (e == EN_ALGO) {
        was = q->st;
        q->st = (uint16_t)clamp(q->st + v, 0, q->en - 16);
        if (q->lp == was || q->lp < q->st)
            q->lp = q->st;
        if (u.link && u.sl && u.sl < 16u && z[u.sl - 1u].en == was)
            z[u.sl - 1u].en = (uint16_t)clamp(q->st, z[u.sl - 1u].st + 16, n);
    } else if (e == EN_PRESET) {
        was = q->en;
        q->en = (uint16_t)clamp(q->en + v, q->st + 16, n);
        if (q->lp > q->en - 16)
            q->lp = q->st;
        if (u.link && (int32_t)u.sl + 1 < ns && z[u.sl + 1u].st == was) {
            int on = z[u.sl + 1u].lp == was;
            z[u.sl + 1u].st = (uint16_t)clamp(q->en, 0, z[u.sl + 1u].en - 16);
            if (on || z[u.sl + 1u].lp < z[u.sl + 1u].st)
                z[u.sl + 1u].lp = z[u.sl + 1u].st;
        }
    } else if (e == EN_K1) {
        q->lp = (uint16_t)clamp(q->lp + v, q->st, q->en - 16);
        if (!(q->flag & 3u))
            q->flag |= SM_LOOP;
    } else if (e == EN_K2) {
        q->flag = (uint8_t)((q->flag & 4u) | (uint32_t)clamp((q->flag & 3) + (d > 0 ? 1 : -1), 0, 3));
    } else if (e == EN_K3) {
        q->pit = (int8_t)clamp(q->pit + d, -24, 24);
    } else {
        q->vol = (uint8_t)clamp(q->vol + fast(d), 0, 127);
    }
    u.dirty = 1;
}

static void chan_enc(uint32_t e, int32_t d)
{
    static const uint8_t HI[NCS] = {NARP - 1, 5, 3, 127, 32, 88, NP - 1};
    uint8_t *q = &eng.s.cs[u.ch][e];
    if (e == A_MODTO)
        graph_enc(EN_K4, d);
    else
        bump(q, e == A_GATE ? fast(d) : d, e == A_TRANS ? 40 : 0, HI[e]);
}

static void key_down(uint32_t k, uint32_t vel, uint32_t btn)
{
    uint32_t i, wh = 99, bl = 99;
    int32_t n;
    for (i = 0; i < 16u; i++)
        if (WK[i] == k)
            wh = i;
    for (i = 0; i < 11u; i++)
        if (BK[i] == k)
            bl = i;
    if (btn >> B_SEL & 1u) {
        if (wh < 16u)
            tool(wh);
        else if (bl < NCH)
            set_ch(bl);
        return;
    }
    if (u.page == P_FX && wh < NBEAT) {
        eng.beat_hold = (uint8_t)wh;
        return;
    }
    if (u.page == P_MIX && wh < NCH) {
        bump(&eng.s.mute[wh], eng.s.mute[wh] ? -1 : 1, 0, 1);
        return;
    }
    if (u.page == P_MIX && bl < NCH) {       /* solo: the others muted; again, all back */
        int on = u.solo != bl + 1u;
        for (i = 0; i < NCH; i++)
            eng.s.mute[i] = on && i != bl;
        u.solo = on ? (uint8_t)(bl + 1u) : 0;
        u.redraw = 1;
        return;
    }
    if (u.page == P_SONG && wh < 16u) {      /* a pattern into the playlist, and on */
        song_put((int32_t)wh);
        u.scur = (uint8_t)clamp(u.scur + (eng.s.plen[wh] == 32 ? 2 : 1), 0, NSONG - 1);
        return;
    }
    if (u.page == P_SONG && bl < 11u) {      /* the tracks muted; the loop's points */
        if (bl < NTRK)
            bump(&eng.s.tmute[bl], eng.s.tmute[bl] ? -1 : 1, 0, 1);
        else if (bl == 4u || bl == 5u)
            loop_pt(bl == 5u, u.scur + (bl == 5u));
        else if (bl == 6u)
            eng.s.la = eng.s.lb = 0;
        u.dirty = u.redraw = 1;
        return;
    }
    if (u.page == P_GRAPH && wh < 16u) {
        u.cursor = (uint8_t)(wh + (u.cursor & 16u));
        u.redraw = 1;
        return;
    }
    if (u.page == P_303) {
        prog_key(k);
        return;
    }
    if (u.page == P_RACK && !u.keys_play) {
        if (wh < 16u)
            toggle(wh + (u.half && plen() == 32u ? 16u : 0u));
        else if (bl < NCH)
            set_ch(bl);
        else if (bl == 9u)
            bump(&eng.s.mute[u.ch], eng.s.mute[u.ch] ? -1 : 1, 0, 1);
        else {
            u.half ^= 1u;
            u.redraw = 1;
        }
        return;
    }
    if ((n = key_note(k)) < 0)
        return;
    if (u.page == P_WAVE)
        u.sl = (uint8_t)(n - 36);
    u.note[k] = (uint8_t)n;
    u.onch[k] = (uint8_t)(u.ch + 1u);
    eng_note(u.ch, n, (int)vel);
    plat_midi_send(0x09u | (0x90u | u.ch) << 8 | (uint32_t)n << 16 | vel << 24, TO_USB);
    if (u.rec) {
        uint32_t at = eng.playing ? eng.step : u.cursor;
        if (eng.playing && eng.cur != epat())
            return;
        u.lv = (uint8_t)clamp((int32_t)vel, 1, 127);
        put_note(at, n);
        if (!eng.playing)
            u.cursor = (uint8_t)((u.cursor + 1u) % plen());
    }
    u.redraw = 1;
}
static void key_up(uint32_t k)
{
    if (u.page == P_FX || eng.beat_hold)
        eng.beat_hold = 0;
    if (u.onch[k]) {
        eng_note(u.onch[k] - 1, u.note[k], 0);
        plat_midi_send(0x08u | (0x80u | (u.onch[k] - 1u)) << 8 | (uint32_t)u.note[k] << 16, TO_USB);
        u.onch[k] = 0;
    }
}

static void page(uint32_t p)
{
    u.redraw = 1;
    if (p == P_SOUND && u.ch == C_BREAK && (u.page == P_SOUND || u.page == P_WAVE)) {
        u.page = u.page == P_SOUND ? P_WAVE : P_SOUND;
        u.row = 0;
        return;
    }
    if (p == P_ROLL && (u.page == P_ROLL || u.page == P_GRAPH || u.page == P_303)) {     /* the roll, the graph, the 303's own */
        u.page = u.page == P_ROLL ? P_GRAPH : u.page == P_GRAPH && u.ch == C_303 ? P_303 : P_ROLL;
        u.tp = 0;
        return;
    }
    if (p == P_MIX && (u.page == P_MIX || u.page == P_CHAN)) {
        u.page = u.page == P_MIX ? P_CHAN : P_MIX;
        return;
    }
    if (p == P_SOUND && u.page == P_SOUND) {
        u.row = (uint8_t)((u.row + 1u) % 3u);
        while (u.row && !PAR_NAME[u.ch][7 * u.row])
            u.row = 0;
    } else if (p == P_FX && u.page == P_FX) {
        u.row ^= 1u;
    } else if (p == P_SONG && u.page == P_SONG) {
        eng.s.songmode ^= 1u;
        app_say(eng.s.songmode ? "SONG" : "PATTERN", "MODE");
        u.dirty = 1;
    } else {
        u.row = 0;
    }
    u.page = (uint8_t)p;
}
/* UNDO: the pattern as it was before the last change to it; again, back. A second's turning is one change */
static int same(const pattern_t *a, const pattern_t *b)
{
    const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
    uint32_t i;
    for (i = 0; i < sizeof *a; i++)
        if (x[i] != y[i])
            return 0;
    return 1;
}
static void undo(void)
{
    uint32_t b = brk(), i;
    if (u.page == P_WAVE && u.wundo == b + 1u) {
        uint8_t n = eng.s.ns[b];
        for (i = 0; i < NSL; i++) {
            slice_t t = eng.s.sl[b][i];
            eng.s.sl[b][i] = wundo_[i];
            wundo_[i] = t;
        }
        eng.s.ns[b] = wundo_n;
        wundo_n = n;
        app_say("UNDONE", "");
    } else if (u.undo_ok) {
        pattern_t *p = &eng.p[u.undo_p];
        now_p = *p;
        *p = undo_;
        undo_ = now_p;
        if (!eng.s.songmode)
            eng.s.pat = u.undo_p;
        pg.ok = 0;
        app_say("UNDONE", "");
    } else {
        app_say("NOTHING", "TO UNDO");
    }
    u.dirty = 1;
}
static void button(uint32_t b)
{
    uint32_t i;
    if (b == B_REC && u.btn >> B_SEL & 1u) {
        undo();
        return;
    }
    for (i = 0; i < P_GRAPH; i++)
        if (PGB[i] == b)
            page(i);
    if (b == B_PLAY) {
        if (eng.ext)
            app_say("MIDI CLOCK", "LEADS");
        else
            eng.want_play = !eng.playing;
    } else if (b == B_REC) {
        u.rec ^= 1u;
        app_say("RECORD", u.rec ? "ON: PLAY THE KEYS" : "OFF");
        u.auto_c = 0;
        if (u.rec && u.page == P_RACK)
            u.keys_play = 1;
    } else if (b == B_HOME) {
        u.keys_play ^= 1u;
        app_say("KEYS:", u.keys_play ? "PLAY NOTES" : "SET STEPS");
    } else if (b == B_SAVE) {
        save();
    } else if (b == B_OCTDN || b == B_OCTUP) {
        if (u.page == P_GRAPH) {
            u.cursor = (uint8_t)((u.cursor & 15u) | (b == B_OCTUP && plen() == 32u ? 16u : 0u));
        } else if (u.page == P_RACK && !u.keys_play) {
            u.half = b == B_OCTUP && plen() == 32u;
        } else {
            u.oct = (int8_t)clamp(u.oct + (b == B_OCTUP ? 1 : -1), -2, 3);
            say_n("OCTAVE", u.oct);
        }
    }
    u.redraw = 1;
}

/* the row of seven the knobs are on: LFO held the second, SEL held the third, else the one ENV chose */
static uint32_t srow(void)
{
    uint32_t r = u.btn >> B_LFO & 1u ? 1u : u.btn >> B_SEL & 1u ? 2u : u.row;
    return r && !PAR_NAME[u.ch][7u * r] ? 0u : r;
}
static void enc(uint32_t e, int32_t d)
{
    step_t *s = stp(u.cursor);
    uint8_t *m = eng.s.mix[u.ch];
    u.redraw = 1;
    if (u.page == P_SOUND) {
        uint32_t i = srow() * 7u + e;
        if (!PAR_NAME[u.ch][i])
            return;
        if (u.ch == C_BREAK && i == 0u)
            bump(&eng.s.par[u.ch][0], d, 0, NBK - 1), app_say("SAMPLE:", eng_bk_name((int)brk())), u.sl = 0;
        else
            tweak(u.ch, i, u.ch >= C_202 && i == 0u ? d : fast(d), 1);
        return;
    }
    if (u.page == P_GRAPH) {
        graph_enc(e, d);
        return;
    }
    if (u.page == P_WAVE) {
        wave_enc(e, d);
        return;
    }
    if (u.page == P_CHAN) {
        chan_enc(e, d);
        return;
    }
    if (u.page == P_303) {
        prog_read();
        if (e == EN_SELECT) {
            u.tp = (uint8_t)clamp((int32_t)u.tp + d, 0, (int32_t)plen() - 1);
        } else if (e == EN_ALGO) {
            u.time = d > 0;
        } else if (u.time && (e == EN_PRESET)) {
            pg.t[u.tp] = (uint8_t)clamp(pg.t[u.tp] + (d > 0 ? 1 : -1), 0, 2);
            prog_write();
        } else if (!u.time && e == EN_PRESET) {
            pg.s[u.tp].note = (uint8_t)clamp(pg.s[u.tp].note + d, 24, 60);
            prog_write();
            prog_say(&pg.s[u.tp]);
        } else if (e == EN_K1 || e == EN_K2) {
            int on = e == EN_K1 ? pg.s[u.tp].vel >= 110 : pg.s[u.tp].len >> 7;
            if (on != (d > 0))
                prog_flag(e == EN_K1 ? 2u : 3u);
        } else if (e == EN_K3) {
            bump(&eng.s.pat, d, 0, NPAT - 1);
        } else if (e == EN_K4) {
            bump(&eng.s.bpm, d, 40, 240);
        }
        return;
    }
    if (u.page == P_FX) {
        uint32_t i = (u.btn >> B_LFO & 1u ? 1u : u.row & 1u) * 7u + e;
        bump(&eng.s.fx[i], i == X_BEAT ? (d > 0 ? 15 : -15) : i == X_DTIME ? (d > 0 ? 16 : -16) : fast(d), 0, i == X_DTIME ? 120 : 127);
        return;
    }
    if (e == EN_SELECT && u.page != P_ROLL && u.page != P_SONG) {
        set_ch((uint32_t)clamp((int32_t)u.ch + d, 0, NCH - 1));
        return;
    }
    switch (u.page) {
    case P_RACK:
        if (e == EN_ALGO) {
            bump(&eng.s.pat, d, 0, NPAT - 1);
            say_n("PATTERN", eng.s.pat + 1);
        } else if (e == EN_PRESET) {
            int32_t n = eng_npreset(u.ch), i = ((int32_t)eng.s.preset[u.ch] + (d > 0 ? 1 : n - 1)) % n;
            eng_preset(u.ch, (int)i);
            u.dirty = 1;
            app_say(CH_NAME[u.ch], eng_preset_name(u.ch, (int)i));
        } else if (e == EN_K1) {
            bump(&m[M_VOL], fast(d), 0, 127);
        } else if (e == EN_K2) {
            bump(&m[M_PAN], fast(d), 0, 127);
        } else if (e == EN_K3) {
            bump(&eng.s.swing, d, 0, 100);
        } else if (e == EN_K4) {
            bump(&eng.s.bpm, d, 40, 240);
        }
        break;
    case P_ROLL:
        if (e == EN_SELECT) {
            u.cursor = (uint8_t)clamp((int32_t)u.cursor + d, 0, (int32_t)plen() - 1);
            break;
        }
        if (!s->note) {
            if (e == EN_ALGO) {
                put_note(u.cursor, u.ln);
                hear(u.cursor);
            }
            break;
        }
        u.dirty = 1;
        if (e == EN_ALGO) {
            s->note = u.ln = (uint8_t)clamp(s->note + d, u.ch == C_BREAK ? 36 : 12, u.ch == C_BREAK ? 52 : 108);
            hear(u.cursor);
        } else if (e == EN_PRESET) {
            int32_t c = clamp((int32_t)(s->mod & 15u) + d, 0, NCHORD - 1);
            s->mod = (uint8_t)((s->mod & 0xF0u) | (uint32_t)c);
            hear(u.cursor);
        } else if (e == EN_K1) {
            int32_t l = (int32_t)(s->len & 63u) + d;
            if (l < 1)                       /* shorter than one step: gone */
                s->note = 0;
            else
                s->len = (uint8_t)((s->len & 128u) | (uint32_t)clamp(l, 1, 32));
        } else if (e == EN_K2) {
            s->vel = (uint8_t)clamp(s->vel + fast(d), 1, 127);
        } else if (e == EN_K3) {
            s->len = (uint8_t)((s->len & 63u) | (d > 0 ? 128u : 0u));
        } else if (e == EN_K4 && u.btn >> B_LFO & 1u) {
            s->mod = (uint8_t)((s->mod & 63u) | (uint32_t)clamp((int32_t)(s->mod >> 6) + (d > 0 ? -1 : 1), 0, 3) << 6);
        } else if (e == EN_K4) {
            s->mod = (uint8_t)((s->mod & 0xCFu) | (uint32_t)clamp((int32_t)(s->mod >> 4 & 3u) + (d > 0 ? 1 : -1), 0, 3) << 4);
        }
        u.lv = s->vel;
        u.ll = s->len;
        u.lm = s->mod;
        break;
    case P_MIX:
        if (e == EN_ALGO)
            bump(&eng.s.fx[X_PUMP], fast(d), 0, 127);
        else if (e == EN_PRESET)
            bump(&eng.s.fx[X_LIMIT], fast(d), 0, 127);
        else
            bump(&m[e - EN_K1], fast(d), 0, 127);
        break;
    case P_SONG:
        if (e == EN_SELECT) {
            u.scur = (uint8_t)clamp((int32_t)u.scur + d, 0, NSONG - 1);
        } else if (e == EN_ALGO) {
            u.trk = (uint8_t)clamp((int32_t)u.trk + d, 0, NTRK - 1);
        } else if (e == EN_PRESET) {         /* below pattern 1: nothing */
            int32_t v = eng.s.song[u.trk][u.scur];
            v = v >= NPAT ? -1 : v;
            song_put(clamp(v + d, -1, NPAT - 1));
        } else if (e == EN_K1 && d) {        /* a bar more, a bar fewer, here, on all the tracks */
            uint32_t i, t;
            for (t = 0; t < NTRK; t++) {
                uint8_t *q = eng.s.song[t];
                if (d > 0) {
                    int cut = q[u.scur] == SONG_HOLD;
                    for (i = NSONG - 1u; i > u.scur; i--)
                        q[i] = q[i - 1u];
                    q[u.scur] = cut ? SONG_HOLD : SONG_END;
                } else {
                    for (i = u.scur; i + 1u < NSONG; i++)
                        q[i] = q[i + 1u];
                    q[NSONG - 1u] = SONG_END;
                    if (q[u.scur] == SONG_HOLD && (!u.scur || q[u.scur - 1u] == SONG_END))
                        q[u.scur] = SONG_END;
                }
            }
            u.dirty = 1;
        } else if (e == EN_K2) {
            loop_pt(0, (uint32_t)clamp(eng.s.la + d, 0, NSONG - 1));
        } else if (e == EN_K3) {
            loop_pt(1, (uint32_t)clamp(eng.s.lb + d, 0, NSONG));
        } else if (e == EN_K4) {
            bump(&eng.s.bpm, d, 40, 240);
        }
        break;
    default:
        break;
    }
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), i, lb = 0, lk = 0, held = btn & (1u << B_SEL | 1u << B_LFO);
    int32_t d;
    const uint32_t was = epat();
    touch_poll();
    keys = touch_keys();
    while (mqr != mqw) {                     /* MIDI's notes */
        uint32_t m = mq[mqr & 63u];
        mqr = mqr + 1u;
        if (m >> 24) {
            uint32_t mc = m & 255u, mi = m >> 8 & 255u, v = m >> 16 & 127u;
            if (PAR_NAME[mc][mi] && !(mc == C_BREAK && mi == 0u && v >= NBK))
                tweak(mc, mi, (int32_t)v, 0);
            continue;
        }
        eng_note((int)(m & 255u), (int)(m >> 8 & 127u), (int)(m >> 16 & 127u));
    }
    now_p = eng.p[was];
    for (i = 0; i < NB; i++)
        if (btn >> i & 1u && !(u.btn >> i & 1u)) {
            button(i);
            now_p = eng.p[was];              /* (UNDO itself is not a change) */
        }
    if (held != (u.btn & (1u << B_SEL | 1u << B_LFO)))
        u.redraw = 1;
    u.btn = btn;
    for (i = 0; i < NKEYS; i++) {
        if (keys >> i & 1u && !(u.keys >> i & 1u))
            key_down(i, touch_vel(i) ? touch_vel(i) : 100u, btn);
        else if (!(keys >> i & 1u) && u.keys >> i & 1u)
            key_up(i);
    }
    u.keys = keys;
    for (i = 0; i < NE; i++)
        if ((d = plat_enc((int)i)) != 0)
            enc(i, d);
    if (!same(&now_p, &eng.p[was])) {
        if (!u.undo_ok || u.undo_p != was || plat_ms() - u.undo_t > 1000u) {
            undo_ = now_p;
            u.undo_p = (uint8_t)was;
            u.undo_ok = 1;
        }
        u.undo_t = plat_ms();
    }
    auto_run();
    /* the lights: the page, what is on, and on the keys the steps with the playhead running through them */
    lb = 1u << PGB[u.page] | (u.keys_play ? 1u << B_HOME : 0u) | (u.dirty ? 1u << B_SAVE : 0u) | (u.rec ? 1u << B_REC : 0u) | held;
    if (eng.playing && eng.step % 4u < 2u)
        lb |= 1u << B_PLAY;
    if (u.page == P_RACK && !u.keys_play) {
        uint32_t o = u.half && plen() == 32u ? 16u : 0u;
        for (i = 0; i < 16u; i++)
            if ((stp(o + i)->note != 0) != (eng.playing && eng.step == o + i))
                lk |= 1u << WK[i];
        lk |= 1u << BK[u.ch];
        if (eng.s.mute[u.ch])
            lk |= 1u << BK[9];
        if (o)
            lk |= 1u << BK[10];
    } else if (u.page == P_MIX) {
        for (i = 0; i < NCH; i++)
            if (!eng.s.mute[i])
                lk |= 1u << WK[i];
    } else if (u.page == P_GRAPH) {
        for (i = 0; i < 16u; i++)
            if (stp((u.cursor & 16u) + i)->note)
                lk |= 1u << WK[i];
    } else if (u.page == P_WAVE) {
        for (i = 0; i < (uint32_t)nslice(); i++)
            lk |= 1u << WK[i];
        lk ^= keys;
    } else if (u.page == P_303) {
        const step_t *s = &pg.s[u.tp];
        if (u.time)
            lk = 1u << (pg.t[u.tp] == T_NOTE ? 0 : pg.t[u.tp] == T_TIE ? 2 : 4);
        else
            lk = 1u << (7 + (s->note + 12) % 12) | (s->note < 36 ? 1u : 0u) | (s->note > 48 ? 4u : 0u) | (s->vel >= 110 ? 16u : 0u) | (s->len >> 7 ? 64u : 0u);
    } else {
        lk = keys;
    }
    plat_glow(1);
    plat_leds(lb, lk);
}
void app_input_only(void) { input(); }

/* ---------------------------------------------------------------- screens --- */
static void d_head(void)
{
    char t[24], n[12];
    int32_t x;
    bx(0, 0, 240, 18, K_DARK);
    if (plat_ms() < u.msg_t) {
        tx(6, 6, u.msg, K_ORANGE, 1);
    } else {
        x = tx(6, 6, PG[u.page], K_ORANGE, 1) + 6;
        x = tx(x, 6, CH_NAME[u.ch], CC[u.ch], 1) + 6;
        tx(x, 6, u.ch == C_BREAK ? eng_bk_name((int)brk()) : eng_preset_name(u.ch, eng.s.preset[u.ch]), K_MUTE, 1);
    }
    bx(166, 3, 21, 12, eng.s.songmode ? K_ORANGE : K_PANEL);    /* the pattern; orange: the song leads */
    txc(166, 22, 6, num(n, (int32_t)epat() + 1), eng.s.songmode ? K_DARK : K_TEXT);
    t[0] = 0;
    cat(t, num(n, eng.s.bpm));
    tx(192, 6, t, eng.ext ? K_ORANGE : K_GREEN, 1);
    if (eng.playing) {
        for (x = 0; x < 5; x++)              /* a play triangle */
            bx(222 + 2 * x, 4 + x, 2, 10 - 2 * x, K_GREEN);
    } else {
        bx(222, 5, 8, 8, K_MUTE);
    }
    if (u.rec)
        bx(214, 7, 5, 5, K_RED);
    bx(0, 17, 240, 1, K_LINE);
}
static void d_foot(const char *const *lab, char v[7][8], const uint8_t *val)   /* the seven knobs, as they lie under it */
{
    int32_t i;
    bx(0, 204, 240, 36, K_DARK);
    for (i = 0; i < 7; i++) {
        int32_t x = 1 + i * 34;
        if (!lab[i])
            continue;
        bx(x, 206, 33, 33, K_PANEL);
        txc(x, 33, 209, lab[i], K_MUTE);
        txc(x, 33, 220, v[i], K_TEXT);
        if (val) {
            bx(x + 3, 232, 27, 3, K_DARK);
            bx(x + 3, 232, 27 * val[i] / 127, 3, K_ORANGE);
        }
    }
}
static void d_rack(void)
{
    static const char *const L[7] = {"CHAN", "PATT", "SOUND", "VOL", "PAN", "SWING", "TEMPO"};
    char v[7][8], n[12];
    uint8_t b[7];
    int32_t c, i, o = u.half && plen() == 32u ? 16 : 0;
    const pattern_t *p = &eng.p[epat()];
    for (c = 0; c < NCH; c++) {
        int32_t y = 21 + c * 20;
        if (y >= oy + STRIP || y + 20 <= oy)
            continue;
        if (c == u.ch)
            bx(0, y - 1, 240, 20, K_PANEL);
        bx(3, y + 6, 6, 6, eng.s.mute[c] ? K_DARK : K_GREEN);    /* the green lamp: on */
        bx(12, y + 2, 38, 14, c == u.ch ? dimc(CC[c]) : K_DARK);
        txc(12, 38, y + 6, CH_NAME[c], eng.s.mute[c] ? K_LINE : c == u.ch ? 0xFFFFu : CC[c]);
        for (i = 0; i < 16; i++) {
            const step_t *s = &p->s[c][o + i];
            int32_t x = 53 + i * 11 + i / 4 * 3, h;
            int lp = eng.s.cs[c][A_LOOP], on = s->note != 0, here = eng.playing && eng.cur == epat() && (lp ? (int)(eng.tick % (uint32_t)lp) : eng.step) == o + i;
            uint16_t k = i / 4 & 1 ? RGB(98, 78, 76) : RGB(84, 94, 104);     /* the PC's grey and red fours */
            if (lp && o + i >= lp)           /* past the channel's own loop */
                k = K_DARK;
            bx(x, y + 1, 10, 16, here && !on ? K_MUTE : k);
            if (on) {
                h = 5 + s->vel * 11 / 127;
                bx(x, y + 1, 10, 16, dimc(CC[c]));
                bx(x, y + 17 - h, 10, h, here ? 0xFFFFu : CC[c]);
                if (s->mod >> 4 & 3u)
                    for (h = 0; h <= (int32_t)(s->mod >> 4 & 3u); h++)
                        bx(x + 1 + h * 2, y + 14, 1, 2, K_DARK);
            }
            if (c == u.ch && o + i == u.cursor)
                bx(x, y + 17, 10, 2, K_ORANGE);
        }
    }
    num(v[0], u.ch + 1);
    num(v[1], eng.s.pat + 1);
    num(v[2], eng.s.preset[u.ch] + 1);
    num(v[3], eng.s.mix[u.ch][M_VOL]);
    num(v[4], eng.s.mix[u.ch][M_PAN] - 64);
    num(v[5], eng.s.swing);
    num(v[6], eng.s.bpm);
    b[0] = (uint8_t)(u.ch * 127 / (NCH - 1));
    b[1] = (uint8_t)(eng.s.pat * 127 / (NPAT - 1));
    b[2] = (uint8_t)(eng.s.preset[u.ch] * 127 / (eng_npreset(u.ch) - 1));
    b[3] = eng.s.mix[u.ch][M_VOL];
    b[4] = eng.s.mix[u.ch][M_PAN];
    b[5] = (uint8_t)(eng.s.swing * 127 / 100);
    b[6] = (uint8_t)((eng.s.bpm - 40) * 127 / 200);
    (void)n;
    d_foot(L, v, b);
}
static void d_tools(void)                /* over the rack and the roll while SEL is held */
{
    int32_t i;
    bx(8, 26, 224, 174, K_DARK);
    bx(8, 26, 224, 12, K_ORANGE);
    tx(12, 29, "SEL + WHITE KEY    SEL + REC: UNDO", K_DARK, 1);
    for (i = 0; i < 16; i++) {
        int32_t x = 14 + i / 8 * 110, y = 44 + i % 8 * 19;
        char n[4];
        bx(x, y, 16, 14, K_PANEL);
        txc(x, 16, y + 4, num(n, i + 1), K_ORANGE);
        tx(x + 22, y + 4, (u.page == P_WAVE ? WTOOL : TOOL)[i], K_TEXT, 1);
    }
}
static void d_roll(void)
{
    static const char *const L[7] = {"STEP", "NOTE", "CHORD", "LEN", "VEL", "SLIDE", "REPT"};
    static const char *const PC[4] = {"100", "75", "50", "25"};
    const step_t *s = stp(u.cursor);
    char v[7][8], n[8];
    int32_t o = u.cursor / 16 * 16, i, j, top, mid = s->note ? s->note : u.ln, rows = 20, y;
    static int32_t view = 48;
    const char *lab[7];
    if (u.ch == C_BREAK)
        view = 34;
    else if (oy == 0) {                      /* the view follows the cursor's note */
        if (mid < view + 2)
            view = mid - 6;
        if (mid > view + rows - 6)
            view = mid - rows + 9;
        if (view < 0)
            view = 0;
    }
    top = view + rows - 1;
    for (i = 0; i < rows; i++) {
        int32_t k = top - i, b = k % 12;
        int blk = b == 1 || b == 3 || b == 6 || b == 8 || b == 10;
        y = 20 + i * 8;
        bx(0, y, 26, 7, blk ? K_DARK : K_TEXT);
        if (u.ch == C_BREAK && k >= 36 && k < 53) {
            bx(0, y, 26, 7, K_DARK);
            tx(2, y, k == 52 ? "LOOP" : num(n, k - 35), CC[u.ch], 1);
        } else if (b == 0) {
            nname(k, n);
            tx(2, y, n, K_ORANGE, 1);
        }
        bx(28, y, 212, 7, blk ? K_DARK : RGB(46, 54, 61));
    }
    for (i = 0; i < 16; i++) {
        int32_t x = 28 + i * 13;
        bx(x, 20, 1, 160, i % 4 ? K_BG : K_LINE);
        if (eng.playing && eng.cur == epat() && eng.step == o + i)
            bx(x + 1, 20, 12, 2, K_GREEN);
        if (o + i == u.cursor) {
            bx(x + 1, 20, 1, 182, K_ORANGE);
            bx(x + 12, 20, 1, 182, K_ORANGE);
        }
    }
    for (i = 0; i < 16; i++) {               /* the notes, and under them their velocities */
        const step_t *q = stp((uint32_t)(o + i));
        int32_t x = 29 + i * 13, w = (q->len & 63) * 13 - 2, h = q->vel * 20 / 127;
        if (!q->note)
            continue;
        if (x + w > 239)
            w = 239 - x;
        for (j = 0; j < 4; j++) {
            int32_t c = u.ch >= C_JUNO ? CHORD_TONE((q->mod & 15u) % NCHORD, j) : j ? -1 : 0;
            if (c < 0)
                continue;
            y = 20 + (top - q->note - c) * 8;
            if (y >= 20 && y < 180) {
                bx(x, y, w, 7, q->vel >= 110 ? 0xFFFFu : CC[u.ch]);
                bx(x, y + 1, w, 5, CC[u.ch]);
                if (q->len & 128)
                    bx(x + w - 3, y, 5, 7, K_ORANGE);
            }
        }
        bx(x + 1, 202 - h, 9, h, q->vel >= 110 ? 0xFFFFu : CC[u.ch]);
    }
    for (i = 0; i < 7; i++)
        lab[i] = L[i];
    num(v[0], u.cursor + 1);
    v[1][0] = v[2][0] = v[3][0] = v[4][0] = v[5][0] = v[6][0] = 0;
    if (s->note) {
        if (u.ch == C_BREAK)
            cat(v[1], s->note == 52 ? "LOOP" : num(n, s->note - 35));
        else
            nname(s->note, v[1]);
        cat(v[2], CHORD_NAME[(s->mod & 15u) % NCHORD]);
        num(v[3], s->len & 63);
        num(v[4], s->vel);
        cat(v[5], s->len & 128 ? "ON" : "-");
        if (u.btn >> B_LFO & 1u) {
            lab[6] = "CHNCE";
            cat(v[6], PC[s->mod >> 6]);
        } else {
            num(v[6], (s->mod >> 4 & 3) + 1);
        }
    } else {
        cat(v[1], "-");
    }
    d_foot(lab, v, 0);
}
static void knob(int32_t cx, int32_t cy, uint32_t val, uint16_t c, int hot)   /* a dial: a disc and a pointer, 270 degrees */
{
    static const int8_t SX[17] = {-7, -9, -10, -10, -9, -8, -5, -3, 0, 3, 5, 8, 9, 10, 10, 9, 7}, SY[17] = {7, 5, 2, -1, -4, -6, -8, -10, -10, -10, -8, -6, -4, -1, 2, 5, 7};
    static const uint8_t W[8] = {8, 8, 8, 7, 7, 6, 5, 3};
    int32_t i, p = (int32_t)(val * 16u + 63u) / 127;
    for (i = 0; i <= 16; i++)
        bx(cx + SX[i] * 12 / 10 - 1, cy + SY[i] * 12 / 10 - 1, 2, 2, i <= p ? c : K_LINE);
    for (i = 0; i < 8; i++) {
        bx(cx - W[i], cy + i, 2 * W[i], 1, hot ? RGB(104, 116, 126) : K_PANEL);
        bx(cx - W[i], cy - 1 - i, 2 * W[i], 1, hot ? RGB(104, 116, 126) : K_PANEL);
    }
    for (i = 2; i < 8; i++)
        bx(cx + SX[p] * i / 10 - 1, cy + SY[p] * i / 10 - 1, 2, 2, 0xFFFFu);
}
static void d_line(int32_t y)            /* the channel's pattern, small, along the foot of its sound page */
{
    int32_t i, n = (int32_t)plen(), w = 224 / n;
    for (i = 0; i < n; i++) {
        const step_t *s = stp((uint32_t)i);
        int32_t x = 8 + i * w;
        bx(x, y, w - 1, 14, eng.playing && eng.cur == epat() && eng.step == i ? K_LINE : i / 4 & 1 ? K_DARK : K_PANEL);
        if (s->note) {
            int32_t h = u.ch == C_BREAK ? (s->note - 36) * 11 / 15 : (s->note % 24) * 11 / 23;
            bx(x, y + 11 - h, w - 1, 3, s->vel >= 110 ? 0xFFFFu : CC[u.ch]);
            if (s->len & 128)
                bx(x + w - 2, y + 11 - h, 3, 3, K_ORANGE);
        }
    }
}
static void d_sound(void)
{
    static const char *const RN[3] = {"", "HOLD LFO", "HOLD SEL"};
    uint32_t r, e, act = srow();
    char n[12];
    for (r = 0; r < 3u; r++) {
        int32_t y = 21 + (int32_t)r * 65;
        if (!PAR_NAME[u.ch][7u * r])
            continue;
        bx(0, y, 240, 63, r == act ? dim2(CC[u.ch]) : K_DARK);
        bx(0, y, 240, 1, r == act ? CC[u.ch] : K_LINE);
        for (e = 0; e < 7u; e++) {
            uint32_t i = r * 7u + e, v = eng.s.par[u.ch][i];
            int32_t x = 2 + (int32_t)e * 34;
            if (!PAR_NAME[u.ch][i])
                continue;
            txc(x, 34, y + 4, PAR_NAME[u.ch][i], r == act ? K_TEXT : K_MUTE);
            if (u.ch == C_BREAK && i == 0u) {
                knob(x + 16, y + 29, v * 127u / (NBK - 1u), CC[u.ch], r == act);
                num(n, (int32_t)v + 1);
            } else {
                knob(x + 16, y + 29, v, CC[u.ch], r == act);
                num(n, i == 0u ? (int32_t)v - 64 : (int32_t)v);
            }
            txc(x, 34, y + 47, n, K_TEXT);
        }
        if (r && r != act)
            tx(192, y + 56, RN[r], K_LINE, 1);
    }
    d_line(221);
}
static void d_mix(void)
{
    static const char *const L[7] = {"CHAN", "PUMP", "LIMIT", "VOL", "PAN", "DELAY", "ROOM"};
    char v[7][8];
    uint8_t b[7];
    int32_t c, i;
    for (c = 0; c <= NCH; c++) {
        int32_t x = 1 + c * 24, h;
        const uint8_t *m = eng.s.mix[c % NCH];
        if (c == NCH) {                      /* the master's meter */
            h = (int32_t)(eng.lev * 130.0f);
            h = clamp(h, 0, 140);
            bx(x, 21, 22, 180, K_DARK);
            for (i = 0; i < 28; i++)
                bx(x + 5, 176 - i * 5, 12, 4, i * 5 < h ? (i > 24 ? K_RED : i > 19 ? K_ORANGE : K_GREEN) : K_PANEL);
            txc(x, 23, 188, "OUT", K_MUTE);
            continue;
        }
        bx(x, 21, 23, 180, c == u.ch ? K_PANEL : K_DARK);
        bx(x + 10, 40, 3, 124, K_BG);
        h = m[M_VOL] * 112 / 127;
        bx(x + 10, 164 - h, 3, h, dimc(CC[c]));
        bx(x + 3, 158 - h, 17, 9, eng.s.mute[c] ? K_LINE : CC[c]);
        bx(x + 3, 162 - h, 17, 1, K_DARK);
        bx(x + 3, 28, 17, 3, K_BG);          /* pan */
        bx(x + 3 + m[M_PAN] * 14 / 127, 26, 3, 7, K_TEXT);
        bx(x + 3, 171, 17 * m[M_DLY] / 127, 3, RGB(90, 180, 255));
        bx(x + 3, 176, 17 * m[M_REV] / 127, 3, RGB(170, 140, 255));
        {
            char n[4];
            n[0] = CH_NAME[c][0];
            n[1] = CH_NAME[c][1];
            n[2] = 0;
            if (c == C_303) { n[0] = '3'; n[1] = '0'; }
            if (c == C_202) { n[0] = '2'; n[1] = '0'; }
            txc(x, 23, 183, n, CC[c]);
        }
        bx(x + 8, 193, 7, 5, eng.s.mute[c] ? K_BG : K_GREEN);
    }
    num(v[0], u.ch + 1);
    num(v[1], eng.s.fx[X_PUMP]);
    num(v[2], eng.s.fx[X_LIMIT]);
    b[0] = (uint8_t)(u.ch * 127 / (NCH - 1));
    b[1] = eng.s.fx[X_PUMP];
    b[2] = eng.s.fx[X_LIMIT];
    for (i = 0; i < 4; i++) {
        num(v[3 + i], eng.s.mix[u.ch][i] - (i == M_PAN ? 64 : 0));
        b[3 + i] = eng.s.mix[u.ch][i];
    }
    d_foot(L, v, b);
}
static void d_fx(void)
{
    uint32_t r, e, act = u.btn >> B_LFO & 1u ? 1u : u.row & 1u, i;
    char n[12];
    int32_t bt = eng.beat_hold ? eng.beat_hold : eng.s.fx[X_BEAT] * NBEAT / 128;
    for (r = 0; r < 2u; r++) {
        int32_t y = 21 + (int32_t)r * 65;
        bx(0, y, 240, 63, r == act ? RGB(74, 48, 20) : K_DARK);
        bx(0, y, 240, 1, r == act ? K_ORANGE : K_LINE);
        for (e = 0; e < 7u; e++) {
            int32_t x = 2 + (int32_t)e * 34, v;
            i = r * 7u + e;
            v = eng.s.fx[i];
            txc(x, 34, y + 4, FX_NAME[i], K_TEXT);
            knob(x + 16, y + 29, (uint32_t)v, K_ORANGE, r == act);
            if (i == X_BEAT)
                txc(x, 34, y + 47, BEAT_NAME[bt], K_TEXT);
            else if (i == X_DTIME) {
                num(n, 1 + (v * 8 >> 7));
                cat(n, "/16");
                txc(x, 34, y + 47, n, K_TEXT);
            } else
                txc(x, 34, y + 47, num(n, i == X_FILT ? v - 64 : v), K_TEXT);
        }
    }
    tx(6, 158, "HOLD A WHITE KEY: BEAT", K_MUTE, 1);
    for (i = 1; i < NBEAT; i++) {
        int32_t x = 4 + ((int32_t)i - 1) * 29;
        bx(x, 172, 28, 34, bt == (int32_t)i ? K_ORANGE : K_PANEL);
        txc(x, 28, 177, num(n, (int32_t)i + 1), bt == (int32_t)i ? K_DARK : K_MUTE);
        txc(x, 28, 191, BEAT_NAME[i], bt == (int32_t)i ? K_DARK : K_TEXT);
    }
    d_line(221);
}
static void d_song(void)
{
    static const char *const L[7] = {"BAR", "TRACK", "PATT", "INSRT", "LP.A", "LP.B", "TEMPO"};
    char v[7][8], n[8];
    int32_t t, i, o = u.scur / 16 * 16, len = eng_songlen();
    tx(6, 23, eng.s.songmode ? "SONG MODE" : "PATTERN MODE - ARP: SONG", eng.s.songmode ? K_ORANGE : K_MUTE, 1);
    for (i = 0; i < 16; i++) {               /* the ruler: the bars, the loop over them */
        int32_t x = 18 + i * 13 + i / 4 * 3, b = o + i;
        int in = eng.s.lb > eng.s.la && b >= eng.s.la && b < eng.s.lb;
        bx(x, 34, 12, 9, in ? K_ORANGE : b < len ? K_PANEL : K_DARK);
        if (i % 4 == 0)
            tx(x + 1, 35, num(n, b + 1), in ? K_DARK : K_MUTE, 1);
        if (eng.playing && eng.s.songmode && eng.songpos == b)
            bx(x, 43, 12, 153, K_LINE);
    }
    for (t = 0; t < NTRK; t++) {
        int32_t y = 46 + t * 38;
        bx(1, y, 14, 35, t == u.trk ? K_PANEL : K_DARK);
        txc(1, 15, y + 7, num(n, t + 1), eng.s.tmute[t] ? K_LINE : K_TEXT);
        bx(5, y + 22, 6, 6, eng.s.tmute[t] ? K_DARK : K_GREEN);
        for (i = 0; i < 16; i++) {
            int32_t x = 18 + i * 13 + i / 4 * 3, b = o + i, p = eng.s.song[t][b], q, k;
            uint16_t c;
            if (b == u.scur && t == u.trk)
                bx(x - 1, y - 2, 14, 39, K_ORANGE);
            if (p == SONG_END) {
                bx(x, y, 12, 35, K_DARK);
                continue;
            }
            for (k = b; k > 0 && eng.s.song[t][k] == SONG_HOLD; k--)
                ;
            q = eng.s.song[t][k];
            c = eng.s.tmute[t] || q >= NPAT ? K_LINE : dimc(CC[q % NCH]);
            bx(p == SONG_HOLD ? x - 1 - (i % 4 == 0 ? 3 : 0) : x, y, p == SONG_HOLD ? 13 + (i % 4 == 0 && i ? 3 : 0) : 12, 35, c);
            if (p < NPAT) {
                bx(x, y, 2, 35, CC[q % NCH]);
                tx(x + 3, y + 3, num(n, q + 1), K_TEXT, 1);
            }
            if (q < NPAT)                    /* the pattern in small: a row a channel */
                for (k = 0; k < NCH; k++) {
                    int32_t off = eng_at(t, b, &off) >= 0 ? off : 0, j;
                    for (j = 0; j < 4; j++) {
                        const step_t *s = &eng.p[q].s[k][(off + j * 4) % NSTEP];
                        if (s[0].note || s[1].note || s[2].note || s[3].note)
                            bx(x + 2 + j * 2, y + 14 + k * 2, 2, 1, CC[k]);
                    }
                }
        }
    }
    num(v[0], u.scur + 1);
    num(v[1], u.trk + 1);
    v[2][0] = v[3][0] = v[4][0] = v[5][0] = 0;
    i = eng.s.song[u.trk][u.scur];
    cat(v[2], i == SONG_END ? "-" : i == SONG_HOLD ? "..." : num(n, i + 1));
    cat(v[3], "+ -");
    if (eng.s.lb > eng.s.la) {
        num(v[4], eng.s.la + 1);
        num(v[5], eng.s.lb);
    } else {
        cat(v[4], "-");
        cat(v[5], "-");
    }
    num(v[6], eng.s.bpm);
    d_foot(L, v, 0);
}
static void d_graph(void)
{
    static const char *const L[7] = {"STEP", "LANE", "VALUE", "RAMP", "ALL", "RAND", "MODTO"};
    char v[7][8], n[8];
    int32_t i, o = u.cursor & 16, lo = LLO[u.lane], hi = LHI[u.lane], z, H = 140;
    if (u.lane == L_NOTE && u.ch == C_BREAK) {
        lo = 35;
        hi = 52;
    }
    z = lo < 0 ? 0 : u.lane == L_NOTE || u.lane == L_SHIFT || u.lane == L_CHANCE ? lo : 0;
    for (i = 0; i < NLANE; i++) {            /* the lanes by name */
        static const char *const SH[NLANE] = {"VEL", "PAN", "SHFT", "MOD", "CHNC", "RPT", "LEN", "NOTE"};
        bx(1 + i * 30, 20, 29, 12, i == u.lane ? K_ORANGE : K_PANEL);
        txc(1 + i * 30, 29, 23, SH[i], i == u.lane ? K_DARK : K_MUTE);
    }
    for (i = 0; i < 16; i++) {
        int32_t x = 3 + i * 14 + i / 4 * 4, y0, y1, w = lane_get((uint32_t)(o + i));
        const step_t *s = stp((uint32_t)(o + i));
        int on = s->note || (u.lane == L_MOD), sel = o + i == u.cursor || (u.keys >> WK[i] & 1u);
        uint16_t c = i / 4 & 1 ? RGB(46, 38, 40) : RGB(38, 46, 54);
        bx(x, 36, 13, H + 2, sel ? K_PANEL : c);
        if (eng.playing && eng.cur == epat() && eng.step == o + i)
            bx(x, 34, 13, 2, K_GREEN);
        y0 = 36 + H - (z - lo) * H / (hi - lo);
        if (on) {
            y1 = 36 + H - (clamp(w, lo, hi) - lo) * H / (hi - lo);
            bx(x + 1, y1 < y0 ? y1 : y0, 11, (y1 < y0 ? y0 - y1 : y1 - y0) + 2, s->note ? CC[u.ch] : dimc(CC[u.ch]));
            bx(x + 1, y1, 11, 2, 0xFFFFu);
        }
        if (lo < 0)
            bx(x, y0, 13, 1, K_LINE);
        bx(x + 4, 182, 5, 5, s->note ? CC[u.ch] : K_DARK);
        if (sel)
            bx(x, 190, 13, 3, K_ORANGE);
    }
    num(v[0], u.cursor + 1);
    v[1][0] = v[2][0] = v[3][0] = v[4][0] = v[5][0] = v[6][0] = 0;
    n[0] = 0;
    cat(n, LANE[u.lane]);
    n[5] = 0;
    cat(v[1], n);
    i = lane_get(u.cursor);
    if (!stp(u.cursor)->note && u.lane != L_MOD)
        cat(v[2], "-");
    else if (u.lane == L_CHANCE)
        num(v[2], 25 * (i + 1));
    else if (u.lane == L_NOTE && u.ch != C_BREAK)
        nname(i, v[2]);
    else
        num(v[2], u.lane == L_NOTE ? i - 35 : i);
    cat(v[3], "/");
    cat(v[4], "+ -");
    cat(v[5], "+ -");
    cat(v[6], PAR_NAME[u.ch][eng.s.cs[u.ch][A_MODTO]]);
    d_foot(L, v, 0);
}
static void d_prog(void)                 /* the 303's programmer: the pitches, the times, and what they make */
{
    static const char *const L[7] = {"PLACE", "MODE", "SET", "ACCNT", "SLIDE", "PATT", "TEMPO"};
    static const char *const TN[3] = {"REST", "NOTE", "TIE"};
    char v[7][8], n[8];
    int32_t i, o = u.tp / 16 * 16, nn = (int32_t)prog_notes(), k = 0;
    const step_t *s = &pg.s[u.tp];
    bx(1, 20, 60, 12, u.time ? K_PANEL : K_ORANGE);
    txc(1, 60, 23, "PITCH", u.time ? K_MUTE : K_DARK);
    bx(63, 20, 60, 12, u.time ? K_ORANGE : K_PANEL);
    txc(63, 60, 23, "TIME", u.time ? K_DARK : K_MUTE);
    tx(126, 23, u.time ? "F NOTE G TIE A REST" : "C-C + F G A B", K_LINE, 1);
    for (i = 0; i < 16; i++) {
        int32_t x = 3 + i * 14 + i / 4 * 4, y, p = o + i;
        const step_t *q = &pg.s[p];
        int used = p < nn, sel = p == u.tp;
        uint16_t c = used ? CC[C_303] : K_LINE;
        bx(x, 36, 13, 92, sel && !u.time ? K_PANEL : K_DARK);    /* the pitch list: three octaves high */
        y = 94 - (clamp(q->note, 24, 60) - 24) * 56 / 36;
        bx(x + 1, y, 11, 4, q->vel >= 110 && used ? 0xFFFFu : c);
        nname(q->note, n);
        n[q->note % 12 == 1 || q->note % 12 == 3 || q->note % 12 == 6 || q->note % 12 == 8 || q->note % 12 == 10 ? 2 : 1] = 0;
        txc(x, 14, 101, n, used ? K_TEXT : K_LINE);
        if (q->vel >= 110)
            txc(x, 14, 111, "A", used ? K_RED : K_LINE);
        if (q->len & 128)
            bx(x + 2, 121, 9, 3, used ? K_ORANGE : K_LINE);
        bx(x, 132, 13, 24, sel && u.time ? K_PANEL : K_DARK);    /* the time list */
        if (eng.playing && eng.cur == epat() && eng.step == p)
            bx(x, 157, 13, 2, K_GREEN);
        if (pg.t[p] == T_NOTE)
            bx(x + 3, 140, 7, 8, CC[C_303]);
        else if (pg.t[p] == T_TIE)
            bx(x - (i % 4 ? 1 : 0), 143, 13, 3, CC[C_303]);
        else
            bx(x + 5, 150, 3, 2, K_LINE);
        if (sel)
            bx(x, u.time ? 154 : 126, 13, 2, K_ORANGE);
    }
    (void)k;
    tx(4, 166, num(n, nn), CC[C_303], 1);
    tx(22, 166, "NOTES TAKE THE PITCHES IN ORDER", K_MUTE, 1);
    d_line(180);
    num(v[0], u.tp + 1);
    v[1][0] = v[2][0] = v[3][0] = v[4][0] = 0;
    cat(v[1], u.time ? "TIME" : "PITCH");
    if (u.time)
        cat(v[2], TN[pg.t[u.tp] % 3u]);
    else
        nname(s->note, v[2]);
    cat(v[3], s->vel >= 110 ? "ON" : "-");
    cat(v[4], s->len & 128 ? "ON" : "-");
    num(v[5], eng.s.pat + 1);
    num(v[6], eng.s.bpm);
    d_foot(L, v, 0);
}
/* the sample as it looks: the highest and lowest of what is under each dot, worked out when the view changes */
#define WPX 232
static struct { int8_t lo[WPX], hi[WPX]; int32_t a, b, n; uint8_t br; } wp;
static void wave_peaks(void)
{
    static int16_t t[BKB];
    int32_t a, b, i, x, k = -1, n = eng_bk_n((int)brk()), j;
    wave_view(&a, &b);
    if (wp.a == a && wp.b == b && wp.br == brk() + 1u && wp.n == n)
        return;
    wp.a = a;
    wp.b = b;
    wp.n = n;
    wp.br = (uint8_t)(brk() + 1u);
    for (x = 0; x < WPX; x++) {
        int32_t s0 = a * 4 + (int32_t)((float)(b - a) * 4.0f * (float)x / WPX), s1 = a * 4 + (int32_t)((float)(b - a) * 4.0f * (float)(x + 1) / WPX), lo = 32767, hi = -32768;
        for (i = s0; i < s1 || i == s0; i++) {
            if (i >> 8 != k) {
                k = i >> 8;
                PLAT_FAR(eng_block)((int)brk(), k, t);
            }
            j = t[i & (BKB - 1)];
            lo = j < lo ? j : lo;
            hi = j > hi ? j : hi;
        }
        wp.lo[x] = (int8_t)(lo / 256);
        wp.hi[x] = (int8_t)(hi / 256);
    }
}
static int32_t wx(int32_t p)             /* where a place in the sample is on the screen */
{
    return wp.b > wp.a ? 4 + (int32_t)((float)(p - wp.a) * WPX / (float)(wp.b - wp.a)) : 0;
}
static void d_wave(void)
{
    static const char *const L0[7] = {"SLICE", "START", "END", "LOOP", "MODE", "PITCH", "LEVEL"},
                      *const L1[7] = {"SMPL", "REVRS", "F.IN", "F.OUT", "ZOOM", "BEATS", "LINK"},
                      *const MO[4] = {"OFF", "LOOP", "PING", "THRU"}, *const ZO[5] = {"ALL", "LOOP", "SLICE", "START", "END"};
    uint32_t b = brk();
    const slice_t *z = eng.s.sl[b], *q = &z[u.sl], *w = &z[16];
    char v[7][8], n[12];
    int32_t i, x, free_ = 0, Y = 104, sx = wx(q->st), ex = wx(q->en), ms;
    int alt = u.btn >> B_LFO & 1u;
    tx(4, 22, eng_bk_name((int)b), CC[C_BREAK], 1);
    if (eng_bk_n((int)b) < 256) {
        tx(24, 80, "EMPTY: SEND A SOUND TO IT", K_TEXT, 1);
        tx(24, 94, "FROM THE LOADER PAGE", K_TEXT, 1);
        tx(24, 118, "LFO + SELECT: ANOTHER SAMPLE", K_MUTE, 1);
    } else {
        ms = (int32_t)((float)(q->en - q->st) * 0.18140590f);
        x = tx(64, 22, u.sl == 16u ? "WHOLE LOOP" : "SLICE ", K_TEXT, 1);
        if (u.sl < 16u) {
            x = tx(x, 22, num(n, u.sl + 1), K_TEXT, 1);
            x = tx(x, 22, "/", K_MUTE, 1);
            x = tx(x, 22, num(n, eng.s.ns[b]), K_MUTE, 1);
        }
        x = tx(150, 22, num(n, ms), K_TEXT, 1);
        tx(x + 2, 22, "MS", K_MUTE, 1);
        tx(198, 22, ZO[u.zoom], K_MUTE, 1);
        bx(4, 34, WPX, 10, K_DARK);          /* the whole loop's points */
        x = wx(w->st);
        bx(clamp(x, 4, 235), 36, clamp(wx(w->en), 4, 236) - clamp(x, 4, 235), 6, u.sl == 16u ? K_ORANGE : K_LINE);
        bx(4, 46, WPX, 117, K_DARK);
        bx(clamp(sx, 4, 236), 46, clamp(ex, 4, 236) - clamp(sx, 4, 236), 117, dim2(CC[C_BREAK]));
        for (i = 0; i < WPX; i++) {
            int32_t lo = wp.lo[i] * 56 / 128, hi = wp.hi[i] * 56 / 128, at = wp.a + (int32_t)((float)(wp.b - wp.a) * (float)i / WPX);
            bx(4 + i, Y - hi, 1, hi - lo + 1, at >= q->st && at < q->en ? CC[C_BREAK] : K_LINE);
        }
        for (i = 0; i < eng.s.ns[b]; i++) {  /* the markers, with their numbers */
            x = wx(z[i].st);
            if (x < 4 || x > 235)
                continue;
            bx(x, 46, 1, 117, i == u.sl ? 0xFFFFu : K_ORANGE);
            if (x < 226 && (i == u.sl || (x > free_ && (i > u.sl || u.sl > 15u || wx(z[u.sl].st) > x + 13)))) {
                tx(x + 2, 154, num(n, i + 1), i == u.sl ? 0xFFFFu : K_ORANGE, 1);
                free_ = x + (i > 8 ? 13 : 7);
            }
        }
        if (ex >= 4 && ex <= 236)
            bx(ex - 1, 46, 1, 117, 0xFFFFu);
        if ((q->flag & 3u) == SM_LOOP || (q->flag & 3u) == SM_PING) {    /* where it goes back to */
            x = wx(q->lp);
            if (x >= 4 && x <= 232) {
                bx(x, 46, 2, 117, K_GREEN);
                bx(x, 46, 6, 3, K_GREEN);
            }
            if (ex >= 10 && ex <= 236)
                bx(ex - 6, 46, 6, 3, K_GREEN);
        }
        if (eng.bkpos >= 0 && (x = wx(eng.bkpos / 4)) >= 4 && x < 236)
            bx(x, 46, 1, 117, K_RED);
    }
    x = tx(4, 170, "HOLD SEL: FIND THE HITS, CUT, TO STEPS", K_MUTE, 1);
    tx(4, 184, alt ? "" : "HOLD LFO: SAMPLE, REVERSE, FADES, ZOOM", K_MUTE, 1);
    v[1][0] = v[2][0] = v[3][0] = v[4][0] = v[5][0] = v[6][0] = 0;
    if (alt) {
        num(v[0], (int32_t)b + 1);
        cat(v[1], q->flag & 4u ? "ON" : "-");
        num(v[2], q->fade & 15);
        num(v[3], q->fade >> 4);
        cat(v[4], ZO[u.zoom]);
        num(v[5], eng_bk_beats((int)b));
        cat(v[6], u.link ? "ON" : "OFF");
    } else {
        v[0][0] = 0;
        cat(v[0], u.sl == 16u ? "LOOP" : num(n, u.sl + 1));
        num(v[1], (int32_t)((float)q->st * 0.18140590f));    /* milliseconds */
        num(v[2], (int32_t)((float)q->en * 0.18140590f));
        num(v[3], (int32_t)((float)q->lp * 0.18140590f));
        cat(v[4], MO[q->flag & 3u]);
        num(v[5], q->pit);
        num(v[6], q->vol * 100 / 64);
    }
    d_foot(alt ? L1 : L0, v, 0);
}
static void d_chan(void)                 /* every channel's settings, the chosen one's under the knobs */
{
    static const char *const L[7] = {"ARP", "RATE", "RANGE", "GATE", "LOOP", "TRANS", "MODTO"}, *const AR[NARP] = {"OFF", "UP", "DOWN", "UP-DN", "RAND"},
                      *const RT[6] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
    char v[7][8], n[8];
    int32_t c, i;
    for (i = 0; i < 7; i++)
        txc(1 + i * 34, 33, 21, L[i], K_MUTE);
    for (c = 0; c < NCH; c++) {
        int32_t y = 32 + c * 19;
        const uint8_t *q = eng.s.cs[c];
        if (y >= oy + STRIP || y + 19 <= oy)
            continue;
        bx(0, y, 240, 18, c == u.ch ? K_PANEL : K_DARK);
        for (i = 0; i < 7; i++)
            v[i][0] = 0;
        if (c >= C_303) {
            cat(v[0], q[A_ARP] ? AR[q[A_ARP] % NARP] : CH_NAME[c]);
            cat(v[1], RT[q[A_RATE] % 6u]);
            num(v[2], q[A_RANGE] + 1);
            num(v[3], q[A_GATE]);
        } else {
            cat(v[0], CH_NAME[c]);
        }
        cat(v[4], q[A_LOOP] ? num(n, q[A_LOOP]) : "-");
        num(v[5], q[A_TRANS] - 64);
        cat(v[6], PAR_NAME[c][q[A_MODTO]]);
        for (i = 0; i < 7; i++)
            txc(1 + i * 34, 33, y + 6, v[i], i == 0 || c == u.ch ? CC[c] : i > 0 && i < 4 && !q[A_ARP] ? K_LINE : K_TEXT);
        if (c == u.ch)
            for (i = 0; i < 7; i++)
                cat(v[i], "");
    }
    c = u.ch;
    for (i = 0; i < 7; i++)
        v[i][0] = 0;
    cat(v[0], c >= C_303 ? AR[eng.s.cs[c][A_ARP] % NARP] : "-");
    cat(v[1], c >= C_303 ? RT[eng.s.cs[c][A_RATE] % 6u] : "-");
    num(v[2], eng.s.cs[c][A_RANGE] + 1);
    num(v[3], eng.s.cs[c][A_GATE]);
    cat(v[4], eng.s.cs[c][A_LOOP] ? num(n, eng.s.cs[c][A_LOOP]) : "-");
    num(v[5], eng.s.cs[c][A_TRANS] - 64);
    cat(v[6], PAR_NAME[c][eng.s.cs[c][A_MODTO]]);
    d_foot(L, v, 0);
}

/* ---------------------------------------------------- samples from a computer --- */
/* F0 7D 4B 4C op .. F7 (the loader page: sim/page.html). A sample comes as the engine keeps it, IMA ADPCM in blocks:
 *   01 place blocks(2) samples(3) beats name(7)     ready for it (numbers in sevens, the high part first)
 *   02 place block(2) data                          blocks from there on, 131 bytes each, 7 bytes in 8
 *   03 place sum(3)                                 all sent: the sum of every byte of them, 21 bits
 *   04                                              what is there
 * Each is answered  F0 7D 4B 4C 40+op status free(2) F7 ; 04 with every place's blocks(2) and name after that. */
static struct { uint32_t sum, on; uint8_t beats; } rx;
int app_sysex(const uint8_t *p, uint32_t n)
{
    uint8_t a[64];
    uint32_t op, s, i, k, m = 0, bad = 0;
    if (n && p[0] == 0xF0u) {
        p++;
        n--;
    }
    if (n < 4u || p[0] != 0x7Du || p[1] != 0x4Bu || p[2] != 0x4Cu)
        return 0;
    op = p[3];
    s = n > 4u ? p[4] : 0u;
    if (op != 4u && s >= NUSR)
        bad = 1;
    else if (op == 1u) {
        char nm[8];
        if (n < 18u) {
            bad = 1;
        } else {
            for (i = 0; i < 7u; i++)
                nm[i] = (char)p[11u + i];
            nm[7] = 0;
            eng_panic();
            k = (uint32_t)p[5] << 7 | p[6];
            bad = eng_usr_begin((int)s, (int)k, (int32_t)((uint32_t)p[7] << 14 | (uint32_t)p[8] << 7 | p[9]), nm) ? 2u : 0u;
            rx.sum = 0;
            rx.beats = p[10];
            rx.on = bad ? 0u : s + 1u;
            app_say("LOADING", nm);
        }
    } else if (op == 2u) {
        uint32_t at = n > 6u ? ((uint32_t)p[5] << 7 | p[6]) * (BKB / 2u + 3u) : 0u, lim = usr.u[s].nb * (BKB / 2u + 3u);
        uint8_t *d = usr.blk[usr.u[s].at];
        if (rx.on != s + 1u || n < 8u)
            bad = 1;
        for (i = 7; i < n && !bad; i += 8u)  /* a byte of top bits, then up to seven bytes without theirs */
            for (k = 1; k < 8u && i + k < n; k++, at++) {
                if (at >= lim) {
                    bad = 1;
                    break;
                }
                d[at] = (uint8_t)(p[i + k] | (p[i] >> (k - 1u) & 1u) << 7);
                rx.sum += d[at];
            }
    } else if (op == 3u) {
        if (rx.on != s + 1u || n < 8u || (rx.sum & 0x1FFFFFu) != ((uint32_t)p[5] << 14 | (uint32_t)p[6] << 7 | p[7])) {
            bad = 3;
            if (rx.on)
                (void)eng_usr_begin((int)rx.on - 1, 0, 0, "");
        }
        if (rx.on)
            eng_usr_end((int)rx.on - 1);     /* finds its hits */
        if (!bad) {
            eng.s.beats[NBREAKS + s] = rx.beats;
            eng.s.par[C_BREAK][0] = (uint8_t)(NBREAKS + s);
            set_ch(C_BREAK);
            u.page = P_WAVE;
            u.sl = 0;
            u.zoom = 0;
            u.dirty = u.sdirty = 1;
            app_say(eng_bk_name((int)(NBREAKS + s)), "IN - SAVE KEEPS IT");
        } else {
            app_say("LOADING", "FAILED");
        }
        rx.on = 0;
    } else if (op != 4u) {
        return 0;
    }
    a[m++] = 0xF0;
    a[m++] = 0x7D;
    a[m++] = 0x4B;
    a[m++] = 0x4C;
    a[m++] = (uint8_t)(0x40u | op);
    a[m++] = (uint8_t)bad;
    k = (uint32_t)eng_usr_free();
    a[m++] = (uint8_t)(k >> 7);
    a[m++] = (uint8_t)(k & 127u);
    if (op == 4u)
        for (i = 0; i < NUSR; i++) {
            a[m++] = (uint8_t)(usr.u[i].nb >> 7);
            a[m++] = (uint8_t)(usr.u[i].nb & 127u);
            for (k = 0; k < 7u; k++)
                a[m++] = (uint8_t)(usr.u[i].name[k] & 127);
        }
    a[m++] = 0xF7;
    (void)plat_sysex_send(a, m);
    u.redraw = 1;
    return 1;
}
/* the title: a rack of nineteen steps whose lit ones are the name, a wizard's hat on the O, a break under it */
void app_splash(void)
{
    static const char *const T[10] = {"#..#..##...##...###",
                                      "#.#..#..#.#..#.#...",
                                      "##...####.#..#..##.",
                                      "#.#..#..#.#..#....#",
                                      "#..#.#..#..##..###.",
                                      "#...###.###.###.###",
                                      "#...#.#.#.#.#.#.#..",
                                      "#...#.#.#.#.###.###",
                                      "#...#.#.#.#.#.....#",
                                      "###.###.###.#...###"},
                      *const HAT[12] = {"............#.....",
                                        "..........###.....",
                                        ".........####.....",
                                        "........##+##.....",
                                        ".......######.....",
                                        ".......#####......",
                                        "......##+####.....",
                                        ".....########.....",
                                        ".....######+##....",
                                        "....==========....",
                                        "..##############..",
                                        ".################."};
    static const uint16_t FADE[10] = {RGB(255, 132, 94), RGB(250, 167, 0), RGB(214, 210, 3), RGB(95, 212, 96),
                                      RGB(7, 199, 173), RGB(1, 191, 221), RGB(94, 176, 255), RGB(162, 157, 255),
                                      RGB(222, 126, 244), RGB(255, 116, 176)};     /* CC's fade in ten */
    int32_t r, i, k;
    for (oy = 0; oy < 240; oy += STRIP) {
        uint32_t q = 7u;
        cv_begin(240, STRIP, K_BG);
        for (r = 0; r < 13; r++)
            for (i = 0; i < 19; i++) {
                int32_t x = 6 + i * 12, y = 26 + r * 12, w = r >= 1 && r <= 5 ? r - 1 : r >= 7 && r <= 11 ? r - 2 : -1;
                if (w >= 0 && T[w][i] == '#') {
                    uint16_t c = FADE[w];
                    bx(x, y, 11, 11, dimc(c));
                    bx(x, y + 2, 11, 9, c);
                } else {
                    bx(x, y, 11, 11, i / 4 & 1 ? RGB(48, 40, 42) : RGB(40, 48, 56));
                }
            }
        for (r = 0; r < 12; r++)
            for (i = 0; i < 18; i++) {
                k = HAT[r][i];
                if (k != '.')
                    bx(123 + i * 3, 4 + r * 3, 3, 3, k == '#' ? RGB(150, 110, 250) : k == '+' ? RGB(255, 230, 110) : K_ORANGE);
            }
        bx(0, 188, 240, 52, K_DARK);
        for (i = 0; i < 114; i++) {          /* hits that die away, each from a marker */
            int32_t at = i % 14, h;
            q = q * 1664525u + 1013904223u;
            h = (int32_t)(4u + (q >> 16) % 9u) * (18 - at) / 18 * ((i / 14) & 1 ? 16 : 11) / 10;
            bx(6 + i * 2, 206 - h, 1, 2 * h + 1, i / 14 == 2 ? CC[C_BREAK] : K_MUTE);
            if (!at)
                bx(6 + i * 2, 190, 1, 32, K_ORANGE);
        }
        txc(0, 240, 228, "A LOOP STUDIO FOR THE FM-1", K_MUTE);
        cv_blit(0, (uint32_t)oy);
    }
}
static void draw(void)
{
    static void (*const D[NPAGE])(void) = {d_rack, d_roll, d_sound, d_mix, d_fx, d_song, d_graph, d_prog, d_wave, d_chan};
    if (u.page == P_WAVE)
        wave_peaks();
    if (u.page == P_303)
        prog_read();
    for (oy = 0; oy < 240; oy += STRIP) {
        cv_begin(240, STRIP, K_BG);
        d_head();
        D[u.page]();
        if (u.btn >> B_SEL & 1u && (u.page == P_RACK || u.page == P_ROLL || u.page == P_WAVE || u.page == P_GRAPH || u.page == P_303))
            d_tools();
        cv_blit(0, (uint32_t)oy);
    }
}

void app_ui_init(void)
{
    touch_on(1);
    u.redraw = 1;
}
void app_frame(void)
{
    static uint32_t last, was;
    uint32_t now = plat_ms(), k;
    input();
    if (u.msg_t && now >= u.msg_t) {
        u.msg_t = 0;
        u.redraw = 1;
    }
    if (eng.polymax < 4u && now - u.ovl_t > 4000u) {     /* four quiet seconds: a voice back */
        eng.polymax++;
        u.ovl_t = now;
    }
    k = eng.step | (uint32_t)eng.playing << 8 | (uint32_t)eng.cur << 16 | (uint32_t)eng.songpos << 24;
    if (k != was || ((u.page == P_MIX || (u.page == P_WAVE && eng.bkpos >= 0)) && eng.lev > 0.01f && now - last > 60u)) {
        was = k;
        u.redraw = 1;
    }
    if (u.redraw && now - last >= 33u) {     /* thirty a second at the most: the panel's bus is slow */
        u.redraw = 0;
        last = now;
        draw();
    }
}
