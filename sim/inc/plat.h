/* SPDX-License-Identifier: MPL-2.0
 * The simulator's stand-in for fm1-base's plat.h: only what KAOS LOOPS calls. */
#pragma once
#include <stdint.h>
enum { B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, B_OCTDN, B_OCTUP, NB };
enum { EN_SELECT, EN_ALGO, EN_PRESET, EN_K1, EN_K2, EN_K3, EN_K4, NE };
#define NKEYS 27
#define PLAT_WHITE_KEYS {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26}
#define PLAT_BLACK_KEYS {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25}
#define TO_USB 1u
#define PLAT_RAM_CODE
#define PLAT_FAR(f) (&(f))
static inline int32_t clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
uint32_t plat_ms(void);
uint32_t plat_buttons(void);
int32_t plat_enc(int e);
void plat_leds(uint32_t b, uint32_t k);
void plat_glow(int on);
int plat_midi_in(uint32_t *pkt, int *port);
void plat_midi_send(uint32_t pkt, uint32_t to);
int plat_store_load(uint32_t o, void *d, uint32_t max);
int plat_store_save(uint32_t o, const void *s, uint32_t n);
int plat_sysex_send(const uint8_t *p, uint32_t n);
void touch_on(int on);
void touch_poll(void);
uint32_t touch_keys(void);
uint8_t touch_vel(uint32_t k);
