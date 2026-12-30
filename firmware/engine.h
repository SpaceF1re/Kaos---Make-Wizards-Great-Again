/* SPDX-License-Identifier: MPL-2.0
 * KAOS LOOPS: the engine. Nothing of the platform's in here: the same code runs on the FM-1, in the test program and in
 * the browser. The audio side calls eng_process, 16 frames at a time; the screen's side writes eng's fields (single
 * bytes) and posts notes with eng_note. */
#pragma once
#include <stdint.h>
#include "breaks.h"
#if defined(__PI32V2__)                  /* the FM-1: big buffers go in fm1-base's pool of RAM (its PLAT_POOL) */
#define ENG_POOL __attribute__((section(".pool")))
#else
#define ENG_POOL
#endif
#define SRATE 44100.0f
#define CK 16                            /* frames a call: the control rate, 0.36 ms */
enum { C_KICK, C_SNARE, C_CLAP, C_HAT, C_BREAK, C_303, C_202, C_JUNO, C_OBX, NCH };
#define NSTEP 32
#define NPAT 16
#define NSONG 64
#define NP 21                            /* a channel's parameters: three rows of seven, a row to the seven knobs */
#define NFX 14
#define NCHORD 12
#define SONG_END 255u

typedef struct {
    uint8_t note;                        /* MIDI note, 0 = no note; the break: 36 + slice */
    uint8_t vel;                         /* 1..127; from 110 on an accent */
    uint8_t len;                         /* steps 1..32; bit 7: slide into the next note */
    uint8_t mod;                         /* bits 0-3 chord, 4-5 repeats - 1, 6-7 chance: 100 / 75 / 50 / 25 % */
} step_t;
typedef struct { step_t s[NCH][NSTEP]; } pattern_t;

enum { M_VOL, M_PAN, M_DLY, M_REV, NMIX };
enum { X_DTIME, X_DFB, X_DTONE, X_RSIZE, X_RTONE, X_PUMP, X_CRUSH, X_BEAT, X_FILT, X_FRES, X_DRIVE, X_LIMIT, X_WIDTH, X_SPREAD };
#define NBEAT 9                          /* X_BEAT: off, four repeats, half speed, reverse, two gates */

typedef struct {                         /* all that is saved, but the patterns */
    uint8_t par[NCH][NP];
    uint8_t mix[NCH][NMIX];
    uint8_t fx[NFX];
    uint8_t song[NSONG];
    uint8_t plen[NPAT];                  /* 16 or 32 */
    uint8_t mute[NCH];
    uint8_t preset[NCH];
    uint8_t bpm;                         /* 40..240 */
    uint8_t swing;                       /* 0..100 */
    uint8_t songmode, pat;
} set_t;

typedef struct {
    set_t s;
    pattern_t p[NPAT];
    /* the screen's side asks, the audio side answers */
    volatile uint8_t want_play, beat_hold;   /* beat_hold: a held key's X_BEAT, 0 none */
    volatile uint8_t polymax;            /* voices a chord synth may use (the CPU's guard) */
    volatile uint8_t playing, step, cur, songpos;
    volatile uint8_t hit[NCH];           /* counts up at each note, for the lights */
    volatile uint8_t ext;                /* following a MIDI clock */
    volatile uint8_t ev_start, ev_stop, ev_clk;   /* clock out: set by the engine, cleared by the caller */
    volatile float lev;                  /* the output's level, falling */
} eng_t;
extern eng_t eng;
extern const char *const CH_NAME[NCH];
extern const char *const PAR_NAME[NCH][NP];
extern const char *const FX_NAME[NFX];
extern const char *const CHORD_NAME[NCHORD];
extern const char *const BEAT_NAME[NBEAT];
extern const int8_t CHORD[NCHORD][4];   /* semitones over the root, -1 none */
#define CHORD_TONE(c, i) CHORD[c][i]

void eng_init(void);                     /* the factory song, silence */
void eng_reset_audio(void);
void eng_demo(void);
int eng_npreset(int ch);
const char *eng_preset_name(int ch, int i);
void eng_preset(int ch, int i);
void eng_note(int ch, int note, int vel);    /* vel 0: off. From one context only */
void eng_ext(int msg);                   /* the MIDI clock's bytes 0xF8 0xFA 0xFB 0xFC, from the audio side */
void eng_process(float *l, float *r);    /* CK frames, about -1..1 */
void eng_panic(void);
