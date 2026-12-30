/* SPDX-License-Identifier: MPL-2.0
 * The engine alone: checks and WAVs. cc -O2 -Iapp sim/engtest.c app/engine.c app/breaks_data.c -lm */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "engine.h"
static int bad;
#ifdef VM                                /* on the FM-1's machine code (unit.sh): fewer rounds, and the load */
void vm_load(const char *name); void vm_end(void);
#define VMLOAD(n) vm_load(n)
#else
#define VMLOAD(n) (void)0
#define vm_end() (void)0
#define VM 1
#endif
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
#if VM > 1
    if (getenv("LOADS")) {                                     /* only the patterns and the song, for the load */
        for (i = 0; i < 6; i++) { eng.s.pat = i; eng.want_play = 1; sprintf(n, "pattern%d", i + 1); VMLOAD(0); run(0, 3.5); VMLOAD(n); eng.want_play = 0; run(0, .5); }
        eng_demo(); eng_panic(); eng.s.songmode = 1; eng.want_play = 1; VMLOAD(0); run(0, 42); VMLOAD("song"); return 0;
    }
#endif
    run(0, 1); CHECK(pkv < 1e-6f);                               /* silent until played */
    for (i = 0; i < 6; i++) { eng.s.pat = i; eng.want_play = 1; sprintf(n, "pattern%d", i + 1); VMLOAD(0); run(n, 7.01); VMLOAD(n); CHECK(rmsv > .03); eng.want_play = 0; run(0, 5); run(0, 1); CHECK(pkv < .02); }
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
    {   /* the break's regions: start, end, loop, ping-pong, reverse, the pitch */
        float l[CK], r[CK]; int32_t p, lo, hi, was, turns; slice_t *q;
        eng_demo(); eng_panic(); eng_preset(C_BREAK, 0); q = &eng.s.sl[0][3];
        q->st = 5000; q->en = 6000; q->lp = 5500; q->flag = SM_LOOP; eng_note(C_BREAK, 39, 100);
#define TRACK(N) do { lo = 1 << 30; hi = 0; was = -1; turns = 0; for (i = 0; i < (N); i++) { eng_process(l, r); p = eng.bkpos; if (p < 0) break; if (p < lo) lo = p; if (p > hi) hi = p; if (was >= 0 && i > 1 && abs(p - was) > 40) turns++; was = p; } } while (0)
        TRACK(300); CHECK(i == 300 || !i); TRACK(4000); CHECK(i == 4000); CHECK(lo >= 22000 && hi < 24000 && lo < 22040 && hi > 23960); CHECK(turns >= 15);
        q->flag = SM_PING; eng_note(C_BREAK, 39, 100); TRACK(400); TRACK(4000); CHECK(i == 4000 && turns == 0 && lo >= 22000 && hi < 24000 && hi - lo > 1900);
        q->flag = SM_OFF; eng_note(C_BREAK, 39, 100); eng_process(l, r); TRACK(4000); CHECK(i < 4000 && lo < 20040 && hi < 24000 && hi > 23900);
        q->flag = 4 | SM_OFF; eng_note(C_BREAK, 39, 100); eng_process(l, r); p = eng.bkpos; CHECK(p > 23900); TRACK(4000); CHECK(i < 4000 && lo >= 20000 && lo < 20050);
        q->flag = SM_THRU; eng_note(C_BREAK, 39, 100); eng_process(l, r); TRACK(4000); CHECK(i == 4000 && hi > 40000);
        q->flag = SM_OFF; eng_note(C_BREAK, 39, 100); TRACK(9999); k = i; q->pit = 12; eng_note(C_BREAK, 39, 100); TRACK(9999); CHECK(abs(k - 2 * i) < 6);
        for (k = 0; k < 2; k++) {                              /* the whole loop keeps time at another tempo, repitched or by its slices */
            eng_demo(); eng_panic(); eng_preset(C_BREAK, 1); eng.s.par[C_BREAK][7] = k * 127; eng.s.bpm = 120; eng.s.sl[1][16].flag = 0; run(0, .1);
            eng_note(C_BREAK, 52, 100); for (i = 0; i < 99999; i++) { eng_process(l, r); if (eng.bkpos < 0 && i > 9) break; }
            printf("a two-bar loop at 120 BPM, %s: %.3f s, right is 4.000\n", k ? "repitched" : "by slices", i * CK / 44100.); CHECK(fabs(i * CK / 44100. - 4) < .03);
        }
        for (i = 0; i < NBREAKS; i++) { int a = eng_slice_auto(i, 0), b = eng_slice_auto(i, 1), c2 = eng_slice_auto(i, 2); CHECK(a <= b && b <= c2 && b >= 6); for (k = 1; k < c2; k++) CHECK(eng.s.sl[i][k].st > eng.s.sl[i][k - 1].st); }
        eng_slice_grid(0, 8); CHECK(eng.s.ns[0] == 8 && eng.s.sl[0][7].en == BREAKS[0].n / 4);
    }
    {   /* a channel's own loop, shift, chance, the arpeggio, two tracks at once */
        int h, a; eng_demo(); eng_panic();
#define HITS(C, SEC) (h = eng.hit[C], run(0, SEC), (uint8_t)(eng.hit[C] - h))
        for (i = 0; i < NCH; i++) for (j = 0; j < NSTEP; j++) eng.p[8].s[i][j].note = eng.p[9].s[i][j].note = 0;
        eng.s.pat = 8; eng.s.bpm = 150; eng.s.plen[8] = eng.s.plen[9] = 16;             /* 0.1 s a step */
        eng.p[8].s[C_HAT][0] = (step_t){60, 100, 1, 0, 0, 0}; eng.s.cs[C_HAT][A_LOOP] = 3; eng.want_play = 1;
        run(0, .05); a = HITS(C_HAT, 4.8); CHECK(a >= 15 && a <= 17);
        eng.s.cs[C_HAT][A_LOOP] = 0; a = HITS(C_HAT, 4.8); CHECK(a == 3);
        eng.p[8].s[C_JUNO][0] = (step_t){57, 100, 16, 3, 0, 0}; eng.s.cs[C_JUNO][A_ARP] = 1; eng.s.cs[C_JUNO][A_RATE] = 3; eng.s.cs[C_JUNO][A_GATE] = 60; run(0, 1.6); a = HITS(C_JUNO, 4.8); CHECK(a >= 47 && a <= 49);      /* (its step has just gone: from the next time round) */
        eng.s.cs[C_JUNO][A_ARP] = 0; eng.want_play = 0; run(0, 1);
        for (i = 0; i < NTRK; i++) for (j = 0; j < NSONG; j++) eng.s.song[i][j] = SONG_END;
        eng.p[9].s[C_KICK][4] = (step_t){60, 100, 1, 0, 0, 0}; eng.s.song[0][0] = 8; eng.s.song[0][1] = 8; eng.s.song[2][1] = 9; CHECK(eng_songlen() == 2);
        eng.s.songmode = 1; eng.want_play = 1; run(0, .05); h = eng.hit[C_KICK]; a = HITS(C_HAT, 6.4); CHECK(a == 4); eng.s.la = 1; eng.s.lb = 2; run(0, 3.2); a = HITS(C_KICK, 6.4); CHECK(a == 4);
        eng.want_play = 0; run(0, .1);
    }
    {   /* a sample of one's own: in, found, played, moved when another goes */
        int n, u; eng_demo(); CHECK(eng_usr_free() == NUB); CHECK(eng_usr_begin(0, NUB + 1, 100, "X") < 0);
        for (u = 0; u < 3; u++) { n = 60 + u * 20; CHECK(!eng_usr_begin(u, n, n * BKB, "DRUM")); for (i = 0; i < n; i++) { memset(usr.blk[usr.u[u].at + i], 0, 131); usr.blk[usr.u[u].at + i][2] = 40; if (i % 10 == 5) for (j = 3; j < 131; j++) usr.blk[usr.u[u].at + i][j] = (uint8_t)(rand() & 0xFF); usr.blk[usr.u[u].at + i][0] = (uint8_t)u; } eng_usr_end(u); CHECK(eng.s.ns[NBREAKS + u] >= 6); }
        CHECK(!eng_usr_begin(1, 0, 0, "")); eng_usr_end(1); CHECK(usr.u[2].at == 60 && usr.blk[60][0] == 2 && usr.blk[159][0] == 2); CHECK(eng_usr_free() == NUB - 160);
        eng.s.par[C_BREAK][0] = NBREAKS + 2; run(0, .01); eng_note(C_BREAK, 37, 120); run(0, .3); CHECK(pkv > .02);
        eng.s.par[C_BREAK][0] = NBREAKS + 1; run(0, .5); eng_note(C_BREAK, 36, 120); run(0, .3); CHECK(pkv < .02);
    }
    eng_demo(); eng_panic();
    srand(1);                                                 /* every knob anywhere, for minutes: nothing blows up */
    for (i = 0; i < 4000 / VM; i++) {
        for (j = 0; j < 6; j++) { eng.s.par[rand() % NCH][rand() % NP] = rand() % 3 ? rand() & 127 : rand() & 1 ? 127 : 0; eng.s.fx[rand() % NFX] = rand() & 127; }
        eng.s.bpm = 40 + rand() % 201; eng.s.swing = rand() % 101; eng.s.pat = rand() % 6; eng_note(rand() % NCH, 24 + rand() % 80, rand() & 127);
        eng.s.cs[rand() % NCH][rand() % NCS] = rand(); { slice_t *q = &eng.s.sl[rand() % NBREAKS][rand() % NSL]; int b = (int)(q - eng.s.sl[0]) / NSL, n4 = BREAKS[b].n / 4; q->st = rand() % n4; q->en = rand() % (n4 + 1); q->lp = rand() % n4; q->flag = rand() & 7; q->fade = rand(); q->pit = rand() % 49 - 24; q->vol = rand() & 127; }
        { step_t *t = &eng.p[eng.s.pat].s[rand() % NCH][rand() % 32]; t->ps = rand(); t->mx = rand(); t->mod = rand(); } eng.s.songmode = rand() & 1; eng.s.la = rand() % 20; eng.s.lb = rand() % 24; if (!(i % 40)) eng_slice_reset(rand() % NBREAKS); eng_fix();
        run(0, .05);
    }
    printf("random knobs: no bad samples\n");
    eng_demo(); eng_panic(); eng.s.pat = 4; eng.want_play = 1;
    { clock_t t = clock(); run(0, 60. / VM); printf("the fullest pattern: %.2f s here\n", (double)(clock() - t) / CLOCKS_PER_SEC); }
    if (c > 1 || VM > 1) { eng_panic(); eng_demo(); eng.s.songmode = 1; eng.want_play = 1; VMLOAD(0); run("song", 42); VMLOAD("song"); }
    vm_end();
    printf(bad ? "%d FAILED\n" : "all checks passed\n", bad);
    return bad != 0;
}
