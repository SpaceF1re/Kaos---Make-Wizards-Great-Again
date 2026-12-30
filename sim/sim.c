/* SPDX-License-Identifier: MPL-2.0
 * KAOS LOOPS on a computer: the panel, the canvas and the store in RAM, around the same app.c and engine the FM-1 runs.
 * For the browser (-DWEB, clang --target=wasm32) or, with a main of its own, for the scripted test. */
#include "app.h"
static uint16_t fb[240 * 240], cv[APP_CANVAS_PX];
static uint32_t cw, chh, btn_, keys_, ledb, ledk, now_;
static int32_t enc_[NE];
static uint8_t vel_[NKEYS], store[OBJ_NOBJ][3840];
static int32_t stn[OBJ_NOBJ];
static uint32_t mi[256], miw, mir, rtn, sent;
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
static void cv_begin(uint32_t w, uint32_t h, uint16_t bg)
{
    uint32_t i;
    cw = w;
    chh = h;
    for (i = 0; i < w * h; i++)
        cv[i] = bg;
}
static void cv_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    int32_t i, j;
    for (j = y < 0 ? 0 : y; j < y + h && j < (int32_t)chh; j++)
        for (i = x < 0 ? 0 : x; i < x + w && i < (int32_t)cw; i++)
            cv[(uint32_t)j * cw + (uint32_t)i] = c;
}
static void cv_blit(uint32_t x, uint32_t y)
{
    uint32_t i;
    (void)x;
    for (i = 0; i < cw * chh; i++)
        fb[y * 240u + i] = cv[i];
}
uint32_t plat_ms(void) { return now_; }
uint32_t plat_buttons(void) { return btn_; }
int32_t plat_enc(int e) { int32_t d = enc_[e]; enc_[e] = 0; return d; }
void plat_leds(uint32_t b, uint32_t k) { ledb = b; ledk = k; }
void plat_glow(int on) { (void)on; }
int plat_midi_in(uint32_t *p, int *port) { if (mir == miw) return 0; *p = mi[mir++ & 255u]; if (port) *port = 0; return 1; }
void plat_midi_send(uint32_t p, uint32_t to) { (void)p; (void)to; sent++; }
int plat_midi_rt(uint32_t p) { (void)p; rtn++; return 1; }
int plat_store_load(uint32_t o, void *d, uint32_t max) { int32_t i; if (!stn[o] || stn[o] > (int32_t)max) return -1; for (i = 0; i < stn[o]; i++) ((uint8_t *)d)[i] = store[o][i]; return stn[o]; }
int plat_store_save(uint32_t o, const void *s, uint32_t n) { uint32_t i; if (n > 3840u) return -1; for (i = 0; i < n; i++) store[o][i] = ((const uint8_t *)s)[i]; stn[o] = (int32_t)n; return 0; }
static uint8_t sxo[128];
static uint32_t sxn;
int plat_sysex_send(const uint8_t *p, uint32_t n) { uint32_t i; for (i = 0; i < n && i < 128u; i++) sxo[i] = p[i]; sxn = i; return 0; }
void touch_on(int on) { (void)on; }
void touch_poll(void) {}
uint32_t touch_keys(void) { return keys_; }
uint8_t touch_vel(uint32_t k) { return vel_[k]; }
#include "../firmware/app.c"
#ifdef WEB
#define EX(n) __attribute__((export_name(#n)))
void *memcpy(void *d, const void *s, __SIZE_TYPE__ n) { uint8_t *a = d; const uint8_t *b = s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, __SIZE_TYPE__ n) { uint8_t *a = d; while (n--) *a++ = (uint8_t)c; return d; }
static uint32_t rgba[240 * 240];
static int32_t abuf[512];
static float fbuf[512];
EX(init) void w_init(void) { app_init(); app_ui_init(); }
EX(store) uint8_t *w_store(int o) { return store[o]; }
EX(stsize) int w_stsize(int o, int n) { if (n >= 0) stn[o] = n; return stn[o]; }
EX(nobj) int w_nobj(void) { return OBJ_NOBJ; }
EX(btn) void w_btn(int b, int on) { btn_ = on ? btn_ | 1u << b : btn_ & ~(1u << b); }
EX(key) void w_key(int k, int v) { if (v) { vel_[k] = (uint8_t)v; keys_ |= 1u << k; } else keys_ &= ~(1u << k); }
EX(enc) void w_enc(int e, int d) { enc_[e] += d; }
EX(midi) void w_midi(uint32_t p) { mi[miw++ & 255u] = p; }
static uint8_t sxi[700];
EX(sxin) uint8_t *w_sxin(void) { return sxi; }
EX(sxout) uint8_t *w_sxout(void) { return sxo; }
EX(sysex) int w_sysex(int n) { return app_sysex(sxi, (uint32_t)n); }
EX(ledb) uint32_t w_ledb(void) { return ledb; }
EX(ledk) uint32_t w_ledk(void) { return ledk; }
EX(frame) uint32_t *w_frame(uint32_t ms)
{
    uint32_t i;
    now_ = ms;
    app_frame();
    for (i = 0; i < 240u * 240u; i++) {
        uint32_t c = fb[i], r = c >> 11, g = c >> 5 & 63u, b = c & 31u;
        rgba[i] = 0xFF000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2);
    }
    return rgba;
}
EX(audio) float *w_audio(uint32_t vol)       /* 256 frames, interleaved */
{
    int i;
    app_render(abuf, 256, vol);
    for (i = 0; i < 512; i++)
        fbuf[i] = (float)abuf[i] / 8388608.0f;
    return fbuf;
}
#endif
