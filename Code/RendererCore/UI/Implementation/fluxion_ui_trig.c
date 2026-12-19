/* SPDX-License-Identifier: (MIT OR Apache-2.0) AND MIT */
/* Sine, cosine, arc tangent, exponent, logarithm and power of a float, the
 * library's own, so a frame draws the same on every machine and C library and
 * builds freestanding: musl's sinf, cosf, atanf, atan2f, expf and logf as
 * Zig's compiler-rt carries them, and the Zig standard library's pow, which is
 * what the Zig version of this library ran.
 *
 * Ported from musl, https://git.musl-libc.org/cgit/musl/tree/src/math/
 * Copyright © 2005-2020 Rich Felker, et al.
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions: The above copyright
 * notice and this permission notice shall be included in all copies or
 * substantial portions of the Software. THE SOFTWARE IS PROVIDED "AS IS",
 * WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED.
 *
 * musl's float kernels come from FreeBSD's msun: Copyright (C) 1993 by Sun
 * Microsystems, Inc. All rights reserved. Developed at SunPro, a Sun
 * Microsystems, Inc. business. Permission to use, copy, modify, and distribute
 * this software is freely granted, provided that this notice is preserved. */

#include "fluxion_ui_internal.h"

static uint32_t bits_of(float x) {
    uint32_t u;
    memcpy(&u, &x, 4);
    return u;
}

static float float_of(uint32_t u) {
    float x;
    memcpy(&x, &u, 4);
    return x;
}

static float sin_kernel(double x) {
    const double S1 = -0x15555554cbac77.0p-55, S2 = 0x111110896efbb2.0p-59;
    const double S3 = -0x1a00f9e2cae774.0p-65, S4 = 0x16cd878c3b46a7.0p-71;
    double z = x * x, w = z * z, r = S3 + z * S4, s = z * x;
    return (float)((x + s * (S1 + z * S2)) + s * w * r);
}

static float cos_kernel(double x) {
    const double C0 = -0x1ffffffd0c5e81.0p-54, C1 = 0x155553e1053a42.0p-57;
    const double C2 = -0x16c087e80f1e27.0p-62, C3 = 0x199342e0ee5069.0p-68;
    double z = x * x, w = z * z, r = C2 + z * C3;
    return (float)(((1.0 + z * C0) + w * C1) + (w * z) * r);
}

/* x less a multiple n of pi/2, into [-pi/4, pi/4]; n back. Past 2^28 pi/2
 * (an angle no step reaches: there one float spans more than a turn) the C
 * library's fmod does it. */
static int reduce(float x, double *y) {
    const double toint = 1.5 / 2.220446049250313e-16, pio4 = 0x1.921fb6p-1;
    const double invpio2 = 6.36619772367581382433e-01;
    const double pio2_1 = 1.57079631090164184570e+00, pio2_1t = 1.58932547735281966916e-08;
    if ((bits_of(x) & 0x7fffffff) < 0x4dc90fdb) {
        double fn = (double)x * invpio2 + toint - toint;
        int n = (int)fn;
        *y = x - fn * pio2_1 - fn * pio2_1t;
        if (*y < -pio4) {
            n--, fn--;
            *y = x - fn * pio2_1 - fn * pio2_1t;
        } else if (*y > pio4) {
            n++, fn++;
            *y = x - fn * pio2_1 - fn * pio2_1t;
        }
        return n;
    }
    double turns = __builtin_floor((double)x / 6.283185307179586);
    double r = (double)x - turns * 6.283185307179586;
    int n = (int)__builtin_floor(r / 1.5707963267948966 + 0.5);
    *y = r - n * 1.5707963267948966;
    return n;
}

static const double pio2[5] = { 0, 1 * 1.5707963267948966, 2 * 1.5707963267948966, 3 * 1.5707963267948966,
                                 4 * 1.5707963267948966 };

static float ui_sin(float x) {
    uint32_t ix = bits_of(x);
    bool sign = ix >> 31;
    ix &= 0x7fffffff;
    if (ix <= 0x3f490fda) return ix < 0x39800000 ? x : sin_kernel(x);
    if (ix <= 0x407b53d1) {
        if (ix <= 0x4016cbe3) return sign ? -cos_kernel(x + pio2[1]) : cos_kernel(x - pio2[1]);
        return sin_kernel(sign ? -(x + pio2[2]) : -(x - pio2[2]));
    }
    if (ix <= 0x40e231d5) {
        if (ix <= 0x40afeddf) return sign ? cos_kernel(x + pio2[3]) : -cos_kernel(x - pio2[3]);
        return sin_kernel(sign ? x + pio2[4] : x - pio2[4]);
    }
    if (ix >= 0x7f800000) return x - x;
    double y;
    switch (reduce(x, &y) & 3) {
    case 0: return sin_kernel(y);
    case 1: return cos_kernel(y);
    case 2: return sin_kernel(-y);
    default: return -cos_kernel(y);
    }
}

static float ui_cos(float x) {
    uint32_t ix = bits_of(x);
    bool sign = ix >> 31;
    ix &= 0x7fffffff;
    if (ix <= 0x3f490fda) return ix < 0x39800000 ? 1.0f : cos_kernel(x);
    if (ix <= 0x407b53d1) {
        if (ix > 0x4016cbe3) return -cos_kernel(sign ? x + pio2[2] : x - pio2[2]);
        return sign ? sin_kernel(x + pio2[1]) : sin_kernel(pio2[1] - x);
    }
    if (ix <= 0x40e231d5) {
        if (ix > 0x40afeddf) return cos_kernel(sign ? x + pio2[4] : x - pio2[4]);
        return sign ? sin_kernel(-x - pio2[3]) : sin_kernel(x - pio2[3]);
    }
    if (ix >= 0x7f800000) return x - x;
    double y;
    switch (reduce(x, &y) & 3) {
    case 0: return cos_kernel(y);
    case 1: return sin_kernel(-y);
    case 2: return -cos_kernel(y);
    default: return sin_kernel(y);
    }
}

static float atan_of(float x) {
    static const float atanhi[] = { 4.6364760399e-01f, 7.8539812565e-01f, 9.8279368877e-01f, 1.5707962513e+00f };
    static const float atanlo[] = { 5.0121582440e-09f, 3.7748947079e-08f, 3.4473217170e-08f, 7.5497894159e-08f };
    static const float aT[] = { 3.3333328366e-01f, -1.9999158382e-01f, 1.4253635705e-01f, -1.0648017377e-01f,
                                6.1687607318e-02f };
    uint32_t hx = bits_of(x), ix = hx & 0x7fffffff;
    bool sign = hx >> 31;
    if (ix >= 0x4c800000) {
        if (x != x) return x;
        float z = atanhi[3] + 0x1p-120f;
        return sign ? -z : z;
    }
    int id = -1;
    if (ix < 0x3ee00000) {
        if (ix < 0x39800000) return x;
    } else {
        x = ui_abs(x);
        if (ix < 0x3f980000) {
            if (ix < 0x3f300000) id = 0, x = (2.0f * x - 1.0f) / (2.0f + x);
            else id = 1, x = (x - 1.0f) / (x + 1.0f);
        } else if (ix < 0x401c0000) {
            id = 2, x = (x - 1.5f) / (1.0f + 1.5f * x);
        } else {
            id = 3, x = -1.0f / x;
        }
    }
    float z = x * x, w = z * z;
    float s1 = z * (aT[0] + w * (aT[2] + w * aT[4]));
    float s2 = w * (aT[1] + w * aT[3]);
    if (id < 0) return x - x * (s1 + s2);
    z = atanhi[id] - ((x * (s1 + s2) - atanlo[id]) - x);
    return sign ? -z : z;
}

static float ui_atan2(float y, float x) {
    const float pi = 3.1415927410e+00f, pi_lo = -8.7422776573e-08f;
    if (x != x || y != y) return x + y;
    uint32_t ix = bits_of(x), iy = bits_of(y);
    if (ix == 0x3f800000) return atan_of(y);
    uint32_t m = ((iy >> 31) & 1) | ((ix >> 30) & 2);
    ix &= 0x7fffffff;
    iy &= 0x7fffffff;
    if (iy == 0) return m < 2 ? y : (m == 2 ? pi : -pi);
    if (ix == 0) return m & 1 ? -pi / 2 : pi / 2;
    if (ix == 0x7f800000) {
        static const float both[] = { 3.1415927410e+00f / 4, -3.1415927410e+00f / 4, 3 * 3.1415927410e+00f / 4,
                                      -3 * 3.1415927410e+00f / 4 };
        static const float along[] = { 0.0f, -0.0f, 3.1415927410e+00f, -3.1415927410e+00f };
        return iy == 0x7f800000 ? both[m] : along[m];
    }
    if (ix + (26u << 23) < iy || iy == 0x7f800000) return m & 1 ? -pi / 2 : pi / 2;
    float z = (m & 2) && iy + (26u << 23) < ix ? 0.0f : atan_of(ui_abs(y / x));
    switch (m) {
    case 0: return z;
    case 1: return -z;
    case 2: return pi - (z - pi_lo);
    default: return (z - pi_lo) - pi;
    }
}

/* x times two to the n, as musl's scalbnf. */
static float scale_by(float x, int n) {
    if (n > 127) {
        x *= 0x1p127f, n -= 127;
        if (n > 127) x *= 0x1p127f, n -= 127;
        if (n > 127) n = 127;
    } else if (n < -126) {
        x *= 0x1p-126f * 0x1p24f, n += 126 - 24;
        if (n < -126) x *= 0x1p-126f * 0x1p24f, n += 126 - 24;
        if (n < -126) n = -126;
    }
    return x * float_of((uint32_t)(0x7f + n) << 23);
}

static float ui_exp(float x) {
    const float half[2] = { 0.5f, -0.5f }, ln2hi = 6.9314575195e-1f, ln2lo = 1.4286067653e-6f, invln2 = 1.4426950216e+0f;
    const float P1 = 1.6666625440e-1f, P2 = -2.7667332906e-3f;
    uint32_t hx = bits_of(x);
    int sign = (int)(hx >> 31), k;
    hx &= 0x7fffffff;
    if (x != x) return x;
    if (hx >= 0x42aeac50) {
        if (hx > 0x7f800000) return x;
        if (hx >= 0x42b17218 && !sign) return x * 0x1p127f;
        if (sign && hx >= 0x42cff1b5) return 0;
    }
    float hi, lo;
    if (hx > 0x3eb17218) {
        k = hx > 0x3f851592 ? (int)(invln2 * x + half[sign]) : 1 - sign - sign;
        float fk = (float)k;
        hi = x - fk * ln2hi;
        lo = fk * ln2lo;
        x = hi - lo;
    } else if (hx > 0x39000000) {
        k = 0, hi = x, lo = 0;
    } else {
        return 1 + x;
    }
    float xx = x * x, c = x - xx * (P1 + xx * P2), y = 1 + (x * c / (2 - c) - lo + hi);
    return k == 0 ? y : scale_by(y, k);
}

static float ui_log(float x) {
    const float ln2_hi = 6.9313812256e-01f, ln2_lo = 9.0580006145e-06f;
    const float Lg1 = 0xaaaaaa.0p-24f, Lg2 = 0xccce13.0p-25f, Lg3 = 0x91e9ee.0p-25f, Lg4 = 0xf89e26.0p-26f;
    uint32_t ix = bits_of(x);
    int k = 0;
    if (ix < 0x00800000 || ix >> 31) {
        if (ix << 1 == 0) return -__builtin_inff();
        if (ix >> 31) return __builtin_nanf("");
        k -= 25, x *= 0x1p25f, ix = bits_of(x);
    } else if (ix >= 0x7f800000) {
        return x;
    } else if (ix == 0x3f800000) {
        return 0;
    }
    ix += 0x3f800000 - 0x3f3504f3;
    k += (int)(ix >> 23) - 0x7f;
    ix = (ix & 0x007fffff) + 0x3f3504f3;
    x = float_of(ix);
    float f = x - 1.0f, s = f / (2.0f + f), z = s * s, w = z * z;
    float R = z * (Lg1 + w * Lg3) + w * (Lg2 + w * Lg4), hfsq = 0.5f * f * f, dk = (float)k;
    return s * (hfsq + R) + dk * ln2_lo - hfsq + f + dk * ln2_hi;
}

/* A normal or subnormal x as a fraction in [0.5, 1) and a power of two. */
static float split(float x, int *exponent) {
    uint32_t u = bits_of(x);
    int e = (int)((u >> 23) & 0xff);
    if (e == 0) {
        if (x == 0) return *exponent = 0, x;
        float f = split(x * 0x1p64f, exponent);
        return *exponent -= 64, f;
    }
    *exponent = e - 126;
    return float_of((u & 0x807fffff) | 0x3f000000);
}

/* The Zig standard library's pow, for the finite cases. */
static float ui_pow(float x, float y) {
    if (y == 0 || x == 1) return 1;
    if (x != x || y != y) return __builtin_nanf("");
    if (y == 1) return x;
    if (x == 0) return y < 0 ? __builtin_inff() : 0;
    if (__builtin_isinf(x) || __builtin_isinf(y)) return y < 0 ? 0 : __builtin_inff();
    if (y == 0.5f) return __builtin_sqrtf(x);
    if (y == -0.5f) return 1 / __builtin_sqrtf(x);
    float yi = __builtin_truncf(ui_abs(y)), yf = ui_abs(y) - yi;
    if (yf != 0 && x < 0) return __builtin_nanf("");
    if (yi >= 0x1p31f) return ui_exp(y * ui_log(ui_abs(x)));
    float a1 = 1;
    int ae = 0;
    if (yf != 0) {
        if (yf > 0.5f) yf -= 1, yi += 1;
        a1 = ui_exp(yf * ui_log(x));
    }
    int xe;
    float x1 = split(x, &xe);
    for (int32_t i = (int32_t)yi; i != 0; i >>= 1) {
        if (xe < -(1 << 9) || (1 << 9) < xe) {
            ae += xe;
            break;
        }
        if (i & 1) a1 *= x1, ae += xe;
        x1 *= x1;
        xe <<= 1;
        if (x1 < 0.5f) x1 += x1, xe -= 1;
    }
    if (y < 0) a1 = 1 / a1, ae = -ae;
    return scale_by(a1, ae);
}
