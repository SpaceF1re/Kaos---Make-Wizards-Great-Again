/* SPDX-License-Identifier: MPL-2.0 */
/* The engine's functions as the FM-1 has them, for sim/engtest.c: each call runs the firmware's machine code in the virtual
 * memory, then this computer's build of the same engine (its names begin with pc_), and their sound and their memory must be
 * the same to the bit. LOCK=0 leaves the second out. */
#include <stdio.h>
#include <stdlib.h>
#include "cpu.h"
#include "vmeng.h"                       /* (eng and usr are the virtual memory's) */
extern char pc_eng[], pc_usr[];
#define NATIVE(ret, name, args) extern ret pc_##name args; extern void v_##name(void);
NATIVE(void, eng_init, (void)) NATIVE(void, eng_demo, (void)) NATIVE(int, eng_npreset, (int)) NATIVE(const char *, eng_preset_name, (int, int))
NATIVE(void, eng_preset, (int, int)) NATIVE(void, eng_note, (int, int, int)) NATIVE(void, eng_ext, (int)) NATIVE(void, eng_process, (float *, float *))
NATIVE(void, eng_panic, (void)) NATIVE(void, eng_fix, (void)) NATIVE(int, eng_songlen, (void)) NATIVE(void, eng_slice_reset, (int))
NATIVE(void, eng_slice_grid, (int, int)) NATIVE(int, eng_slice_auto, (int, int)) NATIVE(int, eng_usr_free, (void))
NATIVE(int, eng_usr_begin, (int, int, int32_t, const char *)) NATIVE(void, eng_usr_end, (int))
static int lock = -1, off; static long calls, same_l;
static double sum_i, lo_s, hi_s, lo16, hi16, lo_w, hi_w, miss_s; static long blocks; static int cold;
extern uint32_t cache_mask; void cache_empty(void);
static void bad(const char *w, long at) { printf("DIFFERENT from this computer's build: %s, %ld, call %ld\n", w, at, calls); if (++off > 5) exit(1); }
static void before(void)
{
    if (lock < 0) {
        const char *d = getenv("BUILD"), *l = getenv("LOCK");
        lock = !l || atoi(l); cold = getenv("COLD") != 0; if (getenv("HALF")) cache_mask = 63;
        if (sizeof(eng_t) != SZ_eng || sizeof(usr_t) != SZ_usr) { printf("the structs differ: %zu %d, %zu %d\n", sizeof(eng_t), SZ_eng, sizeof(usr_t), SZ_usr); exit(1); }
        cpu_start(d ? d : "app/build");
    }
    calls++;
    if (lock) { memcpy(pc_eng, (void *)&eng, sizeof(eng_t)); if (memcmp(pc_usr, &usr, sizeof(usr_t))) memcpy(pc_usr, &usr, sizeof(usr_t)); }
    SP = 0x01C7A000u;
}
static void after(const char *w)
{
    if (SP != 0x01C7A000u) { printf("%s left the stack at %08x\n", w, SP); exit(1); }
    if (!lock) return;
    if (memcmp(pc_eng, (void *)&eng, sizeof(eng_t))) { long i = 0; while (pc_eng[i] == ((char *)&eng)[i]) i++; bad(w, i); }
    if (memcmp(pc_usr, &usr, sizeof(usr_t))) bad("usr", 0);
}
#define V0(n) void n(void) { before(); v_##n(); if (lock) pc_##n(); after(#n); }
#define V1(n) void n(int a) { before(); r[0] = (uint32_t)a; v_##n(); if (lock) pc_##n(a); after(#n); }
#define V2(n) void n(int a, int b) { before(); r[0] = (uint32_t)a; r[1] = (uint32_t)b; v_##n(); if (lock) pc_##n(a, b); after(#n); }
#define RET(n, call) do { int q = (int)r[0]; if (lock && q != call) bad(#n " returned", q); after(#n); return q; } while (0)
V0(eng_init) V0(eng_demo) V0(eng_panic) V0(eng_fix) V1(eng_ext) V1(eng_slice_reset) V1(eng_usr_end) V2(eng_preset) V2(eng_slice_grid)
void eng_note(int a, int b, int c) { before(); r[0] = (uint32_t)a; r[1] = (uint32_t)b; r[2] = (uint32_t)c; v_eng_note(); if (lock) pc_eng_note(a, b, c); after("eng_note"); }
int eng_npreset(int a) { before(); r[0] = (uint32_t)a; v_eng_npreset(); RET(eng_npreset, pc_eng_npreset(a)); }
int eng_songlen(void) { before(); v_eng_songlen(); RET(eng_songlen, pc_eng_songlen()); }
int eng_usr_free(void) { before(); v_eng_usr_free(); RET(eng_usr_free, pc_eng_usr_free()); }
int eng_slice_auto(int a, int b) { before(); r[0] = (uint32_t)a; r[1] = (uint32_t)b; v_eng_slice_auto(); RET(eng_slice_auto, pc_eng_slice_auto(a, b)); }
int eng_usr_begin(int u, int nb, int32_t n, const char *name)
{
    before(); SP -= 16; strncpy((char *)ram + (SP - RAM0), name, 15); r[0] = (uint32_t)u; r[1] = (uint32_t)nb; r[2] = (uint32_t)n; r[3] = SP;
    v_eng_usr_begin(); SP += 16; RET(eng_usr_begin, pc_eng_usr_begin(u, nb, n, name));
}
const char *eng_preset_name(int a, int b)
{
    before(); r[0] = (uint32_t)a; r[1] = (uint32_t)b; v_eng_preset_name(); after("eng_preset_name");
    if (r[0] - XIP0 >= XIPN || (lock && strcmp((char *)xip + (r[0] - XIP0), pc_eng_preset_name(a, b)))) bad("a preset's name", a * 100 + b);
    return (char *)xip + (r[0] - XIP0);
}
/* The FM-1 does not say how long an instruction takes, so two counts, and the truth between them. Low: one cycle each (a pair
 * runs together), 12 a division. High: three more for each load and each float operation, as if the next instruction always
 * waited for it, seven for a jump taken (a loop of one instruction was measured at seven on an FM-1), and 24 a division.
 * Both: 612 for a line the caches miss (1.7 us at 360 MHz, measured on an FM-1). */
static double clow(void) { return (double)(n_ins + n_div * 12 + (n_imiss + n_dmiss) * 612); }
static double chigh(void) { return (double)(n_ins + (n_load + n_fpu) * 3 + n_jump * 7 + n_div * 24 + (n_imiss + n_dmiss) * 612); }
void eng_process(float *l, float *rr)
{
    static float a[CK], b[CK]; double i0 = (double)n_ins, l0, h0; uint32_t p; int k;
    before(); if (cold && !(blocks % 16)) cache_empty();      /* COLD: as if the screen's code took the caches between two blocks */
    miss_s -= (double)(n_imiss + n_dmiss); l0 = clow(); h0 = chigh(); SP -= 8 * CK; p = SP; memset(ram + (p - RAM0), 0xFF, 8 * CK); r[0] = p; r[1] = p + 4 * CK;
    v_eng_process(); SP += 8 * CK;
    memcpy(l, ram + (p - RAM0), 4 * CK); memcpy(rr, ram + (p - RAM0) + 4 * CK, 4 * CK);
    if (lock) {
        pc_eng_process(a, b);
        for (k = 0; k < CK; k++) if (memcmp(a + k, l + k, 4) || memcmp(b + k, rr + k, 4)) { if (a[k] != l[k] || b[k] != rr[k]) { bad("the sound", k); printf("  %.9g %.9g, %.9g %.9g\n", l[k], a[k], rr[k], b[k]); } break; }
    }
    after("eng_process");
    l0 = clow() - l0; h0 = chigh() - h0; sum_i += (double)n_ins - i0; miss_s += (double)(n_imiss + n_dmiss); lo_s += l0; hi_s += h0; lo16 += l0; hi16 += h0; same_l++;
    if (++blocks % 16 == 0) { if (lo16 > lo_w) lo_w = lo16; if (hi16 > hi_w) hi_w = hi16; lo16 = hi16 = 0; }
}
void vm_load(const char *name)           /* the share of the FM-1's time since the last call; the worst of a block of 256 frames */
{
    const double t = 360e6 * CK / 44100. / 100;
    /* where a real FM-1 lies between the two: 0.32 to 0.48 of the way for the four loops of calib.c; 0.41 the first estimate */
    if (name && blocks > 15) printf("load %-10s %6.0f instructions, %5.1f lines missed per 16 frames; %3.0f %% of the time (%3.0f to %3.0f), the worst block %3.0f %% (%3.0f to %3.0f)\n", name, sum_i / (double)blocks, miss_s / (double)blocks,
        (lo_s + .41 * (hi_s - lo_s)) / (double)blocks / t, lo_s / (double)blocks / t, hi_s / (double)blocks / t, (lo_w + .41 * (hi_w - lo_w)) / 16 / t, lo_w / 16 / t, hi_w / 16 / t);
    sum_i = lo_s = hi_s = lo16 = hi16 = lo_w = hi_w = miss_s = 0; blocks = 0;
}
void vm_end(void) { printf("machine code: %ld calls, %ld of sound, %s; the stack's deepest %u of 7936 bytes\n", calls, same_l, off ? "DIFFERENT" : lock ? "each the same as this computer's build to the bit" : "not compared", 0x01C7A000u - sp_low); if (off || 0x01C7A000u - sp_low > 6000) exit(1);    /* (the interrupts have 7,936) */ }
