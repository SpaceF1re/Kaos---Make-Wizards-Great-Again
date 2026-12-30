/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
#define NBREAKS 6
typedef struct {
    const char *name;
    float bpm;
    unsigned slen;                       /* samples a slice (an eighth note), 22,050 Hz */
    const unsigned char *data;           /* IMA ADPCM, low nibble first, the 16 slices in a row */
    const short *pred;                   /* the decoder's state where each slice starts */
    const unsigned char *idx;
} break_t;
extern const break_t BREAKS[NBREAKS];
