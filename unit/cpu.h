/* SPDX-License-Identifier: MPL-2.0 */
/* What the C from pi32v2.py runs on: sixteen registers, the FM-1's memory, and counters. */
#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#pragma GCC diagnostic ignored "-Wunused-label"
extern uint32_t r[16], SP, RETS, ICFG, sp_low;    /* ICFG 0x300: the interrupts on */
void hook(const char *name);              /* a call the harness answers: arguments in r0..r3 and on the stack */
void cpu_call(uint32_t addr);             /* a call through a pointer */
typedef struct { uint32_t at; void (*f)(void); } cpu_fn;
extern const cpu_fn CPU_FN[];             /* every function translated, by its address */
void cpu_irq(int on);
void cpu_bad(const char *what, uint32_t addr);
const uint8_t *cpu_dev(uint32_t a);       /* a read of anything else: the harness's, if it has one */
/* memory: the flash as the CPU maps it, and the RAM; anything else stops the run */
#define XIP0 0x02000000u
#define XIPN 0x000A0000u
#define RAM0 0x01C00000u
#define RAMN 0x00080000u
extern uint8_t xip[XIPN + 8], ram[RAMN + 8];
/* the caches as JieLi's AC79 has them: what they miss is counted, not timed */
extern uint64_t n_ins, n_pair, n_div, n_load, n_store, n_imiss, n_dmiss, n_jump, n_fpu;
void cache_i(uint32_t line);
void cache_d(uint32_t a);
extern uint32_t i_line;
#define T(a) (n_ins++, ((a) >> 5) != i_line ? cache_i((a) >> 5) : (void)0)
#define T2(a) (n_pair++, ((a) >> 5) != i_line ? cache_i((a) >> 5) : (void)0)
static inline const uint8_t *rd(uint32_t a, uint32_t n)
{
    n_load++;
    if (a & (n - 1)) cpu_bad("a read that is not aligned", a);
    if (a - RAM0 < RAMN) return ram + (a - RAM0);
    if (a - XIP0 < XIPN) { cache_d(a); return xip + (a - XIP0); }
    return cpu_dev(a);
}
static inline uint8_t *wr(uint32_t a, uint32_t n)
{
    n_store++;
    if (a & (n - 1)) cpu_bad("a write that is not aligned", a);
    if (a - RAM0 < RAMN) return ram + (a - RAM0);
    cpu_bad("a write outside the RAM", a);
    return ram;
}
static inline uint32_t L8(uint32_t a) { return *rd(a, 1); }
static inline uint32_t L16(uint32_t a) { uint16_t v; memcpy(&v, rd(a, 2), 2); return v; }
static inline uint32_t L32(uint32_t a) { uint32_t v; memcpy(&v, rd(a, 4), 4); return v; }
static inline void S8(uint32_t a, uint32_t v) { *wr(a, 1) = (uint8_t)v; }
static inline void S16(uint32_t a, uint32_t v) { uint16_t h = (uint16_t)v; memcpy(wr(a, 2), &h, 2); }
static inline void S32(uint32_t a, uint32_t v) { memcpy(wr(a, 4), &v, 4); }
static inline float F(uint32_t v) { float f; memcpy(&f, &v, 4); return f; }
static inline uint32_t U(float f) { uint32_t v; memcpy(&v, &f, 4); return v; }
#define FO(a, b) (F(a) == F(a) && F(b) == F(b))
#define STK (SP < sp_low ? (sp_low = SP) : 0)
#define CALL(f, a) do { RETS = (a); f(); } while (0)
#define CPU_END(n) cpu_bad("ran past the end of " n, 0)
static inline uint32_t SHL(uint32_t a, uint32_t n) { return n > 31 ? 0 : a << n; }
static inline uint32_t SHR(uint32_t a, uint32_t n) { return n > 31 ? 0 : a >> n; }
static inline uint32_t SAR(uint32_t a, uint32_t n) { return (uint32_t)((int32_t)a >> (n > 31 ? 31 : n)); }
static inline uint32_t DIVu(uint32_t a, uint32_t b) { n_div++; if (!b) cpu_bad("a division by zero", a); return a / b; }
static inline uint32_t DIVRu(uint32_t a, uint32_t b) { n_div++; if (!b) cpu_bad("a division by zero", a); return a % b; }
static inline uint32_t DIVs(uint32_t a, uint32_t b) { n_div++; if (!b) cpu_bad("a division by zero", a); return (uint32_t)((int32_t)a / (int32_t)b); }
static inline uint32_t DIVRs(uint32_t a, uint32_t b) { n_div++; if (!b) cpu_bad("a division by zero", a); return (uint32_t)((int32_t)a % (int32_t)b); }
static inline uint32_t FTOI(uint32_t v)
{
    float f = F(v);
    if (!(f > -2147483904.0f && f < 2147483648.0f)) { cpu_bad("a float that does not fit an int", v); return 0; }
    return (uint32_t)(int32_t)f;
}
static inline uint32_t FTOU(uint32_t v)
{
    float f = F(v);
    if (!(f > -1.0f && f < 4294967296.0f)) { cpu_bad("a float that does not fit an unsigned", v); return 0; }
    return (uint32_t)f;
}
#define SMAX(a, b) ((int32_t)(a) > (int32_t)(b) ? (a) : (b))
#define SMIN(a, b) ((int32_t)(a) < (int32_t)(b) ? (a) : (b))
#define UMAX(a, b) ((a) > (b) ? (a) : (b))
#define UMIN(a, b) ((a) < (b) ? (a) : (b))
#define FMAX(a, b) U(fmaxf(F(a), F(b)))
#define FMIN(a, b) U(fminf(F(a), F(b)))
#define UEXTRA(a, p, l) (((a) >> (p)) & (uint32_t)((1ull << (l)) - 1))
#define SEXTRA(a, p, l) ((uint32_t)((int32_t)((a) << (32 - (p) - (l))) >> (32 - (l))))
#define INSERT(d, s, p, l) (((d) & ~((uint32_t)((1ull << (l)) - 1) << (p))) | (((s) & (uint32_t)((1ull << (l)) - 1)) << (p)))
#define CLZ(a) ((a) ? (uint32_t)__builtin_clz(a) : 32u)
#define REV8(a) __builtin_bswap32(a)
#define ABS(a) ((int32_t)(a) < 0 ? 0u - (a) : (a))
