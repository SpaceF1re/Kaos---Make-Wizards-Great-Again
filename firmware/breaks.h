/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#define NBREAKS 8
#define BKB 256                          /* samples a block of ADPCM: the decoder can start at any of them */
typedef struct {
    const char *name;
    float bpm;
    int n;                               /* samples, 22,050 Hz */
    const unsigned short *st;            /* where the 16 slices start, in fours of samples */
    const unsigned char *data;           /* IMA ADPCM, low nibble first */
    const short *pred;                   /* the decoder's state where each block starts */
    const unsigned char *idx;
} break_t;
extern const break_t BREAKS[NBREAKS];
