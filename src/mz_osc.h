// mz_osc.h - one band-limited oscillator that gives triangle, saw and pulse together (first written for our Polyz,
// cut down here). Every step gets a 4 point polyBLEP and every corner a 4 point polyBLAMP (cubic B-spline kernel),
// placed at the exact time of the event, hard-sync resets included. The output is two samples late so that the
// correction can reach both sides of an event.
// SPDX-License-Identifier: MIT
#pragma once

#include "mz_math.h"

namespace mz
{
struct MultiOsc
{
    float wTri = 0.0f, wSaw = 1.0f, wPulse = 0.0f, pw = 0.5f;
    float phase = 0.0f;
    float wrapX = -1.0f;        // time since this sample's wrap, -1 if none (for hard sync)

    void reset(float startPhase) noexcept
    {
        phase = startPhase - std::floor(startPhase);
        h0 = h1 = naive(phase);
        pend = 0.0f;
    }

    // one sample; dt = frequency / sample rate (below 0.5); syncX >= 0: the master wrapped that long before this sample
    inline float process(float dt, float syncX = -1.0f) noexcept
    {
        a0 = a1 = a2 = a3 = 0.0f;
        wrapX = -1.0f;
        const float edge = 1.0f - pw;
        if (syncX < 0.0f)
        {
            float b = phase + dt;
            // most samples have no event at all
            if (b < 1.0f && !(phase < 0.5f && 0.5f <= b) && !(phase < edge && edge <= b)) phase = b;
            else run(dt, 1.0f, 0.0f);
        }
        else
        {
            syncX = clampf(syncX, 0.0f, 0.9999f);
            run(dt, 1.0f - syncX, syncX);
            const float slope = phase < 0.5f ? 4.0f * dt : -4.0f * dt;
            step(naive(0.0f) - naive(phase), syncX);
            ramp((4.0f * dt - slope) * wTri, syncX);
            phase = 0.0f;
            run(dt, syncX, 0.0f);
        }
        const float out = h0 + a0;
        h0 = h1 + a1;
        h1 = naive(phase) + a2 + pend;
        pend = a3;
        return out;
    }

private:
    float h0 = 0.0f, h1 = 0.0f, pend = 0.0f;
    float a0 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

    inline float naive(float p) const noexcept
    {
        const float tri = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
        // the pulse is high for the last 'pw' of the cycle; DC removed, as an AC coupled comparator would
        const float pulse = (p >= 1.0f - pw ? 1.0f : -1.0f) - (2.0f * pw - 1.0f);
        return wTri * tri + wSaw * (2.0f * p - 1.0f) + wPulse * pulse;
    }

    // step of height h that happened x samples (0..1) before the current sample n; touches n-2 .. n+1
    inline void step(float h, float x) noexcept
    {
        x = clampf(x, 0.0f, 0.99999f);
        const float x2 = x * x, x3 = x2 * x, x4 = x2 * x2;
        const float t = x - 1.0f, t2 = t * t, t3 = t2 * t, t4 = t2 * t2;
        const float y = 1.0f - x, y2 = y * y;
        a0 += h * (x4 * (1.0f / 24.0f));
        a1 += h * (0.5f + (4.0f * t - 2.0f * t3 - 0.75f * t4) * (1.0f / 6.0f));
        a2 -= h * (0.5f + (-4.0f * x + 2.0f * x3 - 0.75f * x4) * (1.0f / 6.0f));
        a3 -= h * (y2 * y2 * (1.0f / 24.0f));
    }
    static inline float blamp(float t) noexcept     // t in [-1, 0]
    {
        const float t2 = t * t, t4 = t2 * t2, t5 = t4 * t;
        return (1.0f / 120.0f) + 0.5f * (t + 1.0f) + (2.0f * t2 - 0.5f * t4 - 0.15f * t5) * (1.0f / 6.0f) - 0.275f;
    }
    inline void ramp(float ds, float x) noexcept
    {
        if (ds == 0.0f) return;
        x = clampf(x, 0.0f, 0.99999f);
        const float x2 = x * x, y = 1.0f - x, y2 = y * y;
        a0 += ds * (x2 * x2 * x * (1.0f / 120.0f));
        a1 += ds * blamp(x - 1.0f);
        a2 += ds * blamp(-x);
        a3 += ds * (y2 * y2 * y * (1.0f / 120.0f));
    }
    // events at phase points in (a, b]; the segment ends 'tail' samples before the current sample
    inline void crossings(float dt, float a, float b, float tail) noexcept
    {
        const float edge = 1.0f - pw;
        if (wPulse != 0.0f && a < edge && edge <= b) step(2.0f * wPulse, tail + (b - edge) / dt);
        if (a < 0.5f && 0.5f <= b && wTri != 0.0f) ramp(-8.0f * dt * wTri, tail + (b - 0.5f) / dt);
    }
    inline void run(float dt, float dur, float tail) noexcept
    {
        float a = phase, b = a + dt * dur;
        if (b >= 1.0f)
        {
            const float x = tail + (b - 1.0f) / dt;
            crossings(dt, a, 1.0f, x);
            step(-2.0f * wSaw - 2.0f * wPulse, x);
            if (wTri != 0.0f) ramp(8.0f * dt * wTri, x);
            if (wrapX < 0.0f) wrapX = x;
            a = 0.0f;
            b -= 1.0f;
        }
        crossings(dt, a, b, tail);
        phase = b;
    }
};

}  // namespace mz
