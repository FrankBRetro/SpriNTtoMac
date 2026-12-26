/*
 * fpu.h - sine, root and others, from the 68881 itself: no library needed
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#ifndef FPU_H
#define FPU_H

#define M_PI 3.14159265358979323846

#define FPU(name, op) \
    static __inline__ double name(double x) \
    { \
        double r; \
        __asm__ (op ".x %1,%0" : "=f" (r) : "f" (x)); \
        return r; \
    }

FPU(sin, "fsin")
FPU(cos, "fcos")
FPU(sqrt, "fsqrt")
FPU(fpu_whole, "fintrz")
FPU(exp, "fetox")

static __inline__ float sinf(float x) { return (float)sin(x); }
static __inline__ float cosf(float x) { return (float)cos(x); }
static __inline__ float sqrtf(float x) { return (float)sqrt(x); }
static __inline__ float expf(float x) { return (float)exp(x); }
static __inline__ float fabsf(float x) { return x < 0 ? -x : x; }
static __inline__ float fminf(float a, float b) { return a < b ? a : b; }
static __inline__ float fmaxf(float a, float b) { return a > b ? a : b; }

static __inline__ float floorf(float x)
{
    float w = (float)fpu_whole(x);

    return w > x ? w - 1 : w;
}

static __inline__ float ceilf(float x)
{
    float w = (float)fpu_whole(x);

    return w < x ? w + 1 : w;
}

#endif
