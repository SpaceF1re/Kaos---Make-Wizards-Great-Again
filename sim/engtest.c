/* SPDX-License-Identifier: MPL-2.0
 * The engine alone: checks and WAVs. cc -O2 -Ifirmware sim/engtest.c firmware/engine.c firmware/breaks_data.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "engine.h"
static int bad;
static float pkv; static double rmsv;
static void run(const char *name, double sec)
{
    long n = (long)(sec * SRATE / CK), i; int j; float l[CK], r[CK]; double s = 0; FILE *f = 0; int16_t o[2 * CK];
    extern const char *OUT; char p[300];
    if (name && OUT) { uint32_t b = (uint32_t)(n * CK * 4), h[11] = {0x46464952, 36 + b, 0x45564157, 0x20746d66, 16, 0x20001, 44100, 176400, 0x100004, 0x61746164, b};
        snprintf(p, 300, "%s/%s.wav", OUT, name); f = fopen(p, "wb"); fwrite(h, 4, 11, f); }
    pkv = 0;
    for (i = 0; i < n; i++) {
        eng_process(l, r);
        for (j = 0; j < CK; j++) {
            if (!(fabsf(l[j]) < 4) || !(fabsf(r[j]) < 4)) { printf("BAD sample in %s\n", name ? name : "-"); bad++; exit(1); }
            if (fabsf(l[j]) > pkv) pkv = fabsf(l[j]);
            s += l[j] * l[j];
            o[2 * j] = (int16_t)(l[j] * 32000); o[2 * j + 1] = (int16_t)(r[j] * 32000);
        }
        if (f) fwrite(o, 2, 2 * CK, f);
    }
    rmsv = sqrt(s / (n * CK));
    if (name) printf("%-14s peak %.2f rms %.3f\n", name, pkv, rmsv);
    if (f) fclose(f);
}
const char *OUT;
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); bad++; } } while (0)
int main(int c, char **v)
{
    int i, j, k; char n[40];
    OUT = c > 1 ? v[1] : 0;
    eng_init();
    run(0, 1); CHECK(pkv < 1e-6f);                               /* silent until played */
    for (i = 0; i < 6; i++) { eng.s.pat = i; eng.want_play = 1; sprintf(n, "pattern%d", i + 1); run(n, 7.01); CHECK(rmsv > .03); eng.want_play = 0; run(0, 5); run(0, 1); CHECK(pkv < .02); }
    for (i = 0; i < NCH; i++)                                 /* each preset of each channel makes a sound and ends */
        for (j = 0; j < eng_npreset(i); j++) {
            eng_preset(i, j); eng_panic(); eng_note(i, i == C_BREAK ? 36 : i == C_303 || i == C_202 ? 40 : 60, 120);
            sprintf(n, "%d-%s", i, eng_preset_name(i, j)); for (k = 0; n[k]; k++) if (n[k] == ' ') n[k] = '_';
            run(n, 1.2); CHECK(pkv > .05); eng_note(i, i == C_BREAK ? 36 : i == C_303 || i == C_202 ? 40 : 60, 0);
        }
    {   /* the 303's filter: with RANGE down it never rings by itself; with it up it does, and near CUT */
        static float buf[44100]; int rg, ct; float l[CK], r[CK];
        for (rg = 0; rg < 2; rg++)
            for (ct = 30; ct <= 100; ct += 35) {
                double z = 0, e = 0; long q;
                eng_demo(); eng_preset(C_303, 0); eng_panic(); eng.s.mix[C_303][M_DLY] = eng.s.mix[C_303][M_REV] = 0;
                eng.s.par[C_303][3] = ct; eng.s.par[C_303][4] = 127; eng.s.par[C_303][5] = 0; eng.s.par[C_303][16] = rg * 127; eng.s.par[C_303][18] = 127; eng.s.par[C_303][19] = 0; eng.s.par[C_303][1] = 0;
                eng_note(C_303, 1, 90);                      /* 8.7 Hz: far below; what is left between its edges is the ringing */
                for (q = 0; q < 44100; q += CK) { eng_process(l, r); for (j = 0; j < CK && q + j < 44100; j++) buf[q + j] = l[j]; }
                for (q = 38000; q < 44099; q++) { double d0 = buf[q] - buf[q - 1], d1 = buf[q + 1] - buf[q]; if (d0 > 0 && d1 <= 0) z++; e += d0 * d0; }
                printf("303 CUT %3d RANGE %3d: %6.0f Hz of ringing, slope %.4f; CUT means %.0f Hz\n", ct, rg * 127, z * 44100 / 6099, sqrt(e / 6099), 130 * exp2(ct / 127. * 5.1 + .35 * .01));
            }
    }
    eng_demo(); eng_panic();
    {   /* tempo: 137 BPM, 32 steps */
        long t = 0, a = -1, b = -1; float l[CK], r[CK]; int last = 99; eng.want_play = 1;
        while (b < 0) { eng_process(l, r); if (eng.step == 0 && last != 0) { if (a < 0) a = t; else b = t; } last = eng.step; t++; }
        printf("a pattern: %.4f s, right is %.4f\n", (b - a) * CK / 44100., 32 * 15 / 137.); CHECK(fabs((b - a) * CK / 44100. - 32 * 15 / 137.) < .004);
    }
    srand(1);                                                 /* every knob anywhere, for minutes: nothing blows up */
    for (i = 0; i < 4000; i++) {
        for (j = 0; j < 6; j++) { eng.s.par[rand() % NCH][rand() % NP] = rand() % 3 ? rand() & 127 : rand() & 1 ? 127 : 0; eng.s.fx[rand() % NFX] = rand() & 127; }
        eng.s.bpm = 40 + rand() % 201; eng.s.swing = rand() % 101; eng.s.pat = rand() % 6; eng_note(rand() % NCH, 24 + rand() % 80, rand() & 127);
        run(0, .05);
    }
    printf("random knobs: no bad samples\n");
    eng_demo(); eng_panic(); eng.s.pat = 4; eng.want_play = 1;
    { clock_t t = clock(); run(0, 60); printf("60 s of the fullest pattern: %.2f s here\n", (double)(clock() - t) / CLOCKS_PER_SEC); }
    if (c > 1) { eng_panic(); eng_demo(); eng.s.songmode = 1; eng.want_play = 1; run("song", 42); }
    printf(bad ? "%d FAILED\n" : "all checks passed\n", bad);
    return bad != 0;
}
