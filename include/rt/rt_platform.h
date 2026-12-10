/*
 * rt_platform.h - portability layer for the shared rendering core.
 *
 * Every header under include/rt/ is written in the common subset of C99,
 * C++14 and the Metal Shading Language (MSL), so the exact same integrator
 * code runs in the Metal kernels, the CPU reference renderer and the unit
 * tests. This file hides the few things that differ between those
 * languages: function qualifiers, address spaces, math functions and
 * fixed-width integer types.
 */
#ifndef RT_PLATFORM_H
#define RT_PLATFORM_H

#if defined(__METAL_VERSION__)

#include <metal_stdlib>

#define RT_FUNC inline
#define RT_CONSTANT_PTR(T) constant T*
#define RT_THREAD_PTR(T) thread T*
#define RT_STATIC_ASSERT(cond, msg) static_assert(cond, msg)

typedef uint rt_uint;

#define RT_SQRT(x) metal::sqrt(x)
#define RT_SIN(x) metal::sin(x)
#define RT_COS(x) metal::cos(x)
#define RT_POW(x, y) metal::pow(x, y)
#define RT_FABS(x) metal::fabs(x)
#define RT_FMAX(x, y) metal::fmax(x, y)
#define RT_FMIN(x, y) metal::fmin(x, y)
/* Bit test instead of metal::isfinite, which fast-math may assume true. */
#define RT_ISFINITE(x) ((metal::as_type<uint>(x) & 0x7f800000u) != 0x7f800000u)

#else /* C / C++ / CUDA host */

#include <math.h>
#include <stdint.h>
#ifndef __cplusplus
#include <stdbool.h>
#endif

#if defined(__CUDACC__)
#define RT_FUNC static inline __host__ __device__
#else
#define RT_FUNC static inline
#endif
#define RT_CONSTANT_PTR(T) const T*
#define RT_THREAD_PTR(T) T*

#if defined(__cplusplus)
#define RT_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#else
#define RT_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
#endif

typedef uint32_t rt_uint;

#define RT_SQRT(x) sqrtf(x)
#define RT_SIN(x) sinf(x)
#define RT_COS(x) cosf(x)
#define RT_POW(x, y) powf(x, y)
#define RT_FABS(x) fabsf(x)
#define RT_FMAX(x, y) fmaxf(x, y)
#define RT_FMIN(x, y) fminf(x, y)
#define RT_ISFINITE(x) isfinite(x)

#endif

#define RT_PI 3.14159265358979323846f

#endif /* RT_PLATFORM_H */
