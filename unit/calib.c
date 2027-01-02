/* SPDX-License-Identifier: MPL-2.0 */
/* The loops fm1-base's bsp/docs/ACCEL.md gives an FM-1's measured cycles for, written plainly and built with the same compiler:
 * what the virtual CPU counts for them says where between its two counts the real one lies. */
typedef float f32;
void k_mix(f32 *y, const f32 *x, int n, f32 g)          /* 10.6 a sample */
{
    int i;
    for (i = 0; i < n; i += 8) {
        y[i] += x[i] * g; y[i + 1] += x[i + 1] * g; y[i + 2] += x[i + 2] * g; y[i + 3] += x[i + 3] * g;
        y[i + 4] += x[i + 4] * g; y[i + 5] += x[i + 5] * g; y[i + 6] += x[i + 6] * g; y[i + 7] += x[i + 7] * g;
    }
}
void k_biquad(f32 *y, const f32 *x, int n, f32 *c)      /* 30 */
{
    f32 b0 = c[0], b1 = c[1], b2 = c[2], a1 = c[3], a2 = c[4], s1 = c[5], s2 = c[6];
    int i;
    for (i = 0; i < n; i++) {
        f32 v = x[i], o = b0 * v + s1;
        s1 = b1 * v - a1 * o + s2; s2 = b2 * v - a2 * o; y[i] = o;
    }
    c[5] = s1; c[6] = s2;
}
void k_lin(f32 *y, const short *x, int n, f32 *c)       /* 23 */
{
    unsigned p = 0, d = (unsigned)(c[7]); int i;
    for (i = 0; i < n; i++) {
        const short *q = x + (p >> 16); f32 f = (f32)(int)(p & 0xFFFFu) * (1.0f / 65536.0f), a = (f32)q[0];
        y[i] = a + ((f32)q[1] - a) * f; p += d;
    }
}
void k_four(f32 *y, const short *x, int n, f32 *c)      /* 62 */
{
    unsigned p = 65536, d = (unsigned)(c[7]); int i;
    for (i = 0; i < n; i++) {
        const short *q = x + (p >> 16); f32 f = (f32)(int)(p & 0xFFFFu) * (1.0f / 65536.0f), a = q[-1], b = q[0], e = q[1], g = q[2];
        f32 c1 = 0.5f * (e - a), c2 = a - 2.5f * b + 2.0f * e - 0.5f * g, c3 = 0.5f * (g - a) + 1.5f * (b - e);
        y[i] = ((c3 * f + c2) * f + c1) * f + b; p += d;
    }
}
