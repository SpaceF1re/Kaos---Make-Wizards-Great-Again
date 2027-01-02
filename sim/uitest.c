/* SPDX-License-Identifier: MPL-2.0
 * The whole instrument, played by a script: presses, turns, what must follow, and pictures of each screen. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef VM                                /* in the virtual FM-1 (unit.sh) */
#include "../unit/vmsim.c"
#else
#include "sim.c"
#endif
static int bad; static const char *dir; static double peak;
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\n", __LINE__, #x); bad++; } } while (0)
static void go(int ms)
{
    static int acc; int32_t lr[512]; int i;
    for (; ms > 0; ms -= 5) {
        now_ += 5; app_frame();
        for (acc += 5 * 441; acc >= 2560; acc -= 2560) { app_render(lr, 256, 4096); for (i = 0; i < 512; i++) if (abs(lr[i]) > peak) peak = abs(lr[i]); }
    }
}
static void press(int b) { btn_ |= 1u << b; go(20); btn_ &= ~(1u << b); go(20); }
static void hold(int b, int on) { btn_ = on ? btn_ | 1u << b : btn_ & ~(1u << b); go(40); }
static void key(int k, int v) { vel_[k] = (uint8_t)v; if (v) keys_ |= 1u << k; else keys_ &= ~(1u << k); go(20); }
static void tap(int k) { key(k, 100); key(k, 0); }
static void turn(int e, int d) { enc_[e] += d; go(20); }
static void shot0(const char *n)          /* the screen as it is */
{
    char p[300]; FILE *f; int i;
    if (!dir) return;
    snprintf(p, 300, "%s/%s.ppm", dir, n); f = fopen(p, "wb"); fprintf(f, "P6 240 240 255\n");
    for (i = 0; i < 240 * 240; i++) { int c = fb[i]; fputc((c >> 11) * 255 / 31, f); fputc((c >> 5 & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f); }
    fclose(f);
}
static void shot(const char *n) { go(80); shot0(n); }
static void ui2(void)                    /* the sample's page, the graph, the 303's programmer, the settings, undo, a sample sent */
{
    static const uint8_t W[16] = PLAT_WHITE_KEYS, B[11] = PLAT_BLACK_KEYS; int i, k, n; slice_t *z; uint8_t f[660];
    eng.s.songmode = 0; eng.s.pat = 2; u.page = P_RACK; u.keys_play = 0; hold(B_SEL, 1); tap(B[C_BREAK]); hold(B_SEL, 0);
    press(B_ENV); press(B_ENV); CHECK(u.page == P_WAVE); z = eng.s.sl[0]; turn(EN_SELECT, 4); CHECK(u.sl == 4);
    i = z[4].st; turn(EN_ALGO, 3); CHECK(z[4].st > i && z[3].en == z[4].st && z[4].lp == z[4].st); i = z[4].en; turn(EN_PRESET, -2); CHECK(z[4].en < i && z[5].st == z[4].en);
    turn(EN_K1, 2); CHECK((z[4].flag & 3) == SM_LOOP && z[4].lp > z[4].st); turn(EN_K2, 1); CHECK((z[4].flag & 3) == SM_PING); turn(EN_K3, 5); CHECK(z[4].pit == 5); turn(EN_K4, 4); CHECK(z[4].vol > 64);
    hold(B_LFO, 1); turn(EN_ALGO, 1); CHECK(z[4].flag & 4); turn(EN_PRESET, 3); turn(EN_K1, 4); CHECK(z[4].fade == 0x43); turn(EN_K2, 2); CHECK(u.zoom == 2); shot("wave-lfo"); hold(B_LFO, 0); shot("wave-slice");
    hold(B_LFO, 1); turn(EN_K2, -4); hold(B_LFO, 0);
    turn(EN_SELECT, 99); CHECK(u.sl == 16); turn(EN_PRESET, -5); CHECK(z[16].en < BREAKS[0].n / 4); shot("wave-loop"); key(B[0], 100); go(60); CHECK(eng.bkpos >= 0); key(B[0], 0);
    hold(B_SEL, 1); shot("wave-tools"); tap(W[14]); CHECK(z[4].pit == 0 && z[16].en == BREAKS[0].n / 4 && eng.s.ns[0] == 16); tap(W[3]); CHECK(eng.s.ns[0] == 4); tap(W[1]); CHECK(eng.s.ns[0] >= 10); press(B_REC); CHECK(eng.s.ns[0] == 4); press(B_REC); CHECK(eng.s.ns[0] >= 10);
    tap(W[14]); tap(W[4]); u.sl = 2; tap(W[6]); CHECK(eng.s.ns[0] == 9 && z[2].en == z[3].st); tap(W[7]); CHECK(eng.s.ns[0] == 8); tap(W[14]); eng.s.pat = 10; tap(W[8]); for (i = n = 0; i < 32; i++) n += eng.p[10].s[C_BREAK][i].note != 0; CHECK(n == 16); tap(W[9]); CHECK(eng.p[10].s[C_BREAK][0].note == 51); hold(B_SEL, 0);
    tap(W[5]); CHECK(u.sl == 5);
    /* the graph */
    hold(B_SEL, 1); hold(B_SEL, 0); eng.s.pat = 0; press(B_EDIT); hold(B_SEL, 1); tap(B[C_303]); hold(B_SEL, 0); press(B_EDIT); CHECK(u.page == P_GRAPH); u.lane = L_VEL; u.cursor = 0; i = stp(0)->vel; turn(EN_PRESET, 5); CHECK(stp(0)->vel > i); shot("graph");
    n = stp(2)->vel; k = stp(3)->vel; key(W[2], 90); key(W[3], 90); turn(EN_PRESET, -4); CHECK(stp(2)->vel < n && stp(3)->vel < k); key(W[2], 0); key(W[3], 0);
    go(1200); turn(EN_ALGO, 1); CHECK(u.lane == L_PAN); turn(EN_K2, 3); CHECK(stp(0)->ps >> 4 == 3); hold(B_SEL, 1); press(B_REC); hold(B_SEL, 0); CHECK(stp(0)->ps >> 4 == 0); turn(EN_ALGO, 2); u.cursor = 0; turn(EN_K1, 9); CHECK(stp(31)->mx > stp(8)->mx && stp(8)->mx > 0); shot("graph-mod"); turn(EN_K2, 0); for (i = 0; i < 12; i++) turn(EN_K3, -1); CHECK(stp(31)->mx == 0);
    /* a knob recorded: the steps move it, the knob itself stays */
    press(B_ENV); press(B_PLAY); go(300); press(B_REC); i = eng.s.par[C_303][3]; for (k = 0; k < 12; k++) { turn(EN_K1, 1); go(60); } CHECK(eng.s.par[C_303][3] == i && eng.s.cs[C_303][A_MODTO] == 3); for (k = n = 0; k < 32; k++) n += eng.p[0].s[C_303][k].mx > 0; CHECK(n >= 6); press(B_REC); press(B_PLAY); go(50);
    /* the 303's own way: pitches, then times */
    eng.s.pat = 11; press(B_EDIT); press(B_EDIT); press(B_EDIT); CHECK(u.page == P_303); eng.s.plen[11] = 16;
    tap(7); tap(10); tap(4); tap(19); tap(6); tap(12); tap(0); CHECK(eng.p[11].s[C_303][0].note == 0);
    tap(24); CHECK(u.time); { static const uint8_t T[8] = {0, 2, 4, 0, 0, 2, 2, 0}; for (i = 0; i < 8; i++) tap(T[i]); }
    { const step_t *q = eng.p[11].s[C_303]; CHECK(q[0].note == 36 && (q[0].len & 63) == 2); CHECK(q[2].note == 0); CHECK(q[3].note == 39 && q[3].vel == 122); CHECK(q[4].note == 48 && q[4].len == (128 | 3)); CHECK(q[7].note == 29 && (q[7].len & 63) == 1); }
    shot("prog"); tap(26); CHECK(u.tp == 7); tap(24); shot("prog-pitch");
    /* the settings */
    press(B_GLO); press(B_GLO); CHECK(u.page == P_CHAN); turn(EN_SELECT, 1); CHECK(eng.s.cs[C_303][A_ARP] == 1); turn(EN_K2, 5); CHECK(eng.s.cs[C_303][A_LOOP] == 5); turn(EN_K4, 1); CHECK(eng.s.cs[C_303][A_MODTO] == 4); shot("chan"); turn(EN_SELECT, -1); turn(EN_K2, -5);
    /* a sample over USB: 40 blocks, noise bursts on a quiet ground */
    n = 40; { uint8_t h[18] = {0x7D, 0x4B, 0x4C, 1, 2, 0, 40, 0, 80, 0, 4, 'M', 'Y', ' ', 'D', 'R', 'U', 'M'}; CHECK(app_sysex(h, 18) == 1 && sxo[5] == 0); }
    { uint32_t sum = 0; uint8_t blk[131]; for (i = 0; i < n; i++) { for (k = 0; k < 131; k++) { blk[k] = k == 2 ? (i % 8 == 3 ? 60 : 0) : k < 3 || i % 8 != 3 ? 0 : (uint8_t)(rand() & 0xFF); sum += blk[k]; } f[0] = 0x7D; f[1] = 0x4B; f[2] = 0x4C; f[3] = 2; f[4] = 2; f[5] = 0; f[6] = (uint8_t)i; { int m = 7, j; for (k = 0; k < 131; k += 7) { f[m] = 0; for (j = 0; j < 7 && k + j < 131; j++) { f[m] |= (blk[k + j] >> 7) << j; f[m + 1 + j] = blk[k + j] & 127; } m += j + 1; } CHECK(app_sysex(f, m) == 1 && sxo[5] == 0); } }
      f[3] = 3; f[5] = sum >> 14 & 127; f[6] = sum >> 7 & 127; f[7] = sum & 127; CHECK(app_sysex(f, 8) == 1 && sxo[5] == 0); }
    CHECK(u.page == P_WAVE && eng.s.par[C_BREAK][0] == NBREAKS + 2 && eng.s.ns[NBREAKS + 2] >= 4 && eng.s.beats[NBREAKS + 2] == 4); shot("wave-user"); peak = 0; tap(W[2]); go(100); CHECK(peak > 1e5);
    press(B_SAVE); usr.u[2].n = 0; usr.blk[7][9] ^= 1; k = usr.blk[7][9] ^ 1; app_init(); CHECK(usr.u[2].n == 40 * 256 && usr.blk[7][9] == k); CHECK(eng_bk_n(NBREAKS + 2) == 40 * 256);
    CHECK(app_sysex((const uint8_t *)"\x7DSR", 3) == 0);
    u.page = P_RACK; eng.s.par[C_BREAK][0] = 0;
}
int main(int c, char **v)
{
    static const uint8_t W[16] = PLAT_WHITE_KEYS, B[11] = PLAT_BLACK_KEYS; int i;
    dir = c > 1 ? v[1] : 0;
#ifdef VM
    if (getenv("FRAMES")) { const char *q = getenv("PART"); app_init(); vm_frames(getenv("FRAMES")); vm_store_test(q ? q[0] - '0' : 0, q ? q[2] - '0' : 0); vm_end(); return nbad != 0; }
#endif
    app_splash(); shot0("splash");
    app_init(); app_ui_init(); go(1500); shot("rack");
    CHECK(peak < 50);
    CHECK(eng.p[0].s[C_KICK][1].note == 0); tap(W[1]); CHECK(eng.p[0].s[C_KICK][1].note == 60); tap(W[1]); CHECK(eng.p[0].s[C_KICK][1].note == 0);
    CHECK(ledb >> B_SAVE & 1);
    tap(B[C_303]); CHECK(u.ch == C_303);
    press(B_PLAY); go(900); CHECK(eng.playing); CHECK(peak > 1e6); shot("rack-play"); CHECK(rtn > 20);
    turn(EN_K4, 3); CHECK(eng.s.bpm == 140); turn(EN_K4, -3);
    press(B_ENV); shot("sound303");
    { uint8_t a[7]; memcpy(a, &eng.s.par[C_303][0], 7); for (i = 0; i < 7; i++) enc_[i] = -2; go(20); for (i = 0; i < 7; i++) CHECK(eng.s.par[C_303][i] < a[i]); for (i = 0; i < 7; i++) enc_[i] = 2; go(20); }
    hold(B_LFO, 1); i = eng.s.par[C_303][11]; turn(EN_K2, 3); CHECK(eng.s.par[C_303][11] > i); shot("sound303-lfo"); hold(B_LFO, 0);
    hold(B_SEL, 1); i = eng.s.par[C_303][16]; turn(EN_PRESET, 3); CHECK(eng.s.par[C_303][16] > i); hold(B_SEL, 0);
    for (i = 0; i < 21; i++) mi[miw++ & 255] = 0x0Bu | (0xB0u | C_303) << 8 | (uint32_t)(20 + i) << 16 | (uint32_t)(30 + i) << 24;
    go(20); for (i = 0; i < 21; i++) CHECK(eng.s.par[C_303][i] == 30 + i);
    eng_preset(C_303, 2);
    press(B_SEQ); hold(B_SEL, 1); shot("tools"); tap(B[C_BREAK]); hold(B_SEL, 0); CHECK(u.ch == C_BREAK);
    turn(EN_ALGO, 2); go(5000); CHECK(eng.cur == 2); press(B_ENV); shot("break"); press(B_ENV); CHECK(u.page == P_WAVE); shot("wave"); press(B_EDIT); shot("roll-break");
    turn(EN_SELECT, 3); CHECK(u.cursor == 4); hold(B_SEL, 1); tap(B[C_JUNO]); hold(B_SEL, 0); eng.s.pat = 1; go(4000);
    turn(EN_SELECT, -9); go(20); CHECK(stp(0)->note == 57); shot("roll-juno"); turn(EN_ALGO, 2); CHECK(eng.p[1].s[C_JUNO][0].note == 59); turn(EN_ALGO, -2);
    turn(EN_PRESET, -1); CHECK((eng.p[1].s[C_JUNO][0].mod & 15) == 10); turn(EN_PRESET, 1);
    turn(EN_K1, -9); CHECK(eng.p[1].s[C_JUNO][0].note == 0); turn(EN_ALGO, 1); CHECK(eng.p[1].s[C_JUNO][0].note);
    press(B_GLO); shot("mixer"); tap(W[0]); CHECK(eng.s.mute[0]); tap(W[0]); CHECK(!eng.s.mute[0]); tap(B[5]); CHECK(eng.s.mute[0] && !eng.s.mute[5]); tap(B[5]); CHECK(!eng.s.mute[0]);
    press(B_FX); key(W[3], 100); CHECK(eng.beat_hold == 3); go(600); shot("fx"); key(W[3], 0); CHECK(eng.beat_hold == 0);
    press(B_ARP); press(B_ARP); CHECK(eng.s.songmode); go(200); shot("song"); tap(W[7]); CHECK(eng.s.song[0][0] == 7 && eng.s.song[0][1] == SONG_HOLD && u.scur == 2); turn(EN_SELECT, -9); tap(W[0]);
    turn(EN_ALGO, 1); CHECK(u.trk == 1); turn(EN_ALGO, -1); turn(EN_SELECT, -9); turn(EN_SELECT, 4); tap(B[4]); turn(EN_SELECT, 3); tap(B[5]); CHECK(eng.s.la == 4 && eng.s.lb == 8); shot("song-loop"); tap(B[6]); CHECK(!eng.s.lb); tap(B[1]); CHECK(eng.s.tmute[1]); tap(B[1]);
    press(B_PLAY); go(6000); peak = 0; go(500); CHECK(!eng.playing); CHECK(peak < 100000);
    ui2();
    /* step recording, stopped */
    press(B_ARP); turn(EN_SELECT, 0); press(B_SEQ); hold(B_SEL, 1); tap(B[C_202]); hold(B_SEL, 0); eng.s.songmode = 0; eng.s.pat = 9; u.cursor = 0;
    press(B_REC); CHECK(u.keys_play); tap(0); tap(4); tap(7); CHECK(eng.p[9].s[C_202][0].note == 29 && eng.p[9].s[C_202][1].note == 33 && eng.p[9].s[C_202][2].note == 36); press(B_REC);
    /* save, and a new start */
    press(B_SAVE); CHECK(!u.dirty); eng_demo(); memset(&u, 0, sizeof u); app_init(); CHECK(eng.p[9].s[C_202][1].note == 33); CHECK(eng.s.pat == 9);
    /* MIDI clock: 24 a beat at 120 */
    eng.s.pat = 0; mi[miw++ & 255] = 0xFA0F; for (i = 0; i < 24 * 9; i++) { mi[miw++ & 255] = 0xF80F; go(i % 6 ? 20 : 25); }
    CHECK(eng.ext && eng.playing); CHECK(eng.step == 35 % 32); CHECK(eng.s.bpm >= 118 && eng.s.bpm <= 122); mi[miw++ & 255] = 0xFC0F; go(50); CHECK(!eng.playing);
    /* the clean start-over wants asking twice */
    u.page = P_RACK; u.keys_play = 0; hold(B_SEL, 1); tap(W[14]); CHECK(eng.p[9].s[C_202][1].note == 33); tap(W[14]); CHECK(eng.p[9].s[C_202][1].note == 0); hold(B_SEL, 0);
    if (dir) { eng_demo(); u.btn = btn_ = 0; eng.s.pat = 4; u.ch = C_303; u.half = 0; u.keys_play = 0; page(P_RACK); u.cursor = 0; press(B_PLAY); go(3300); shot("card"); press(B_PLAY); }
    /* a monkey at the panel */
    srand(3);
    for (i = 0; i < 20000; i++) { int r = rand() % 10; if (r < 3) btn_ ^= 1u << rand() % NB; else if (r < 7) { int k = rand() % NKEYS; if (keys_ >> k & 1) keys_ &= ~(1u << k); else { vel_[k] = 1 + rand() % 127; keys_ |= 1u << k; } } else enc_[rand() % NE] += rand() % 9 - 4; go(5); }
#ifdef VM
    btn_ = keys_ = 0; go(50); vm_end();
#endif
    printf(bad ? "%d FAILED\n" : "panel: all checks passed\n", bad);
    return bad != 0;
}
