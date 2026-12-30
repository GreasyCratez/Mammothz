// mz_engine.h - six voices of three oscillators: key assigner, contours, oscillators, mixer drive, ladder filter.
//
// One voice, run at twice the sample rate:
//   osc 3 (also the audio-rate modulator) -> osc 1 (sync master) -> osc 2 (sync slave) + pink noise
//   -> mixer: levels, then one soft clipper on the sum (the drive) -> 4 pole ladder low-pass -> VCA -> pan
// The voices are added at twice the rate and brought down once (half-band).
// Realtime: nothing here allocates after prepare().  SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "mz_math.h"
#include "mz_osc.h"
#include "mz_over.h"
#include "mz_simd.h"

namespace mm {

constexpr int kVoices6 = 6;
constexpr int kBlock = 16;          // control block, in output samples

struct Params
{
    int oct[3] = { 1, 1, 1 }, wave[3] = { 2, 2, 2 };
    float pw[3] = { 50, 50, 50 }, freq2 = 0, freq3 = 0;
    bool sync = false, low3 = false, kbd3 = true;
    float mix[4] = { 4, 4, 0, 0 };
    int kbtrack = 1;
    float cutoff = 6, emph = 2, contour = 3;
    float fa = 0, fd = 5, fs = 4, fr = 3, aa = 0, ad = 5, as = 8, ar = 3;
    bool rtz = false, uncond = false, kfollow = false, release = true;
    float vmOsc3 = 0, vmEnv = 0;
    bool vmContoured = false, vmInvert = false, vmO1 = false, vmO2 = false, vmPw1 = false, vmPw2 = false, vmFilt = false;
    float lfoRate = 5.6f;
    int lfoWave = 0;
    float modAmt = 0;
    bool lfoO[3] = { true, true, false }, lfoPw[3] = { false, false, false }, lfoFilt = false;
    bool glideOn = false;
    float glide = 3;
    bool mono = false;
    int voices = 6, prio = 0, poly = 0;
    bool multi = false;
    int arp = 0;
    bool latch = false;
    int arpSync = 0, bend = 2, octave = 1;
    float tune = 0, velF = 0, velA = 0, vintage = 0, spread = 0, progVol = 7;
    int chord = 0, chordN = 0;
    int iv[6] = { 0, 0, 0, 0, 0, 0 };
};

// ---- knob laws, shared by the engine and the value texts -------------------------------------------------------------
inline float attackSeconds(float k) { return 0.001f * std::pow(10000.0f, k * 0.1f); }        // 1 ms .. 10 s
inline float decaySeconds(float k) { return 0.002f * std::pow(10000.0f, k * 0.1f); }         // 2 ms .. 20 s
inline float lfoHz(float k) { return 0.1f * std::pow(1000.0f, k * 0.1f); }                   // 0.1 .. 100 Hz
inline float cutoffHz(float k) { return 20.0f * std::pow(1000.0f, k * 0.1f); }               // 20 Hz .. 20 kHz
inline float glideSeconds(float k) { return 0.1f * k * k; }                                   // for 60 semitones, 0 .. 10 s
inline float emphFeedback(float e) { return e <= 7.0f ? e * (3.93f / 7.0f) : 3.93f + (e - 7.0f) * 0.34f; }   // 4 = oscillation
inline float osc3Range(bool low, bool kbd) { return (low || !kbd) ? 30.0f : 8.0f; }          // semitones each way

// ---- an ADSR with the four switches of the original -------------------------------------------------------------------
struct Env
{
    enum { Idle, Zero, Attack, Decay, Release };
    float v = 0;
    int st = Idle;
    bool pend = false;          // key already let go, waiting for the attack to finish (unconditional)

    void on(bool rtz) { pend = false; st = (rtz && v > 0.0005f) ? Zero : Attack; }
    void off(bool uncond)
    {
        if (st == Idle) return;
        if (uncond && (st == Attack || st == Zero)) pend = true;
        else st = Release;
    }
    inline float tick(float ca, float cd, float sus, float cr, float zstep)
    {
        switch (st)
        {
            case Zero: v -= zstep; if (v <= 0.0f) { v = 0.0f; st = Attack; } break;
            case Attack:
                v += ca * (1.3f - v);
                if (v >= 1.0f) { v = 1.0f; st = pend ? Release : Decay; pend = false; }
                break;
            case Decay: v += cd * (sus - v); break;
            case Release: v += cr * (-0.001f - v); if (v <= 0.0f) { v = 0.0f; st = Idle; } break;
            default: break;
        }
        return v;
    }
};

struct Voice
{
    mz::MultiOsc osc[3];
    float s[4] = { 0, 0, 0, 0 };      // ladder state
    Env fenv, aenv;
    int note = 60, mem = -1;
    bool gate = false, down = false, sus = false, used = false;
    uint32_t age = 0, offAge = 0;
    float pitch = 60, target = 60, vel = 1;
    // control-rate values
    float inc[3] = { 0.01f, 0.01f, 0.01f };
    float wt[3][3] = {};        // ramped waveform weights: tri, saw, pulse
    float pw[3] = { 0.5f, 0.5f, 0.5f };
    float cutOct = 10, cutTarget = 10, panL = 1, panR = 1, amp = 0;
    float ca = 0.1f, cd = 0.01f, cr = 0.01f, fca = 0.1f, fcd = 0.01f, fcr = 0.01f;
    float x1 = 0, x2 = 0, x3 = 0;     // the mixer sum, for the step up to twice the rate
};

class Engine
{
public:
    Params p;
    bool chordDirty = false;            // the engine learned a new chord: the plugin writes it into the parameters

    void prepare(float fs)
    {
        fs_ = fs;
        fs2_ = fs * 2.0f;
        for (auto& d : dec_) d.prepare();
        reset();
    }

    void reset()
    {
        mz::Random r; r.seed(0x4d616d6dU);
        for (int i = 0; i < kVoices6; ++i)
        {
            voice_[i] = Voice();
            for (int k = 0; k < 3; ++k) { voice_[i].osc[k].reset(r.unipolar()); vint_[i][k] = r.bipolar(); }
            vint_[i][3] = r.bipolar(); vint_[i][4] = r.bipolar();
        }
        for (auto& d : dec_) d.reset();
        noise_.seed(0x70696e6bU); pink_ = mz::PinkFilter();
        std::memset(down_, 0, sizeof down_); std::memset(latched_, 0, sizeof latched_);
        nOrder_ = 0; counter_ = 0; cyc_ = -1; monoNote_ = -1; chordKey_ = -1; pedal_ = false;
        lfoPhase_ = 0; lfoHeld_ = 0; lfoVal_ = 0; arpPhase_ = 1.0; arpPos_ = 0; arpLast_ = -1000000; arpOn_ = false; arpNote_ = -1;
        smoothed_ = false; bend_ = 0; wheel_ = 0; buildN_ = 0;
    }

    // ---- MIDI --------------------------------------------------------------------------------------------------------
    void noteOn(int n, int v)
    {
        if (n < 0 || n > 127) return;
        const bool none = nOrder_ == 0;
        pushKey(n);
        vel_ = (float)v / 127.0f;
        if (p.arp != 0)
        {
            if (none)
            {
                std::memset(latched_, 0, sizeof latched_);
                arpPhase_ = 1.0; arpPos_ = 0; arpLast_ = -1000000; lfoPhase_ = 0.0;     // the keyboard resets the clock
            }
            latched_[n] = true;
            return;
        }
        if (p.chord == 1) { buildAdd(n); polyOn(n, true); return; }
        if (p.chord == 2 && p.chordN > 0) { chordOn(n); return; }
        if (p.mono) monoOn(none); else polyOn(n, none);
    }

    void noteOff(int n)
    {
        if (n < 0 || n > 127 || !down_[n]) return;
        popKey(n);
        if (p.arp != 0) return;                       // the clock sees the keys
        if (p.chord == 1) return;                     // being built: notes stay until the mode is left
        if (p.chord == 2 && p.chordN > 0)
        {
            if (n == chordKey_) { releaseAll(true); chordKey_ = -1; }
            return;
        }
        if (p.mono) monoOff();
        else
            for (auto& v : voice_) if (v.down && v.note == n) { v.down = false; if (pedal_) v.sus = true; else release(v); }
    }

    void pitchBend(int value) { bend_ = (float)std::max(-8192, std::min(8191, value)) / 8192.0f; }
    void modWheel(int v) { wheel_ = (float)v / 127.0f; }
    void sustainPedal(bool downNow)
    {
        pedal_ = downNow;
        if (!downNow)
            for (auto& v : voice_) if (v.sus) { v.sus = false; if (!v.down) release(v); }
    }
    void allNotesOff()
    {
        nOrder_ = 0; std::memset(down_, 0, sizeof down_); std::memset(latched_, 0, sizeof latched_);
        pedal_ = false; monoNote_ = -1; chordKey_ = -1;
        for (auto& v : voice_) { v.down = false; v.sus = false; release(v); }
    }

    // ---- switches that change what held keys do ----------------------------------------------------------------------
    void modeChanged()      // mono / poly or arpeggiator on / off
    {
        std::memset(latched_, 0, sizeof latched_);
        for (int i = 0; i < nOrder_; ++i) latched_[order_[i]] = true;
        monoNote_ = -1; arpPhase_ = 1.0; arpLast_ = -1000000; arpOn_ = false; arpNote_ = -1;
        releaseAll(false);
    }
    void latchChanged()
    {
        std::memset(latched_, 0, sizeof latched_);
        for (int i = 0; i < nOrder_; ++i) latched_[order_[i]] = true;
    }
    void chordMode(int from, int to)
    {
        if (from == to) return;
        if (from == 1) buildEnd();                                  // releasing HOLD memorises the chord
        if (to == 1)
        {
            buildN_ = 0;
            for (int i = 0; i < nOrder_; ++i) buildAdd(order_[i]);
            return;
        }
        if (to == 2 && from == 0 && nOrder_ > 0)                    // hold a chord, then press: learned
        {
            buildN_ = 0;
            for (int i = 0; i < nOrder_; ++i) buildAdd(order_[i]);
            buildEnd();
        }
        chordKey_ = -1;
        releaseAll(false);
    }

    // ---- audio -------------------------------------------------------------------------------------------------------
    // n <= kBlock output samples.
    void render(float* L, float* R, int n, bool playing, double ppq, double bpm)
    {
        control(n, playing, ppq, bpm);
        float l2[2 * kBlock] = {}, r2[2 * kBlock] = {}, noise[kBlock];
        for (int i = 0; i < n; ++i) noise[i] = pink_.process(noise_.bipolar());
        float g[4], dg[4];
        const float inv = 1.0f / (float)n;
        for (int k = 0; k < 4; ++k) { g[k] = gNow_[k]; dg[k] = (gTarget_[k] - gNow_[k]) * inv; }
        Group grp;
        int lanes = 0;
        for (int i = 0; i < kVoices6; ++i)
        {
            Voice& v = voice_[i];
            if (v.aenv.st == Env::Idle) { v.s[0] = v.s[1] = v.s[2] = v.s[3] = 0; v.x1 = v.x2 = v.x3 = 0; continue; }
            renderVoice(v, grp, lanes, noise, n, g, dg);
            if (++lanes == 4) { renderGroup(grp, lanes, l2, r2, noise, n); lanes = 0; }
        }
        if (lanes) renderGroup(grp, lanes, l2, r2, noise, n);
        for (int k = 0; k < 4; ++k) gNow_[k] = gTarget_[k];
        float dl[2 * kBlock], dr[2 * kBlock];
        for (int i = 0; i < 2 * n; ++i) { dl[i] = l2[i] + 1e-18f; dr[i] = r2[i] + 1e-18f; }
        dec_[0].process(dl, L, n, 2);
        dec_[1].process(dr, R, n, 2);
    }

    // 0..7 for the lamp of voice v, oscillator o: how loud the voice is and how hard that oscillator drives the mixer
    int lamp(int v, int o) const
    {
        const Voice& x = voice_[v];
        if (x.aenv.st == Env::Idle || p.wave[o] == 0 || p.mix[o] <= 0.05f) return 0;
        const float a = std::sqrt(std::max(0.0f, x.aenv.v) * p.mix[o] * 0.1f);
        return std::max(0, std::min(7, (int)(a * 7.0f + 0.7f)));
    }
    int activeVoices() const { int n = 0; for (auto& v : voice_) n += v.aenv.st != Env::Idle; return n; }
    const Voice& voice(int i) const { return voice_[i]; }        // for tests

private:
    // four voices side by side for the clipper and the ladder
    struct Group
    {
        float x[kBlock][4];         // mixer sum, base rate
        float f[kBlock][4];         // ladder cutoff (prewarped)
        float a[kBlock][4];         // amplifier
        float panL[4], panR[4];
        Voice* v[4];
        bool mod;
    };
    static float tanPade(float x) { const float x2 = x * x; return x * (15.0f - x2) / (15.0f - 6.0f * x2); }

    // Oscillators and mixer levels run at the base rate (the polyBLEP keeps them clean there); the sum is stepped up to
    // twice the rate for the two places that bend it: the mixer's clipper and the ladder.
    void renderVoice(Voice& v, Group& grp, int lane, const float* noise, int n, const float* g0, const float* dg)
    {
        float g[4] = { g0[0], g0[1], g0[2], g0[3] };
        float wt[3][3], dwt[3][3];
        const float inv = 1.0f / (float)n;
        for (int k = 0; k < 3; ++k)
            for (int w = 0; w < 3; ++w) { wt[k][w] = v.wt[k][w]; dwt[k][w] = (waveTarget(k, w) - wt[k][w]) * inv; v.wt[k][w] = waveTarget(k, w); }
        float cut = v.cutOct, dcut = 0;
        if (v.used) dcut = (v.cutTarget - v.cutOct) * inv; else cut = v.cutTarget;
        v.cutOct = v.cutTarget; v.used = true;
        bool ramping = false;
        for (int k = 0; k < 3; ++k) for (int w = 0; w < 3; ++w) ramping = ramping || std::fabs(dwt[k][w]) > 1e-9f;
        v.osc[0].wTri = wt[0][0]; v.osc[0].wSaw = wt[0][1]; v.osc[0].wPulse = wt[0][2];
        v.osc[1].wTri = wt[1][0]; v.osc[1].wSaw = wt[1][1]; v.osc[1].wPulse = wt[1][2];
        v.osc[2].wTri = wt[2][0]; v.osc[2].wSaw = wt[2][1]; v.osc[2].wPulse = wt[2][2];

        const bool m1 = p.vmO1, m2 = p.vmO2, w1 = p.vmPw1, w2 = p.vmPw2, mf = p.vmFilt;
        const bool anyMod = (m1 || m2 || w1 || w2 || mf) && (modOsc_ > 1e-5f || modEnv_ > 1e-5f);
        const bool sync = p.sync;
        // an oscillator nobody hears and nothing listens to is not run
        const bool use3 = g0[2] > 1e-5f || gTarget_[2] > 1e-5f || (anyMod && modOsc_ > 1e-5f);
        const bool use2 = g0[1] > 1e-5f || gTarget_[1] > 1e-5f;
        const bool use1 = g0[0] > 1e-5f || gTarget_[0] > 1e-5f || (sync && use2);
        const float sus = p.as * 0.1f, fsus = p.fs * 0.1f, zstep = 1.0f / (0.001f * fs_);
        const float piT = 3.14159265f / fs2_, fmax = std::min(20000.0f, 0.4f * fs2_);
        const float amp = v.amp;
        grp.v[lane] = &v; grp.panL[lane] = v.panL; grp.panR[lane] = v.panR;
        if (lane == 0) grp.mod = false;
        grp.mod = grp.mod || (anyMod && mf);
        const bool moving = std::fabs(dcut) > 1e-6f || envOct_ > 0.001f;

        // local copies keep the state in registers
        mz::MultiOsc oA = v.osc[0], oB = v.osc[1], oC = v.osc[2];
        oC.pw = v.pw[2];
        float fc = std::max(8.0f, std::min(fmax, mz::fastExp2(cut + v.fenv.v * envOct_)));
        float f = tanPade(fc * piT);
        for (int i = 0; i < n; ++i)
        {
            const float fe = v.fenv.tick(v.fca, v.fcd, fsus, v.fcr, zstep);
            const float ae = v.aenv.tick(v.ca, v.cd, sus, v.cr, zstep);
            cut += dcut;
            const float oct = cut + fe * envOct_;
            if (moving) { fc = std::max(8.0f, std::min(fmax, mz::fastExp2(oct))); f = tanPade(fc * piT); }
            for (int k = 0; k < 4; ++k) g[k] += dg[k];
            if (ramping)
            {
                for (int k = 0; k < 3; ++k) { wt[k][0] += dwt[k][0]; wt[k][1] += dwt[k][1]; wt[k][2] += dwt[k][2]; }
                oA.wTri = wt[0][0]; oA.wSaw = wt[0][1]; oA.wPulse = wt[0][2];
                oB.wTri = wt[1][0]; oB.wSaw = wt[1][1]; oB.wPulse = wt[1][2];
                oC.wTri = wt[2][0]; oC.wSaw = wt[2][1]; oC.wPulse = wt[2][2];
            }
            const float o3 = use3 ? oC.process(v.inc[2]) : 0.0f;
            float inc0 = v.inc[0], inc1 = v.inc[1], pw0 = v.pw[0], pw1 = v.pw[1];
            float fUse = f;
            if (anyMod)
            {
                const float shape = p.vmContoured ? (p.vmInvert ? 1.0f - fe : fe) : 1.0f;
                const float mod = modOsc_ * shape * (p.vmInvert ? -o3 : o3) * o3norm_ + modEnv_ * fe;
                if (m1) inc0 = std::min(0.49f, inc0 * mz::fastExp2(2.0f * mod));
                if (m2) inc1 = std::min(0.49f, inc1 * mz::fastExp2(2.0f * mod));
                if (w1) pw0 = mz::clampf(pw0 + 0.5f * mod, 0.0f, 1.0f);
                if (w2) pw1 = mz::clampf(pw1 + 0.5f * mod, 0.0f, 1.0f);
                if (mf) fUse = tanPade(std::max(8.0f, std::min(fmax, mz::fastExp2(oct + 4.0f * mod))) * piT);
            }
            oA.pw = pw0; oB.pw = pw1;
            const float o1 = use1 ? oA.process(inc0) : 0.0f;
            const float o2 = use2 ? oB.process(inc1, sync && use1 ? oA.wrapX : -1.0f) : 0.0f;
            // the mixer: every level into one clipper, so loud signals round off and beat against each other
            const float x = g[0] * o1 + g[1] * o2 + g[2] * o3 + g[3] * noise[i] * 2.2f;
            grp.x[i][lane] = x;
            grp.f[i][lane] = fUse;
            grp.a[i][lane] = ae * amp;
        }
        v.osc[0] = oA; v.osc[1] = oB; v.osc[2] = oC;
    }

    // The mixer's clipper and the 4 pole ladder, at twice the rate, for up to four voices at once. Each voice's sum is
    // stepped up by putting a point half way between its samples.
    void renderGroup(Group& grp, int lanes, float* l2, float* r2, const float* noise, int n)
    {
        for (int k = lanes; k < 4; ++k)
        {
            grp.v[k] = nullptr; grp.panL[k] = grp.panR[k] = 0;
            for (int i = 0; i < n; ++i) { grp.x[i][k] = 0; grp.f[i][k] = 0.1f; grp.a[i][k] = 0; }
        }
        float st[4][4] = {}, h[3][4] = {};
        for (int k = 0; k < lanes; ++k)
        {
            const Voice& v = *grp.v[k];
            for (int j = 0; j < 4; ++j) st[j][k] = v.s[j];
            h[0][k] = v.x1; h[1][k] = v.x2; h[2][k] = v.x3;
        }
        F4 s0 = load4(st[0]), s1 = load4(st[1]), s2 = load4(st[2]), s3 = load4(st[3]);
        F4 x1 = load4(h[0]), x2 = load4(h[1]), x3 = load4(h[2]);
        const F4 panL = load4(grp.panL), panR = load4(grp.panR);
        const F4 res = set4(res_), makeup = set4(1.0f + 0.1f * res_), one = set4(1.0f), two = set4(2.0f);
        F4 t0 = one, t1 = one, t2 = one, t3 = one, t4 = one, g0 = one, g1 = one, g2 = one, g3 = one;
        F4 f0 = set4(0), f1 = f0, f2 = f0, f3 = f0, norm = one;
        const int every = grp.mod ? 1 : 2;
        for (int i = 0; i < n; ++i)
        {
            const F4 x = load4(grp.x[i]), f = load4(grp.f[i]), vca = load4(grp.a[i]);
            const F4 mid = set4(0.5625f) * (x1 + x2) - set4(0.0625f) * (x + x3);
            const F4 now = x1;
            x3 = x2; x2 = x1; x1 = x;
            const F4 seed = set4(noise[i] * 4e-5f);         // a trace of noise starts the self oscillation
            const F4 a = clipDrive(mid) + seed, b = clipDrive(now) + seed;
            if (i % every == 0)
            {
                t0 = sat4(a - res * s3); t1 = sat4(s0); t2 = sat4(s1); t3 = sat4(s2); t4 = sat4(s3);
                g0 = inv4(one + f * t1); g1 = inv4(one + f * t2); g2 = inv4(one + f * t3); g3 = inv4(one + f * t4);
                f3 = f * t3 * g3; f2 = f * t2 * g2 * f3; f1 = f * t1 * g1 * f2; f0 = f * t0 * g0 * f1;
                norm = inv4(one + res * f0);
            }
            const F4 c0 = g0 * s0, c1 = g1 * s1, c2 = g2 * s2, c3 = g3 * s3;
            F4 out[2];
            const F4 in[2] = { a, b };
            F4 k0 = c0, k1 = c1, k2 = c2, k3 = c3;
            for (int os = 0; os < 2; ++os)
            {
                if (os) { k0 = g0 * s0; k1 = g1 * s1; k2 = g2 * s2; k3 = g3 * s3; }
                const F4 y3 = (k3 + f3 * k2 + f2 * k1 + f1 * k0 + f0 * in[os]) * norm;
                const F4 xx = t0 * (in[os] - res * y3);
                const F4 y0 = t1 * (k0 + g0 * f * xx);
                const F4 y1 = t2 * (k1 + g1 * f * y0);
                const F4 y2 = t3 * (k2 + g2 * f * y1);
                s0 = s0 + two * f * (xx - y0);
                s1 = s1 + two * f * (y0 - y1);
                s2 = s2 + two * f * (y1 - y2);
                s3 = s3 + two * f * (y2 - t4 * y3);
                out[os] = y3 * makeup * vca;                // the bass still falls as emphasis rises
            }
            for (int os = 0; os < 2; ++os)
            {
                l2[2 * i + os] += sum4(out[os] * panL);
                r2[2 * i + os] += sum4(out[os] * panR);
            }
        }
        store4(st[0], s0); store4(st[1], s1); store4(st[2], s2); store4(st[3], s3);
        store4(h[0], x1); store4(h[1], x2); store4(h[2], x3);
        for (int k = 0; k < lanes; ++k)
        {
            Voice& v = *grp.v[k];
            for (int j = 0; j < 4; ++j) v.s[j] = std::fabs(st[j][k]) < 1e-15f ? 0.0f : st[j][k];
            v.x1 = h[0][k]; v.x2 = h[1][k]; v.x3 = h[2][k];
        }
    }

    float waveTarget(int osc, int w) const
    {
        const int m = p.wave[osc];
        return (m >> w) & 1 ? 1.0f : 0.0f;
    }

    void control(int n, bool playing, double ppq, double bpm)
    {
        const float dt = (float)n / fs_;
        // ---- the LFO ----
        lfoPhase_ += dt * lfoHz(p.lfoRate);
        if (lfoPhase_ >= 1.0f) { lfoPhase_ -= std::floor(lfoPhase_); lfoHeld_ = noise_.bipolar(); }
        const float ph = lfoPhase_;
        float lv;
        switch (p.lfoWave)
        {
            case 1: lv = 2.0f * ph - 1.0f; break;
            case 2: lv = 1.0f - 2.0f * ph; break;
            case 3: lv = ph < 0.5f ? 1.0f : -1.0f; break;
            case 4: lv = lfoHeld_; break;
            default: lv = ph < 0.25f ? 4.0f * ph : ph < 0.75f ? 2.0f - 4.0f * ph : 4.0f * ph - 4.0f; break;
        }
        // about 2 ms of slew: the square and S&H steps do not tick
        const float sl = smoothed_ ? 1.0f - std::exp(-dt / 0.0015f) : 1.0f;
        lfoVal_ += sl * (lv - lfoVal_);

        arpeggiate(dt, playing, ppq, bpm);

        // ---- panel values, smoothed ----
        const float k = smoothed_ ? 1.0f - std::exp(-dt / 0.012f) : 1.0f;
        for (int i = 0; i < 4; ++i)
        {
            // level 10 drives the clipper far past its flat top; 4..5 is where it starts to round off
            const float want = p.mix[i] * 0.19f;
            gTarget_[i] = gNow_[i] + k * (want - gNow_[i]);
            if (!smoothed_) gNow_[i] = gTarget_[i] = want;
        }
        cutS_ += k * (4.321928f + p.cutoff * 0.9965784f - cutS_);
        envS_ += k * (p.contour * 0.7f - envS_);
        resS_ += k * (emphFeedback(p.emph) - resS_);
        const float md = std::min(1.0f, p.modAmt * 0.1f + wheel_);
        lfoAmt_ += k * (md * md - lfoAmt_);
        const float a3 = p.vmOsc3 * 0.1f, ae = p.vmEnv * 0.1f;
        modOsc_ += k * (a3 * a3 - modOsc_);
        modEnv_ += k * (ae * ae - modEnv_);
        tuneS_ += k * ((float)(p.octave - 1) * 12.0f + p.tune * 0.01f + bend_ * (float)p.bend - tuneS_);
        freqS_[0] += k * (p.freq2 * 8.0f - freqS_[0]);
        freqS_[1] += k * (p.freq3 * osc3Range(p.low3, p.kbd3) - freqS_[1]);
        for (int i = 0; i < 3; ++i) pwS_[i] += k * (p.pw[i] * 0.01f - pwS_[i]);
        pvolS_ += k * (p.progVol * p.progVol / 49.0f - pvolS_);
        if (!smoothed_)
        {
            cutS_ = 4.321928f + p.cutoff * 0.9965784f; envS_ = p.contour * 0.7f; resS_ = emphFeedback(p.emph);
            lfoAmt_ = md * md; modOsc_ = a3 * a3; modEnv_ = ae * ae;
            tuneS_ = (float)(p.octave - 1) * 12.0f + p.tune * 0.01f + bend_ * (float)p.bend;
            freqS_[0] = p.freq2 * 8.0f; freqS_[1] = p.freq3 * osc3Range(p.low3, p.kbd3);
            for (int i = 0; i < 3; ++i) pwS_[i] = p.pw[i] * 0.01f;
            pvolS_ = p.progVol * p.progVol / 49.0f;
            smoothed_ = true;
        }
        res_ = resS_; envOct_ = envS_;
        int bits = 0; for (int w = 0; w < 3; ++w) bits += (p.wave[2] >> w) & 1;
        o3norm_ = bits > 1 ? 1.0f / (float)bits : 1.0f;
        const float lm = lfoVal_ * lfoAmt_;

        // ---- every voice ----
        const float glideT = p.glideOn ? glideSeconds(p.glide) : 0.0f;
        const float step = glideT > 0.004f ? 60.0f / glideT * dt : 1e9f;
        const int stack = p.mono ? std::max(1, std::min(kVoices6, p.voices)) : 1;
        const float stackGain = 1.0f / std::sqrt((float)stack);
        const float vint = p.vintage * 0.01f;
        static const float pan[kVoices6] = { -0.8f, 0.8f, -0.45f, 0.45f, -0.2f, 0.2f };
        static const float stackCents[kVoices6] = { 0.0f, 2.2f, -2.0f, 1.1f, -1.3f, 0.6f };
        static const float octs[4] = { -12, 0, 12, 24 };
        static const float kt[4] = { 0.0f, 1.0f / 3.0f, 2.0f / 3.0f, 1.0f };
        for (int i = 0; i < kVoices6; ++i)
        {
            Voice& v = voice_[i];
            const float d = v.target - v.pitch;
            v.pitch += d > step ? step : d < -step ? -step : d;
            const float base = v.pitch + tuneS_ + (p.mono ? stackCents[i] * 0.01f : 0.0f);
            for (int o = 0; o < 3; ++o)
            {
                float pitch = base;
                if (o == 2)
                {
                    if (!p.kbd3) pitch = 60.0f + tuneS_;
                    pitch += freqS_[1];
                    if (p.low3) pitch -= 60.0f;
                }
                else if (o == 1) pitch += freqS_[0];
                pitch += octs[p.oct[o] & 3] + vint * vint_[i][o] * 0.09f;
                if (p.lfoO[o]) pitch += lm * 12.0f;
                const float hz = 440.0f * mz::fastExp2((pitch - 69.0f) * (1.0f / 12.0f));
                v.inc[o] = std::min(0.45f, hz / fs_);
                float w = pwS_[o];
                if (p.lfoPw[o]) w += 0.5f * lm;
                v.pw[o] = mz::clampf(w, 0.0f, 1.0f);
            }
            float c = cutS_ + kt[p.kbtrack & 3] * (v.pitch - 60.0f) / 12.0f + vint * vint_[i][3] * 0.3f
                      + (v.vel - 0.8f) * p.velF * 0.03f;
            if (p.lfoFilt) c += 4.0f * lm;
            v.cutTarget = c;
            const float spread = pan[i] * p.spread * 0.01f;
            v.panL = 1.0f - std::max(0.0f, spread) * 0.85f;
            v.panR = 1.0f + std::min(0.0f, spread) * 0.85f;
            const float vl = 1.0f - p.velA * 0.01f * (1.0f - v.vel);
            const float want = 0.40f * vl * stackGain * pvolS_;
            v.amp = v.aenv.st == Env::Idle || v.amp <= 0.0f ? want : v.amp + k * (want - v.amp);

            // contour times; with keyboard follow the low keys are slower
            float tm = 1.0f + vint * vint_[i][4] * 0.2f;
            if (p.kfollow) tm *= mz::clampf(mz::fastExp2(-(v.pitch - 60.0f) / 30.0f), 0.25f, 4.0f);
            v.ca = attackCoef(attackSeconds(p.aa) * tm);
            v.fca = attackCoef(attackSeconds(p.fa) * tm);
            v.cd = fallCoef(decaySeconds(p.ad) * tm);
            v.fcd = fallCoef(decaySeconds(p.fd) * tm);
            v.cr = fallCoef(p.release ? decaySeconds(p.ar) * tm : 0.004f);
            v.fcr = fallCoef(p.release ? decaySeconds(p.fr) * tm : 0.004f);
        }
    }

    float attackCoef(float seconds) const { return 1.0f - std::exp(-1.466337f / (seconds * fs_)); }
    float fallCoef(float seconds) const { return 1.0f - std::exp(-4.60517f / (seconds * fs_)); }

    // ---- assigner ----------------------------------------------------------------------------------------------------
    void pushKey(int n)
    {
        if (down_[n]) popKey(n);
        down_[n] = true;
        order_[nOrder_++] = n;
    }
    void popKey(int n)
    {
        down_[n] = false;
        int w = 0;
        for (int i = 0; i < nOrder_; ++i) if (order_[i] != n) order_[w++] = order_[i];
        nOrder_ = w;
    }
    int priorityNote() const
    {
        if (nOrder_ == 0) return -1;
        if (p.prio == 0) return order_[nOrder_ - 1];
        int best = order_[0];
        for (int i = 1; i < nOrder_; ++i)
            if (p.prio == 1 ? order_[i] < best : order_[i] > best) best = order_[i];
        return best;
    }

    void trigger(Voice& v) { v.fenv.on(p.rtz); v.aenv.on(p.rtz); }
    void release(Voice& v)
    {
        if (!v.gate) return;
        v.gate = false; v.sus = false; v.offAge = ++counter_;
        v.fenv.off(p.uncond); v.aenv.off(p.uncond);
    }
    void releaseAll(bool honourPedal)
    {
        for (auto& v : voice_)
        {
            v.down = false;
            if (honourPedal && pedal_ && v.gate) v.sus = true; else release(v);
        }
        monoNote_ = -1;
    }
    void startVoice(int i, int note, bool fire)
    {
        Voice& v = voice_[i];
        const bool sounding = v.aenv.st != Env::Idle;
        v.note = note; v.mem = note; v.target = (float)note; v.vel = vel_;
        v.down = true; v.sus = false;
        if (!p.glideOn || v.age == 0) v.pitch = v.target;
        if (!sounding) { v.cutOct = v.cutTarget; v.used = false; v.amp = 0; }
        v.gate = true;
        v.age = ++counter_;
        if (fire) trigger(v);
    }

    void polyOn(int n, bool none)
    {
        int pick = -1;
        for (int i = 0; i < kVoices6; ++i) if (voice_[i].gate && voice_[i].note == n) pick = i;
        const bool reset = p.poly >= 2, memory = p.poly == 1 || p.poly == 3;
        if (reset && none) cyc_ = -1;
        if (pick < 0 && p.poly == 3 && none && !voice_[0].gate) pick = 0;
        if (pick < 0 && memory)
            for (int i = 0; i < kVoices6; ++i) if (!voice_[i].gate && voice_[i].mem == n) { pick = i; break; }
        if (pick < 0)
            for (int s = 1; s <= kVoices6; ++s)
            {
                const int i = (cyc_ + s + kVoices6) % kVoices6;
                if (!voice_[i].gate) { pick = i; break; }
            }
        if (pick < 0)       // all six held: take the oldest
        {
            pick = 0;
            for (int i = 1; i < kVoices6; ++i) if (voice_[i].age < voice_[pick].age) pick = i;
        }
        cyc_ = pick;
        startVoice(pick, n, true);
        if (p.multi)
            for (int i = 0; i < kVoices6; ++i) if (i != pick && voice_[i].gate) trigger(voice_[i]);
    }

    void monoStack(int note, bool fire)
    {
        const int stack = std::max(1, std::min(kVoices6, p.voices));
        const float from = voice_[0].age ? voice_[0].pitch : (float)note;
        for (int i = 0; i < kVoices6; ++i)
        {
            if (i >= stack) { voice_[i].down = false; release(voice_[i]); continue; }
            Voice& v = voice_[i];
            const bool was = v.gate;
            if (p.glideOn) { if (v.age == 0 || !was) v.pitch = from; }
            startVoice(i, note, fire || !was);
            v.pitch = p.glideOn ? v.pitch : (float)note;
        }
        monoNote_ = note;
    }
    void monoOn(bool none)
    {
        const int n = priorityNote();
        if (n != monoNote_ || p.multi || none || !voice_[0].gate) monoStack(n, p.multi || none);
    }
    void monoOff()
    {
        if (nOrder_ == 0)
        {
            for (auto& v : voice_) { v.down = false; if (pedal_ && v.gate) v.sus = true; else release(v); }
            monoNote_ = -1;
        }
        else
        {
            const int n = priorityNote();
            if (n != monoNote_) monoStack(n, false);
        }
    }

    // ---- chord memory ------------------------------------------------------------------------------------------------
    void buildAdd(int n)
    {
        for (int i = 0; i < buildN_; ++i) if (build_[i] == n) { buildLast_ = n; return; }
        if (buildN_ < 6) build_[buildN_++] = n;
        buildLast_ = n;
    }
    void buildEnd()
    {
        if (buildN_ == 0) return;                       // nothing played: keep the chord that was there
        p.chordN = buildN_;
        for (int i = 0; i < 6; ++i) p.iv[i] = i < buildN_ ? std::max(-60, std::min(60, build_[i] - buildLast_)) : 0;
        chordDirty = true;
        buildN_ = 0;
    }
    void chordOn(int n)
    {
        chordKey_ = n;
        const int count = std::max(0, std::min(6, p.chordN));
        for (int i = 0; i < kVoices6; ++i)
        {
            if (i >= count) { voice_[i].down = false; release(voice_[i]); continue; }
            startVoice(i, std::max(0, std::min(127, n + p.iv[i])), true);
        }
    }

    // ---- arpeggiator: clocked by the LFO rate, or in time with the MPC ------------------------------------------------
    void arpeggiate(float dt, bool playing, double ppq, double bpm)
    {
        if (p.arp == 0) return;
        const bool* set = p.latch ? latched_ : down_;
        int count = 0;
        for (int i = 0; i < 128; ++i) if (set[i]) list_[count++] = i;
        if (count == 0)
        {
            if (arpOn_) { releaseAll(false); arpOn_ = false; }
            return;
        }
        bool tick = false;
        double frac;
        static const double beats[7] = { 1.0, 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
        if (p.arpSync > 0 && playing)
        {
            const double at = ppq / beats[p.arpSync];
            const long long step = (long long)std::floor(at + 1e-6);
            frac = at - (double)step;
            if (step != arpLast_) { tick = true; arpLast_ = step; }
        }
        else
        {
            const double hz = p.arpSync > 0 ? bpm / 60.0 / beats[p.arpSync] : (double)lfoHz(p.lfoRate);
            if (arpPhase_ >= 1.0) { tick = true; arpPhase_ -= std::floor(arpPhase_); }
            frac = arpPhase_;
            arpPhase_ += (double)dt * hz;
        }
        if (tick)
        {
            if (p.mono)                 // no arpeggio in mono: the priority note strikes again
            {
                int n = count ? list_[0] : -1;
                if (p.prio == 2) n = list_[count - 1];
                if (p.prio == 0) { n = list_[count - 1]; for (int i = nOrder_ - 1; i >= 0; --i) if (set[order_[i]]) { n = order_[i]; break; } }
                monoStack(n, true);
            }
            else
            {
                const int period = p.arp == 3 ? std::max(1, 2 * count - 2) : count;
                const int k = (int)(arpPos_ % (unsigned)period);
                int idx = p.arp == 1 ? k : p.arp == 2 ? count - 1 - k : (k < count ? k : period - k);
                idx = std::max(0, std::min(count - 1, idx));
                for (int i = 1; i < kVoices6; ++i) { voice_[i].down = false; release(voice_[i]); }
                startVoice(0, list_[idx], true);
                ++arpPos_;
            }
            arpOn_ = true;
        }
        else if (arpOn_ && frac > 0.55)
        {
            releaseAll(false);
            arpOn_ = false;
        }
    }

    float fs_ = 44100.0f, fs2_ = 88200.0f;
    Voice voice_[kVoices6];
    float vint_[kVoices6][5] = {};
    mz::Downsampler dec_[2];
    mz::Random noise_;
    mz::PinkFilter pink_;
    bool down_[128] = {}, latched_[128] = {};
    int order_[129] = {}, nOrder_ = 0, list_[128] = {};
    uint32_t counter_ = 0;
    int cyc_ = -1, monoNote_ = -1, chordKey_ = -1;
    int build_[6] = {}, buildN_ = 0, buildLast_ = 60;
    bool pedal_ = false, smoothed_ = false, arpOn_ = false;
    float vel_ = 0.8f, bend_ = 0, wheel_ = 0;
    float lfoPhase_ = 0, lfoHeld_ = 0, lfoVal_ = 0;
    double arpPhase_ = 1.0;
    unsigned arpPos_ = 0;
    long long arpLast_ = -1000000;
    int arpNote_ = -1;
    float gNow_[4] = {}, gTarget_[4] = {};
    float cutS_ = 10, envS_ = 2, resS_ = 1, lfoAmt_ = 0, modOsc_ = 0, modEnv_ = 0, tuneS_ = 0, freqS_[2] = {}, pwS_[3] = {}, pvolS_ = 1;
    float res_ = 1, envOct_ = 2, o3norm_ = 1;
};

}  // namespace mm
