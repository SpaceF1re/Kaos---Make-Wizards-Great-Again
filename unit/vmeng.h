/* SPDX-License-Identifier: MPL-2.0 */
/* For a test of the engine alone: its state is the virtual FM-1's, at the addresses the build gave it (at.h). */
#pragma once
#include "engine.h"
#include "at.h"
extern uint8_t ram[];
#define eng (*(eng_t *)(ram + (AT_eng - 0x01C00000)))
#define usr (*(usr_t *)(ram + (AT_usr - 0x01C00000)))
