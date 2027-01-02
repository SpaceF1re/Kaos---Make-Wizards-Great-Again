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
#define NSONG 64                         /* the playlist: bars, */
#define NTRK 4                           /* and tracks, whose patterns play together */
#define NUSR 4                           /* samples of the player's own, and */
#define NUB 480                          /* the blocks of ADPCM they share: 5.5 s */
#define NBK (NBREAKS + NUSR)
#define NSL 17                           /* a break's regions: 16 slices and the whole loop */
#define NP 21                            /* a channel's parameters: three rows of seven, a row to the seven knobs */
#define NFX 14
#define NCHORD 12
#define SONG_END 255u                    /* the playlist: nothing here, */
#define SONG_HOLD 254u                   /* and the pattern to the left goes on */

typedef struct {
    uint8_t note;                        /* MIDI note, 0 = no note; the break: 36 + slice */
    uint8_t vel;                         /* 1..127; from 110 on an accent */
    uint8_t len;                         /* steps 1..32; bit 7: slide into the next note */
    uint8_t mod;                         /* bits 0-3 chord, 4-5 repeats - 1, 6-7 chance: 100 / 75 / 50 / 25 % */
    uint8_t ps;                          /* bits 0-3 late by so many sixteenths of a step, 4-7 pan, -8..7 */
    int8_t mx;                           /* added to the channel's MODTO control from this step to the next */
} step_t;
typedef struct { step_t s[NCH][NSTEP]; } pattern_t;
typedef struct {                         /* a break's slice: places in fours of samples */
    uint16_t st, en, lp;                 /* start, end, and where a loop goes back to */
    uint8_t vol;                         /* 64: as it is */
    int8_t pit;                          /* semitones */
    uint8_t flag;                        /* bits 0-1 SM_*, bit 2 reverse */
    uint8_t fade;                        /* bits 0-3 fade in, 4-7 fade out, sixteenths of the slice */
} slice_t;
enum { SM_OFF, SM_LOOP, SM_PING, SM_THRU };

enum { A_ARP, A_RATE, A_RANGE, A_GATE, A_LOOP, A_TRANS, A_MODTO, NCS };   /* a channel's settings */
#define NARP 5
enum { M_VOL, M_PAN, M_DLY, M_REV, NMIX };
enum { X_DTIME, X_DFB, X_DTONE, X_RSIZE, X_RTONE, X_PUMP, X_CRUSH, X_BEAT, X_FILT, X_FRES, X_DRIVE, X_LIMIT, X_WIDTH, X_SPREAD };
#define NBEAT 9                          /* X_BEAT: off, four repeats, half speed, reverse, two gates */

typedef struct {                         /* all that is saved, but the patterns */
    uint8_t par[NCH][NP];
    uint8_t mix[NCH][NMIX];
    uint8_t fx[NFX];
    uint8_t song[NTRK][NSONG];
    uint8_t tmute[NTRK];
    uint8_t la, lb;                      /* the playlist's loop: bars la..lb-1; lb 0: all of it */
    uint8_t cs[NCH][NCS];
    slice_t sl[NBK][NSL];
    uint8_t ns[NBK];                     /* how many slices there are, 1..16 */
    uint8_t beats[NBK];                  /* between the whole loop's points; 0: worked out from the tempo it came with */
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
    volatile uint16_t tick;              /* steps since the pattern began: a channel's own LOOP counts these */
    volatile int32_t bkpos;              /* the break's playhead, a sample; -1 silent */
    volatile uint8_t ext;                /* following a MIDI clock */
    volatile uint8_t ev_start, ev_stop, ev_clk;   /* clock out: set by the engine, cleared by the caller */
    volatile float lev;                  /* the output's level, falling */
} eng_t;
extern eng_t eng;
typedef struct {                         /* the player's samples: kept apart from the song, in flash as they are here */
    uint32_t magic;
    struct { uint16_t at, nb; int32_t n; char name[8]; } u[NUSR];   /* first block, blocks, samples */
    uint8_t blk[NUB][BKB / 2 + 3];       /* a block: the decoder's state (2 + 1 bytes), then the ADPCM */
} usr_t;
extern usr_t usr;
extern volatile uint8_t usr_busy;        /* they are being changed: the break's channel keeps off */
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
void eng_fix(void);                      /* what was loaded, made safe */
int eng_songlen(void);                   /* the playlist's bars */
int eng_at(int t, int bar, int *off);    /* the pattern track t plays in a bar, -1 none; off: its step there */
void eng_block(int b, int k, int16_t *o);        /* a break's block k, decoded: BKB samples */
void eng_slice_reset(int b);             /* the markers as they came */
void eng_slice_grid(int b, int n);       /* n equal slices between the whole loop's points */
int eng_slice_auto(int b, int sens);     /* finds the hits: sens 0 only the big ones, 1, 2 the quiet ones too; how many */
const char *eng_bk_name(int b);
int32_t eng_bk_n(int b);                 /* samples, 0 an empty place */
int eng_bk_beats(int b);
int eng_usr_free(void);                  /* blocks */
int eng_usr_begin(int u, int nb, int32_t n, const char *name);    /* place u made ready for nb blocks: 0, or -1 no room */
void eng_usr_end(int u);                 /* all in: its slices found */
void eng_slice_norm(int b);
