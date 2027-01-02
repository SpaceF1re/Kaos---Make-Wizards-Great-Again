/* SPDX-License-Identifier: MPL-2.0
 * KAOS LOOPS: the sequencer, the drums, the break slicer, the four synths, the mixer and its effects. See engine.h. */
#include "engine.h"
/* HOT: what makes the sound runs from the FM-1's RAM, not through the flash's cache, which the screen's code uses too: how
 * long a block takes then hardly depends on what else ran. Code in the flash calls it FAR. (unit.sh counts it.) */
#ifdef __PI32V2__
#include "plat.h"
#define HOT PLAT_RAM_CODE __attribute__((noinline))
#define FAR(f) PLAT_FAR(f)
#else
#define HOT
#define FAR(f) (f)
#endif
#define INL static inline __attribute__((always_inline))

eng_t eng ENG_POOL;
usr_t usr ENG_POOL;
volatile uint8_t usr_busy;

/* ---------------------------------------------------------------- maths --- */
typedef union { float f; uint32_t u; int32_t i; } fb_t;
INL float absf(float x) { fb_t b; b.f = x; b.u &= 0x7FFFFFFFu; return b.f; }
INL float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
INL float ex2(float x)                   /* 2^x, within 0.01 % */
{
    fb_t b;
    int32_t n;
    float f;
    x = clampf(x, -60.0f, 60.0f);
    n = (int32_t)(x + 64.0f) - 64;
    f = x - (float)n;
    b.f = 1.0f + f * (0.6930321f + f * (0.2413791f + f * (0.0520323f + f * 0.0135564f)));
    b.i += n * (1 << 23);
    return b.f;
}
INL float sinp(float p)        /* sin(2 pi p), p in 0..1 */
{
    float x = 2.0f * p - 1.0f, y = 4.0f * x * (1.0f - absf(x));
    return -(0.225f * (y * absf(y) - y) + y);
}
INL float tang(float x) { float q = x * x; return x * (15.0f - q) / (15.0f - 6.0f * q); }
INL float soft(float x)        /* cheap: a cubic knee, flat from 1.5 on */
{
    x = clampf(x, -1.5f, 1.5f);
    return x - 0.1481481f * x * x * x;
}
INL float tanhq(float x)       /* a rational tanh, for the 303 */
{
    float q;
    x = clampf(x, -3.0f, 3.0f);
    q = x * x;
    return x * (27.0f + q) / (27.0f + 9.0f * q);
}
static uint32_t rs = 0x9E3779B9u;
INL float noise(void)
{
    rs = rs * 1664525u + 1013904223u;
    return (float)(int32_t)rs * 4.656613e-10f;
}
INL float hz(float note) { return 440.0f * ex2((note - 69.0f) * 0.08333333f); }
INL float coefms(float ms) { return 1.0f - ex2(-1.442695f * CK * 1000.0f / (SRATE * (ms < 0.05f ? 0.05f : ms))); }   /* a control step's share of a time constant */
INL float wrap(float p) { return p >= 1.0f ? p - 1.0f : p; }
INL float blep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
INL float saw(float p, float dt) { return 2.0f * p - 1.0f - blep(p, dt); }
INL float pulse(float p, float dt, float w)
{
    float q = p + 1.0f - w;
    if (q >= 1.0f)
        q -= 1.0f;
    return (p < w ? 1.0f : -1.0f) + blep(p, dt) - blep(q, dt);
}
static uint8_t ep[NCH][NP];             /* the controls as they sound: the knobs, and the steps' MODTO on top */
#define PAR(c, i) ((float)ep[c][i] * 0.007874016f)
#define FXP(i) ((float)eng.s.fx[i] * 0.007874016f)

/* ---------------------------------------------------------------- names --- */
const char *const CH_NAME[NCH] = {"KICK", "SNARE", "CLAP", "HAT", "BREAK", "TB303", "MC202", "JUNO", "OB-X"};
const char *const CHORD_NAME[NCHORD] = {"NOTE", "OCT", "5TH", "MIN", "MAJ", "MIN7", "MAJ7", "SUS4", "DIM", "MIN9", "DOM7", "HOOV"};
const int8_t CHORD[NCHORD][4] = {{0, -1, -1, -1}, {0, 12, -1, -1}, {0, 7, 12, -1}, {0, 3, 7, -1}, {0, 4, 7, -1},
    {0, 3, 7, 10}, {0, 4, 7, 11}, {0, 5, 7, -1}, {0, 3, 6, 9}, {0, 3, 10, 14}, {0, 4, 7, 10}, {0, 7, 12, 19}};
const char *const BEAT_NAME[NBEAT] = {"OFF", "1/4", "1/8", "1/16", "1/32", "HALF", "REV", "GT8", "GT16"};
const char *const FX_NAME[NFX] = {"TIME", "FEEDB", "TONE", "ROOM", "DAMP", "PUMP", "CRUSH",
                                  "BEAT", "FILT", "RESO", "DRIVE", "LIMIT", "WIDTH", "SPRED"};
const char *const PAR_NAME[NCH][NP] = {
    {"TUNE", "DECAY", "SWEEP", "CLICK", "DRIVE", "TONE", "SUB"},
    {"TUNE", "DECAY", "BODY", "WIRES", "SNAP", "TONE", "DRIVE"},
    {"TUNE", "DECAY", "SPRED", "TAIL", "TONE", "ROOM", "DRIVE"},
    {"TUNE", "DECAY", "OPEN", "METAL", "TONE", "RESO", "DRIVE"},
    {"LOOP", "PITCH", "GATE", "CUT", "RESO", "CRUSH", "DRIVE", "SYNC", "START", "ROLL", "HPASS", "PUNCH", "SWIRL", "TAPE"},
    {"TUNE", "ACCNT", "DRIVE", "CUT", "RESO", "ENV", "DECAY",
     "SLIDE", "ACDEC", "SWEEP", "SOFT", "VCFFM", "TRACK", "SUB",
     "WAVE", "MUFFL", "RANGE", "SUB-2", "AMPDC", "THIN", "DRIFT"},
    {"TUNE", "PWIDE", "DRIVE", "CUT", "RESO", "ENV", "DECAY",
     "SAW", "PULSE", "SUB", "NOISE", "ATTCK", "SUST", "REL",
     "LFO", "LPITC", "LPWM", "LCUT", "GLIDE", "SUB-2", "TRACK"},
    {"TUNE", "PWM", "CHORS", "CUT", "RESO", "ENV", "DECAY",
     "SAW", "PULSE", "SUB", "NOISE", "ATTCK", "SUST", "REL",
     "LFO", "LPITC", "LCUT", "HPASS", "PWMRT", "PENV", "TRACK"},
    {"TUNE", "DETUN", "XMOD", "CUT", "RESO", "ENV", "DECAY",
     "VCO1", "VCO2", "SHAPE", "NOISE", "ATTCK", "SUST", "REL",
     "LFO", "LPITC", "LCUT", "OCT2", "GLIDE", "SPRED", "MODE"},
};

/* -------------------------------------------------------------- presets --- */
typedef struct { const char *n; uint8_t v[NP]; } preset_t;
static const preset_t PR_KICK[] = {
    {"909", {64, 60, 70, 60, 40, 80, 40}}, {"808", {50, 110, 40, 20, 20, 50, 90}}, {"HARD", {68, 70, 100, 90, 110, 100, 40}},
    {"JUNGLE", {76, 36, 60, 70, 40, 90, 10}}, {"FRUITY", {62, 50, 84, 80, 64, 90, 50}}};
static const preset_t PR_SNARE[] = {
    {"909", {64, 60, 70, 80, 60, 80, 30}}, {"808", {58, 50, 80, 60, 40, 60, 10}}, {"TIGHT", {84, 30, 60, 90, 90, 100, 40}},
    {"BIG", {52, 100, 80, 90, 70, 70, 80}}, {"RIM", {110, 16, 110, 10, 100, 80, 40}}};
static const preset_t PR_CLAP[] = {
    {"909", {64, 60, 60, 60, 70, 40, 20}}, {"808", {56, 70, 70, 80, 60, 20, 0}}, {"TIGHT", {80, 30, 30, 30, 90, 10, 30}},
    {"HALL", {60, 90, 90, 110, 60, 110, 30}}};
static const preset_t PR_HAT[] = {
    {"909", {64, 40, 80, 80, 80, 40, 10}}, {"808", {54, 36, 90, 110, 70, 60, 0}}, {"TICK", {90, 14, 50, 50, 110, 50, 10}},
    {"NOISE", {64, 40, 80, 10, 70, 20, 30}}};
static const preset_t PR_BREAK[] = {
    {"AMEN", {0, 64, 127, 127, 0, 0, 20, 127, 0, 0, 0, 30, 0, 0}}, {"FUNKY", {1, 64, 127, 127, 0, 0, 20, 127, 0, 0, 0, 30, 0, 0}},
    {"THINK", {2, 64, 127, 127, 0, 0, 20, 127, 0, 0, 0, 30, 0, 0}}, {"APACHE", {3, 64, 127, 127, 0, 0, 20, 127, 0, 0, 0, 30, 0, 0}},
    {"IMPEACH", {4, 64, 127, 127, 0, 0, 20, 127, 0, 0, 0, 30, 0, 0}}, {"HOTPANT", {5, 64, 127, 127, 0, 0, 20, 127, 0, 0, 0, 30, 0, 0}},
    {"SYNSUB", {6, 64, 127, 127, 0, 0, 20, 127, 0, 0, 0, 30, 0, 0}}, {"HIHACHE", {7, 64, 127, 127, 0, 0, 20, 127, 0, 0, 0, 30, 0, 0}},
    {"AMEN HI", {0, 90, 100, 127, 0, 0, 40, 0, 0, 0, 40, 60, 0, 0}}, {"SP1200", {1, 60, 127, 90, 20, 60, 50, 127, 0, 0, 0, 40, 0, 0}},
    {"RAVE", {2, 80, 90, 110, 30, 30, 80, 127, 0, 0, 20, 90, 20, 0}}};
static const preset_t PR_303[] = {
    {"CLASSIC", {64, 80, 0, 48, 96, 70, 50, 50, 20, 40, 0, 0, 0, 0, 0, 0, 0, 0, 90, 20, 10}},
    {"SQUARE", {64, 70, 0, 44, 100, 64, 44, 50, 20, 40, 0, 0, 0, 0, 127, 0, 0, 0, 90, 20, 10}},
    {"HARDFLR", {64, 110, 84, 50, 110, 84, 60, 50, 40, 60, 0, 0, 0, 0, 0, 20, 40, 0, 100, 30, 10}},
    {"DEVIL", {64, 120, 60, 40, 118, 100, 80, 70, 70, 90, 10, 50, 30, 40, 40, 10, 100, 0, 110, 20, 20}},
    {"SUBBY", {64, 60, 24, 30, 60, 60, 40, 50, 30, 40, 0, 0, 20, 110, 127, 30, 0, 0, 90, 0, 10}},
    {"FMSCREAM", {64, 127, 110, 60, 120, 90, 70, 80, 60, 100, 0, 110, 60, 30, 60, 50, 110, 127, 100, 50, 20}},
    {"SOFTY", {64, 40, 0, 36, 40, 40, 70, 60, 60, 30, 70, 0, 20, 20, 90, 20, 0, 0, 110, 10, 20}},
    {"FUZZLEAD", {76, 90, 127, 70, 90, 50, 90, 90, 90, 80, 0, 20, 90, 60, 20, 90, 20, 0, 120, 60, 30}}};
static const preset_t PR_202[] = {
    {"SH BASS", {64, 64, 20, 44, 40, 60, 50, 90, 40, 90, 0, 0, 30, 20, 40, 0, 20, 0, 0, 0, 40}},
    {"ACIDIC", {64, 64, 40, 30, 100, 90, 40, 110, 0, 30, 0, 0, 0, 10, 40, 0, 0, 0, 30, 0, 50}},
    {"RUBBER", {64, 40, 10, 34, 70, 70, 36, 0, 110, 80, 0, 0, 10, 20, 50, 0, 60, 0, 40, 0, 40}},
    {"REESE", {52, 64, 60, 50, 20, 10, 90, 100, 100, 60, 0, 6, 110, 30, 26, 0, 100, 20, 30, 0, 30}},
    {"SUBDROP", {52, 64, 30, 24, 10, 20, 90, 0, 30, 127, 0, 2, 110, 30, 30, 0, 0, 0, 70, 127, 20}},
    {"LEAD", {76, 64, 30, 70, 50, 40, 70, 90, 70, 30, 0, 2, 80, 40, 80, 10, 50, 0, 50, 0, 80}},
    {"ZAPS", {64, 64, 30, 30, 110, 127, 30, 60, 60, 0, 30, 0, 0, 10, 100, 0, 0, 40, 0, 0, 80}},
    {"WIND", {76, 64, 0, 50, 100, 10, 90, 0, 0, 0, 127, 60, 90, 80, 30, 0, 0, 60, 30, 0, 127}}};
static const preset_t PR_JUNO[] = {
    {"HOOVER", {52, 110, 110, 84, 20, 30, 90, 127, 90, 70, 0, 4, 110, 50, 60, 10, 0, 10, 100, 70, 40}},
    {"PAD", {64, 80, 110, 50, 20, 20, 100, 90, 70, 40, 6, 80, 100, 90, 30, 4, 10, 10, 40, 0, 40}},
    {"STAB", {64, 40, 80, 50, 40, 80, 44, 110, 50, 30, 0, 0, 0, 36, 40, 0, 0, 20, 40, 0, 50}},
    {"ORGAN", {64, 0, 60, 60, 10, 20, 20, 0, 110, 90, 0, 0, 90, 10, 60, 0, 0, 10, 0, 0, 60}},
    {"STRINGS", {76, 70, 127, 70, 10, 10, 100, 110, 50, 0, 6, 60, 110, 80, 50, 6, 0, 50, 50, 0, 60}},
    {"RAVEPNO", {76, 20, 60, 60, 30, 90, 56, 60, 100, 0, 0, 0, 10, 40, 40, 0, 0, 30, 30, 0, 80}},
    {"MENTASM", {40, 127, 127, 100, 60, 10, 90, 127, 127, 60, 0, 2, 120, 60, 80, 20, 20, 0, 120, 100, 20}},
    {"SWEEP", {64, 60, 110, 20, 80, 110, 120, 110, 40, 40, 10, 90, 40, 100, 20, 0, 20, 0, 40, 0, 30}}};
static const preset_t PR_OBX[] = {
    {"BRASS", {64, 40, 0, 54, 20, 60, 70, 110, 110, 0, 0, 24, 80, 50, 60, 4, 0, 0, 0, 60, 0}},
    {"JUMP", {64, 50, 0, 84, 10, 20, 80, 110, 110, 0, 0, 4, 100, 40, 40, 0, 0, 0, 0, 80, 0}},
    {"PAD", {64, 60, 0, 40, 30, 30, 110, 100, 100, 40, 6, 90, 100, 100, 26, 6, 16, 0, 10, 110, 0}},
    {"SYNCISH", {64, 20, 90, 60, 50, 80, 70, 40, 120, 30, 0, 0, 70, 40, 40, 0, 20, 64, 0, 50, 0}},
    {"PLUCK", {76, 36, 0, 30, 50, 90, 40, 110, 80, 60, 0, 0, 0, 40, 40, 0, 0, 127, 0, 90, 0}},
    {"BASS", {40, 30, 0, 34, 40, 70, 50, 110, 110, 30, 0, 0, 40, 20, 40, 0, 0, 0, 10, 10, 0}},
    {"NOTCHY", {64, 60, 10, 50, 60, 50, 100, 110, 110, 20, 0, 40, 100, 80, 20, 0, 90, 0, 0, 110, 64}},
    {"GLASS", {76, 24, 70, 40, 60, 40, 80, 70, 90, 100, 0, 2, 50, 80, 30, 0, 10, 127, 0, 120, 127}}};
#define PN(a) (int)(sizeof(a) / sizeof(a[0]))
static const preset_t *const PRE[NCH] = {PR_KICK, PR_SNARE, PR_CLAP, PR_HAT, PR_BREAK, PR_303, PR_202, PR_JUNO, PR_OBX};
static const uint8_t NPRE[NCH] = {PN(PR_KICK), PN(PR_SNARE), PN(PR_CLAP), PN(PR_HAT), PN(PR_BREAK), PN(PR_303), PN(PR_202), PN(PR_JUNO), PN(PR_OBX)};
int eng_npreset(int ch) { return NPRE[ch]; }
const char *eng_preset_name(int ch, int i) { return PRE[ch][i % NPRE[ch]].n; }
void eng_preset(int ch, int i)
{
    int k;
    i %= NPRE[ch];
    for (k = 0; k < NP; k++)
        eng.s.par[ch][k] = PRE[ch][i].v[k];
    eng.s.preset[ch] = (uint8_t)i;
}

/* --------------------------------------------------------------- voices --- */
typedef struct {
    float p1, p2, ps, e, z[4], hp, amp, note, tgt, vel, drift, pe;
    uint8_t gate, att, key;              /* gate held; in its attack; the note it was given */
    int32_t off;                         /* frames to the gate's end; -1: held by a key */
    uint32_t age;
} voice_t;
#define NPOLY 4
static voice_t v202, vp[2][NPOLY];       /* the 202; the Juno's and the OB-X's */
static uint32_t agec;
static float lfo[3], pwl;                /* the LFOs of the 202, the Juno, the OB-X; the Juno's own for the pulse width */

static struct {
    float ph, ps, note, tgt, env, cap, amp, vca, s1, s2, s3, s4, fbh, last, hp, mf, mf2, dly, dr, fc;
    uint8_t gate, acc, key, slide, att;
    int32_t off;
} t3;

static struct { float e, p, pe, nz, a, b, c, d, lp, hp, vel, q[6]; int32_t t; } dr[4];
static uint8_t hat_open;
static struct {
    float frac, gain, env, vel, s1, s2, h1, h2, sh, shc, rate, shift, pt, dc, last, pit, vt, bpm;
    int32_t pos, a, b, l, off, rollc, el;    /* the playhead; the slice's start, end, loop; samples since it began */
    int32_t dir;
    uint8_t on, br, sl, mode, rev, walk, fi, fo;
} bk;
static int16_t bkc[2][BKB];              /* two blocks decoded: the playhead's and its neighbour */
static int32_t bkn[2] = {-1, -1};

static struct { int32_t rc, ri; uint8_t left; step_t s; } sq[NCH];   /* the repeats still to come */
static struct { int32_t t, len; uint8_t on; step_t s; } late[NCH];  /* a step with a shift, waiting */
static struct { uint8_t n[16], key[4], nk, cnt, i, live, on, vel; int32_t rc, left; } arp[NCH];
static float span[NCH];                  /* the last step's own pan */

/* notes from the keys and MIDI: one writer, one reader */
static volatile struct { uint8_t c, n, v; } nq[32];
static volatile uint32_t nqw, nqr;
void eng_note(int ch, int note, int vel)
{
    uint32_t w = nqw;
    if (w - nqr >= 32u || ch < 0 || ch >= NCH)
        return;
    nq[w & 31u].c = (uint8_t)ch;
    nq[w & 31u].n = (uint8_t)note;
    nq[w & 31u].v = (uint8_t)vel;
    nqw = w + 1u;
}

static void v_on(voice_t *v, int note, float vel, int32_t off, int legato)
{
    v->tgt = (float)note;
    v->key = (uint8_t)note;
    v->vel = vel;
    v->off = off;
    v->age = ++agec;
    if (!legato) {
        v->att = 1;
        v->pe = 1.0f;
    }
    v->gate = 1;
}

static void poly_on(int k, int note, float vel, int32_t off)
{
    int i, b = 0, n = eng.polymax < 2 ? 2 : eng.polymax > NPOLY ? NPOLY : eng.polymax;
    float best = -1.0f;
    for (i = 0; i < n; i++) {            /* a silent voice, else the one let go longest, else the oldest */
        voice_t *v = &vp[k][i];
        float s = v->gate && v->key == note ? 1e9f : v->amp < 0.0005f && !v->gate ? 1e8f : (float)(agec - v->age) + (v->gate ? 0.0f : 1e5f);
        if (s > best) {
            best = s;
            b = i;
        }
    }
    if (vp[k][b].amp < 0.0005f && !ep[C_OBX][18])
        vp[k][b].note = (float)note;
    v_on(&vp[k][b], note, vel, off, 0);
}

static const int16_t ST[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
    97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
    1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845,
    8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
static const int8_t IX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
INL int32_t bk_n(int b) { return b < NBREAKS ? BREAKS[b].n : usr.u[b - NBREAKS].n; }
int32_t eng_bk_n(int b) { return bk_n(b); }
static const char *const UNAME[NUSR] = {"USER 1", "USER 2", "USER 3", "USER 4"};
const char *eng_bk_name(int b) { return b < NBREAKS ? BREAKS[b].name : usr.u[b - NBREAKS].n ? usr.u[b - NBREAKS].name : UNAME[b - NBREAKS]; }
int eng_bk_beats(int b)
{
    const slice_t *w = &eng.s.sl[b][16];
    float len = (float)(w->en - w->st) * 4.0f / 22050.0f, n;
    if (eng.s.beats[b])
        return eng.s.beats[b];
    if (b < NBREAKS) {
        n = len * BREAKS[b].bpm * 0.016666667f + 0.5f;
        return n < 1.0f ? 1 : (int)n;
    }
    for (n = 1.0f; n < 64.0f && n * 60.0f < 78.0f * len; n *= 2.0f)   /* a player's own: 1, 2, 4.. beats at 78 BPM or more */
        ;
    return (int)n;
}
HOT void eng_block(int b, int k, int16_t *o)
{
    int32_t i, n = bk_n(b) - k * BKB, pred, idx, c, st, d;
    const uint8_t *p;
    if (k < 0 || n <= 0) {
        for (i = 0; i < BKB; i++)
            o[i] = 0;
        return;
    }
    if (b < NBREAKS) {
        p = BREAKS[b].data + k * (BKB / 2);
        pred = BREAKS[b].pred[k];
        idx = BREAKS[b].idx[k];
    } else {
        p = usr.blk[(usr.u[b - NBREAKS].at + k) % NUB];
        pred = (int16_t)(p[0] | p[1] << 8);
        idx = p[2] > 88 ? 88 : p[2];
        p += 3;
    }
    n = n > BKB ? BKB : n;
    for (i = 0; i < n; i++) {
        c = i & 1 ? p[i >> 1] >> 4 : p[i >> 1] & 15;
        st = ST[idx];
        d = st >> 3;
        if (c & 4)
            d += st;
        if (c & 2)
            d += st >> 1;
        if (c & 1)
            d += st >> 2;
        pred += c & 8 ? -d : d;
        pred = pred > 32767 ? 32767 : pred < -32768 ? -32768 : pred;
        idx += IX[c & 7];
        idx = idx < 0 ? 0 : idx > 88 ? 88 : idx;
        o[i] = (int16_t)pred;
    }
    for (; i < BKB; i++)
        o[i] = 0;
}
INL float bk_at(int32_t i)     /* the break's sample i */
{
    int32_t k = i >> 8, t = k & 1, tag = k | bk.br << 16;
    if (bkn[t] != tag) {
        eng_block(bk.br, k, bkc[t]);
        bkn[t] = tag;
    }
    return (float)bkc[t][i & (BKB - 1)];
}
static HOT void bk_go(int sl)                /* the playhead to the start of a slice */
{
    const slice_t *q = &eng.s.sl[bk.br][sl];
    int32_t n = bk_n(bk.br), skip;
    if (sl < 16)                         /* fewer slices than keys: they come again */
        q = &eng.s.sl[bk.br][sl % (eng.s.ns[bk.br] ? eng.s.ns[bk.br] : 16)];
    bk.sl = (uint8_t)sl;
    bk.a = q->st * 4;
    bk.b = q->en * 4;
    if (bk.b > n)
        bk.b = n;
    if (bk.a > bk.b - 64)
        bk.a = bk.b - 64;
    if (bk.a < 0)
        bk.a = 0;
    bk.l = q->lp * 4;
    if (bk.l < bk.a || bk.l > bk.b - 64)
        bk.l = bk.a;
    bk.mode = q->flag & 3;
    bk.rev = q->flag >> 2 & 1;
    bk.fi = q->fade & 15;
    bk.fo = q->fade >> 4;
    bk.pit = (float)q->pit;
    bk.gain = (float)q->vol * 0.015625f;
    skip = (int32_t)(PAR(C_BREAK, 8) * 0.9f * (float)(bk.b - bk.a));
    bk.dir = bk.rev ? -1 : 1;
    bk.pos = bk.rev ? bk.b - 1 - skip : bk.a + skip;
    bk.el = 0;
    bk.frac = 0.0f;
    bk.dc = bk.last;                     /* the step from the old sound to the new one, let down gently: no click */
    bk.last = 0.0f;
}
static void bk_on(int note, float vel, int32_t off)
{
    int sl = note < 36 ? 0 : note > 52 ? (note - 36) & 15 : note - 36;
    bk.br = ep[C_BREAK][0] % NBK;
    if (usr_busy || eng_bk_n(bk.br) < 256) {
        bk.on = 0;
        return;
    }
    if (!bk.on)
        bk.last = 0.0f;
    FAR(bk_go)(sl);
    {   /* the tempo between the whole loop's points: they hold a whole number of beats */
        const slice_t *w = &eng.s.sl[bk.br][16];
        bk.bpm = (float)eng_bk_beats(bk.br) * 60.0f * 22050.0f / ((float)(w->en - w->st) * 4.0f);
    }
    /* the whole loop, not repitched to the tempo: its slices keep time instead, each at its own pitch */
    bk.walk = sl == 16 && ep[C_BREAK][7] < 64 && !bk.rev;
    bk.vt = (float)bk.a;
    bk.vel = vel;
    bk.off = off;
    bk.on = 1;
    bk.env = 1.0f;
    bk.pt = 1.0f;
    bk.shift = 0.0f;
    bk.rollc = 0;
}

static float spstep;                     /* frames a step, unswung */
static int32_t scount;                   /* frames to the next step */

static void note_on(int c, int note, int veli, int32_t off, int slide)
{
    float vel = (float)veli * 0.007874016f;
    eng.hit[c]++;
    if (c <= C_HAT) {
        dr[c].t = 0;
        dr[c].vel = vel * vel * 0.8f + vel * 0.2f;
        dr[c].e = dr[c].pe = dr[c].nz = 1.0f;
        dr[c].d = (float)(note - 60 + eng.s.cs[c][A_TRANS] - 64);
        if (c == C_KICK || c == C_SNARE)
            dr[c].p = 0.0f;
        if (c == C_HAT)
            hat_open = off < 0 ? 0 : (float)off > spstep * 1.5f;
    } else if (c == C_BREAK) {
        bk_on(note, vel, off);
    } else if (c == C_303) {
        int leg = t3.gate && t3.slide;
        t3.tgt = (float)note;
        t3.key = (uint8_t)note;
        if (!leg) {
            t3.note = (float)note;
            t3.env = 1.0f;
            t3.vca = 1.0f;
            t3.att = 1;
        }
        t3.acc = veli >= 110;            /* (a slid note's accent counts too: only its envelope does not start again) */
        t3.gate = 1;
        t3.slide = (uint8_t)slide;
        t3.off = off;
    } else if (c == C_202) {
        int leg = v202.gate && v202.hp > 0.5f;
        if (!leg && !ep[C_202][18])
            v202.note = (float)note;
        v_on(&v202, note, vel, off, leg);
        v202.hp = (float)slide;          /* (the 202 has no high-pass: its field keeps the slide) */
    } else {
        poly_on(c - C_JUNO, note, vel, off);
    }
}
static void note_off(int c, int note)
{
    int i;
    if (c == C_BREAK && bk.off < 0 && ep[C_BREAK][2] < 127)
        bk.on = bk.on ? 2 : 0;
    if (c == C_303 && t3.key == note && t3.off < 0)
        t3.gate = 0;
    if (c == C_202 && v202.key == note && v202.off < 0)
        v202.gate = 0;
    if (c >= C_JUNO)
        for (i = 0; i < NPOLY; i++)
            if (vp[c - C_JUNO][i].key == note && vp[c - C_JUNO][i].off < 0)
                vp[c - C_JUNO][i].gate = 0;
}

static int tr_(int c, int note)          /* the channel's TRANS */
{
    note += eng.s.cs[c][A_TRANS] - 64;
    return note < 1 ? 1 : note > 126 ? 126 : note;
}
static int32_t arp_len(int c)            /* frames a note of the arpeggio */
{
    static const float RL[6] = {4.0f, 2.0f, 1.3333333f, 1.0f, 0.6666667f, 0.5f};     /* 1/4 1/8 1/8T 1/16 1/16T 1/32 */
    return (int32_t)(spstep * RL[eng.s.cs[c][A_RATE] % 6u]);
}
static void arp_fill(int c)              /* its keys, sorted, up through its octaves */
{
    int i, j, o, k = 0;
    for (i = 1; i < arp[c].nk; i++)
        for (j = i; j > 0 && arp[c].key[j - 1] > arp[c].key[j]; j--) {
            uint8_t t = arp[c].key[j];
            arp[c].key[j] = arp[c].key[j - 1];
            arp[c].key[j - 1] = t;
        }
    for (o = 0; o <= (eng.s.cs[c][A_RANGE] & 3); o++)
        for (i = 0; i < arp[c].nk; i++)
            if (arp[c].key[i] + 12 * o < 127)
                arp[c].n[k++] = (uint8_t)(arp[c].key[i] + 12 * o);
    arp[c].cnt = (uint8_t)k;
}
static void arp_tick(int c)
{
    int n = arp[c].cnt, m = eng.s.cs[c][A_ARP], i = arp[c].i, k;
    int32_t l = arp_len(c);
    if (!n)
        return;
    if (m == 1)
        k = i % n;
    else if (m == 2)
        k = n - 1 - i % n;
    else if (m == 3) {
        k = n > 1 ? i % (2 * n - 2) : 0;
        k = k < n ? k : 2 * n - 2 - k;
    } else {
        rs = rs * 1664525u + 1013904223u;
        k = (int)((rs >> 16) % (uint32_t)n);
    }
    arp[c].i++;
    if (arp[c].i >= 240)
        arp[c].i = 0;
    arp[c].rc += l;
    note_on(c, tr_(c, arp[c].n[k]), arp[c].vel, (int32_t)((float)l * (0.08f + 1.1f * (float)eng.s.cs[c][A_GATE] * 0.007874016f)), eng.s.cs[c][A_GATE] > 115);
}
static void fire(int c, const step_t *s, int32_t len)   /* a step's note, its chord, or the arpeggio they start */
{
    int slide = s->len >> 7, i;
    const int8_t *ch = CHORD[(s->mod & 15u) % NCHORD];
    int32_t p = s->ps >> 4;
    span[c] = (float)(p > 7 ? p - 16 : p) * 0.14f;
    if (c >= C_303 && eng.s.cs[c][A_ARP]) {
        arp[c].nk = 0;
        for (i = 0; i < 4; i++)
            if (ch[i] >= 0 && s->note + ch[i] < 127)
                arp[c].key[arp[c].nk++] = (uint8_t)(s->note + ch[i]);
        arp_fill(c);
        arp[c].i = 0;
        arp[c].rc = 0;
        arp[c].left = len;
        arp[c].live = 0;
        arp[c].on = 1;
        arp[c].vel = s->vel;
        arp_tick(c);
    } else if (c >= C_JUNO) {
        for (i = 0; i < 4; i++)
            if (ch[i] >= 0 && s->note + ch[i] < 127)
                note_on(c, tr_(c, s->note + ch[i]), s->vel, len, 0);
        eng.hit[c]++;
    } else {
        note_on(c, c >= C_303 ? tr_(c, s->note) : s->note, s->vel, len, slide);
    }
}
static void key_on(int c, int n, int v)  /* a note from the keys or MIDI */
{
    int i;
    span[c] = 0.0f;
    if (c < C_303 || !eng.s.cs[c][A_ARP]) {
        note_on(c, c >= C_303 ? tr_(c, n) : n, v, -1, 0);
        return;
    }
    if (!arp[c].on || !arp[c].live) {
        arp[c].nk = 0;
        arp[c].i = 0;
        arp[c].rc = 0;
    }
    for (i = 0; i < arp[c].nk; i++)
        if (arp[c].key[i] == n)
            return;
    if (arp[c].nk >= 4)
        return;
    arp[c].key[arp[c].nk++] = (uint8_t)n;
    arp[c].vel = (uint8_t)v;
    arp_fill(c);
    if (arp[c].nk == 1) {
        arp[c].on = arp[c].live = 1;
        arp_tick(c);
    }
}
static void key_off(int c, int n)
{
    int i, j;
    if (c >= C_303 && arp[c].on && arp[c].live) {
        for (i = j = 0; i < arp[c].nk; i++)
            if (arp[c].key[i] != n)
                arp[c].key[j++] = arp[c].key[i];
        arp[c].nk = (uint8_t)j;
        arp_fill(c);
        if (!j)
            arp[c].on = 0;
        return;
    }
    note_off(c, c >= C_303 ? tr_(c, n) : n);
}

int eng_songlen(void)
{
    int t, b, n = 0;
    for (t = 0; t < NTRK; t++)
        for (b = n; b < NSONG; b++)
            if (eng.s.song[t][b] != SONG_END)
                n = b + 1;
    return n;
}
int eng_at(int t, int bar, int *off)
{
    int b = bar, p;
    while (b > 0 && eng.s.song[t][b] == SONG_HOLD)
        b--;
    p = eng.s.song[t][b];
    if (p >= NPAT)
        return -1;
    *off = (bar - b) * 16 % (eng.s.plen[p] == 32 ? 32 : 16);
    return p;
}

static void launch(int c, const step_t *s, int32_t len)
{
    uint32_t n = 1u + (s->mod >> 4 & 3u);
    sq[c].left = 0;
    if (n > 1u) {
        sq[c].left = (uint8_t)(n - 1u);
        sq[c].ri = sq[c].rc = (int32_t)(spstep / (float)n);
        sq[c].s = *s;
        len = (int32_t)(spstep / (float)n * 0.7f);
    }
    fire(c, s, len);
}
static void play_pat(int pat, int at, int tick, int8_t *mo)      /* a pattern's step, all its channels */
{
    const pattern_t *p = &eng.p[pat];
    int c;
    for (c = 0; c < NCH; c++) {
        int lp = eng.s.cs[c][A_LOOP];
        step_t s = p->s[c][lp ? tick % lp : at];
        uint32_t ch = s.mod >> 6;
        float l;
        if (s.mx)
            mo[c] = s.mx;
        if (!s.note || eng.s.mute[c])
            continue;
        if (ch) {
            rs = rs * 1664525u + 1013904223u;
            if ((rs >> 28 & 3u) < ch)
                continue;
        }
        l = (float)(s.len & 63u ? s.len & 63u : 1u) * spstep;
        if (s.len & 128u)
            l += spstep * 0.25f;         /* into the next note: it finds the gate still up */
        else
            l -= spstep * (c == C_303 ? 0.45f : c == C_BREAK ? 0.0f : 0.12f);
        if (late[c].on) {                /* one still waiting: it goes now */
            late[c].on = 0;
            launch(c, &late[c].s, late[c].len);
        }
        if (s.ps & 15u) {
            late[c].on = 1;
            late[c].t = (int32_t)(spstep * (float)(s.ps & 15u) * 0.0625f);
            late[c].len = (int32_t)l;
            late[c].s = s;
        } else {
            launch(c, &s, (int32_t)l);
        }
    }
}
static int8_t mo_[NCH];
static void do_step(void)                /* the step eng.step, now */
{
    int c, t, o;
    for (c = 0; c < NCH; c++)
        mo_[c] = 0;
    if (eng.s.songmode && eng_songlen()) {
        int bs = eng.tick & 15;
        for (t = 0; t < NTRK; t++) {
            int p = eng_at(t, eng.songpos, &o), b = eng.songpos;
            if (p < 0 || eng.s.tmute[t])
                continue;
            while (b > 0 && eng.s.song[t][b] == SONG_HOLD)
                b--;
            play_pat(p, o + bs, (eng.songpos - b) * 16 + bs, mo_);
        }
    } else {
        play_pat(eng.cur, eng.step, eng.tick, mo_);
    }
}

static int32_t swung(int st)             /* the frames step st lasts */
{
    float sw = (float)eng.s.swing * 0.0033f * spstep;
    return (int32_t)(spstep + (st & 1 ? -sw : sw));
}
static float extn, extt;
static int extc;
static uint8_t extgo;
static float clkc;

static void song_show(void)              /* what the screen follows: the first track that plays here */
{
    int t, o, p;
    for (t = 0; t < NTRK; t++)
        if (!eng.s.tmute[t] && (p = eng_at(t, eng.songpos, &o)) >= 0) {
            eng.cur = (uint8_t)p;
            eng.step = (uint8_t)(o + (eng.tick & 15));
            return;
        }
    eng.step = (uint8_t)(eng.tick & 15);
}
static void start(void)
{
    eng.playing = 1;
    eng.songpos = eng.s.lb > eng.s.la ? eng.s.la : 0;
    eng.step = 0;
    eng.tick = 0;
    eng.cur = eng.s.pat % NPAT;
    if (eng.s.songmode && eng_songlen())
        song_show();
    scount = 0;
    clkc = 0.0f;
    extc = 0;
    extn = extt = 0.0f;
}
static void stop(void)
{
    int i;
    eng.playing = 0;
    for (i = 0; i < NCH; i++)
        sq[i].left = late[i].on = arp[i].on = 0;
    t3.gate = v202.gate = 0;
    bk.on = bk.on ? 2 : 0;
    for (i = 0; i < NPOLY; i++)
        vp[0][i].gate = vp[1][i].gate = 0;
}
void eng_ext(int m)
{
    if (m == 0xFA || m == 0xFB) {
        eng.ext = 1;
        eng.want_play = 1;
        start();
        extgo = 0;
    } else if (m == 0xFC) {
        if (eng.ext) {
            eng.want_play = 0;
            stop();
            eng.ext = 0;
        }
    } else if (m == 0xF8 && eng.ext) {
        extn += 1.0f;
        if (extn > 24.0f) {              /* the tempo, a beat at a time: for the gates, the delay and the breaks */
            float b = 60.0f * SRATE / extt;
            if (b >= 40.0f && b <= 240.0f)
                eng.s.bpm = (uint8_t)(b + 0.5f);
            extn = 1.0f;
            extt = 0.0f;
        }
        if (extc == 0)
            extgo++;
        extc = extc == 5 ? 0 : extc + 1;
    }
}

static void next_step(void)
{
    int n = eng.s.plen[eng.cur] == 32 ? 32 : 16, len;
    eng.tick++;
    if (eng.s.songmode && (len = eng_songlen()) != 0) {
        if (!(eng.tick & 15)) {          /* the next bar; at the end, or the loop's, back */
            int q = eng.songpos + 1, lo = 0, hi = len;
            if (eng.s.lb > eng.s.la) {
                lo = eng.s.la;
                hi = eng.s.lb;
            }
            if (q >= hi || q >= NSONG)
                q = lo;
            eng.songpos = (uint8_t)q;
        }
        song_show();
        return;
    }
    if (eng.step + 1 < n) {              /* (another pattern chosen comes at this one's end) */
        eng.step++;
        return;
    }
    eng.step = 0;
    if (eng.cur != eng.s.pat % NPAT) {
        eng.cur = eng.s.pat % NPAT;
        eng.tick = 0;
    }
}

static uint8_t begun;                    /* the first step after a start plays where it is */
static void sequencer(void)
{
    int c, go = 0;
    spstep = SRATE * 15.0f / (float)(eng.s.bpm < 40 ? 40 : eng.s.bpm);
    while (nqr != nqw) {
        uint32_t r = nqr & 31u;
        int ch = nq[r].c, n = nq[r].n, v = nq[r].v;
        nqr++;
        if (v)
            key_on(ch, n, v);
        else
            key_off(ch, n);
    }
    if (eng.want_play != eng.playing && !eng.ext) {
        if (eng.want_play) {
            start();
            begun = 0;
            eng.ev_start = 1;
        } else {
            stop();
            eng.ev_stop = 1;
        }
    }
    if (eng.playing) {
        if (eng.ext) {
            extt += CK;
            if (extgo) {
                extgo--;
                go = 1;
            }
        } else {
            clkc -= CK;
            if (clkc <= 0.0f) {
                clkc += spstep / 6.0f;
                eng.ev_clk++;
            }
            scount -= CK;
            go = scount <= 0;
        }
        if (go) {
            if (begun)
                next_step();
            begun = 1;
            scount += swung(eng.step);
            do_step();
        }
    } else {
        begun = 0;
    }
    for (c = 0; c < NCH; c++) {          /* shifted steps, arpeggios */
        if (late[c].on && (late[c].t -= CK) <= 0) {
            late[c].on = 0;
            launch(c, &late[c].s, late[c].len);
        }
        if (arp[c].on) {
            if (!eng.s.cs[c][A_ARP] || (!arp[c].live && (arp[c].left -= CK) <= 0))
                arp[c].on = 0;
            else if ((arp[c].rc -= CK) <= 0)
                arp_tick(c);
        }
    }
    for (c = 0; c < NCH; c++)            /* repeats */
        if (sq[c].left && (sq[c].rc -= CK) <= 0) {
            sq[c].left--;
            sq[c].rc += sq[c].ri;
            fire(c, &sq[c].s, sq[c].ri * 7 / 10);
        }
    /* gates that end */
    if (t3.off >= 0 && t3.gate && (t3.off -= CK) < 0)
        t3.gate = 0;
    if (v202.off >= 0 && v202.gate && (v202.off -= CK) < 0)
        v202.gate = 0;
    if (bk.on == 1 && bk.off >= 0 && (bk.off -= CK) < 0)
        bk.on = 2;
    for (c = 0; c < 2 * NPOLY; c++) {
        voice_t *v = &vp[c / NPOLY][c % NPOLY];
        if (v->off >= 0 && v->gate && (v->off -= CK) < 0)
            v->gate = 0;
    }
}

/* ---------------------------------------------------------------- drums --- */
INL void r_kick(float *o)
{
    float f = 46.0f * ex2(PAR(0, 0) * 1.6f - 0.8f + dr[0].d * 0.0833f), sw = PAR(0, 2), dec = coefms(40.0f + 700.0f * PAR(0, 1) * PAR(0, 1)),
          cl = PAR(0, 3), g = 1.0f + 9.0f * PAR(0, 4) * PAR(0, 4), tone = 0.08f + 0.9f * PAR(0, 5), sub = PAR(0, 6), e0 = dr[0].e, de,
          cp = coefms(9.0f + 26.0f * (1.0f - sw)), cn = coefms(2.2f), inc;
    int i;
    if (dr[0].e < 0.0004f)
        return;
    dr[0].e -= dr[0].e * dec;
    dr[0].pe -= dr[0].pe * cp;
    dr[0].nz -= dr[0].nz * cn;
    de = (dr[0].e - e0) / CK;
    inc = f * (1.0f + dr[0].pe * (1.0f + sw * 7.0f)) / SRATE;
    for (i = 0; i < CK; i++) {
        float s;
        dr[0].p = wrap(dr[0].p + inc);
        dr[0].q[0] = wrap(dr[0].q[0] + inc * 0.5f);
        s = sinp(dr[0].p) * e0 + dr[0].nz * cl * (0.55f * noise() + 0.5f);
        s = soft(s * g * dr[0].vel) * (1.0f / (1.0f + 0.05f * g));
        s += sub * 0.35f * sinp(dr[0].p) * e0 * dr[0].vel;
        dr[0].lp += tone * (s - dr[0].lp);
        o[i] = dr[0].lp * 0.95f;
        e0 += de;
    }
}
INL float svf_bp(float x, float *a, float *b, float g, float d, float r)   /* a band-pass: g, 1/(1+g(g+r)) */
{
    float h = (x - (r + g) * *a - *b) * d, bp = g * h + *a;
    *a = g * h + bp;
    *b = g * bp + (g * bp + *b);
    return bp;
}
INL void r_snare(float *o)
{
    float f = 178.0f * ex2(PAR(1, 0) * 1.6f - 0.8f + dr[1].d * 0.0833f), dt = coefms(28.0f + 170.0f * PAR(1, 1)), dn = coefms(30.0f + 330.0f * PAR(1, 1) * PAR(1, 1)),
          body = PAR(1, 2), w = PAR(1, 3), sn = PAR(1, 4), g = tang(3.1416f * (1500.0f + 6000.0f * PAR(1, 5)) / SRATE), r = 1.1f,
          d = 1.0f / (1.0f + g * (g + r)), dv = 1.0f + 5.0f * PAR(1, 6), inc;
    int i;
    if (dr[1].e < 0.0004f && dr[1].nz < 0.0004f)
        return;
    dr[1].e -= dr[1].e * dt;
    dr[1].nz -= dr[1].nz * dn;
    dr[1].pe -= dr[1].pe * coefms(5.0f);
    inc = f * (1.0f + dr[1].pe * 0.7f) / SRATE;
    for (i = 0; i < CK; i++) {
        float n = noise(), s;
        dr[1].p = wrap(dr[1].p + inc);
        dr[1].q[0] = wrap(dr[1].q[0] + inc * 1.83f);
        s = body * dr[1].e * (0.75f * sinp(dr[1].p) + 0.45f * sinp(dr[1].q[0]));
        s += w * dr[1].nz * 1.3f * svf_bp(n, &dr[1].a, &dr[1].b, g, d, r) + sn * dr[1].pe * n * 0.5f;
        o[i] = soft(s * dv * dr[1].vel) * 0.85f;
    }
}
INL void r_clap(float *o)
{
    float g = tang(3.1416f * (700.0f + 1500.0f * PAR(2, 0) + 14.0f * dr[2].d) / SRATE), r = 0.9f - 0.4f * PAR(2, 4), d = 1.0f / (1.0f + g * (g + r)),
          gap = 0.006f + 0.012f * PAR(2, 2), t = (float)dr[2].t / SRATE, e = 0.0f, dv = 1.0f + 5.0f * PAR(2, 6), hi = PAR(2, 4) * 0.4f;
    int i, k = (int)(t / gap);
    if (dr[2].vel < 0.001f)
        return;
    if (k < 3)
        e = ex2(-(t - (float)k * gap) * 420.0f);
    else
        dr[2].nz -= dr[2].nz * coefms(18.0f + 190.0f * PAR(2, 1) * PAR(2, 1) + 30.0f * PAR(2, 3));
    if (k >= 3) {
        e = dr[2].nz;
        if (e < 0.0004f)
            return;
    }
    for (i = 0; i < CK; i++) {
        float n = noise(), s = svf_bp(n, &dr[2].a, &dr[2].b, g, d, r) + hi * n;
        dr[2].lp += 0.08f * (e - dr[2].lp);
        o[i] = soft(s * dr[2].lp * dv * dr[2].vel * 1.5f) * 0.9f;
    }
    dr[2].t += CK;
}
INL void r_hat(float *o)
{
    static const float R[6] = {1.0f, 1.342f, 1.7f, 2.03f, 2.45f, 3.19f};
    float f = 320.0f * ex2(PAR(3, 0) * 2.0f - 1.0f + dr[3].d * 0.0833f) / SRATE, m = PAR(3, 3), dec, g = tang(3.1416f * (4000.0f + 7500.0f * PAR(3, 4)) / SRATE),
          r = 1.3f - 1.1f * PAR(3, 5), d = 1.0f / (1.0f + g * (g + r)), dv = 1.0f + 6.0f * PAR(3, 6), n0 = 1.0f - m * 0.75f;
    int i, k;
    if (dr[3].e < 0.0004f)
        return;
    dec = coefms(hat_open ? 60.0f + 600.0f * PAR(3, 2) : 8.0f + 120.0f * PAR(3, 1) * PAR(3, 1) + 12.0f * PAR(3, 1));
    dr[3].e -= dr[3].e * dec;
    for (i = 0; i < CK; i++) {
        float s = 0.0f, h;
        for (k = 0; k < 6; k++) {
            dr[3].q[k] = wrap(dr[3].q[k] + f * R[k]);
            s += dr[3].q[k] < 0.5f ? 0.3f : -0.3f;
        }
        s = m * s + n0 * noise();
        h = (s - (r + g) * dr[3].a - dr[3].b) * d;      /* the high-pass of an SVF */
        s = g * h + dr[3].a;
        dr[3].a = g * h + s;
        dr[3].b = g * s + (g * s + dr[3].b);
        o[i] = soft((h + s * 0.5f) * dr[3].e * dr[3].vel * dv * 1.6f) * 0.7f;
    }
}

/* ---------------------------------------------------------------- break --- */
INL void bk_step(void)                /* the playhead one sample on, by the slice's loop */
{
    bk.el++;
    bk.pos += bk.dir;
    if (bk.walk) {                       /* (the loop's slices in time: r_break moves it; past its slice, silence) */
        if (bk.pos >= bk.b)
            bk.pos = bk.b - 1;
        return;
    }
    switch (bk.mode) {
    case SM_LOOP:
        if (bk.dir > 0 && bk.pos >= bk.b) {
            bk.pos = bk.l;
            bk.dc += bk.last - bk_at(bk.pos);
        } else if (bk.dir < 0 && bk.pos < bk.l) {
            bk.pos = bk.b - 1;
            bk.dc += bk.last - bk_at(bk.pos);
        }
        break;
    case SM_PING:
        if (bk.dir > 0 && bk.pos >= bk.b) {
            bk.pos = bk.b - 1;
            bk.dir = -1;
        } else if (bk.dir < 0 && bk.pos < bk.l) {
            bk.pos = bk.l;
            bk.dir = 1;
        }
        break;
    case SM_THRU:
        if (bk.pos >= bk_n(bk.br))
            bk.pos = 0;
        if (bk.pos < 0)
            bk.pos = bk_n(bk.br) - 1;
        break;
    default:
        if (bk.pos >= bk.b || bk.pos < bk.a) {
            bk.pos = bk.pos >= bk.b ? bk.b - 1 : bk.a;
            bk.on = 0;
        }
        break;
    }
}
INL void r_break(float *o)
{
    const uint8_t *q = ep[C_BREAK];
    float ratio, g, r, d, hc, dv = 1.0f + 6.0f * PAR(4, 6) * PAR(4, 6), cr = PAR(4, 5), shr, mk, pn, gt = PAR(4, 2), fi, fo, sv;
    int32_t last = bk_n(bk.br) - 1;
    int i;
    if (usr_busy) {
        bk.on = 0;
        bkn[0] = bkn[1] = -1;
    }
    if (!bk.on && absf(bk.dc) < 1.0f && absf(bk.s2) < 1e-4f) {
        bk.dc = bk.last = 0.0f;
        eng.bkpos = -1;
        return;
    }
    ratio = ex2((((float)q[1] - 64.0f) * 0.5f + bk.pit + (float)eng.s.cs[C_BREAK][A_TRANS] - 64.0f) * 0.08333333f);
    if (q[7] >= 64)
        ratio *= (float)eng.s.bpm / bk.bpm;
    if (q[13]) {                                                  /* TAPE: each slice slows down as it plays */
        bk.shift += (1.0f - bk.shift) * coefms(900.0f - 800.0f * PAR(4, 13));
        ratio *= 1.0f - bk.shift * 0.95f;
    }
    bk.rate = clampf(ratio * 0.5f, 0.01f, 3.0f);
    if (q[2] < 127)
        bk.env -= bk.env * coefms(12.0f + 700.0f * gt * gt);
    if (bk.on == 2) {                                             /* let go: 1.5 ms */
        bk.env -= bk.env * coefms(1.5f);
        if (bk.env < 0.001f)
            bk.on = 0;
    }
    if (bk.walk && bk.on) {                                       /* the whole loop by its slices: the clock runs at the song's tempo, */
        const slice_t *z = eng.s.sl[bk.br];                       /* each slice starts when the clock gets to it */
        float was = bk.vt, e = (float)(eng.s.sl[bk.br][16].en * 4);
        int k;
        bk.vt += (float)CK * 0.5f * (float)eng.s.bpm / bk.bpm;
        for (k = 0; k < eng.s.ns[bk.br]; k++)
            if ((float)(z[k].st * 4) > was && (float)(z[k].st * 4) <= bk.vt && z[k].st >= eng.s.sl[bk.br][16].st) {
                bk.dc += bk.last;
                bk.pos = z[k].st * 4;
                bk.b = z[k].en * 4;
                bk.dc -= bk_at(bk.pos);
                bk.el = 100;
            }
        if (bk.vt >= e) {
            if (eng.s.sl[bk.br][16].flag & 3) {                   /* round again, on time */
                float over = bk.vt - e;
                float v = bk.dc + bk.last;
                bk_go(16);
                bk.dc = v;
                bk.vt = (float)bk.l + over;
                bk.pos = bk.l;
                if (z[0].st * 4 <= bk.l && z[0].en * 4 > bk.l)
                    bk.b = z[0].en * 4;
            } else {
                bk.on = 0;
            }
        } else if (was <= (float)bk.a && z[0].st * 4 <= bk.a && z[0].en * 4 > bk.a) {
            bk.b = z[0].en * 4;
        }
    }
    if (q[9] && bk.on) {                                          /* ROLL: the slice again and again, 1/8 .. 1/64 */
        static const float RL[4] = {2.0f, 1.0f, 0.5f, 0.25f};
        bk.rollc += CK;
        if ((float)bk.rollc >= spstep * RL[q[9] >> 5 & 3]) {
            bk.rollc = 0;
            bk_go(bk.sl);
        }
    }
    eng.bkpos = bk.on ? bk.pos : -1;
    bk.pt -= bk.pt * coefms(14.0f);
    pn = 1.0f + PAR(4, 11) * 1.6f * bk.pt;
    bk.shc = wrap(bk.shc + 0.35f * CK / SRATE);
    g = 60.0f * ex2(PAR(4, 3) * 8.2f) * ex2(PAR(4, 12) * 2.0f * sinp(bk.shc) - PAR(4, 12) * 1.5f);
    g = tang(3.1416f * clampf(g, 40.0f, 15000.0f) / SRATE);
    r = 1.5f - 1.4f * PAR(4, 4);
    d = 1.0f / (1.0f + g * (g + r));
    hc = 0.0008f + 0.12f * PAR(4, 10) * PAR(4, 10);
    shr = cr > 0.0f ? 1.0f - 0.9f * cr : 1.0f;
    mk = ex2(15.0f - 11.0f * cr);
    sv = (float)(bk.b - bk.a);
    fi = 1.0f / (bk.fi ? sv * (float)bk.fi * 0.0625f : 6.0f);     /* never none: 6 samples in, 48 out, against clicks */
    fo = 1.0f / (bk.fo ? sv * (float)bk.fo * 0.0625f : 48.0f);
    for (i = 0; i < CK; i++) {
        float s = 0.0f, h, bp;
        if (bk.on) {
            int32_t nx;
            float e;
            bk.frac += bk.rate;
            while (bk.frac >= 1.0f && bk.on) {
                bk.frac -= 1.0f;
                bk_step();
            }
            nx = bk.pos + bk.dir;
            nx = nx < 0 ? 0 : nx > last ? last : nx;
            s = bk_at(bk.pos);
            s += (bk_at(nx) - s) * bk.frac;
            e = (float)(bk.el + 1) * fi;
            if (e < 1.0f)
                s *= e;
            if (bk.mode == SM_OFF || bk.walk) {
                e = (float)(bk.dir > 0 ? bk.b - 1 - bk.pos : bk.pos - bk.a) * fo;
                if (e < 1.0f)
                    s *= e;
            }
            s *= bk.gain;
            bk.last = s;
        } else {
            bk.dc += bk.last;
            bk.last = 0.0f;
        }
        bk.dc *= 0.965f;
        s = (s + bk.dc) * 3.0517578e-5f;
        if (cr > 0.0f) {
            bk.sh += shr;
            if (bk.sh >= 1.0f) {
                bk.sh -= 1.0f;
                bk.h2 = (float)(int32_t)(s * mk) / mk;
            }
            s = bk.h2;
        }
        s = soft(s * dv * pn) * bk.env;
        bk.h1 += hc * (s - bk.h1);
        s -= bk.h1;
        h = (s - (r + g) * bk.s1 - bk.s2) * d;
        bp = g * h + bk.s1;
        bk.s1 = g * h + bp;
        s = g * bp + bk.s2;
        bk.s2 = g * bp + s;
        o[i] = s * bk.vel * 0.95f;
    }
}

/* the sample's editor: its markers */
static void sl_def(slice_t *q, int32_t st, int32_t en, int mode)
{
    q->st = q->lp = (uint16_t)st;
    q->en = (uint16_t)en;
    q->vol = 64;
    q->pit = 0;
    q->flag = (uint8_t)mode;
    q->fade = 0;
}
static void sl_ends(int b, const uint16_t *st, int n)    /* n slices, each to where the next begins; the rest repeat them */
{
    int i;
    n = n < 1 ? 1 : n > 16 ? 16 : n;
    eng.s.ns[b] = (uint8_t)n;
    for (i = 0; i < n; i++)
        sl_def(&eng.s.sl[b][i], st[i], i + 1 < n ? st[i + 1] : eng.s.sl[b][16].en, SM_OFF);
    for (; i < 16; i++)
        eng.s.sl[b][i] = eng.s.sl[b][i % n];
}
void eng_slice_reset(int b)
{
    int n = 1;
    sl_def(&eng.s.sl[b][16], 0, eng_bk_n(b) / 4, SM_LOOP);
    eng.s.beats[b] = 0;
    if (b >= NBREAKS) {
        if (eng_bk_n(b) >= 256)
            eng_slice_auto(b, 1);
        else
            sl_ends(b, &eng.s.sl[b][16].st, 1);
        return;
    }
    while (n < 16 && BREAKS[b].st[n] > BREAKS[b].st[n - 1])
        n++;
    sl_ends(b, BREAKS[b].st, n);
    if (n == 16 && BREAKS[b].st[15] < BREAKS[b].n / 4 * 9 / 16)     /* four bars, marked for the first two */
        eng.s.sl[b][15].en = (uint16_t)(BREAKS[b].st[15] + BREAKS[b].st[1]);
}
void eng_slice_grid(int b, int n)
{
    const slice_t *w = &eng.s.sl[b][16];
    uint16_t st[16];
    int i;
    for (i = 0; i < n; i++)
        st[i] = (uint16_t)(w->st + (w->en - w->st) * i / n);
    sl_ends(b, st, n);
}
static float lg2(float x)                /* log2, within 0.01 */
{
    fb_t b;
    float e;
    b.f = x < 1e-12f ? 1e-12f : x;
    e = (float)((b.i >> 23) - 127);
    b.i = (b.i & 0x7FFFFF) | 0x3F800000;
    return e + (b.f - 1.0f) * (1.4425449f - 0.7181452f * (b.f - 1.0f) + 0.2756f * (b.f - 1.0f) * (b.f - 1.0f));
}
/* The hit finder. The level of the sound's edges (its difference, so that a hat counts beside a kick) is followed in
 * hops of 3 ms, in octaves; a hit is where it jumps over all of the 12 ms before. The biggest jumps are taken, a jump
 * weighing more the louder it lands; none nearer to another than 45 ms; at most sixteen. */
#define NHOP 2400
int eng_slice_auto(int b, int sens)
{
    static int16_t t[BKB] ENG_POOL;
    static float lv[NHOP];
    static const float THR[3] = {2.4f, 1.3f, 0.7f};
    const slice_t *w = &eng.s.sl[b][16];
    int32_t a = w->st * 4, n = (w->en - w->st) * 4, hop = 64, i, k = -1, m = 0, c = 0, gap, cnt = 0;
    float e = 0.0f, prev = 0.0f, top = -40.0f, j1, j2;
    int16_t at[17];
    float wt[17];
    uint16_t st[16];
    while (n / hop > NHOP)
        hop *= 2;
    for (i = 0; i < n && m < NHOP; i++) {
        float x;
        if ((a + i) >> 8 != k) {
            k = (a + i) >> 8;
            FAR(eng_block)(b, k, t);
        }
        x = (float)t[(a + i) & (BKB - 1)] * 3.0517578e-5f;
        if (!i)
            prev = x;
        e += (x - prev) * (x - prev) + 0.003f * x * x;
        prev = x;
        if (++c == hop) {
            lv[m] = lg2(e);
            top = lv[m] > top ? lv[m] : top;
            m++;
            e = 0.0f;
            c = 0;
        }
    }
    for (i = 0; i < m; i++)              /* 30 dB under the loudest is silence */
        if (lv[i] < top - 10.0f)
            lv[i] = top - 10.0f;
    gap = 1000 / hop;
    for (i = 0; i < m; i++) {            /* the sixteen best so far, in order of place */
        float d = i ? 99.0f : 0.0f, up;
        for (c = 1; c <= 4 && i; c++) {  /* the jump: this hop and the next, over the loudest of the four before */
            up = i - c >= 0 ? lv[i - c] : top - 10.0f;
            j1 = lv[i] - up;
            j2 = (i + 1 < m ? lv[i + 1] : lv[i]) - up;
            j1 = j2 > j1 && lv[i] - up > 0.35f * (j2) ? j2 : j1;
            d = j1 < d ? j1 : d;
        }
        d *= 1.0f + 0.12f * (lv[i] - top);       /* (at 24 dB down a jump counts a tenth) */
        if (i && d < THR[sens < 0 ? 0 : sens > 2 ? 2 : sens])
            continue;
        if (!i)
            d = 1000.0f;                 /* the first slice is the loop's start */
        if (cnt && i - at[cnt - 1] < gap) {      /* too near the last: the bigger of the two */
            if (d <= wt[cnt - 1])
                continue;
            cnt--;
        }
        at[cnt] = (int16_t)i;
        wt[cnt++] = d;
        if (cnt > 16) {                  /* one too many: the least goes */
            int lo = 1;
            for (c = 2; c < cnt; c++)
                if (wt[c] < wt[lo])
                    lo = c;
            for (c = lo; c + 1 < cnt; c++) {
                at[c] = at[c + 1];
                wt[c] = wt[c + 1];
            }
            cnt--;
        }
    }
    for (i = 0; i < cnt; i++) {          /* a hair before the jump, so that no attack is cut */
        c = at[i] * hop - 40;
        st[i] = (uint16_t)(w->st + (c > 0 ? c / 4 : 0));
    }
    sl_ends(b, st, cnt);
    return cnt;
}

int eng_usr_free(void)
{
    int i, n = NUB;
    for (i = 0; i < NUSR; i++)
        n -= usr.u[i].nb;
    return n;
}
int eng_usr_begin(int u, int nb, int32_t n, const char *name)
{
    int i, j, k, z = 0;
    if (nb < 0 || nb > eng_usr_free() + usr.u[u].nb || n > nb * BKB || n < 0)
        return -1;
    usr_busy = 1;
    usr.u[u].n = usr.u[u].nb = 0;
    for (i = 0; i < NUSR; i++) {         /* the others moved down, the lowest first, so the room is in one piece at the end */
        int b = -1;
        for (j = 0; j < NUSR; j++)
            if (usr.u[j].nb && usr.u[j].at >= z && (b < 0 || usr.u[j].at < usr.u[b].at))
                b = j;
        if (b < 0)
            break;
        for (k = 0; k < usr.u[b].nb && usr.u[b].at != z; k++)
            for (j = 0; j < BKB / 2 + 3; j++)
                usr.blk[z + k][j] = usr.blk[usr.u[b].at + k][j];
        usr.u[b].at = (uint16_t)z;
        z += usr.u[b].nb;
    }
    usr.u[u].at = (uint16_t)z;
    usr.u[u].nb = (uint16_t)nb;
    usr.u[u].n = n;
    for (i = 0; i < 7 && name[i]; i++)
        usr.u[u].name[i] = name[i];
    usr.u[u].name[i] = 0;
    return 0;
}
void eng_usr_end(int u)
{
    eng_slice_reset(NBREAKS + u);
    usr_busy = 0;
}
void eng_slice_norm(int b)
{
    static int16_t t[BKB];
    int s;
    for (s = 0; s < 16; s++) {
        slice_t *q = &eng.s.sl[b][s];
        int32_t i, k = -1, pk = 1, v;
        for (i = q->st * 4; i < q->en * 4; i++) {
            if (i >> 8 != k) {
                k = i >> 8;
                FAR(eng_block)(b, k, t);
            }
            v = t[i & (BKB - 1)];
            v = v < 0 ? -v : v;
            pk = v > pk ? v : pk;
        }
        v = 64 * 30000 / pk;
        q->vol = (uint8_t)(v > 127 ? 127 : v);
    }
}
void eng_fix(void)
{
    int i, k;
    for (k = 0; k < NTRK; k++)
        for (i = 0; i < NSONG; i++)
            if (eng.s.song[k][i] >= NPAT && eng.s.song[k][i] != SONG_HOLD)
                eng.s.song[k][i] = SONG_END;
    if (eng.s.lb > NSONG || eng.s.la >= eng.s.lb)
        eng.s.la = eng.s.lb = 0;
    for (i = 0; i < NCH; i++) {
        uint8_t *q = eng.s.cs[i];
        q[A_ARP] = (uint8_t)(q[A_ARP] % NARP);
        q[A_RATE] = (uint8_t)(q[A_RATE] % 6);
        q[A_RANGE] &= 3;
        q[A_GATE] &= 127;
        q[A_LOOP] = q[A_LOOP] > NSTEP ? 0 : q[A_LOOP];
        q[A_TRANS] = q[A_TRANS] < 40 || q[A_TRANS] > 88 ? 64 : q[A_TRANS];
        q[A_MODTO] = q[A_MODTO] >= NP || !PAR_NAME[i][q[A_MODTO]] ? 3 : q[A_MODTO];
    }
    k = 0;
    for (i = 0; i < NUSR; i++) {         /* the samples' places: inside the room, and not over each other's sum */
        usr.u[i].name[7] = 0;
        k += usr.u[i].nb;
        if (usr.u[i].at + usr.u[i].nb > NUB || usr.u[i].n > usr.u[i].nb * BKB || usr.u[i].n < 0 || k > NUB) {
            k -= usr.u[i].nb;
            usr.u[i].nb = 0;
            usr.u[i].n = 0;
        }
    }
    for (i = 0; i < NBK; i++) {
        int n = eng_bk_n(i) / 4;
        if (eng.s.ns[i] < 1 || eng.s.ns[i] > 16 || eng.s.beats[i] > 64) {
            eng_slice_reset(i);
            continue;
        }
        for (k = 0; k < NSL && n; k++) {
            slice_t *q = &eng.s.sl[i][k];
            if (q->en > n || q->st + 16 > q->en) {
                eng_slice_reset(i);
                break;
            }
            if (q->lp < q->st || q->lp + 16 > q->en)
                q->lp = q->st;
            q->vol &= 127;
        }
    }
}

/* ------------------------------------------------------------------ 303 --- */
/* The filter is the 303's diode ladder: four RC stages that load each other, solved together each sample (trapezoidal,
 * a tridiagonal system), with the feedback through a high-pass as in the original's coupling capacitor and a tanh where
 * the first transistor pair saturates. It runs at twice the sample rate. With the input at u, the chain is
 *   x1' = w(u - 2 x1 + x2)   x2' = w(x1 - 2 x2 + x3)   x3' = w(x2 - 2 x3 + x4)   x4' = w(x3 - x4)
 * which oscillates at a feedback of 18.4, at 1.195 w. */
typedef struct { float g, a1, a2, a3, a4, d1, d2, d3, d4, A; } dio_t;
INL void dio_set(dio_t *c, float g)
{
    c->g = g;
    c->d4 = 1.0f / (1.0f + g);
    c->a4 = g * c->d4;
    c->d3 = 1.0f / (1.0f + 2.0f * g - g * c->a4);
    c->a3 = g * c->d3;
    c->d2 = 1.0f / (1.0f + 2.0f * g - g * c->a3);
    c->a2 = g * c->d2;
    c->d1 = 1.0f / (1.0f + 2.0f * g - g * c->a2);
    c->a1 = g * c->d1;
    c->A = c->a1 * c->a2 * c->a3 * c->a4;
}
INL float dio_run(const dio_t *c, float in, float k)
{
    float b4 = t3.s4 * c->d4, b3 = (t3.s3 + c->g * b4) * c->d3, b2 = (t3.s2 + c->g * b3) * c->d2, b1 = (t3.s1 + c->g * b2) * c->d1,
          B = ((b1 * c->a2 + b2) * c->a3 + b3) * c->a4 + b4, y, u, x1, x2, x3, x4;
    /* y = A u + B, u = in - k (y - its slow part): solved for y, then u through the tanh */
    y = (c->A * (in + k * t3.fbh) + B) / (1.0f + k * c->A);
    u = tanhq(in - k * (y - t3.fbh));
    x1 = c->a1 * u + b1;
    x2 = c->a2 * x1 + b2;
    x3 = c->a3 * x2 + b3;
    x4 = c->a4 * x3 + b4;
    t3.s1 = 2.0f * x1 - t3.s1;
    t3.s2 = 2.0f * x2 - t3.s2;
    t3.s3 = 2.0f * x3 - t3.s3;
    t3.s4 = 2.0f * x4 - t3.s4;
    t3.fbh += 0.0055f * (x4 - t3.fbh);       /* about 80 Hz */
    return x4;
}
INL void r_303(float *o)
{
    const int C = C_303;
    float acc = PAR(C, 1), cut = PAR(C, 3), res = PAR(C, 4), em = PAR(C, 5), fc, k, inc, a0, a1, da, atk, wv = PAR(C, 14), sub = PAR(C, 13),
          dg = PAR(C, 2), fm = PAR(C, 11), rng = PAR(C, 16), mu = PAR(C, 15), thin, sd = ep[C][17] >= 64 ? 0.25f : 0.5f, w, vol;
    dio_t c;
    int i, acct = t3.acc && acc > 0.0f;
    if (!t3.gate && t3.amp < 0.0002f) {
        t3.amp = 0.0f;
        t3.cap -= t3.cap * coefms(120.0f);
        return;
    }
    /* pitch: the slide is an RC, 60 ms on the original */
    t3.note += (t3.tgt - t3.note) * (t3.slide || t3.note != t3.tgt ? coefms(4.0f + 140.0f * PAR(C, 7) * PAR(C, 7)) : 1.0f);
    t3.dr += 0.002f * noise() - 0.0008f * t3.dr;
    inc = hz(t3.note + ((float)ep[C][0] - 64.0f) * 0.2f + t3.dr * PAR(C, 20) * 6.0f) / SRATE;
    /* the main envelope: DECAY, or ACDEC on an accent (fixed short on the original) */
    t3.env -= t3.env * coefms(acct ? 60.0f + 1400.0f * PAR(C, 8) * PAR(C, 8) : 90.0f + 1900.0f * PAR(C, 6) * PAR(C, 6));
    /* the accent's sweep: a capacitor charged by accented envelopes. It has not emptied when the next one comes, so accents in a row climb */
    {
        float t = acct ? t3.env * acc : 0.0f;
        t3.cap += (t - t3.cap) * coefms(t > t3.cap ? 12.0f + 40.0f * PAR(C, 9) : 60.0f + 420.0f * PAR(C, 9));
    }
    /* the amplifier: a fast attack (SOFT slows it, not on accents), a slow decay of its own, 8 ms to close */
    t3.vca -= t3.vca * coefms(200.0f + 4500.0f * PAR(C, 18) * PAR(C, 18));
    atk = coefms(acct ? 1.0f : 1.0f + 60.0f * PAR(C, 10) * PAR(C, 10));
    a0 = t3.amp;
    w = t3.gate ? t3.vca * (acct ? 0.72f + 0.6f * acc : 0.72f) : 0.0f;
    a1 = a0 + (w - a0) * (t3.gate ? atk : coefms(5.0f));
    da = (a1 - a0) / CK;
    t3.amp = a1;
    fc = 130.0f * ex2(cut * 5.1f - em * 0.8f + t3.env * (0.35f + em * 4.0f) * (acct ? 1.0f + 0.25f * acc : 1.0f) + t3.cap * 1.9f
                      + PAR(C, 12) * (t3.note - 40.0f) * 0.0833f);
    fc = clampf(fc, 40.0f, 16000.0f);
    t3.fc += (fc - t3.fc) * 0.6f;
    w = tang(3.14159f * t3.fc / (2.0f * SRATE)) * 0.837f;           /* so that CUT is where it rings */
    dio_set(&c, w);
    k = (res * (2.0f - res)) * (17.4f + rng * 5.5f);             /* 17.4: just short of ringing by itself; RANGE takes it past */
    vol = 2.5f + res * 1.8f;                                      /* the ladder's own loss as the resonance comes up, half given back */
    thin = 0.004f + 0.05f * PAR(C, 19) * PAR(C, 19);
    for (i = 0; i < CK; i++) {
        float x, y, s, m;
        t3.ph = wrap(t3.ph + inc);
        t3.ps = wrap(t3.ps + inc * sd);
        s = saw(t3.ph, inc);
        if (wv > 0.0f) {                     /* the original's square: made from the saw, soft on one side, not quite 50 % */
            float q = pulse(t3.ph, inc, 0.47f);
            q = q * 0.62f - 0.22f * s;
            s += wv * (q - s);
        }
        if (sub > 0.0f)
            s += sub * 0.8f * pulse(t3.ps, inc * sd, 0.5f);
        s *= 0.55f;
        if (fm > 0.0f)
            dio_set(&c, clampf(w * (1.0f + fm * 1.8f * t3.last), 0.0015f, 1.6f));
        x = 0.5f * (s + t3.dly);             /* twice the rate: the sample between, then this one */
        t3.dly = s;
        y = dio_run(&c, x, k);
        y = 0.5f * (y + dio_run(&c, s, k));
        t3.last = y;
        s = y * vol * a0;
        a0 += da;
        t3.hp += thin * (s - t3.hp);
        s -= t3.hp;
        if (dg > 0.0f) {                     /* DRIVE: an uneven clipper with gain, blended in */
            float gn = 1.0f + dg * dg * 16.0f;
            m = tanhq(s * gn + 0.12f * dg);
            s += (m * (0.62f - 0.12f * dg) - s) * (dg < 0.25f ? dg * 4.0f : 1.0f);
        }
        if (mu > 0.0f) {                     /* MUFFL: the top after the clipper, two poles */
            float mc = 0.9f - 0.83f * mu;
            t3.mf += mc * (s - t3.mf);
            t3.mf2 += mc * (t3.mf - t3.mf2);
            s = t3.mf2 * (1.0f + 0.4f * mu);
        }
        o[i] = soft(s * 0.95f) * 1.1f;
    }
}

/* ------------------------------------------------------ 202, Juno, OB-X --- */
static HOT float env_run(voice_t *v, float a, float d, float s, float r)   /* one ADSR: the amplifier's and the filter's */
{
    if (v->gate) {
        if (v->att) {
            v->e += (1.25f - v->e) * coefms(0.6f + 2600.0f * a * a * a);
            if (v->e >= 1.0f) {
                v->e = 1.0f;
                v->att = 0;
            }
        } else {
            v->e += (s - v->e) * coefms(14.0f + 3200.0f * d * d * d);
        }
    } else {
        v->e -= v->e * coefms(4.0f + 2600.0f * r * r * r);
        if (v->e < 0.0001f)
            v->e = 0.0f;
    }
    return v->e;
}
typedef struct { float g, G, G4, k, c; } lad_t;
INL void lad_set(lad_t *l, float fc, float res)
{
    l->g = tang(3.14159f * clampf(fc, 25.0f, 15500.0f) / SRATE);
    l->G = l->g / (1.0f + l->g);
    l->G4 = l->G * l->G * l->G * l->G;
    l->k = res * 4.15f;
    l->c = 1.0f / (1.0f + l->k * l->G4);
}
INL float lad(const lad_t *l, float *z, float x)   /* four OTA stages (IR3109, IR3R05), the first one saturating */
{
    float G = l->G, h = 1.0f - G, S = h * (z[3] + G * (z[2] + G * (z[1] + G * z[0]))), u, v, y;
    u = soft((x * (1.0f + 0.5f * l->k * 0.6f) - l->k * S) * l->c);
    v = (u - z[0]) * G; y = v + z[0]; z[0] = y + v;
    v = (y - z[1]) * G; y = v + z[1]; z[1] = y + v;
    v = (y - z[2]) * G; y = v + z[2]; z[2] = y + v;
    v = (y - z[3]) * G; y = v + z[3]; z[3] = y + v;
    return y;
}
static float lfo_run(int i, float rate)
{
    float t;
    lfo[i] = wrap(lfo[i] + 0.08f * ex2(rate * 8.0f) * CK / SRATE);
    t = lfo[i];
    return 4.0f * absf(t - 0.5f) - 1.0f;     /* a triangle */
}

INL void r_202(float *o)
{
    const int C = C_202;
    voice_t *v = &v202;
    float l = lfo_run(0, PAR(C, 14)), e, a0 = v->amp, da, inc, fc, pw, sw = PAR(C, 7), pu = PAR(C, 8), sb = PAR(C, 9), nz = PAR(C, 10),
          dg = 1.0f + 5.0f * PAR(C, 2) * PAR(C, 2), sd = ep[C][19] >= 64 ? 0.25f : 0.5f, gl = PAR(C, 18), em = PAR(C, 5);
    lad_t f;
    int i;
    if (!v->gate && v->amp < 0.0002f && v->e == 0.0f)
        return;
    e = env_run(v, PAR(C, 11), PAR(C, 6), PAR(C, 12), PAR(C, 13));
    v->note += (v->tgt - v->note) * (gl > 0.0f || v->hp > 0.5f || v->note != v->tgt ? coefms(2.0f + (gl > 0.0f ? 400.0f * gl * gl : 40.0f)) : 1.0f);
    v->amp = e * (0.35f + 0.65f * v->vel);
    da = (v->amp - a0) / CK;
    inc = hz(v->note + ((float)ep[C][0] - 64.0f) + l * PAR(C, 15) * PAR(C, 15) * 7.0f) / SRATE;
    if (inc > 0.4f)
        inc = 0.4f;
    pw = clampf(0.5f - 0.44f * absf(PAR(C, 1) * 2.0f - 1.0f) + 0.42f * l * PAR(C, 16), 0.05f, 0.95f);
    fc = 30.0f * ex2(PAR(C, 3) * 9.0f + e * em * 6.5f * (0.6f + 0.4f * v->vel) + l * PAR(C, 17) * 3.0f + PAR(C, 20) * (v->note - 48.0f) * 0.0833f);
    lad_set(&f, fc, PAR(C, 4) * 1.02f);
    for (i = 0; i < CK; i++) {
        float s = 0.0f;
        v->p1 = wrap(v->p1 + inc);
        v->ps = wrap(v->ps + inc * sd);
        if (sw > 0.0f)
            s += sw * saw(v->p1, inc);
        if (pu > 0.0f)
            s += pu * 0.8f * pulse(v->p1, inc, pw);
        if (sb > 0.0f)
            s += sb * 0.9f * pulse(v->ps, inc * sd, 0.5f);
        if (nz > 0.0f)
            s += nz * noise();
        s = lad(&f, v->z, s * 0.5f) * a0;
        a0 += da;
        o[i] = soft(s * dg * 1.6f);
    }
}

#define CHN 1024
static float cho[CHN];
static uint32_t chw;
static float chl, jhp;
INL void r_juno(float *ol, float *or_)    /* the Alpha Juno: a DCO whose saw is pulse-width modulated too, sub, noise, HPF, IR3R05, the chorus */
{
    const int C = C_JUNO;
    float l = lfo_run(1, PAR(C, 14)), sum[CK], sw = PAR(C, 7), pu = PAR(C, 8), sb = PAR(C, 9), nz = PAR(C, 10), hpc = 0.002f + 0.09f * PAR(C, 17) * PAR(C, 17),
          ch = PAR(C, 2), pwr = PAR(C, 18), pwm = PAR(C, 1), tune = (float)ep[C][0] - 64.0f, pw0;
    int i, j, any = 0;
    static float tail;
    for (i = 0; i < CK; i++)
        sum[i] = 0.0f;
    pwl = wrap(pwl + 0.15f * ex2(pwr * 6.5f) * CK / SRATE);
    pw0 = clampf(0.5f + 0.44f * pwm * (4.0f * absf(pwl - 0.5f) - 1.0f), 0.04f, 0.96f);
    for (j = 0; j < NPOLY; j++) {
        voice_t *v = &vp[0][j];
        float e, a0 = v->amp, da, inc, fc;
        lad_t f;
        if (!v->gate && v->amp < 0.0002f && v->e == 0.0f)
            continue;
        any = 1;
        e = env_run(v, PAR(C, 11), PAR(C, 6), PAR(C, 12), PAR(C, 13));
        v->note = v->tgt;
        v->pe -= v->pe * coefms(55.0f);
        v->amp = e * (0.4f + 0.6f * v->vel);
        da = (v->amp - a0) / CK;
        inc = hz(v->note + tune + l * PAR(C, 15) * PAR(C, 15) * 5.0f - v->pe * PAR(C, 19) * 14.0f) / SRATE;
        if (inc > 0.4f)
            inc = 0.4f;
        fc = 40.0f * ex2(PAR(C, 3) * 8.5f + e * PAR(C, 5) * 5.0f + l * PAR(C, 16) * 2.5f + PAR(C, 20) * (v->note - 60.0f) * 0.0833f);
        lad_set(&f, fc, PAR(C, 4) * 0.98f);
        for (i = 0; i < CK; i++) {
            float s = 0.0f, q;
            v->p1 = wrap(v->p1 + inc);
            v->ps = wrap(v->ps + inc * 0.5f);
            if (sw > 0.0f) {
                q = wrap(v->p1 + pw0);
                s += sw * 0.7f * (saw(v->p1, inc) + pwm * saw(q, inc));
            }
            if (pu > 0.0f)
                s += pu * 0.6f * pulse(v->p1, inc, pw0);
            if (sb > 0.0f)
                s += sb * 0.8f * pulse(v->ps, inc * 0.5f, 0.5f);
            if (nz > 0.0f)
                s += nz * 0.7f * noise();
            sum[i] += lad(&f, v->z, s * 0.5f) * a0;
            a0 += da;
        }
    }
    if (any)
        tail = 1.0f;
    if (tail < 0.01f)
        return;
    tail *= 0.96f;
    chl = wrap(chl + (0.35f + 0.5f * ch) * CK / SRATE);
    {
        float t = 4.0f * absf(chl - 0.5f) - 1.0f, d1 = 150.0f + 85.0f * t, d2 = 150.0f - 85.0f * t, w = ch * 0.85f;
        static float o1 = 150.0f, o2 = 150.0f;
        float s1 = (d1 - o1) / CK, s2 = (d2 - o2) / CK;
        for (i = 0; i < CK; i++) {
            float s = soft(sum[i] * 2.1f), a, b, fr;
            uint32_t k;
            jhp += hpc * (s - jhp);
            s -= jhp;
            cho[chw & (CHN - 1u)] = s;
            o1 += s1;
            o2 += s2;
            k = (uint32_t)o1;
            fr = o1 - (float)k;
            a = cho[(chw - k) & (CHN - 1u)];
            a += (cho[(chw - k - 1u) & (CHN - 1u)] - a) * fr;
            k = (uint32_t)o2;
            fr = o2 - (float)k;
            b = cho[(chw - k) & (CHN - 1u)];
            b += (cho[(chw - k - 1u) & (CHN - 1u)] - b) * fr;
            chw++;
            ol[i] = s * (1.0f - 0.3f * w) + a * w;
            or_[i] = s * (1.0f - 0.3f * w) + b * w;
        }
    }
}

INL void r_obx(float *ol, float *or_)     /* the OB-X: two VCOs a voice, cross modulation, the two-pole filter, the voices spread and none quite in tune */
{
    const int C = C_OBX;
    static const float DT[NPOLY] = {-0.045f, 0.03f, 0.06f, -0.02f}, PN[NPOLY] = {-0.8f, 0.7f, -0.35f, 0.4f};
    float l = lfo_run(2, PAR(C, 14)), v1 = PAR(C, 7), v2 = PAR(C, 8), sh = PAR(C, 9), nz = PAR(C, 10), xm = PAR(C, 2), tune = (float)ep[C][0] - 64.0f,
          gl = PAR(C, 18), sp = PAR(C, 19), md = PAR(C, 20), det = PAR(C, 1) * PAR(C, 1) * 0.6f, o2 = (float)(ep[C][17] * 25 / 128),
          r = 1.7f - 1.62f * PAR(C, 4), lpg = md < 0.5f ? 1.0f : 2.0f - 2.0f * md, hpg = md < 0.5f ? 2.0f * md : 1.0f;
    int i, j;
    for (j = 0; j < NPOLY; j++) {
        voice_t *v = &vp[1][j];
        float e, a0 = v->amp, da, i1, i2, fc, g, d, pl = 0.5f - 0.5f * PN[j] * sp, pr = 0.5f + 0.5f * PN[j] * sp;
        if (!v->gate && v->amp < 0.0002f && v->e == 0.0f)
            continue;
        e = env_run(v, PAR(C, 11), PAR(C, 6), PAR(C, 12), PAR(C, 13));
        v->note += (v->tgt - v->note) * (gl > 0.0f ? coefms(2.0f + 500.0f * gl * gl) : 1.0f);
        v->drift += 0.001f * noise() - 0.0005f * v->drift;
        v->amp = e * (0.4f + 0.6f * v->vel);
        da = (v->amp - a0) / CK;
        i1 = v->note + tune + l * PAR(C, 15) * PAR(C, 15) * 5.0f + DT[j] + v->drift;
        i2 = hz(i1 + det + o2 + 0.02f) / SRATE;
        i1 = hz(i1) / SRATE;
        if (i1 > 0.35f)
            i1 = 0.35f;
        if (i2 > 0.35f)
            i2 = 0.35f;
        fc = 40.0f * ex2(PAR(C, 3) * 8.5f + e * PAR(C, 5) * 5.5f + l * PAR(C, 16) * 2.5f + (v->note - 60.0f) * 0.035f + DT[j]);
        g = tang(3.14159f * clampf(fc, 30.0f, 15000.0f) / SRATE);
        d = 1.0f / (1.0f + g * (g + r));
        for (i = 0; i < CK; i++) {
            float a, b, s, h, bp, lp, ph;
            v->p2 = wrap(v->p2 + i2);
            b = saw(v->p2, i2);
            ph = i1 * (1.0f + xm * xm * 2.2f * b);
            v->p1 += ph;
            if (v->p1 >= 1.0f)
                v->p1 -= 1.0f;
            else if (v->p1 < 0.0f)
                v->p1 += 1.0f;
            a = saw(v->p1, i1);
            if (sh > 0.0f) {
                a += sh * (pulse(v->p1, i1, 0.36f) * 0.8f - a);
                b += sh * (pulse(v->p2, i2, 0.42f) * 0.8f - b);
            }
            s = (v1 * a + v2 * b) * 0.4f + (nz > 0.0f ? nz * 0.6f * noise() : 0.0f);
            h = (s - (r + g) * v->z[0] - v->z[1]) * d;
            bp = soft(g * h + v->z[0]);
            v->z[0] = g * h + bp;
            lp = g * bp + v->z[1];
            v->z[1] = g * bp + lp;
            s = (lpg * lp + hpg * h) * a0 * 2.6f;
            a0 += da;
            ol[i] += s * pl;
            or_[i] += s * pr;
        }
    }
}

/* ---------------------------------------------------- the mixer, effects --- */
#define DN 16384u                        /* the delay, half the rate: 0.74 s */
#define RN 32768u                        /* BEAT's memory: 0.74 s */
static int16_t dbuf[DN][2] ENG_POOL;
static int16_t ring[RN][2] ENG_POOL;
#define R0 1031
#define R1 1327
#define R2 1523
#define R3 1871
static float rv[R0 + R1 + R2 + R3], ra[347];     /* (in .bss: the pool has the platform's canvas in it as well) */
static uint32_t dw, rw;
static int ri[4], rai;
static float rlp[4], dlp[2], dhp[2], dol[2], dnl[2], rol[2], rnl[2], dt_now;
static float duck, comp, mf[4], cr_h[2], cr_c, bt0;
static float vols[NCH][2];
static uint32_t bstart;
static uint8_t bmode;
static int32_t bpos;

INL int16_t s16(float x) { x *= 16000.0f; return (int16_t)(x > 32767.0f ? 32767.0f : x < -32768.0f ? -32768.0f : x); }

INL void half_fx(float dl, float dr_, float rin)   /* the delay and the room, one of their samples (22,050 Hz) */
{
    float fb = FXP(X_DFB) * 0.97f, tc = 0.12f + 0.85f * FXP(X_DTONE), sp = FXP(X_SPREAD), l, r, w = 0.0f, y[4], g, dm = 0.75f - 0.6f * FXP(X_RTONE), x;
    static const int L[4] = {R0, R1, R2, R3}, O[4] = {0, R0, R0 + R1, R0 + R1 + R2};
    uint32_t k = (uint32_t)dt_now;
    int j;
    l = (float)dbuf[(dw - k) & (DN - 1u)][0] * 6.25e-5f;
    r = (float)dbuf[(dw - k) & (DN - 1u)][1] * 6.25e-5f;
    dlp[0] += tc * (l - dlp[0]);
    dlp[1] += tc * (r - dlp[1]);
    dhp[0] += 0.02f * (dlp[0] - dhp[0]);
    dhp[1] += 0.02f * (dlp[1] - dhp[1]);
    l = dlp[0] - dhp[0];
    r = dlp[1] - dhp[1];
    x = 0.5f * (dl + dr_);                   /* SPRED: from two straight delays to one that bounces */
    dbuf[dw & (DN - 1u)][0] = s16(soft(dl + sp * (2.0f * x - dl) + fb * (l + sp * (r - l))));
    dbuf[dw & (DN - 1u)][1] = s16(soft(dr_ - sp * dr_ + fb * (r + sp * (l - r))));
    dw++;
    dol[0] = dnl[0]; dol[1] = dnl[1];
    dnl[0] = l; dnl[1] = r;
    /* the room: an all-pass into four delays that feed each other */
    g = ra[rai];
    x = rin + 0.55f * g;
    ra[rai] = x;
    x = g - 0.55f * x;
    if (++rai >= 347)
        rai = 0;
    for (j = 0; j < 4; j++) {
        y[j] = rv[O[j] + ri[j]];
        rlp[j] += dm * (y[j] - rlp[j]);
        w += rlp[j];
    }
    g = 0.55f + 0.43f * FXP(X_RSIZE);
    for (j = 0; j < 4; j++) {
        rv[O[j] + ri[j]] = x + g * (rlp[j] - 0.5f * w) + 1e-12f;
        if (++ri[j] >= L[j])
            ri[j] = 0;
    }
    rol[0] = rnl[0]; rol[1] = rnl[1];
    rnl[0] = (y[0] + y[2]) * 0.5f;
    rnl[1] = (y[1] - y[3]) * 0.5f;
}

static HOT void sound(float *L, float *R)
{
    static float bus[NCH][CK], js[CK], os[CK], ml[CK], mr[CK];   /* (static: the interrupt's stack is small) */
    float pump = FXP(X_PUMP), dtgt;
    int c, i, md;
    for (c = 0; c < NCH; c++) {
        const uint8_t *k = eng.s.par[c];
        for (i = 0; i < NP; i++)
            ep[c][i] = k[i];
        if (mo_[c] && eng.playing) {
            int m = eng.s.cs[c][A_MODTO], v;
            m = m < NP ? m : 3;
            v = ep[c][m] + mo_[c];
            ep[c][m] = (uint8_t)(v < 0 ? 0 : v > 127 ? 127 : v);
        }
    }
    for (c = 0; c < NCH; c++)
        for (i = 0; i < CK; i++)
            bus[c][i] = 0.0f;
    for (i = 0; i < CK; i++)
        js[i] = os[i] = ml[i] = mr[i] = 0.0f;
    r_kick(bus[C_KICK]);
    r_snare(bus[C_SNARE]);
    r_clap(bus[C_CLAP]);
    r_hat(bus[C_HAT]);
    r_break(bus[C_BREAK]);
    r_303(bus[C_303]);
    r_202(bus[C_202]);
    r_juno(bus[C_JUNO], js);
    r_obx(bus[C_OBX], os);
    /* PUMP: the kick ducks all but the drums */
    {
        static uint8_t kh;
        if (kh != eng.hit[C_KICK]) {
            kh = eng.hit[C_KICK];
            duck = 1.0f;
        }
        duck -= duck * coefms(spstep * 1.6f / 44.1f);
    }
    dtgt = spstep * 0.5f * (float)(1 + (eng.s.fx[X_DTIME] * 8 >> 7));   /* 1..8 sixteenths */
    while (dtgt > (float)(DN - 2u))
        dtgt *= 0.5f;
    dt_now += (dtgt - dt_now) * 0.004f;
    if (absf(dtgt - dt_now) < 0.5f || dt_now < 1.0f)
        dt_now = dtgt;
    {
        float dl[CK], dr2[CK], rs2[CK];
        for (i = 0; i < CK; i++)
            dl[i] = dr2[i] = rs2[i] = 0.0f;
        for (c = 0; c < NCH; c++) {
            const uint8_t *m = eng.s.mix[c];
            const float *a = bus[c], *b = c == C_JUNO ? js : c == C_OBX ? os : bus[c];
            float v = (float)m[M_VOL] * 0.007874016f, p = ((float)m[M_PAN] - 64.0f) * 0.015625f, tl, tr, ds, rr, ql, qr;
            p = clampf(p + span[c], -1.0f, 1.0f);
            v = eng.s.mute[c] && !eng.playing ? v * v : eng.s.mute[c] ? 0.0f : v * v;
            if (c > C_HAT)
                v *= 1.0f - pump * duck * 0.92f;
            tl = v * (p > 0.0f ? 1.0f - p : 1.0f);
            tr = v * (p < 0.0f ? 1.0f + p : 1.0f);
            ds = (float)m[M_DLY] * 0.007874016f;
            rr = (float)m[M_REV] * 0.007874016f;
            ds *= ds;
            rr *= rr;
            ql = (tl - vols[c][0]) / CK;
            qr = (tr - vols[c][1]) / CK;
            for (i = 0; i < CK; i++) {
                float x, y;
                vols[c][0] += ql;
                vols[c][1] += qr;
                x = a[i] * vols[c][0];
                y = b[i] * vols[c][1];
                ml[i] += x;
                mr[i] += y;
                dl[i] += x * ds;
                dr2[i] += y * ds;
                rs2[i] += (x + y) * rr;
            }
        }
        for (i = 0; i < CK; i += 2) {
            half_fx(0.5f * (dl[i] + dl[i + 1]), 0.5f * (dr2[i] + dr2[i + 1]), 0.22f * (rs2[i] + rs2[i + 1]));
            ml[i] += 0.5f * (dol[0] + dnl[0] + rol[0] + rnl[0]);
            mr[i] += 0.5f * (dol[1] + dnl[1] + rol[1] + rnl[1]);
            ml[i + 1] += dnl[0] + rnl[0];
            mr[i + 1] += dnl[1] + rnl[1];
        }
    }
    /* the master filter: below the middle a low-pass, above it a high-pass */
    {
        float x = FXP(X_FILT) * 2.0f - 1.008f, r = 1.4f - 1.25f * FXP(X_FRES), g, d;
        int hp = x > 0.0f;
        if (absf(x) > 0.03f) {
            g = hp ? 25.0f * ex2(x * 8.3f) : 15000.0f * ex2(x * 8.0f);
            g = tang(3.14159f * clampf(g, 25.0f, 15000.0f) / SRATE);
            d = 1.0f / (1.0f + g * (g + r));
            for (i = 0; i < CK; i++) {
                float h, b;
                h = (ml[i] - (r + g) * mf[0] - mf[1]) * d; b = g * h + mf[0]; mf[0] = g * h + b;
                ml[i] = g * b + mf[1]; mf[1] = g * b + ml[i];
                if (hp) ml[i] = h;
                h = (mr[i] - (r + g) * mf[2] - mf[3]) * d; b = g * h + mf[2]; mf[2] = g * h + b;
                mr[i] = g * b + mf[3]; mf[3] = g * b + mr[i];
                if (hp) mr[i] = h;
            }
        }
    }
    /* BEAT: repeats, half speed, reverse, gates, on the beat */
    md = eng.beat_hold ? eng.beat_hold : eng.s.fx[X_BEAT] * NBEAT / 128;
    if (md != bmode) {
        bmode = (uint8_t)md;
        bstart = rw;
        bpos = 0;
        bt0 = 1.0f;
    }
    {
        int32_t beat = (int32_t)(spstep * 4.0f), len = beat, k;
        if (md >= 1 && md <= 4)
            len = beat >> (md - 1);
        while (len > (int32_t)RN / 2 - 64)
            len >>= 1;
        for (i = 0; i < CK; i++) {
            float x = ml[i], y = mr[i];
            uint32_t q;
            ring[rw & (RN - 1u)][0] = s16(x * 0.7f);
            ring[rw & (RN - 1u)][1] = s16(y * 0.7f);
            if (md >= 1 && md <= 6) {
                float e;
                k = bpos;
                if (md <= 4) {               /* the first round is heard as it is recorded, then it comes again */
                    if (bpos < len)
                        q = rw;
                    else
                        q = bstart + (uint32_t)(bpos % len);
                    k = bpos % len;
                } else if (md == 5) {        /* two beats' time, a beat's sound */
                    k = bpos % (2 * len);
                    if (k == 0)
                        bstart = rw;
                    q = bstart + (uint32_t)(k >> 1);
                    k = k >= 2 * len - 64 ? k - len : k;
                } else {
                    k = bpos % len;
                    if (k == 0)
                        bstart = rw;
                    q = bstart - 1u - (uint32_t)k;
                }
                e = k < 64 ? (float)k * 0.015625f : k > len - 64 ? (float)(len - k) * 0.015625f : 1.0f;
                if (md <= 4 && bpos < len - 64)
                    e = 1.0f;
                x = (float)ring[q & (RN - 1u)][0] * 8.92857e-5f * e;
                y = (float)ring[q & (RN - 1u)][1] * 8.92857e-5f * e;
                /* (the memory must outlast the hold: it is written again only every RN frames, so repeats copy themselves on) */
                if (md <= 4 && bpos >= len) {
                    ring[rw & (RN - 1u)][0] = ring[q & (RN - 1u)][0];
                    ring[rw & (RN - 1u)][1] = ring[q & (RN - 1u)][1];
                    if (bpos % len == len - 1)
                        bstart = rw + 1u - (uint32_t)len;
                }
                bpos++;
            } else if (md >= 7) {
                int32_t gl = md == 7 ? (int32_t)(spstep * 2.0f) : (int32_t)spstep;
                float on = bpos % gl < gl / 2 ? 1.0f : 0.0f;
                bt0 += (on - bt0) * 0.02f;
                x *= bt0;
                y *= bt0;
                bpos++;
            }
            rw++;
            ml[i] = x;
            mr[i] = y;
        }
    }
    /* CRUSH, DRIVE, WIDTH, LIMIT */
    {
        float cr = FXP(X_CRUSH), dg = FXP(X_DRIVE), lim = FXP(X_LIMIT), wd = FXP(X_WIDTH) * 2.0f, pk = 0.0f, th = 1.0f - 0.7f * lim, gn, lv = eng.lev,
              q = ex2(14.0f - 10.0f * cr), sr = 1.0f - 0.93f * cr;
        dg = 1.0f + dg * dg * 7.0f;
        for (i = 0; i < CK; i++) {
            float x = ml[i] * 0.62f, y = mr[i] * 0.62f, m, s;
            if (cr > 0.0f) {
                cr_c += sr;
                if (cr_c >= 1.0f) {
                    cr_c -= 1.0f;
                    cr_h[0] = (float)(int32_t)(x * q) / q;
                    cr_h[1] = (float)(int32_t)(y * q) / q;
                }
                x = cr_h[0];
                y = cr_h[1];
            }
            if (dg > 1.0f) {
                x = soft(x * dg) * (1.1f / (1.0f + 0.12f * (dg - 1.0f)));
                y = soft(y * dg) * (1.1f / (1.0f + 0.12f * (dg - 1.0f)));
            }
            m = 0.5f * (x + y);
            s = 0.5f * (x - y) * wd;
            x = m + s;
            y = m - s;
            ml[i] = x;
            mr[i] = y;
            x = absf(x);
            y = absf(y);
            pk = x > pk ? x : pk;
            pk = y > pk ? y : pk;
        }
        comp += (pk - comp) * (pk > comp ? 0.35f : 0.004f);
        gn = comp > th ? th / comp : 1.0f;
        gn *= 1.0f + 1.1f * lim;                 /* made up again */
        {
            static float g0 = 1.0f;
            float dgn = (gn - g0) / CK;
            for (i = 0; i < CK; i++) {
                g0 += dgn;
                L[i] = soft(ml[i] * g0);
                R[i] = soft(mr[i] * g0);
            }
        }
        eng.lev = pk > lv ? pk : lv * 0.996f;
    }
}

void eng_process(float *L, float *R)
{
    sequencer();
    FAR(sound)(L, R);
}

/* ----------------------------------------------------------------- song --- */
static void put(int p, int c, int st, int note, int vel, int len, int mod)
{
    step_t *s = &eng.p[p].s[c][st];
    s->note = (uint8_t)note;
    s->vel = (uint8_t)vel;
    s->len = (uint8_t)len;
    s->mod = (uint8_t)mod;
    s->ps = 0;
    s->mx = 0;
}
static void drum(int p, int c, const char *s)        /* x a hit, X loud, o long, r twice */
{
    int i;
    for (i = 0; s[i]; i++)
        if (s[i] != '.')
            put(p, c, i, 60, s[i] == 'X' ? 120 : s[i] == '-' ? 60 : 96, s[i] == 'o' ? 2 : 1, s[i] == 'r' ? 16 : 0);
}
static void acid(int p, const char *n, const char *f)    /* n: a..z semitones over C2, f: - plain, A accent, S slide, B both */
{
    int i;
    for (i = 0; n[i]; i++)
        if (n[i] != '.')
            put(p, C_303, i, 36 + n[i] - 'a', f[i] == 'A' || f[i] == 'B' ? 122 : 90, f[i] == 'S' || f[i] == 'B' ? 129 : 1, 0);
}
static void bass(int p, const char *n, int len)
{
    int i;
    for (i = 0; n[i]; i++)
        if (n[i] != '.')
            put(p, C_202, i, 33 + n[i] - 'a', 100, len, 0);
}
static void loop(int p, const char *s)               /* slices 0-9 a-f */
{
    int i;
    for (i = 0; s[i]; i++)
        if (s[i] != '.')
            put(p, C_BREAK, i, 36 + (s[i] >= 'a' ? s[i] - 'a' + 10 : s[i] - '0'), 105, 2, 0);
}
void eng_demo(void)
{
    int i, c;
    uint8_t *z = (uint8_t *)eng.p;
    for (i = 0; i < (int)sizeof eng.p; i++)
        z[i] = 0;
    for (i = 0; i < NPAT; i++)
        eng.s.plen[i] = 32;
    for (c = 0; c < NCH; c++) {
        static const uint8_t V[NCH] = {112, 92, 86, 74, 98, 92, 92, 74, 74}, D[NCH] = {0, 0, 20, 16, 0, 56, 0, 50, 46}, Q[NCH] = {0, 24, 40, 10, 14, 14, 0, 56, 60};
        eng_preset(c, 0);
        eng.s.mix[c][M_VOL] = V[c];
        eng.s.mix[c][M_PAN] = 64;
        eng.s.mix[c][M_DLY] = D[c];
        eng.s.mix[c][M_REV] = Q[c];
        eng.s.mute[c] = 0;
    }
    {
        static const uint8_t X[NFX] = {40, 60, 70, 80, 50, 50, 0, 0, 64, 20, 0, 40, 64, 100};
        for (i = 0; i < NFX; i++)
            eng.s.fx[i] = X[i];
    }
    eng_preset(C_303, 2);
    eng.s.bpm = 137;
    eng.s.swing = 0;
    eng.s.songmode = 0;
    eng.s.pat = 0;
    for (c = 0; c < NTRK; c++)
        for (i = 0; i < NSONG; i++)
            eng.s.song[c][i] = SONG_END;
    for (i = 0; i < 24; i++) {                                       /* six patterns of two bars, each twice */
        eng.s.song[0][i] = i & 1 ? SONG_HOLD : (uint8_t)(i / 4);
        if (i >= 8 && i < 20)                                        /* and over the middle of it the arpeggio */
            eng.s.song[1][i] = i & 1 ? SONG_HOLD : 6;
    }
    for (i = 0; i < NTRK; i++)
        eng.s.tmute[i] = 0;
    eng.s.la = eng.s.lb = 0;
    for (c = 0; c < NCH; c++) {
        static const uint8_t K[NCS] = {0, 3, 1, 70, 0, 64, 3};
        for (i = 0; i < NCS; i++)
            eng.s.cs[c][i] = K[i];
    }
    for (i = 0; i < NBK; i++)
        eng_slice_reset(i);
#define K4 "X...X...X...X...X...X...X...X..."
    drum(0, C_KICK, K4);                                             /* 1: acid and the machine */
    drum(0, C_CLAP, "....x.......x.......x.......x...");
    drum(0, C_HAT, "x.o.x.o.x.o.x.oxx.o.x.o.x.o.x.or");
    acid(0, "a.am.ad.a.k.moa.a.am.ad.a.kpmoa.", "-.A-.-S.A.-.SB-.-.A-.-S.A.-SAB-.");
    drum(1, C_KICK, K4);                                             /* 2: the hoover comes in */
    drum(1, C_CLAP, "....x.......x.......x.......x..r");
    drum(1, C_HAT, "x.o.x.o.x.o.x.oxx.o.x.o.x.o.x.or");
    acid(1, "a.am.ad.a.k.moa.a.am.ad.a.kpmoa.", "-.A-.-S.A.-.SB-.-.A-.-S.A.-SAB-.");
    put(1, C_JUNO, 0, 57, 110, 6, 11);
    put(1, C_JUNO, 10, 60, 100, 3, 11);
    put(1, C_JUNO, 16, 57, 110, 6, 11);
    put(1, C_JUNO, 26, 55, 110, 5, 11);
    loop(2, "0.1.2.3.4.5.6.7.8.9.a.b.c.d.e.f.");                     /* 3: the first break as it is, and a sub */
    drum(2, C_HAT, "..-...-...-...-...-...-...-...-.");
    bass(2, "a.....a...d.....a.....a...h.f...", 3);
    loop(3, "0.1.0.3.4.1.6.3.0.0.3.b.4.3.e3f3");                     /* 4: cut up */
    put(3, C_BREAK, 28, 39, 110, 1, 32);
    bass(3, "a.....a...d.....a.....a...h.f...", 3);
    put(3, C_OBX, 0, 57, 90, 14, 9);
    put(3, C_OBX, 16, 53, 90, 14, 6);
    loop(4, "0.1.2.3.4.5.6.7.8.9.a.b.c.d.e.f.");                     /* 5: everything */
    drum(4, C_KICK, K4);
    acid(4, "a.am.ad.a.k.moa.a.am.ad.a.kpmoa.", "-.A-.-S.A.-.SB-.-.A-.-S.A.-SAB-.");
    put(4, C_JUNO, 0, 57, 110, 6, 11);
    put(4, C_JUNO, 16, 60, 110, 6, 11);
    put(4, C_OBX, 8, 69, 84, 2, 3);
    put(4, C_OBX, 14, 69, 84, 2, 3);
    put(4, C_OBX, 24, 65, 84, 2, 4);
    put(4, C_OBX, 30, 67, 84, 2, 4);
    drum(5, C_KICK, "X.......x.x.....X.......x.x.....");             /* 6: the way out */
    drum(5, C_SNARE, "....X..-.-..X......-X..-.-..X.rr");
    drum(5, C_HAT, "x-x-x-x-x-x-x-o.x-x-x-x-x-x-x-o.");
    bass(5, "a..a..m...a..d..a..a..m...f..h..", 2);
    put(5, C_OBX, 0, 57, 90, 14, 5);
    put(5, C_OBX, 16, 53, 90, 7, 6);
    put(5, C_OBX, 24, 55, 90, 7, 4);
    for (i = 0; i < 32; i++) {                                       /* 7: sixteenths going up and down, over the others */
        static const char N[] = "a.ehl.he";
        static const uint8_t R[4] = {57, 57, 53, 55};
        if (N[i % 8] != '.') {
            put(6, C_202, i, R[i / 8] + 12 + N[i % 8] - 'a', i % 4 ? 70 : 96, 1, 0);
            eng.p[6].s[C_202][i].ps = (uint8_t)((i & 1 ? 12 : 4) << 4);
        }
        eng.p[6].s[C_202][i].mx = (int8_t)(i < 16 ? i * 2 : 62 - i * 2);
    }
}

void eng_reset_audio(void)
{
    uint32_t i;
    for (i = 0; i < DN; i++)
        dbuf[i][0] = dbuf[i][1] = 0;
    for (i = 0; i < RN; i++)
        ring[i][0] = ring[i][1] = 0;
    for (i = 0; i < R0 + R1 + R2 + R3; i++)
        rv[i] = 0.0f;
    for (i = 0; i < 347; i++)
        ra[i] = 0.0f;
}
void eng_panic(void)
{
    int i;
    eng.want_play = eng.playing = 0;
    t3.gate = v202.gate = 0;
    t3.amp = v202.amp = v202.e = 0.0f;
    for (i = 0; i < NPOLY; i++) {
        vp[0][i].gate = vp[1][i].gate = 0;
        vp[0][i].amp = vp[1][i].amp = vp[0][i].e = vp[1][i].e = 0.0f;
    }
    for (i = 0; i < 4; i++)
        dr[i].e = dr[i].nz = dr[i].vel = 0.0f;
    bk.on = 0;
    eng_reset_audio();
}
void eng_init(void)
{
    uint32_t i;
    for (i = 0; i < sizeof eng; i++)     /* (the pool's RAM comes as it was) */
        ((uint8_t *)&eng)[i] = 0;
    for (i = 0; i < sizeof usr.u; i++)
        ((uint8_t *)usr.u)[i] = 0;
    eng.bkpos = -1;
    eng.polymax = NPOLY;
    eng_reset_audio();
    eng_demo();
    spstep = SRATE * 15.0f / 137.0f;
}
