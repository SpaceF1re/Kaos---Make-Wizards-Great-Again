/* SPDX-License-Identifier: MPL-2.0
 * KAOS LOOPS: makes the eight breakbeats. Your own recordings, if breaks/ has them (breaks/README.md), take a break's
 * place. Otherwise no recording is used: every drum hit below is synthesised, and the
 * patterns are played by this program in the manner of six well-known breaks. Output: a C source with the audio as
 * 4-bit IMA ADPCM, 22,050 Hz, 16 slices (eighth notes) a break, each slice with its own decoder state.
 *   cc -O2 -o mkbreaks tools/mkbreaks.c -lm && ./mkbreaks firmware/breaks_data.c [wav-dir]        */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define SR 44100.0
#define TAU 6.283185307179586
static uint32_t seed = 0x1234567;
static double rnd(void) { seed = seed * 1664525u + 1013904223u; return (double)(int32_t)seed / 2147483648.0; }
static double *mix, *room;
static int N;
typedef struct { double a, b; } bp_t;
/* two-pole band-pass, used for the noise parts and the metal */
static double bpf(bp_t *s, double x, double f, double q)
{
    double g = tan(3.14159265 * f / SR), k = 1 / q, v3 = x - s->b, d = 1 / (1 + g * (g + k));
    double v1 = d * (s->a + g * v3), v2 = s->b + g * v1;
    s->a = 2 * v1 - s->a; s->b = 2 * v2 - s->b;
    return v1 * k;
}
static void put(int i, double v, double send) { if (i >= 0) { mix[i % N] += v; room[i % N] += v * send; } }

static void kick(double t, double v, double f)          /* a damped 22" kick: shell mode, second mode, beater */
{
    int i, n = (int)(0.32 * SR), o = (int)(t * SR);
    double p = 0, p2 = 0; bp_t b = {0, 0};
    for (i = 0; i < n; i++) {
        double x = i / SR, fr = f * (1 + 1.5 * exp(-x * 70) + 0.12 * exp(-x * 12));
        p += fr / SR; p2 += fr * 1.72 / SR;
        put(o + i, v * (0.95 * sin(TAU * p) * exp(-x * 13) * (1 - exp(-x * 900)) + 0.25 * sin(TAU * p2) * exp(-x * 34)
            + 0.6 * bpf(&b, rnd(), 2600, 0.8) * exp(-x * 170)), 0.12);
    }
}
static void snare(double t, double v, double f, double ring)   /* two shell modes, wires, stick; quiet = ghost */
{
    int i, n = (int)(0.34 * SR), o = (int)(t * SR);
    double p = 0, p2 = 0, p3 = 0, soft = v < 0.45 ? 1.5 : 1; bp_t a = {0, 0}, b = {0, 0}, c = {0, 0};
    for (i = 0; i < n; i++) {
        double x = i / SR, bend = 1 + 0.18 * exp(-x * 60), w = rnd();
        p += f * bend / SR; p2 += f * 1.59 * bend / SR; p3 += f * 2.92 / SR;
        put(o + i, v * (0.55 * sin(TAU * p) * exp(-x * 38 / ring) + 0.3 * sin(TAU * p2) * exp(-x * 52 / ring)
            + 0.08 * ring * sin(TAU * p3) * exp(-x * 60 / ring)
            + (1.5 * bpf(&a, w, 3300, 0.6) + 1.2 * bpf(&b, w, 7200, 0.7)) * exp(-x * 19 * soft) * (1 - exp(-x * 1500))
            + 0.7 * bpf(&c, rnd(), 1900, 1.0) * exp(-x * 260)), 0.42);
    }
}
static void metal(double t, double v, double dec, double tone, double bell, double len)   /* hats, ride, crash */
{
    static const double R[6] = {2.0, 3.0, 4.16, 5.43, 6.79, 8.21};
    int i, k, n = (int)(len * SR), o = (int)(t * SR);
    double p[6] = {0, .3, .7, .1, .9, .5}; bp_t a = {0, 0}, b = {0, 0};
    for (i = 0; i < n; i++) {
        double x = i / SR, s = 0, w;
        for (k = 0; k < 6; k++) { p[k] += 205.3 * R[k] * tone / SR; p[k] -= floor(p[k]); s += p[k] < 0.5 ? 1 : -1; }
        w = 0.5 * bpf(&a, s * 0.3 + rnd() * 0.9, 8200, 0.7) + 0.4 * bpf(&b, s * 0.25 + rnd() * 0.7, 5200, 1.1);
        put(o + i, v * (w * (exp(-x * dec) + 0.6 * exp(-x * 160))
            + bell * 0.2 * (sin(TAU * 2950 * tone * x) + 0.6 * sin(TAU * 4310 * tone * x)) * exp(-x * 14)) * fmin(1, (len - x) * 200), 0.18);
    }
}
static void bongo(double t, double v, double f)
{
    int i, n = (int)(0.22 * SR), o = (int)(t * SR);
    double p = 0; bp_t a = {0, 0};
    for (i = 0; i < n; i++) {
        double x = i / SR;
        p += f * (1 + 0.1 * exp(-x * 90)) / SR;
        put(o + i, v * (0.6 * sin(TAU * p) * exp(-x * 21) + 0.25 * sin(TAU * p * 2.13) * exp(-x * 45)
            + 0.5 * bpf(&a, rnd(), f * 6, 0.9) * exp(-x * 190)), 0.5);
    }
}
static void tamb(double t, double v)
{
    int i, n = (int)(0.16 * SR), o = (int)(t * SR);
    bp_t a = {0, 0}, b = {0, 0};
    for (i = 0; i < n; i++) {
        double x = i / SR, e = exp(-x * 30) + 0.7 * exp(-fabs(x - 0.028) * 130);
        put(o + i, v * e * (0.5 * bpf(&a, rnd(), 9300, 2.4) + 0.4 * bpf(&b, rnd(), 6700, 3)), 0.25);
    }
}

/* two bars of sixteenths a row; '.' rest, 1..9 loudness. k kick, s snare, h closed hat, o open hat, r ride, c crash,
 * b / B bongo high / low, t tambourine */
typedef struct {
    const char *name; double bpm, swing, kf, sf, ring, drive, roomy;
    struct { char inst; const char *p; } row[8];
} brk_t;
#define NB 8
static const brk_t B[NB] = {
    {"AMEN", 137, .04, 62, 212, 1.35, 1.9, .55, {
        {'k', "9.8.......87...." "..98......8....."}, {'s', "....9..4.4..9..4" ".4..9..4.4....9."},
        {'r', "8.6.8.6.8.6.8.6." "8.6.8.6.8......."}, {'c', "................" "..........8....."}}},
    {"FUNKY", 101, .08, 58, 188, .8, 1.3, .3, {
        {'k', "9.7...8...8..7.." "9.7...8...8..7.."}, {'s', "....9..3.3.39..3" "....9..3.3.39..3"},
        {'h', "7575757.7575757." "7575757.75757.75"}, {'o', ".......6........" ".......6.....6.."}}},
    {"THINK", 113, .05, 66, 226, 1.0, 1.5, .4, {
        {'k', "9.....7..79....." "9.....7..79....7"}, {'s', "....9..5.5..9..." "....9..5.5..9.5."},
        {'h', "7.5.7.5.7.5.7.5." "7.5.7.5.7.5.7.5."}, {'t', "6467646764676467" "6467646764676467"}}},
    {"APACHE", 115, .03, 60, 200, 1.1, 1.4, .6, {
        {'k', "9.....8...9....." "9.....8...9..8.."}, {'s', "....9.......9..." "....9.......9..4"},
        {'h', "6.5.6.5.6.5.6.5." "6.5.6.5.6.5.6.5."}, {'b', "7.57..75.7.57.7." "7.57..75.7.5777."},
        {'B', "....7...7.7..7.." "....7...7.7..7.."}}},
    {"IMPEACH", 94, .1, 55, 176, .75, 1.6, .25, {
        {'k', "9......78.7....." "9......78.7..7.."}, {'s', "....9.......9..." "....9.......9..."},
        {'h', "7.6.7.6.7...7.67" "7.6.7.6.7...7.6."}, {'o', "..........7....." "..........7....."}}},
    {"HOTPANTS", 110, .06, 64, 204, .9, 1.5, .35, {
        {'k', "9.8....8..8....." "9.8....8..8..7.."}, {'s', "....9..4....9.4." "....9..4.4..9..5"},
        {'h', "7676767676767676" "7676767676767676"}, {'t', "....8.......8..." "....8.......8..."}}},
    {"SYNTHSUB", 94, .06, 57, 184, .85, 1.5, .3, {
        {'k', "9.8....8.89...8." "9.8....8.89....8"}, {'s', "....9.......9..." "....9.......9..."},
        {'h', "7.6.7.6.7.6.7.6." "7.6.7.6.7.6.7.6."}}},
    {"HIHACHE", 105, .04, 61, 206, 1.0, 1.4, .35, {
        {'k', "9..8...98...8..." "9..8.....8..9..."}, {'s', "....9.......9..." "....9.......9..."},
        {'h', "7.6.7.6.7.6.7.6." "7.6.7.6.7.6.7.6."}}},
};

static void wav(const char *dir, const char *n, const int16_t *d, int c)
{
    char p[300]; uint32_t h[11] = {0x46464952, 36 + c * 2, 0x45564157, 0x20746d66, 16, 0x10001, 22050, 44100, 0x100002, 0x61746164, c * 2};
    FILE *f; snprintf(p, sizeof p, "%s/break-%s.wav", dir, n);
    if ((f = fopen(p, "wb"))) { fwrite(h, 4, 11, f); fwrite(d, 2, c, f); fclose(f); }
}
static void slices(const char *dir, const char *n, const int16_t *d, int tot, const int *st)
{
    char p[40]; int i, e;
    for (i = 0; i < 16; i++) {
        e = i < 15 && st[i + 1] > st[i] ? st[i + 1] : tot;
        snprintf(p, sizeof p, "%s-slice-%02d", n, i + 1); wav(dir, p, d + st[i], e - st[i]);
    }
}
/* ---- your own recordings: WAV, 16 / 24 / 32-bit or float, any rate, mono or stereo -> 22,050 Hz mono, -1..1 */
static uint32_t le(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | p[n]; return v; }
static double *rdwav(const char *path, int *cnt)
{
    FILE *f = fopen(path, "rb"); uint8_t *b, *q = 0; long sz, o; uint32_t dl = 0, fmt = 0, ch = 0, sr = 0, bits = 0;
    double *x, *y; int i, j, n, m, k;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); sz = ftell(f); rewind(f);
    if (sz < 44 || sz > 100000000 || !(b = malloc(sz)) || fread(b, 1, sz, f) != (size_t)sz || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) goto bad;
    fclose(f); f = 0;
    for (o = 12; o + 8 <= sz; ) {
        uint32_t l = le(b + o + 4, 4); long left = sz - o - 8;
        if (!memcmp(b + o, "fmt ", 4) && l >= 16 && left >= 16) {
            fmt = le(b + o + 8, 2); ch = le(b + o + 10, 2); sr = le(b + o + 12, 4); bits = le(b + o + 22, 2);
            if (fmt == 0xFFFE && l >= 26 && left >= 26) fmt = le(b + o + 32, 2);
        } else if (!memcmp(b + o, "data", 4)) { q = b + o + 8; dl = (long)l > left ? (uint32_t)left : l; break; }
        if ((long)l > left) break;
        o += 8 + (long)l + (l & 1);
    }
    if (!q || ch < 1 || ch > 8 || sr < 8000 || sr > 192000 || !((fmt == 1 && (bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32))) goto bad;
    k = bits / 8; n = dl / (k * ch); x = calloc(n + 1, 8);
    for (i = 0; i < n; i++)
        for (j = 0; j < (int)ch; j++) {
            uint32_t v = le(q + (size_t)(i * (long)ch + j) * k, k); float fl;
            if (fmt == 3) { memcpy(&fl, &v, 4); x[i] += (isfinite(fl) ? fl : 0) / ch; }
            else x[i] += (int32_t)(v << (32 - bits)) / 2147483648.0 / ch;
        }
    m = (int)((double)n * 22050 / sr); y = calloc(m + 1, 8);
    for (i = 0; i < m; i++) {                              /* a windowed sinc, cut at the lower of the two rates */
        double c = (double)i * sr / 22050, w = sr > 22050 ? 22050.0 / sr : 1, h = 16 / w, a = 0, g = 0; int t;
        for (t = (int)ceil(c - h); t <= c + h; t++) {
            double d = (t - c) * w, z = fabs(d) < 1e-9 ? 1 : sin(TAU / 2 * d) / (TAU / 2 * d); z *= .5 + .5 * cos(TAU / 2 * (t - c) / h);
            g += z; if (t >= 0 && t < n) a += z * x[t];
        }
        y[i] = a / g;
    }
    free(x); free(b); *cnt = m; return y;
bad:
    fprintf(stderr, "%s: not a WAV this can read (16, 24 or 32-bit)\n", path); exit(1);
}
/* breaks/NAME.wav a loop, with breaks/NAME.cut (tools/cutbreaks.py: the tempo, the 16 slices' starts in seconds) or
 * without; or breaks/NAME/01.wav .. 16.wav one-shots. 0 if there is neither. st: where the slices start */
static int16_t *import(const char *n, int *tot, double *bpm, int *st)
{
    char p[300]; int c, i, j, k, bars, hit = 0, all = 0, L[16] = {0}; double *x, *y[16] = {0}, pk = 1e-6, d; int16_t *o; FILE *f;
    snprintf(p, sizeof p, "breaks/%s.wav", n);
    if ((x = rdwav(p, &c))) {
        d = c / 22050.0;                                   /* its length is its tempo: 1, 2 or 4 bars */
        *bpm = 480 / d; bars = 2;
        if (*bpm > 150) { *bpm /= 2; bars = 1; } else if (*bpm < 75) { *bpm *= 2; bars = 4; }
        if (*bpm < 65 || *bpm > 190) { fprintf(stderr, "%s: %.2f s is not 1, 2 or 4 bars of 65 to 190 BPM; trim it to a loop\n", p, d); exit(1); }
        *tot = c & ~1;
        for (i = 0; i < 16; i++) st[i] = (int)((double)c * (i % (bars * 8)) / (bars * 8));
        snprintf(p, sizeof p, "breaks/%s.cut", n);
        if ((f = fopen(p, "r"))) {
            if (fscanf(f, "%lf", &d) != 1 || d < 40 || d > 300) { fprintf(stderr, "%s: no tempo\n", p); exit(1); }
            *bpm = d; bars = (int)(c / 22050.0 * d / 240 + .5);
            for (i = 0; i < 16; i++) {
                if (fscanf(f, "%lf", &d) != 1 || d < 0 || d * 22050 > c - 64) { fprintf(stderr, "%s: slice %d\n", p, i + 1); exit(1); }
                st[i] = (int)(d * 22050);
            }
            fclose(f);
        }
        o = calloc(*tot + 4, 2);
        for (i = 0; i < *tot; i++) if (fabs(x[i]) > pk) pk = fabs(x[i]);
        for (i = 0; i < *tot; i++) o[i] = (int16_t)lrint(x[i] / pk * 31000);
        fprintf(stderr, "%-9s from breaks/%s.wav: %d bar%s\n", n, n, bars, bars > 1 ? "s" : ""); free(x); return o;
    }
    for (i = 0; i < 16; i++) {
        snprintf(p, sizeof p, "breaks/%s/%02d.wav", n, i + 1);
        if ((y[i] = rdwav(p, &L[i]))) hit++;
        if (L[i] > 22050) L[i] = 22050;                    /* a second at the most */
        if (L[i] < 256) L[i] = 256;
        L[i] = (L[i] + 3) & ~3; all += L[i];
    }
    if (!hit) return 0;
    for (i = 0, *tot = all, all = 0; i < 16; i++) { st[i] = all; all += L[i]; }
    *bpm = 120;
    o = calloc(*tot + 4, 2);
    for (i = 0; i < 16; i++) {
        if (!y[i]) continue;
        snprintf(p, sizeof p, "breaks/%s/%02d.wav", n, i + 1);
        free(y[i]); y[i] = rdwav(p, &c); k = c < L[i] ? c : L[i];
        for (pk = 1e-6, j = 0; j < k; j++) if (fabs(y[i][j]) > pk) pk = fabs(y[i][j]);
        for (j = 0; j < k; j++) o[st[i] + j] = (int16_t)lrint(y[i][j] / pk * 31000 * fmin(1, (k - j) / 100.0));
        free(y[i]);
    }
    fprintf(stderr, "%-9s from breaks/%s/: %d one-shots\n", n, n, hit); return o;
}
static const int STEP[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,
    173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,
    2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,
    24623,27086,29794,32767};
static const int IDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

int main(int argc, char **argv)
{
    FILE *f = fopen(argc > 1 ? argv[1] : "breaks_data.c", "w");
    int b, i, j, r, SL[NB], ST[NB][16], total = 0; double BP[NB];
    if (!f) return 1;
    fprintf(f, "/* made by tools/mkbreaks.c. Do not edit. */\n#include \"breaks.h\"\n");
    for (b = 0; b < NB; b++) {
        const brk_t *q = &B[b];
        int slen = (int)(22050.0 * 30.0 / q->bpm) & ~1, tot = slen * 16;
        double six = slen / 22050.0 / 2, pk = 0, *c[4], *ap;
        int L[4] = {1557, 1871, 2203, 2503}, A = 419, pi[4] = {0}, ai = 0;
        double lp[4] = {0}, h1 = 0, h2 = 0;
        int16_t *o = malloc(tot * 2 + 4);
        int pred = 0, idx = 0;
        BP[b] = q->bpm;
        for (i = 0; i < 16; i++) ST[b][i] = i * slen;
        { int16_t *own = import(q->name, &tot, &BP[b], ST[b]); if (own) { free(o); o = own; goto encode; } }
        N = tot * 2;
        mix = calloc(N, 8); room = calloc(N, 8);
        for (r = 0; r < 8 && q->row[r].p; r++) {
            if (strlen(q->row[r].p) != 32) { fprintf(stderr, "%s row %c: %d steps\n", q->name, q->row[r].inst, (int)strlen(q->row[r].p)); return 1; }
            for (i = 0; i < 32; i++) {
                char ch = q->row[r].p[i];
                double v, t;
                if (ch < '1' || ch > '9') continue;
                v = (ch - '0') / 9.0; v *= 1 + 0.05 * rnd();
                /* the hits a slice starts on stay on its edge or after it, so no slice begins with a tail */
                t = i * six + ((i & 1) ? q->swing * six : 0) + (0.0012 + 0.0012 * rnd());
                switch (q->row[r].inst) {
                case 'k': kick(t, v, q->kf); break;
                case 's': snare(t, v * v * 1.05, q->sf * (1 + 0.01 * rnd()), q->ring); break;
                case 'h': metal(t, v * .55, 62, 1.0, 0, .12); break;
                case 'o': metal(t, v * .6, 11, 1.0, 0, six * 1.02); break;
                case 'r': metal(t, v * .5, 12, .83, .5, .4); break;
                case 'c': metal(t, v * .9, 3.2, .71, .2, 1.2); break;
                case 'b': bongo(t, v * .7, 395 * (1 + .01 * rnd())); break;
                case 'B': bongo(t, v * .7, 272); break;
                case 't': tamb(t, v * .5); break;
                }
            }
        }
        for (j = 0; j < 4; j++) c[j] = calloc(L[j], 8);
        ap = calloc(A, 8);
        for (r = 0; r < 2; r++)                           /* twice round: the loop's tail is under its start */
            for (i = 0; i < N; i++) {
                double x = room[i], w = 0, y;
                for (j = 0; j < 4; j++) {
                    y = c[j][pi[j]]; lp[j] += 0.45 * (y - lp[j]); w += y;
                    c[j][pi[j]] = x + lp[j] * 0.62; pi[j] = (pi[j] + 1) % L[j];
                }
                y = ap[ai]; ap[ai] = w * .25 + y * .5; ai = (ai + 1) % A; w = y - ap[ai] * .5;
                if (r) mix[i] += w * q->roomy * .5;
            }
        for (r = 0; r < 2; r++)
            for (i = 0; i < N; i++) {                     /* tape: saturation, then the top rolled off */
                double x = tanh(mix[i] * q->drive * .8 + .04) - .04;
                h1 += .72 * (x - h1); h2 += .72 * (h1 - h2);
                if (r) room[i] = h2;
            }
        for (i = 0; i < N; i++) if (fabs(room[i]) > pk) pk = fabs(room[i]);
        for (i = 0; i < tot; i++) {
            double x = (room[(2 * i + N - 1) % N] + 2 * room[2 * i] + room[2 * i + 1]) * .25 / pk;
            o[i] = (int16_t)lrint(x * 31000);
        }
        for (j = 0; j < 4; j++) free(c[j]);
        free(ap); free(mix); free(room);
        if (b >= 5) {                                      /* the last three: a bar, or all eight would not fit */
            tot /= 2;
            for (i = 8; i < 16; i++) ST[b][i] = ST[b][i - 8];
        }
encode:
        if (argc > 2) { wav(argv[2], q->name, o, tot); slices(argv[2], q->name, o, tot, ST[b]); }
        SL[b] = tot; total += tot / 2 + 3 * (tot / 256 + 1);
        fprintf(f, "static const unsigned char D%d[%d] = {", b, tot / 2);
        {
            static int16_t P[4096]; static int X[4096]; int byte = 0, nb = (tot + 255) / 256;
            if (nb > 1023) { fprintf(stderr, "%s: longer than 11 seconds\n", q->name); return 1; }
             double er = 0, sg = 0;
            for (i = 0; i < tot; i++) {
                int st, d, code = 0, v;
                if (i % 256 == 0) { P[i / 256] = (int16_t)pred; X[i / 256] = idx; }
                st = STEP[idx]; d = o[i] - pred;
                if (d < 0) { code = 8; d = -d; }
                v = st >> 3;
                if (d >= st) { code |= 4; d -= st; v += st; }
                if (d >= st >> 1) { code |= 2; d -= st >> 1; v += st >> 1; }
                if (d >= st >> 2) { code |= 1; v += st >> 2; }
                pred += code & 8 ? -v : v;
                pred = pred > 32767 ? 32767 : pred < -32768 ? -32768 : pred;
                idx += IDX[code & 7]; idx = idx < 0 ? 0 : idx > 88 ? 88 : idx;
                er += (double)(o[i] - pred) * (o[i] - pred); sg += (double)o[i] * o[i];
                if (i & 1) fprintf(f, "%s%d,", (i / 2) % 32 == 0 ? "\n" : "", byte | code << 4); else byte = code;
            }
            fprintf(f, "};\nstatic const short P%d[%d] = {", b, nb);
            for (i = 0; i < nb; i++) fprintf(f, "%d,", P[i]);
            fprintf(f, "};\nstatic const unsigned char X%d[%d] = {", b, nb);
            for (i = 0; i < nb; i++) fprintf(f, "%d,", X[i]);
            fprintf(f, "};\nstatic const unsigned short S%d[16] = {", b);
            for (i = 0; i < 16; i++) fprintf(f, "%d,", ST[b][i] / 4);
            fprintf(f, "};\n");
            fprintf(stderr, "%-9s %3.0f BPM  %5d bytes  coding S/N %.1f dB\n", q->name, BP[b], tot / 2, 10 * log10(sg / er));
        }
        free(o);
    }
    if (total > 400000) { fprintf(stderr, "the breaks take %d bytes; the FM-1 has room for about 400,000: use shorter loops\n", total); return 1; }
    fprintf(stderr, "all the breaks: %d bytes\n", total);
    fprintf(f, "const break_t BREAKS[NBREAKS] = {\n");
    for (b = 0; b < NB; b++)
        fprintf(f, "    {\"%s\", %.3ff, %d, S%d, D%d, P%d, X%d},\n", B[b].name, BP[b], SL[b], b, b, b, b);
    fprintf(f, "};\n");
    return fclose(f);
}
