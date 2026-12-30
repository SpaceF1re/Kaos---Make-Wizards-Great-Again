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

/* the song (sounds, mixer, effects, playlist), the panel's calibration (the platform's), the patterns three to an object */
enum { OBJ_SONG, OBJ_PANEL, OBJ_P0, OBJ_P1, OBJ_P2, OBJ_P3, OBJ_P4, OBJ_P5, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xD0000u, 0xD2000u, 0xD4000u, 0xD6000u, 0xD8000u, 0xDA000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);
void app_overload(void);
