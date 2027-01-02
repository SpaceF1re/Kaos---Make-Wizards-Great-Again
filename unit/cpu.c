/* SPDX-License-Identifier: MPL-2.0 */
/* The virtual FM-1's memory, caches and traps. The program in it comes from the build's own section images. */
#include <stdio.h>
#include <stdlib.h>
#include "cpu.h"
uint32_t r[16], SP, RETS, ICFG = 0x300, sp_low;
uint8_t xip[XIPN + 8], ram[RAMN + 8];
uint64_t n_ins, n_pair, n_div, n_load, n_store, n_imiss, n_dmiss, n_jump, n_fpu;
uint32_t i_line;
/* 8 ways of 4 KiB, lines of 32 bytes, the one longest unused goes (bsp/chip/fm1_cache_ram.h); the code's own the same */
static uint32_t it[128][8], dt[128][8];
uint32_t cache_mask = 127;               /* 63: half the size */
void cache_empty(void) { memset(it, 0, sizeof it); memset(dt, 0, sizeof dt); i_line = 0; }
static int look(uint32_t (*t)[8], uint32_t line)
{
    uint32_t *s = t[line & cache_mask], i, tag = line | 0x80000000u;
    if (s[0] == tag) return 1;
    for (i = 1; i < 7 && s[i] != tag; i++) ;
    { int hit = s[i] == tag; memmove(s + 1, s, i * 4); s[0] = tag; return hit; }
}
void cache_i(uint32_t line)
{
    i_line = line;
    if (line >= XIP0 >> 5 && !look(it, line)) n_imiss++;
}
void cache_d(uint32_t a) { if (!look(dt, a >> 5)) n_dmiss++; }
void cpu_bad(const char *what, uint32_t addr)
{
    int i;
    printf("STOP: %s, %08x (after %llu instructions, the last near %08x)\n", what, addr, (unsigned long long)n_ins, i_line << 5);
    for (i = 0; i < 16; i++) printf("r%d %08x%s", i, r[i], i % 8 == 7 ? "\n" : "  ");
    printf("sp %08x rets %08x\n", SP, RETS); fflush(stdout); abort();
}
__attribute__((weak)) const uint8_t *cpu_dev(uint32_t a) { cpu_bad("a read outside the memory", a); return xip; }
void cpu_call(uint32_t a)
{
    const cpu_fn *f;
    for (f = CPU_FN; f->f; f++) if (f->at == a) { f->f(); return; }
    cpu_bad("a call to what is no function", a);
}
static uint32_t load(const char *dir, const char *name, uint8_t *to, uint32_t room)
{
    char p[400]; FILE *f; uint32_t n;
    snprintf(p, sizeof p, "%s/%s", dir, name);
    if (!(f = fopen(p, "rb"))) { perror(p); exit(2); }
    n = (uint32_t)fread(to, 1, room, f); fclose(f);
    return n;
}
void cpu_start(const char *dir)          /* as the start code leaves it: the RAM's code and data copied, the rest zero */
{
    memset(ram, 0, sizeof ram); memset(xip, 0xFF, sizeof xip);
    load(dir, "text.bin", xip + 0x120, XIPN - 0x120);
    load(dir, "ramtext.bin", ram, 0x8000);
    load(dir, "data.bin", ram + 0x8000, 0x18000);
    SP = 0x01C7A000u; if (!sp_low) sp_low = SP;
}
