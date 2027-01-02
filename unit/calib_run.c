/* SPDX-License-Identifier: MPL-2.0 */
#include <stdio.h>
#include "cpu.h"
void v_k_mix(void); void v_k_biquad(void); void v_k_lin(void); void v_k_four(void);
void hook(const char *n) { cpu_bad(n, 0); }
void cpu_irq(int on) { (void)on; }
int main(void)
{
    static const struct { const char *n; void (*f)(void); double real; } K[4] = {{"mix", v_k_mix, 10.6}, {"filter section", v_k_biquad, 30}, {"2-point", v_k_lin, 23}, {"4-point", v_k_four, 62}};
    int i, k;
    for (k = 0; k < 4; k++) {
        double lo, hi;
        memset(ram, 0, sizeof ram); for (i = 0; i < 8; i++) S32(RAM0 + 0x3000 + 4 * i, U(i == 7 ? 58982.f : .1f * i));
        r[0] = RAM0 + 0x1000; r[1] = RAM0 + 0x2000; r[2] = 256; r[3] = k ? RAM0 + 0x3000 : U(.5f); SP = 0x01C7A000u;
        n_ins = n_load = n_fpu = n_jump = n_div = 0; K[k].f();
        lo = (double)(n_ins + n_div * 12) / 256; hi = (double)(n_ins + (n_load + n_fpu) * 3 + n_jump * 7 + n_div * 24) / 256;
        printf("%-15s low %5.1f  high %5.1f  an FM-1 %5.1f: %.2f of the way  (ins %.1f load %.1f fpu %.1f jump %.2f)\n", K[k].n, lo, hi, K[k].real, (K[k].real - lo) / (hi - lo), n_ins / 256., n_load / 256., n_fpu / 256., n_jump / 256.);
    }
    return 0;
}
