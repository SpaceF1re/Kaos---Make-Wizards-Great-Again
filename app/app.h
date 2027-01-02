/* SPDX-License-Identifier: MPL-2.0
 * KAOS LOOPS on the FM-1: the app's half of fm1-base's contract (its include/plat.h, device/unity.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "KAOS LOOPS"
#define APP_SPLASH_RGB RGB(255, 122, 0)
#define APP_BLOCK 256u
#define APP_CANVAS_PX (240u * 60u)       /* the screen is drawn in four strips */
#define APP_TOUCH                        /* velocity from the keys */
#define APP_OVERLOAD                     /* the render took too long: fewer voices */

#define FM1B_ERASE_SLICED 1              /* SAVE while it plays: the flash erased 1 ms at a time, the sound on between */
#define APP_SPLASH                       /* the title at the start: app_splash */
#define APP_SYSEX                        /* samples from a computer: app_sysex */

/* the song (sounds, mixer, effects, playlist, slices), the panel's calibration (the platform's), the patterns two to an
 * object, the player's samples (OBJ_S0 on: 3,840 bytes each) */
#define NSOBJ 17u
enum { OBJ_SONG, OBJ_PANEL, OBJ_P0, OBJ_S0 = OBJ_P0 + 8, OBJ_NOBJ = OBJ_S0 + 17 };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xCC000u, 0xCE000u, 0xD0000u, 0xD2000u, 0xD4000u, 0xD6000u, 0xD8000u, 0xDA000u, \
                       0xAA000u, 0xAC000u, 0xAE000u, 0xB0000u, 0xB2000u, 0xB4000u, 0xB6000u, 0xB8000u, 0xBA000u, 0xBC000u, \
                       0xBE000u, 0xC0000u, 0xC2000u, 0xC4000u, 0xC6000u, 0xC8000u, 0xCA000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
void app_overload(void);
void app_splash(void);
int app_sysex(const uint8_t *p, uint32_t n);
