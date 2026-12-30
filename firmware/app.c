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
static const uint16_t CC[NCH] = {RGB(255, 120, 40), RGB(255, 180, 50), RGB(250, 220, 90), RGB(170, 220, 90), RGB(80, 210, 150),
                                 RGB(210, 230, 40), RGB(90, 180, 255), RGB(170, 140, 255), RGB(255, 120, 190)};
static uint16_t dimc(uint16_t c) { return (uint16_t)((c >> 1) & 0x7BEFu); }
static uint16_t dim2(uint16_t c) { return (uint16_t)((c >> 2) & 0x39E7u); }

/* ----------------------------------------------------------------- state --- */
enum { P_RACK, P_ROLL, P_SOUND, P_MIX, P_FX, P_SONG, NPAGE };
static const char *const PG[NPAGE] = {"RACK", "ROLL", "SOUND", "MIXER", "FX", "SONG"};
static const uint8_t PGB[NPAGE] = {B_SEQ, B_EDIT, B_ENV, B_GLO, B_FX, B_ARP};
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
    uint8_t have;
} u;
#define SONG_MAGIC 0x31504C4Bu           /* "KLP1" */
static struct { uint32_t magic; set_t s; } rec_;

void app_say(const char *a, const char *b)
{
    char t[64];
    uint32_t i;
    t[0] = 0;
    cat(t, a ? a : "");
    if (b && *b) {
        cat(t, " ");
        cat(t, b);
    }
    t[27] = 0;
    for (i = 0; i < 28u; i++)
        u.msg[i] = t[i];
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
static int32_t base_note(int c) { return c <= C_HAT ? 60 : c == C_BREAK ? 36 : c <= C_202 ? 36 : 60; }

/* ----------------------------------------------------------------- store --- */
static void save(void)
{
    uint32_t i, bad = 0;
    rec_.magic = SONG_MAGIC;
    rec_.s = eng.s;
    if (plat_store_save(OBJ_SONG, &rec_, sizeof rec_))
        bad = 1;
    for (i = 0; i < 6u; i++) {
        uint32_t n = i == 5u ? 1u : 3u;
        if (plat_store_save(OBJ_P0 + i, &eng.p[3u * i], n * sizeof(pattern_t)))
            bad = 1;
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
    for (i = 0; i < 6u; i++) {
        uint32_t n = i == 5u ? 1u : 3u;
        step_t *s = &eng.p[3u * i].s[0][0];
        if (plat_store_load(OBJ_P0 + i, s, n * sizeof(pattern_t)) != (int)(n * sizeof(pattern_t))) {
            for (k = 0; k < n * NCH * NSTEP; k++)
                s[k].note = 0;
            continue;
        }
        for (k = 0; k < n * NCH * NSTEP; k++) {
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
}

/* ----------------------------------------------------------------- audio --- */
/* MIDI in: channels 1 to 9 play the rack's nine, any other the one on the screen; CC 20 to 40 are that channel's 21
 * sound controls, so a controller moves all of them at once; CC 7, 10, 91, 93 its volume, pan, room and delay */
static volatile uint32_t mq[16], mqw, mqr;   /* notes for the main loop to post: eng_note has one writer */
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
            if (mqw - mqr < 16u) {
                mq[mqw & 15u] = c | d1 << 8 | ((st & 0xF0u) == 0x90u ? d2 : 0u) << 16;
                mqw = mqw + 1u;
            }
        } else if ((st & 0xF0u) == 0xB0u) {
            if (d1 >= 20u && d1 < 20u + NP)
                eng.s.par[c][d1 - 20u] = (uint8_t)d2;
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
            plat_midi_rt(0xFA0Fu);
        }
        if (eng.ev_clk) {
            eng.ev_clk = 0;
            plat_midi_rt(0xF80Fu);
        }
        if (eng.ev_stop) {
            eng.ev_stop = 0;
            plat_midi_rt(0xFC0Fu);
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
static void toggle(uint32_t i)
{
    step_t *s = stp(i);
    if (s->note) {
        s->note = 0;
        u.dirty = 1;
    } else {
        int32_t n = u.ch <= C_HAT ? 60 : u.ln;
        if (u.ch == C_BREAK)
            n = 36 + (int32_t)(i / 2u % 16u);        /* the slice that belongs there */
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
static void tool(uint32_t k)             /* SEL held and a white key: what a right click does on the PC */
{
    uint32_t i, n = plen();
    step_t t;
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
                put_note(i, u.ch <= C_HAT ? 60 : u.ch == C_BREAK ? 36 + (int32_t)(i / 2u) : u.ln);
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
            put_note(i, u.ch <= C_HAT ? 60 : u.ch == C_BREAK ? 36 + (int32_t)((r >> 9 & 3u) ? i / 2u : r >> 11 & 15u) : b + SC[r >> 9 & 7u]);
        }
        u.lv = 96;
        u.ll = u.ch == C_BREAK ? 2 : 1;
    } else if (k == 6u) {
        for (i = 0; i < NSTEP; i++)
            stp(i)->note = 0;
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
                stp(i)->note = (uint8_t)clamp(stp(i)->note + (k == 12u ? -1 : 1), u.ch == C_BREAK ? 36 : 1, u.ch == C_BREAK ? 51 : 126);
    } else {
        eng.want_play = 0;
        if (k == 15u) {
            eng_demo();
        } else {
            step_t *z = &eng.p[0].s[0][0];
            for (i = 0; i < NPAT * NCH * NSTEP; i++)
                z[i].note = 0;
            for (i = 0; i < NSONG; i++)
                eng.s.song[i] = SONG_END;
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
                return 36 + (int32_t)i;
        return -1;
    }
    return clamp((u.ch == C_303 || u.ch == C_202 ? 29 : 53) + (int32_t)k + 12 * u.oct, 1, 126);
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
        eng.s.song[u.scur] = (uint8_t)wh;
        if (u.scur < NSONG - 1u)
            u.scur++;
        u.dirty = u.redraw = 1;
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
    u.redraw = 1;
}
static void button(uint32_t b)
{
    uint32_t i;
    for (i = 0; i < NPAGE; i++)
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
        if (u.rec && u.page == P_RACK)
            u.keys_play = 1;
    } else if (b == B_HOME) {
        u.keys_play ^= 1u;
        app_say("KEYS:", u.keys_play ? "PLAY NOTES" : "SET STEPS");
    } else if (b == B_SAVE) {
        save();
    } else if (b == B_OCTDN || b == B_OCTUP) {
        if (u.page == P_RACK && !u.keys_play) {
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
            bump(&eng.s.par[u.ch][0], d, 0, NBREAKS - 1);
        else
            bump(&eng.s.par[u.ch][i], u.ch >= C_202 && i == 0u ? d : fast(d), 0, 127);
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
            s->note = u.ln = (uint8_t)clamp(s->note + d, u.ch == C_BREAK ? 36 : 12, u.ch == C_BREAK ? 51 : 108);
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
        } else if (e == EN_ALGO) {           /* below pattern 1: the end */
            int32_t v = eng.s.song[u.scur] == SONG_END ? -1 : eng.s.song[u.scur];
            v = clamp(v + d, -1, NPAT - 1);
            eng.s.song[u.scur] = v < 0 ? SONG_END : (uint8_t)v;
            u.dirty = 1;
        } else if (e == EN_K1 && d) {        /* a place more, a place fewer, here */
            uint32_t i;
            if (d > 0)
                for (i = NSONG - 1u; i > u.scur; i--)
                    eng.s.song[i] = eng.s.song[i - 1u];
            else {
                for (i = u.scur; i + 1u < NSONG; i++)
                    eng.s.song[i] = eng.s.song[i + 1u];
                eng.s.song[NSONG - 1u] = SONG_END;
            }
            u.dirty = 1;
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
    touch_poll();
    keys = touch_keys();
    while (mqr != mqw) {                     /* MIDI's notes */
        uint32_t m = mq[mqr & 15u];
        mqr = mqr + 1u;
        eng_note((int)(m & 255u), (int)(m >> 8 & 127u), (int)(m >> 16 & 127u));
    }
    for (i = 0; i < NB; i++)
        if (btn >> i & 1u && !(u.btn >> i & 1u))
            button(i);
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
        tx(x, 6, eng_preset_name(u.ch, eng.s.preset[u.ch]), K_MUTE, 1);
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
            int on = s->note != 0, here = eng.playing && eng.cur == epat() && eng.step == o + i;
            uint16_t k = i / 4 & 1 ? RGB(98, 78, 76) : RGB(84, 94, 104);     /* the PC's grey and red fours */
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
    tx(12, 29, "HOLD SEL + A WHITE KEY", K_DARK, 1);
    for (i = 0; i < 16; i++) {
        int32_t x = 14 + i / 8 * 110, y = 44 + i % 8 * 19;
        char n[4];
        bx(x, y, 16, 14, K_PANEL);
        txc(x, 16, y + 4, num(n, i + 1), K_ORANGE);
        tx(x + 22, y + 4, TOOL[i], K_TEXT, 1);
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
        if (u.ch == C_BREAK && k >= 36 && k < 52) {
            bx(0, y, 26, 7, K_DARK);
            tx(2, y, num(n, k - 35), CC[u.ch], 1);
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
            num(v[1], s->note - 35);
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
                knob(x + 16, y + 29, v * 127u / (NBREAKS - 1u), CC[u.ch], r == act);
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
    static const char *const L[7] = {"PLACE", "PATT", 0, "INSRT", 0, 0, "TEMPO"};
    char v[7][8], n[8];
    int32_t i, len = 0;
    while (len < NSONG && eng.s.song[len] != SONG_END)
        len++;
    tx(6, 23, eng.s.songmode ? "SONG MODE" : "PATTERN MODE - ARP: SONG", eng.s.songmode ? K_ORANGE : K_MUTE, 1);
    for (i = 0; i < NSONG; i++) {            /* eight to a line: two bars a block, so a line is a verse */
        int32_t x = 4 + i % 8 * 29, y = 34 + i / 8 * 21, p = eng.s.song[i];
        int here = eng.playing && eng.s.songmode && eng.songpos == i;
        if (y >= oy + STRIP || y + 21 <= oy)
            continue;
        bx(x, y, 28, 19, i == u.scur ? K_ORANGE : K_DARK);
        bx(x + 1, y + 1, 26, 17, i < len ? (here ? 0xFFFFu : dimc(CC[p % NCH])) : p != SONG_END ? K_PANEL : K_BG);
        if (p != SONG_END)
            txc(x, 29, y + 6, num(n, p + 1), here ? K_DARK : K_TEXT);
        else if (i == len)
            txc(x, 29, y + 6, "END", K_MUTE);
    }
    v[2][0] = v[4][0] = v[5][0] = 0;
    num(v[0], u.scur + 1);
    if (eng.s.song[u.scur] == SONG_END) {
        v[1][0] = 0;
        cat(v[1], "END");
    } else {
        num(v[1], eng.s.song[u.scur] + 1);
    }
    v[3][0] = 0;
    cat(v[3], "+ -");
    num(v[6], eng.s.bpm);
    d_foot(L, v, 0);
}
static void draw(void)
{
    static void (*const D[NPAGE])(void) = {d_rack, d_roll, d_sound, d_mix, d_fx, d_song};
    for (oy = 0; oy < 240; oy += STRIP) {
        cv_begin(240, STRIP, K_BG);
        d_head();
        D[u.page]();
        if (u.btn >> B_SEL & 1u && (u.page == P_RACK || u.page == P_ROLL))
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
    if (k != was || (u.page == P_MIX && eng.lev > 0.01f && now - last > 60u)) {
        was = k;
        u.redraw = 1;
    }
    if (u.redraw && now - last >= 33u) {     /* thirty a second at the most: the panel's bus is slow */
        u.redraw = 0;
        last = now;
        draw();
    }
}
