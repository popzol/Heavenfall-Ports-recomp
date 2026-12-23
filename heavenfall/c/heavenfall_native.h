/* Heavenfall's native kernels (docs/develop/native.md): pure functions over buffers, each the exact twin of a Python
   function, loaded with ctypes by core/native/__init__.py. A kernel either does the whole job and returns HF_DONE, or
   returns HF_REFUSED before its result is used: for any input where the Python twin would raise or behave in a way
   the kernel does not reproduce (out of bounds, a division by zero, a value that is not finite). The caller then
   runs the Python twin, which gives the exact result or error.

   Float discipline: every expression is evaluated in the order the Python twin writes it, in doubles, with no
   contraction into fused multiply-adds (-ffp-contract=off) and no fast-math; sqrt is IEEE's, correctly rounded.
   Tuning values (margins, grid sizes, thresholds) come from Python as arguments, never from here. */

#ifndef HEAVENFALL_NATIVE_H
#define HEAVENFALL_NATIVE_H

#include <stddef.h>
#include <stdint.h>

#define HF_ABI 1            /* core/native/__init__.py ABI: bumped when a signature changes */
#define HF_DONE 0
#define HF_REFUSED 1

#if defined(_WIN32)
#define HF_EXPORT __declspec(dllexport)
#else
#define HF_EXPORT __attribute__((visibility("default")))
#endif

/* |x| below this converts to int64 exactly with room to add and subtract small values */
#define HF_INT_LIMIT 4611686018427387904.0      /* 2^62 */

static inline uint32_t hf_le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }

static inline uint32_t hf_le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static inline void hf_put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static inline void hf_put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* Whether `n` bytes at `at` lie inside a buffer of `size` bytes. */
static inline int hf_inside(int64_t size, int64_t at, int64_t n) { return at >= 0 && n >= 0 && at <= size - n; }

static inline int hf_finite(double x) { return x - x == 0.0; }

/* Python's math.floor of a finite double, as an int64; 0 when it does not fit (the caller refuses then). */
static inline int hf_floor(double x, int64_t *out) {
    if (!(x > -HF_INT_LIMIT && x < HF_INT_LIMIT)) return 0;
    int64_t i = (int64_t)x;                       /* truncates towards zero, exactly */
    if ((double)i > x) i -= 1;
    *out = i;
    return 1;
}

/* Python's round() of a finite double (half to even), as an int64; 0 when it does not fit. */
static inline int hf_round(double x, int64_t *out) {
    if (!(x > -HF_INT_LIMIT && x < HF_INT_LIMIT)) return 0;
    int64_t i = (int64_t)x;                       /* truncates towards zero, exactly */
    double fraction = x - (double)i;              /* exact: the bits below the units */
    double away = fraction < 0 ? -fraction : fraction;
    if (away > 0.5 || (away == 0.5 && (i & 1))) i += x < 0 ? -1 : 1;
    *out = i;
    return 1;
}

static inline double hf_sqrt(double x) { return __builtin_sqrt(x); }

static inline double hf_fabs(double x) { return __builtin_fabs(x); }

#endif
