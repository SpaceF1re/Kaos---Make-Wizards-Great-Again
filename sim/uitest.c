/* SPDX-License-Identifier: MPL-2.0
 * The whole instrument, played by a script: presses, turns, what must follow, and pictures of each screen. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim.c"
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
static void shot(const char *n)
{
    char p[300]; FILE *f; int i;
    go(80); if (!dir) return;
    snprintf(p, 300, "%s/%s.ppm", dir, n); f = fopen(p, "wb"); fprintf(f, "P6 240 240 255\n");
    for (i = 0; i < 240 * 240; i++) { int c = fb[i]; fputc((c >> 11) * 255 / 31, f); fputc((c >> 5 & 63) * 255 / 63, f); fputc((c & 31) * 255 / 31, f); }
    fclose(f);
}
int main(int c, char **v)
{
    static const uint8_t W[16] = PLAT_WHITE_KEYS, B[11] = PLAT_BLACK_KEYS; int i;
    dir = c > 1 ? v[1] : 0;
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
    turn(EN_ALGO, 2); go(5000); CHECK(eng.cur == 2); press(B_ENV); shot("break"); press(B_EDIT); shot("roll-break");
    turn(EN_SELECT, 3); CHECK(u.cursor == 4); hold(B_SEL, 1); tap(B[C_JUNO]); hold(B_SEL, 0); eng.s.pat = 1; go(4000);
    turn(EN_SELECT, -9); go(20); CHECK(stp(0)->note == 57); shot("roll-juno"); turn(EN_ALGO, 2); CHECK(eng.p[1].s[C_JUNO][0].note == 59); turn(EN_ALGO, -2);
    turn(EN_PRESET, -1); CHECK((eng.p[1].s[C_JUNO][0].mod & 15) == 10); turn(EN_PRESET, 1);
    turn(EN_K1, -9); CHECK(eng.p[1].s[C_JUNO][0].note == 0); turn(EN_ALGO, 1); CHECK(eng.p[1].s[C_JUNO][0].note);
    press(B_GLO); shot("mixer"); tap(W[0]); CHECK(eng.s.mute[0]); tap(W[0]); CHECK(!eng.s.mute[0]); tap(B[5]); CHECK(eng.s.mute[0] && !eng.s.mute[5]); tap(B[5]); CHECK(!eng.s.mute[0]);
    press(B_FX); key(W[3], 100); CHECK(eng.beat_hold == 3); go(600); shot("fx"); key(W[3], 0); CHECK(eng.beat_hold == 0);
    press(B_ARP); press(B_ARP); CHECK(eng.s.songmode); go(200); shot("song"); tap(W[7]); CHECK(eng.s.song[0] == 7 && u.scur == 1); eng.s.song[0] = 0;
    press(B_PLAY); go(6000); peak = 0; go(500); CHECK(!eng.playing); CHECK(peak < 100000);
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
    printf(bad ? "%d FAILED\n" : "panel: all checks passed\n", bad);
    return bad != 0;
}
