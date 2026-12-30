// mz_simd.h - four floats at once (NEON on the MPC, SSE on a PC) through the compiler's vector types.
// SPDX-License-Identifier: MIT
#pragma once

#include <cstring>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace mm {

typedef float F4 __attribute__((vector_size(16)));

inline F4 set4(float x) { return F4{ x, x, x, x }; }
inline F4 load4(const float* p) { F4 v; std::memcpy(&v, p, sizeof v); return v; }
inline void store4(float* p, F4 v) { std::memcpy(p, &v, sizeof v); }
inline F4 min4(F4 a, F4 b) { return a < b ? a : b; }
inline F4 max4(F4 a, F4 b) { return a > b ? a : b; }
inline float sum4(F4 v) { return (v[0] + v[2]) + (v[1] + v[3]); }

// 1 / x. 32 bit NEON has no divide: an estimate and two refinement steps.
inline F4 inv4(F4 x)
{
#if (defined(__ARM_NEON) || defined(__ARM_NEON__)) && !defined(__aarch64__)
    float32x4_t v = (float32x4_t)x, e = vrecpeq_f32(v);
    e = vmulq_f32(e, vrecpsq_f32(v, e));
    e = vmulq_f32(e, vrecpsq_f32(v, e));
    return (F4)e;
#else
    return set4(1.0f) / x;
#endif
}

// tanh(x) / x, close enough and one division
inline F4 sat4(F4 x)
{
    const F4 x2 = min4(x * x, set4(9.0f));
    return (set4(27.0f) + x2) * inv4(set4(27.0f) + set4(9.0f) * x2);
}

// The mixer's clipper: straight for small signals, a firm round knee, flat from 1.25 upwards; a little lopsided, so it
// adds some even harmonics too. clipCurve(x) is x - x^5 / (5 * 1.25^4).
inline F4 clipCurve(F4 x)
{
    const F4 c = min4(max4(x, set4(-1.25f)), set4(1.25f));
    const F4 c2 = c * c;
    return c - c * c2 * c2 * set4(0.08192f);
}
inline F4 clipDrive(F4 x)
{
    // 0.0499999 = clipCurve(0.05)
    return (clipCurve(x + set4(0.05f)) - set4(0.04999997f)) * set4(0.55f);
}

}  // namespace mm
