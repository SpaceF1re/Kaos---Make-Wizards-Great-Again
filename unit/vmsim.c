/* SPDX-License-Identifier: MPL-2.0 */
/* The whole instrument in the virtual FM-1, for sim/uitest.c in place of sim.c: each refresh, block of sound and USB frame
 * runs the firmware's machine code; then this computer's build does the same, and the state, the screen, the sound and the
 * lights must be equal. SAVE runs the platform's own store on a flash chip with a chip's rules (a write only clears bits,
 * an erase takes 4 KiB); a USB frame comes in as USB-MIDI packets through the platform's own receive code. */
#include "../sim/sim.c"
#include <stdio.h>
#include <stdlib.h>
#include "cpu.h"
#include "at.h"
#define VA(name) (ram + (AT_##name - 0x01C00000u))
void v_app_init(void); void v_app_frame(void); void v_app_render(void); void v_app_splash(void); void v_app_sysex(void); void v_touch_on(void);
void v_sysex_byte(void); void v_ota_frame_get(void); void v_ota_frame_done(void);
static uint8_t flash[0x100000]; static uint32_t f_erase, f_prog, f_cut = ~0u, f_ops, f_off;    /* f_cut: the power goes at that operation */
static uint16_t vfb[240 * 240]; static uint32_t lx0, ly0, lw0, lh0, ln0; static uint8_t wbuf[240 * 240 * 2];
static uint32_t v_b, v_k, v_sent, v_rtn, v_sxn; static uint8_t v_sx[128];
static long nframe, nrend, nsx; static int nbad;
#define CHECK_(x) do { if (!(x)) { printf("FAIL vmsim %d: %s\n", __LINE__, #x); if (++nbad > 5) exit(1); } } while (0)
static void differ(const char *w, long at) { printf("DIFFERENT from this computer's build: %s, %ld (refresh %ld, block %ld)\n", w, at, nframe, nrend); if (++nbad > 5) exit(1); }
static void lcd_end(void)
{
    uint32_t i, x, y;
    if (!ln0) return;
    if (ln0 != lw0 * lh0 * 2) { printf("an LCD window of %ux%u got %u bytes\n", lw0, lh0, ln0); exit(1); }
    for (i = 0, y = ly0; y < ly0 + lh0; y++) for (x = lx0; x < lx0 + lw0; x++, i += 2) vfb[y * 240 + x] = (uint16_t)(wbuf[i] << 8 | wbuf[i + 1]);
    ln0 = 0;
}
static uint8_t *at(uint32_t a, uint32_t n) { if (a - RAM0 >= RAMN || a - RAM0 + n > RAMN) cpu_bad("a buffer outside the RAM", a); return ram + (a - RAM0); }
static int is(const char *a, const char *b) { return !strcmp(a, b); }
static void flash_op(void) { if (f_ops++ >= f_cut) f_off = 1; }
static uint32_t e_at, e_left, e_n; static int e_play; static int32_t e_snd[64][512];    /* an erase under way: its sector, windows left; the sound rendered in its gaps */
const uint8_t *cpu_dev(uint32_t a)       /* the clock, the flash's plain window on (the start code's), the flash past the image */
{
    static uint32_t t4, on = 2;
    if (a == 0x10804) { t4 += 24; return (uint8_t *)&t4; }
    if (a == 0x40300) return (uint8_t *)&on;
    if (a - XIP0 < sizeof flash - 0x4000) return flash + (a - XIP0) + 0x4000;
    cpu_bad("a read outside the memory", a); return xip;
}
void cpu_irq(int on)                     /* the interrupts back on between two windows of an erase: the sound's comes in */
{
    uint32_t k[16], s = SP, rt = RETS, m = mir, p;
    if (!on || !e_left || !e_play || (e_left & 1) || e_n >= 64) return;
    memcpy(k, r, sizeof k); SP = (SP - 2048 - 256) & ~7u; p = SP; r[0] = p; r[1] = 256; r[2] = 4096; v_app_render(); memcpy(e_snd[e_n++], ram + (p - RAM0), 2048);
    memcpy(r, k, sizeof k); SP = s; RETS = rt; mir = m;
}
void hook(const char *n)
{
    uint32_t i;
    if (is(n, "plat_buttons")) r[0] = btn_;
    else if (is(n, "plat_enc")) r[0] = (uint32_t)plat_enc((int)r[0]);
    else if (is(n, "touch_keys")) r[0] = keys_;
    else if (is(n, "touch_vel")) r[0] = vel_[r[0]];
    else if (is(n, "touch_poll") || is(n, "touch_on") || is(n, "lcd_sync")) ;
    else if (is(n, "plat_lights")) { v_b = r[0]; v_k = r[1]; }
    else if (is(n, "plat_leds")) { v_b = r[0]; v_k = r[1]; }
    else if (is(n, "plat_midi_in")) { uint32_t p; int port; uint32_t a = r[0], b = r[1]; if ((r[0] = (uint32_t)plat_midi_in(&p, &port)) != 0) { S32(a, p); if (b) S32(b, (uint32_t)port); } }
    else if (is(n, "plat_midi_send")) { if ((r[0] & 15u) == 15u) v_rtn++; else v_sent++; }
    else if (is(n, "ota_wire_send") || is(n, "plat_sysex_send")) { uint8_t *p = r[0] - XIP0 < XIPN ? xip + (r[0] - XIP0) : at(r[0], r[1]); for (i = 0; i < r[1] && i < 128u; i++) v_sx[i] = p[i]; v_sxn = i; r[0] = 0; }
    else if (is(n, "lcd_window")) { lcd_end(); lx0 = r[0]; ly0 = r[1]; lw0 = r[2] - r[0] + 1; lh0 = r[3] - r[1] + 1; if (lx0 + lw0 > 240 || ly0 + lh0 > 240) cpu_bad("a window off the screen", r[2]); }
    else if (is(n, "lcd_data")) { if (ln0 + r[1] > lw0 * lh0 * 2) cpu_bad("too much for the LCD's window", r[1]); memcpy(wbuf + ln0, at(r[0], r[1]), r[1]); ln0 += r[1]; lcd_end(); }
    else if (is(n, "fl_erase_window_ram")) {     /* (off, 0 start or 1 go on, the job): an erase in five windows, the sector neither old nor blank until the last */
        i = r[0];
        if (f_off) { r[0] = 0; return; }         /* (the power is gone: whatever it does now, nothing happens) */
        if (!r[1]) { if (e_left || (i & 4095u) || !((i >= 0x97000 && i < 0xE0000) || (i >= 0xFC000 && i < 0xFF000))) cpu_bad("an erase of what is not the store's", i); e_at = i; e_left = 5; f_erase++; }
        if (i != e_at || !e_left) cpu_bad("an erase that is not the one under way", i);
        if (!L32(r[2])) cpu_bad("an erase in one piece", i);
        flash_op(); e_left--;
        if (!f_off) { uint32_t q; for (q = 0; q < 4096; q++) flash[i + q] |= e_left ? (uint8_t)(rand() & rand()) : 0xFF; }
        r[0] = e_left ? 1 : 0;
    }
    else if (is(n, "fl_prog_ram")) {
        uint32_t o = r[0], k, c = r[2]; const uint8_t *p = at(r[1], c);
        if (!c || c > 256 || (o & 255u) + c > 256 || !((o >= 0x97000 && o + c <= 0xE0000) || (o >= 0xFC000 && o + c <= 0xFF000))) cpu_bad("a write of what is not the store's", o);
        if (e_left && !f_off) cpu_bad("a write in the middle of an erase", o);
        flash_op();
        for (k = 0; k < (f_off ? (f_ops - 1 == f_cut ? c / 2 : 0) : c); k++) flash[o + k] &= p[k];     /* (the power went in the middle of it) */
        f_prog++; if (r[3]) S32(r[3], 700); r[0] = 0;
    }
    else if (is(n, "fl_read_ram")) { if (e_left && !f_off && r[0] < e_at + 4096 && r[0] + r[2] > e_at) cpu_bad("a read of the sector being erased", r[0]); if (r[0] + r[2] > sizeof flash) cpu_bad("a read past the flash", r[0]); memcpy(at(r[1], r[2]), flash + r[0], r[2]); r[0] = 0; }
    else cpu_bad(n, 0);
}
/* flash_ok: the start code (not run here) has read the chip's name and knows it */
/* what both have: the test writes this computer's, so it goes in before a call and the machine code's comes out after */
static void state_in(void)
{
    static int up; const char *d = getenv("BUILD");
    if (!up) {
        up = 1; memset(flash, 0xFF, sizeof flash);
        if (sizeof eng != SZ_eng || sizeof usr != SZ_usr || sizeof u != SZ_u) { printf("the structs differ: %zu %zu %zu\n", sizeof eng, sizeof usr, sizeof u); exit(1); }
        cpu_start(d ? d : "app/build"); *VA(flash_ok) = 1;
    }
    memcpy(VA(eng), (void *)&eng, sizeof eng); memcpy(VA(usr), &usr, sizeof usr); memcpy(VA(u), &u, sizeof u);
    *VA(usr_busy) = usr_busy; memcpy(VA(fm1_ms), &now_, 4); SP = 0x01C7A000u;
}
static void both(const char *w)
{
    long i = 0;
    if (SP != 0x01C7A000u) { printf("%s left the stack at %08x\n", w, SP); exit(1); }
    if (memcmp(VA(eng), (void *)&eng, sizeof eng)) { while (VA(eng)[i] == ((uint8_t *)&eng)[i]) i++; differ(w, i); }
    if (memcmp(VA(usr), &usr, sizeof usr)) { while (VA(usr)[i] == ((uint8_t *)&usr)[i]) i++; differ("the samples", i); }
    if (memcmp(VA(u), &u, sizeof u)) { while (VA(u)[i] == ((uint8_t *)&u)[i]) i++; differ("the panel's state", i); }
    if (*VA(usr_busy) != usr_busy) differ("usr_busy", 0);
    memcpy((void *)&eng, VA(eng), sizeof eng); memcpy(&usr, VA(usr), sizeof usr); memcpy(&u, VA(u), sizeof u);
}
static void same_screen(void) { long i; for (i = 0; i < 240 * 240; i++) if (vfb[i] != fb[i]) { differ("the screen, dot", i); memcpy(fb, vfb, sizeof fb); return; } }
static void vm_init(void) { state_in(); v_app_init(); app_init(); both("app_init"); }
static void vm_splash(void) { state_in(); v_app_splash(); app_splash(); both("app_splash"); same_screen(); }
static void vm_frame(void)
{
    int32_t e[NE]; memcpy(e, enc_, sizeof e); state_in();
    v_app_frame(); lcd_end(); memcpy(enc_, e, sizeof e); app_frame(); nframe++;
    both("app_frame"); same_screen(); if (v_b != ledb || v_k != ledk) differ("the lights", (long)(v_b ^ ledb));
}
static void vm_render(int32_t *lr, uint32_t n, uint32_t g)
{
    uint32_t m = mir, p; state_in(); SP -= 8 * n; p = SP; r[0] = p; r[1] = n; r[2] = g; v_app_render(); SP += 8 * n;
    mir = m; app_render(lr, n, g); nrend++; both("app_render"); if (memcmp(lr, ram + (p - RAM0), 8 * n)) differ("the sound", 0);
    if (v_rtn != rtn || v_sent != sent) differ("MIDI out", (long)v_rtn);
}
static int vm_sysex(const uint8_t *p, uint32_t n)      /* as a computer sends it: F0 .. F7 in packets of three bytes */
{
    static uint8_t f[700]; uint32_t i = 0, k, q, m; int a, b;
    VA(usb)[1] = 1;                      /* a computer is there: usb.config */
    f[0] = 0xF0; memcpy(f + 1, p, n); f[n + 1] = 0xF7; state_in();
    for (; i < n + 2; i++) { r[0] = f[i]; v_sysex_byte(); if (i == 5) { r[0] = 0xF8; v_sysex_byte(); } }    /* (a clock byte may come in between) */
    SP -= 8; q = SP; r[0] = q; r[1] = q + 4; v_ota_frame_get();
    if (r[0] != 1) { printf("a USB frame of %u bytes did not come through\n", n); nbad++; SP += 8; return 0; }
    k = L32(q); m = L32(q + 4); if (m != n || memcmp(at(k, m), p, n)) differ("a USB frame", (long)m);
    r[0] = k; r[1] = m; v_app_sysex(); a = (int)r[0]; SP += 8; { uint32_t z = SP; v_ota_frame_done(); SP = z; } sxn = 0;
    b = app_sysex(p, n); nsx++; both("app_sysex"); if (a != b || (a && (v_sxn != sxn || memcmp(v_sx, sxo, sxn)))) { uint32_t j; printf("%u:", v_sxn); for (j = 0; j < v_sxn; j++) printf(" %02x", v_sx[j]); printf("\n%u:", sxn); for (j = 0; j < sxn; j++) printf(" %02x", sxo[j]); printf("\n"); differ("the answer over USB", a); }
    return a;
}
static void vm_power(void)               /* off and on: the RAM gone, only the flash left */
{
    const char *d = getenv("BUILD"); f_off = 0; f_cut = ~0u; f_ops = 0; e_left = 0; ICFG = 0x300;
    cpu_start(d ? d : "app/build"); *VA(flash_ok) = 1; memset((void *)&eng, 0, sizeof eng); memset(&usr, 0, sizeof usr); memset(&u, 0, sizeof u);
    memset(VA(eng), 0xA5, sizeof eng); memset(VA(usr), 0x5A, sizeof usr);      /* (the pool's RAM comes as it was) */
    SP = 0x01C7A000u; v_app_init(); memcpy((void *)&eng, VA(eng), sizeof eng); memcpy(&usr, VA(usr), sizeof usr); memcpy(&u, VA(u), sizeof u);
}
/* SAVE and the power: all that was saved comes back; if the power goes in the middle, at whichever write or erase, each part
 * comes back whole, as it was before or as it was being saved, and the instrument starts */
static int part(const void *now, const void *a, const void *b, size_t n) { return !memcmp(now, a, n) || !memcmp(now, b, n); }
static void vm_store_test(int part_, int parts)        /* parts 0: some sixty of the operations; else every one, shared out */
{
    static uint8_t f0[sizeof flash]; static eng_t a, b, *e = (eng_t *)&eng; static usr_t ua, ub; uint32_t n, k, i, step; int tried = 0;
    const size_t used = (size_t)((uint8_t *)usr.blk[NUB - eng_usr_free()] - (uint8_t *)&usr);    /* (the rest is not saved: nothing is in it) */
    srand(11); u.ch = C_303; eng.s.bpm = 101; for (i = 0; i < sizeof eng.p; i++) ((uint8_t *)eng.p)[i] = (uint8_t)(rand() % 100); eng_fix(); u.dirty = 1; u.sdirty = 1;
    btn_ = 1u << B_SAVE; vm_frame(); btn_ = 0; vm_frame(); CHECK_(!u.dirty && !strcmp(u.msg, "SAVE DONE"));
    {   /* the same while it plays: the sound's interrupt comes in between the windows, on top of the save */
        int32_t lr[512]; e_play = 1; e_n = 0; eng.playing = 1; eng.want_play = 1; u.dirty = 1; u.sdirty = 1; state_in(); btn_ = 1u << B_SAVE; v_app_frame(); lcd_end(); app_frame(); btn_ = 0; e_play = 0;
        for (i = 0; i < e_n; i++) { app_render(lr, 256, 4096); if (memcmp(lr, e_snd[i], sizeof lr)) { differ("the sound while saving, block", i); break; } }
        memcpy(&u, VA(u), sizeof u);      /* (its frame was drawn after that sound, this computer's before) */
        both("SAVE while playing"); CHECK_(e_n > 20 && !u.dirty && eng.playing); printf("SAVE while playing: %u blocks of sound in between, the same as without it\n", e_n);
    }
    vm_frame(); a = *e; ua = usr; memcpy(f0, flash, sizeof f0);
    vm_power(); CHECK_(!memcmp(&e->s, &a.s, sizeof a.s) && !memcmp(e->p, a.p, sizeof a.p) && !memcmp(&usr, &ua, used));    /* off and on */
    /* another song and other samples over it, the power gone at operation k */
    for (k = 0, step = 1, n = ~0u; k <= n; k += step) {
        memcpy(flash, f0, sizeof f0); vm_power();
        eng.s.bpm = 77; eng.s.par[C_303][3] ^= 21; for (i = 0; i < sizeof eng.p; i++) ((uint8_t *)eng.p)[i] ^= 1; for (i = 0; i < sizeof usr.blk; i += 7) ((uint8_t *)usr.blk)[i] ^= 4;
        eng_fix(); u.dirty = u.sdirty = 1; f_ops = 0; f_cut = n == ~0u ? n : k; state_in(); btn_ = 1u << B_SAVE; v_app_frame(); lcd_end(); btn_ = 0;
        if (n == ~0u) { b = *(eng_t *)VA(eng); ub = *(usr_t *)VA(usr); n = f_ops; step = parts ? (uint32_t)parts : n / 60 + 1; k = (uint32_t)part_ - step; continue; }
        vm_power(); tried++;
        CHECK_(part(&e->s, &a.s, &b.s, sizeof a.s)); for (i = 0; i < NPAT; i += 2) CHECK_(part(&e->p[i], &a.p[i], &b.p[i], 2 * sizeof(pattern_t)));
        CHECK_(usr.magic == ua.magic || !usr.u[2].n); for (i = 0; usr.u[2].n && i * 3840 < used; i++) { size_t l = used - i * 3840; CHECK_(part((uint8_t *)&usr + i * 3840, (uint8_t *)&ua + i * 3840, (uint8_t *)&ub + i * 3840, l > 3840 ? 3840 : l)); }
    }
    printf("SAVE: all back after switching off and on (%u bytes of samples); %u flash operations; the power cut at %d of them: %s\n", (unsigned)used, n, tried, nbad ? "WRONG" : "each time every part was whole, the old one or the new one");
    memcpy(flash, f0, sizeof f0); vm_power();
}
static void vm_frames(const char *name)  /* what the loader page sent (usb_page.js), then SAVE, off and on */
{
    FILE *f = fopen(name, "rb"); uint8_t h[2], d[700]; static usr_t was; uint32_t n, k = 0; int i, got = 0;
    if (!f) { perror(name); exit(2); }
    vm_power();
    while (fread(h, 1, 2, f) == 2) {
        n = h[0] | h[1] << 8; if (n > sizeof d || fread(d, 1, n, f) != n) break;
        CHECK_(d[0] == 0xF0 && d[n - 1] == 0xF7 && vm_sysex(d + 1, n - 2) == 1); if (d[4] != 4) CHECK_(v_sx[5] == 0); k++;
    }
    fclose(f); for (i = 0; i < NUSR; i++) got = usr.u[i].n > got ? usr.u[i].n : got;
    was = usr; now_ += 20; btn_ = 1u << B_SAVE; vm_frame(); btn_ = 0; vm_frame(); CHECK_(got && !strcmp(u.msg, "SAVE DONE"));
    vm_power(); CHECK_(!memcmp(usr.u, was.u, sizeof was.u) && !memcmp(usr.blk, was.blk, (size_t)(NUB - eng_usr_free()) * sizeof usr.blk[0]));
    printf("from the page: %u USB frames, a sample of %.2f s, saved, off and on, there: %s\n", k, got / 22050., nbad ? "WRONG" : "the same");
}
static void vm_end(void) { printf("machine code: %ld refreshes of the screen, %ld blocks of sound, %ld USB frames, %u sectors erased, %u pages written: %s; the stack's deepest %u of 24320 bytes\n", nframe, nrend, nsx, f_erase, f_prog, nbad ? "DIFFERENT" : "each the same as this computer's build", 0x01C7A000u - sp_low); if (nbad || 0x01C7A000u - sp_low > 16000) exit(1); }
#define app_init() vm_init()
#define app_ui_init() (app_ui_init)()
#define app_splash() vm_splash()
#define app_frame() vm_frame()
#define app_render(a, b, c) vm_render(a, b, c)
#define app_sysex(a, b) vm_sysex(a, b)
