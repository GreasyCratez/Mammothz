// mz_fx.h - after the voices: our own chorus, delay and reverb (none of them on the original), all off by default.
// Adapted from our own Sixerz effects. Header only; no allocation after prepare().
// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mm {

struct FxParams
{
    float choMix = 0, choRate = 4, dlyMix = 0, dlyFbk = 30, revMix = 0, revSize = 50, revTone = 50;
    float dlySeconds = 0.5f;
};

struct Lp2          // two one-pole low-passes: the bucket brigade's input and output filters
{
    float a = 0.5f, z1 = 0, z2 = 0;
    void set(float fs, float hz) { a = 1.0f - std::exp(-6.2831853f * std::min(hz, fs * 0.45f) / fs); }
    float tick(float x) { z1 += a * (x - z1); z2 += a * (z1 - z2); return z2; }
    void flush() { if (std::fabs(z1) < 1e-15f) z1 = 0; if (std::fabs(z2) < 1e-15f) z2 = 0; }
    void clear() { z1 = z2 = 0; }
};

struct Line
{
    std::vector<float> buf;
    uint32_t mask = 0, w = 0;
    void alloc(float samples)
    {
        uint32_t n = 1; while ((float)n < samples + 8.0f) n <<= 1;
        buf.assign(n, 0.0f); mask = n - 1; w = 0;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.0f); }
    void write(float x) { buf[w & mask] = x; ++w; }
    float read(float d) const                     // d samples behind the last written one, cubic
    {
        const float pos = (float)(w & mask) - 1.0f - d + (float)(mask + 1);
        const uint32_t i = (uint32_t)pos;
        const float f = pos - (float)i;
        const float x0 = buf[(i - 1) & mask], x1 = buf[i & mask], x2 = buf[(i + 1) & mask], x3 = buf[(i + 2) & mask];
        const float c1 = 0.5f * (x2 - x0), c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3, c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
        return ((c3 * f + c2) * f + c1) * f + x1;
    }
    float at(uint32_t d) const { return buf[(w - d) & mask]; }
};

class Fx
{
public:
    static constexpr int kCtl = 16;
    FxParams p;

    void prepare(float sampleRate)
    {
        fs_ = sampleRate;
        for (auto& l : bbd_) l.alloc(0.030f * fs_);
        dlyL_.alloc(2.1f * fs_); dlyR_.alloc(2.1f * fs_);
        static const float ms[4] = { 29.7f, 37.1f, 43.3f, 53.9f };
        for (int i = 0; i < 4; ++i) { revLen_[i] = (uint32_t)(ms[i] * 0.001f * fs_ * 1.6f); rev_[i].alloc((float)revLen_[i] + 4); }
        ap_[0].alloc(0.012f * fs_); ap_[1].alloc(0.012f * fs_);
        pre_.set(fs_, 9000.0f);
        for (auto& f : post_) f.set(fs_, 9000.0f);
        smooth_ = 1.0f - std::exp(-1.0f / (0.012f * fs_));
        reset();
    }
    void reset()
    {
        for (auto& l : bbd_) l.clear();
        dlyL_.clear(); dlyR_.clear();
        for (auto& l : rev_) l.clear();
        ap_[0].clear(); ap_[1].clear();
        pre_.clear(); for (auto& f : post_) f.clear();
        for (float& v : revLp_) v = 0;
        wetG_ = 0;
        for (float& v : d_) v = 0;
        lfoA_ = 0; ctl_ = 0; dlyZ_[0] = dlyZ_[1] = 0; dlyNow_ = -1; dlyG_ = 0; revG_ = 0;
        dlyIdle_ = revIdle_ = true; dlyIn_ = revIn_ = 0;
        hpL_ = hpR_ = xl_ = xr_ = 0;
    }
    
    // l, r: the voices in, the finished signal out (before the master volume).
    void process(float* l, float* r, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (ctl_ == 0) { control(); ctl_ = kCtl; }
            --ctl_;
            float L = l[i], R = r[i];
            // ---- chorus ----
            wetG_ += smooth_ * (p.choMix * 0.01f - wetG_);
            const float mono = 0.5f * (L + R), side0 = 0.5f * (L - R);
            const float in = pre_.tick(mono);
            for (int k = 0; k < 2; ++k) { bbd_[k].write(in); d_[k] += dStep_[k]; }
            if (wetG_ > 1e-4f)
            {
                const float w0 = post_[0].tick(bbd_[0].read(d_[0]));
                const float w1 = post_[1].tick(bbd_[1].read(d_[1]));
                const float mid = mono + wetG_ * (0.35f * (w0 + w1) - 0.28f * mono);
                const float side = side0 + wetG_ * 0.45f * (w0 - w1);
                L = mid + side; R = mid - side;
            }

            // ---- delay ----
            dlyG_ += smooth_ * (p.dlyMix * 0.01f - dlyG_);
            if (dlyG_ > 0.0005f)
            {
                dlyIdle_ = false;
                dlyIn_ += 0.002f * (1.0f - dlyIn_);
                const float want = p.dlySeconds * fs_;
                if (dlyNow_ < 0) dlyNow_ = want;
                dlyNow_ += 0.0002f * (want - dlyNow_);
                const float a = dlyL_.read(dlyNow_), b = dlyR_.read(dlyNow_);
                dlyZ_[0] += 0.45f * (a - dlyZ_[0]); dlyZ_[1] += 0.45f * (b - dlyZ_[1]);
                const float fb = p.dlyFbk * 0.01f;
                dlyL_.write(0.5f * (L + R) * dlyIn_ + dlyZ_[1] * fb + 1e-18f);
                dlyR_.write(dlyZ_[0] * fb + 1e-18f);
                const float wm = 0.5f * (a + b), ws = 0.5f * (a - b);
                L += (wm + ws) * dlyG_; R += (wm - ws) * dlyG_;
            }
            else if (!dlyIdle_) { dlyL_.clear(); dlyR_.clear(); dlyIdle_ = true; dlyNow_ = -1; dlyIn_ = 0; }

            // ---- reverb: two all-passes into four delay lines that feed each other ----
            revG_ += smooth_ * (p.revMix * 0.01f - revG_);
            if (revG_ > 0.0005f)
            {
                revIdle_ = false;
                revIn_ += 0.0004f * (1.0f - revIn_);
                float x = 0.5f * (L + R) * revIn_;
                for (int a = 0; a < 2; ++a)
                {
                    const float z = ap_[a].at(a == 0 ? (uint32_t)(0.0051f * fs_) : (uint32_t)(0.0113f * fs_));
                    const float y = z - 0.6f * x;
                    ap_[a].write(x + 0.6f * y + 1e-18f);
                    x = y;
                }
                float o[4];
                for (int k = 0; k < 4; ++k)
                {
                    const float z = rev_[k].at((uint32_t)((float)revLen_[k] * revScale_));
                    revLp_[k] += revDamp_ * (z - revLp_[k]);
                    o[k] = revLp_[k] * revFb_;
                }
                const float h0 = 0.5f * (o[0] + o[1] + o[2] + o[3]), h1 = 0.5f * (o[0] - o[1] + o[2] - o[3]);
                const float h2 = 0.5f * (o[0] + o[1] - o[2] - o[3]), h3 = 0.5f * (o[0] - o[1] - o[2] + o[3]);
                rev_[0].write(x + h0 + 1e-18f); rev_[1].write(x + h1 + 1e-18f); rev_[2].write(x + h2 + 1e-18f); rev_[3].write(x + h3 + 1e-18f);
                const float wm = 0.5f * (o[0] + o[2] + o[1] + o[3]) * 0.55f, ws = 0.5f * (o[0] - o[2] + o[1] - o[3]) * 0.55f;
                L += (wm + ws) * revG_; R += (wm - ws) * revG_;
            }
            else if (!revIdle_) { for (auto& ln : rev_) ln.clear(); ap_[0].clear(); ap_[1].clear(); revIdle_ = true; revIn_ = 0; }

            // ---- a DC blocker at 8 Hz ----
            const float yl = L - xl_ + hpR1_ * hpL_, yr = R - xr_ + hpR1_ * hpR_;
            xl_ = L; xr_ = R;
            hpL_ = std::fabs(yl) < 1e-15f ? 0.0f : yl; hpR_ = std::fabs(yr) < 1e-15f ? 0.0f : yr;
            l[i] = hpL_; r[i] = hpR_;
        }
        pre_.flush(); for (auto& f : post_) f.flush();
    }

private:
    void control()
    {
        const float dt = (float)kCtl / fs_;
        hpR1_ = 1.0f - 6.2831853f * 8.0f / fs_;
        const float hz = 0.12f * std::pow(60.0f, p.choRate * 0.1f);
        lfoA_ += hz * dt; lfoA_ -= std::floor(lfoA_);
        const float tri = 1.0f - 4.0f * std::fabs(lfoA_ - 0.5f);
        const float depth = std::min(1.0f, 0.22f / (0.2f + hz));
        const float d[2] = { 7.0f + 3.2f * tri * depth, 7.0f - 3.2f * tri * depth };
        for (int i = 0; i < 2; ++i)
        {
            const float want = d[i] * 0.001f * fs_;
            if (d_[i] <= 0.0f) d_[i] = want;
            dStep_[i] = (want - d_[i]) / (float)kCtl;
        }
        revScale_ = 0.45f + 0.55f * p.revSize * 0.01f;
        revFb_ = 0.70f + 0.25f * p.revSize * 0.01f;
        revDamp_ = 0.12f + 0.70f * p.revTone * 0.01f;
    }

    float fs_ = 44100.0f, smooth_ = 0.002f;
    Line bbd_[2], dlyL_, dlyR_, rev_[4], ap_[2];
    Lp2 pre_, post_[2];
    float wetG_ = 0.0f;
    float d_[2] = {}, dStep_[2] = {}, lfoA_ = 0;
    float dlyZ_[2] = {}, dlyNow_ = -1, dlyG_ = 0, revG_ = 0, revLp_[4] = {}, revScale_ = 1, revFb_ = 0.8f, revDamp_ = 0.5f;
    uint32_t revLen_[4] = {};
    bool dlyIdle_ = true, revIdle_ = true;
    float dlyIn_ = 0.0f, revIn_ = 0.0f;
    int ctl_ = 0;
    float xl_ = 0, xr_ = 0, hpL_ = 0, hpR_ = 0, hpR1_ = 0.999f;
};

}  // namespace mm
