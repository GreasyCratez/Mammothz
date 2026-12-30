// probe.cpp - drives the real plugin class and measures it.   probe core | programs [wav] | panel | speed | show
// Every check prints its number; a failed check is counted and makes the exit code 1.
// SPDX-License-Identifier: MIT
#define GC_PLUGIN_ENTRY(PluginClass)
#include "../src/Mammothz.cpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <string>

#include "probe_util.h"


// ---- core measurements --------------------------------------------------------------------------------------------
void fft(std::vector<double>& re, std::vector<double>& im)
{
    const size_t n = re.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double a = -6.283185307179586 / len;
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const double wr = std::cos(a * k), wi = std::sin(a * k);
                const size_t x = i + k, y = x + len / 2;
                const double tr = re[y] * wr - im[y] * wi, ti = re[y] * wi + im[y] * wr;
                re[y] = re[x] - tr; im[y] = im[x] - ti; re[x] += tr; im[x] += ti;
            }
    }
}
// energy off the harmonics of f0 (dB against the whole), 20 Hz .. 16 kHz
double aliasDb(const std::vector<float>& x, double fs, double f0)
{
    const size_t n = 32768;
    std::vector<double> re(n), im(n, 0.0);
    for (size_t i = 0; i < n; ++i) { const double a = 6.283185307179586 * i / (n - 1); re[i] = x[x.size() - n + i] * (0.35875 - 0.48829 * std::cos(a) + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a)); }
    fft(re, im);
    double total = 0, off = 0;
    for (size_t k = (size_t)(20 * n / fs); k < (size_t)(16000 * n / fs); ++k)
    {
        const double p = re[k] * re[k] + im[k] * im[k], hz = k * fs / n, h = hz / f0;
        total += p;
        if (std::fabs(h - std::round(h)) * f0 > 6.5 * fs / n || std::round(h) < 1) off += p;
    }
    return 10 * std::log10(off / total + 1e-20);
}
double offFraction(const std::vector<float>& x, double fs, double f0)
{
    const size_t n = 8192; std::vector<double> re(n), im(n, 0.0);
    for (size_t i = 0; i < n; ++i) { const double a = 6.283185307179586 * i / (n - 1); re[i] = x[x.size() - n + i] * (0.35875 - 0.48829 * std::cos(a) + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a)); }
    fft(re, im); double total = 1e-30, off = 0;
    for (size_t k = 4; k < n / 3; ++k) { const double p = re[k] * re[k] + im[k] * im[k], h = k * fs / n / f0; total += p; if (std::fabs(h - std::round(h)) * f0 > 3.0 * fs / n || std::round(h) < 1) off += p; }
    return off / total;
}
double noteHz(int n) { return 440.0 * std::pow(2.0, (n - 69) / 12.0); }
double maxStep(const std::vector<float>& x, size_t a = 1) { double m = 0; for (size_t i = std::max<size_t>(a, 2); i < x.size(); ++i) m = std::max(m, (double)std::fabs(x[i] - 2 * x[i - 1] + x[i - 2])); return m; }
double centroid(const std::vector<float>& x, double fs)
{
    const size_t n = 16384; std::vector<double> re(n), im(n, 0.0);
    for (size_t i = 0; i < n; ++i) re[i] = x[x.size() - n + i] * (0.5 - 0.5 * std::cos(6.283185307 * i / (n - 1)));
    fft(re, im); double a = 0, b = 1e-30; for (size_t k = 2; k < n / 2; ++k) { const double p = re[k] * re[k] + im[k] * im[k]; a += p * k * fs / n; b += p; } return a / b;
}
double diffRms(const std::vector<float>& a, const std::vector<float>& b) { double s = 0; const size_t n = std::min(a.size(), b.size()); for (size_t i = 0; i < n; ++i) s += (double)(a[i] - b[i]) * (a[i] - b[i]); return std::sqrt(s / std::max<size_t>(1, n)); }

std::vector<float> note(Rig& r, int n, double hold = 1.0) { r.on(n); r.run(0.3); return r.take(hold); }
const Voice& V(Rig& r, int i) { return r.s.engine().voice(i); }
int voiceOf(Rig& r, int n) { for (int i = 0; i < 6; ++i) if (V(r, i).gate && V(r, i).note == n) return i; return -1; }

void testPitch()
{
    double worst = 0;
    for (int n = 24; n <= 96; n += 12)
    {
        Rig r; r.init(); r.set(kCutoff, 10);
        auto x = note(r, n, 1.5);
        const double hz = findHz(x, r.fs, noteHz(n));
        const double c = 1200 * std::log2(hz / noteHz(n)); worst = std::max(worst, std::fabs(c));
    }
    check("pitch C1..C7, saw 8'", worst < 2.0, F("worst %.2f cents", worst));
    const float oct[4] = { -12, 0, 12, 24 };
    for (int o = 0; o < 4; ++o)
    {
        Rig r; r.init(); r.set(kO1Oct, (float)o); auto x = note(r, 48);
        const double want = noteHz(48 + (int)oct[o]);
        check(F("octave switch %.0f'", 16 >> o).c_str(), std::fabs(1200 * std::log2(findHz(x, r.fs, want) / want)) < 3 && tone(x, r.fs, want) > 0.01, F("%.1f Hz", findHz(x, r.fs, want)));
    }
    for (float f : { -1.0f, 1.0f })
    {
        Rig r; r.init(); r.set(kMix1, 0); r.set(kMix2, 3); r.set(kO2Freq, f); auto x = note(r, 60);
        const double want = noteHz(60) * std::pow(2.0, f * 8 / 12.0);
        check(F("osc 2 freq end %+.0f = a minor sixth", f).c_str(), std::fabs(1200 * std::log2(findHz(x, r.fs, want) / want)) < 3, F("%.1f Hz, want %.1f", findHz(x, r.fs, want), want));
    }
    {
        Rig r; r.init(); r.set(kMix1, 0); r.set(kMix3, 3); r.set(kO3Low, 1); auto x = note(r, 96, 4.0);
        const double want = noteHz(36);
        check("osc 3 LOW drops 5 octaves", std::fabs(1200 * std::log2(findHz(x, r.fs, want) / want)) < 8, F("C7 sounds at %.2f Hz (C2 = %.2f)", findHz(x, r.fs, want), want));
    }
    for (int low = 0; low < 2; ++low)
    {
        Rig r; r.init(); r.set(kMix1, 0); r.set(kMix3, 3); r.set(kO3Kbd, 0); r.set(kO3Freq, 1); auto a = note(r, 36);
        const double want = noteHz(60) * std::pow(2.0, 30 / 12.0);
        Rig r2; r2.init(); r2.set(kMix1, 0); r2.set(kMix3, 3); r2.set(kO3Kbd, 0); r2.set(kO3Freq, 1); auto b = note(r2, 84);
        check("osc 3 keyboard off: fixed pitch, range 2.5 octaves", std::fabs(1200 * std::log2(findHz(a, r.fs, want) / want)) < 4 && std::fabs(findHz(a, r.fs, want) - findHz(b, r.fs, want)) < 1, F("C2 and C6 both %.1f Hz (want %.1f)", findHz(a, r.fs, want), want));
        break;
    }
    Rig r; r.init(); { mpc::MidiEvent e; e.size = 3; e.data[0] = 0xE0; e.data[1] = 127; e.data[2] = 127; r.queue.push_back(e); } r.set(kBend, 12); auto x = note(r, 48);
    check("bend range one octave", std::fabs(1200 * std::log2(findHz(x, r.fs, noteHz(60)) / noteHz(60))) < 5, F("%.1f Hz", findHz(x, r.fs, noteHz(60))));
}

void testWaves()
{
    const double f = noteHz(45);
    const char* name[8] = { "off", "tri", "saw", "tri+saw", "pulse", "tri+pulse", "saw+pulse", "all" };
    std::vector<std::vector<float>> all;
    for (int w = 0; w < 8; ++w)
    {
        Rig r; r.init(); r.set(kO1Wave, (float)w); r.set(kMix1, 2); r.set(kO1Pw, 30); auto x = note(r, 45);
        all.push_back(x);
        std::printf("    wave %-10s rms %6.1f dB  h1 %6.1f  h2 %6.1f  h3 %6.1f  h4 %6.1f\n", name[w], dB(rms(x)), dB(tone(x, r.fs, f)), dB(tone(x, r.fs, 2 * f)), dB(tone(x, r.fs, 3 * f)), dB(tone(x, r.fs, 4 * f)));
    }
    check("wave off is silent", rms(all[0]) < 1e-4, F("%.1f dB", dB(rms(all[0]))));
    check("triangle: even harmonics far down", tone(all[1], 44100, 2 * f) < tone(all[1], 44100, f) * 0.03, F("h2 %.1f dB under h1", dB(tone(all[1], 44100, f) / tone(all[1], 44100, 2 * f))));
    for (int w : { 3, 5, 6, 7 })
    {
        const double e = rms(all[w]);
        double parts = 0; for (int b = 0; b < 3; ++b) if (w >> b & 1) parts += rms(all[1 << b]);
        check(F("combined waves %.0f add (not replace)", w).c_str(), e > 0.55 * parts / (w == 7 ? 1.7 : 1.3) && diffRms(all[w], all[w & -w]) > 0.3 * rms(all[w & -w]), F("rms %.3f, parts %.3f", e, parts));
    }
    for (float pw : { 0.0f, 100.0f, 2.0f, 50.0f })
    {
        Rig r; r.init(); r.set(kO1Wave, 4); r.set(kO1Pw, pw); auto x = note(r, 45);
        if (pw == 0 || pw == 100) check(F("pulse width %.0f %% is silent", pw).c_str(), rms(x) < 2e-3, F("%.1f dB", dB(rms(x))));
        else std::printf("    pulse width %3.0f %%: rms %.1f dB\n", pw, dB(rms(x)));
    }
}

void testSyncAlias()
{
    const double f = noteHz(96);
    double worstSync = -200, plain = 0;
    { Rig r; r.init(); auto x = note(r, 96); plain = aliasDb(x, r.fs, f); }
    double lo = 1e9, hi = 0;
    for (float s : { 0.1f, 0.3f, 0.5f, 0.75f, 1.0f })
    {
        Rig r; r.init(); r.set(kMix1, 0); r.set(kMix2, 3); r.set(kSync, 1); r.set(kO2Freq, s); r.set(kO2Oct, 2);
        auto x = note(r, 96); worstSync = std::max(worstSync, aliasDb(x, r.fs, f));
        const double c = centroid(x, r.fs); lo = std::min(lo, c); hi = std::max(hi, c);
    }
    check("plain saw at C7: aliasing", plain < -40, F("%.1f dB of the energy is off the harmonics", plain));
    check("sync sweep at C7 (osc 2 an octave up): aliasing", worstSync < -30, F("worst %.1f dB", worstSync));
    check("sync sweep changes the colour", hi > lo * 1.15, F("centroid %.0f .. %.0f Hz", lo, hi));
    Rig r; r.init(); r.set(kMix1, 0); r.set(kMix2, 3); r.set(kSync, 1); r.set(kO2Freq, 0.6f); auto x = note(r, 48);
    check("synced osc 2 keeps osc 1's pitch", tone(x, r.fs, noteHz(48)) > 0.01, F("fundamental %.1f dB", dB(tone(x, r.fs, noteHz(48)))));
}

void testDrive()
{
    const double f = noteHz(48);
    double thd[11] = {}, h3[11] = {}, level[11] = {};
    for (int lv = 1; lv <= 10; ++lv)
    {
        Rig r; r.init(); r.set(kO1Wave, 1); r.set(kMix1, (float)lv); r.set(kProgVol, 4); auto x = note(r, 48);
        const double h1 = tone(x, r.fs, f); level[lv] = h1;
        double s = 0; for (int h = 2; h <= 12; ++h) { const double a = tone(x, r.fs, h * f); s += a * a; }
        thd[lv] = std::sqrt(s) / h1 * 100; h3[lv] = tone(x, r.fs, 3 * f) / h1;
    }
    std::printf("    triangle, mixer 1..10: distortion %%:"); for (int i = 1; i <= 10; ++i) std::printf(" %.1f", thd[i]);
    std::printf("\n    fundamental dB:                    "); for (int i = 1; i <= 10; ++i) std::printf(" %.1f", dB(level[i])); std::printf("\n");
    std::printf("    3rd harmonic dB under fundamental: "); for (int i = 1; i <= 10; ++i) std::printf(" %.0f", -dB(h3[i])); std::printf("\n");
    double sawThd[11] = {};
    for (int lv = 1; lv <= 10; ++lv)
    {
        Rig r; r.init(); r.set(kMix1, (float)lv); r.set(kProgVol, 4); auto x = note(r, 48);
        const double h1 = tone(x, r.fs, f); sawThd[lv] = tone(x, r.fs, 2 * f) / h1;
    }
    std::printf("    saw: 2nd / 1st (ideal 0.5):        "); for (int i = 1; i <= 10; ++i) std::printf(" %.2f", sawThd[i]); std::printf("\n");
    const double comp4 = dB(level[4] / level[2]) - dB(2.0), comp10 = dB(level[10] / level[2]) - dB(5.0);
    check("mixer nearly straight up to 4", std::fabs(comp4) < 0.5, F("level 4 is %.2f dB off a straight line", comp4));
    check("mixer compresses above 5", comp10 < -1.5, F("level 10 is %.1f dB under a straight line", comp10));
    check("triangle is rounded towards a sine around 5..7", std::min(h3[5], std::min(h3[6], h3[7])) < h3[2] * 0.7, F("3rd harmonic %.0f dB at level 2, %.0f at 5, %.0f at 7", dB(h3[2]), dB(h3[5]), dB(h3[7])));
    // two oscillators a fifth apart: the difference tone
    double imd[2];
    for (int i = 0; i < 2; ++i)
    {
        Rig r; r.init(); r.set(kO1Wave, 1); r.set(kO2Wave, 1); r.set(kO2Freq, 0.875f); const float lv = i ? 10.0f : 3.0f;
        r.set(kMix1, lv); r.set(kMix2, lv); r.set(kProgVol, 4); auto x = note(r, 60, 2.0);
        const double f1 = noteHz(60), f2 = noteHz(67);
        imd[i] = dB(tone(x, r.fs, f2 - f1) / tone(x, r.fs, f1));
    }
    check("intermodulation: faint at 3, clear at 10", imd[1] > -34 && imd[1] > imd[0] + 9, F("difference tone %.0f dB at 3, %.0f dB at 10", imd[0], imd[1]));
}

double sine(Rig& r, double f) { return tone(r.L, r.fs, f); }
void testFilter()
{
    // slope: a low saw, cutoff at 500 Hz, harmonics one octave apart well above it
    auto saw = [](float cutoff, float emph, double f0, int n) {
        Rig r; r.init(); r.set(kCutoff, cutoff); r.set(kEmph, emph); r.set(kMix1, 2); auto x = note(r, n, 2.0); return x; };
    const int n = 33; const double f0 = noteHz(n);
    const float c500 = (float)(std::log10(500.0 / 20) / 3 * 10);
    auto open = saw(10, 0, f0, n), shut = saw(c500, 0, f0, n);
    auto att = [&](int h) { return dB(tone(shut, 44100, h * f0) / tone(open, 44100, h * f0)); };
    const double slope = (att(73) - att(36));     // about 2 kHz and 4 kHz
    check("filter slope 24 dB an octave", slope < -20 && slope > -27, F("%.1f dB from 2 to 4 kHz (cutoff 500 Hz)", slope));
    // bass loss with emphasis
    const double b0 = tone(open, 44100, f0);
    double loss[3]; const float e[3] = { 3, 5, 7 };
    for (int i = 0; i < 3; ++i) { auto x = saw(8, e[i], f0, n); auto ref = saw(8, 0, f0, n); loss[i] = dB(tone(x, 44100, f0) / tone(ref, 44100, f0)); }
    check("bass falls as emphasis rises", loss[0] < -1 && loss[1] < loss[0] && loss[2] < loss[1] && loss[2] > -14, F("%.1f / %.1f / %.1f dB at emphasis 3 / 5 / 7", loss[0], loss[1], loss[2]));
    (void)b0;
    // self oscillation
    auto ring = [](float emph, float cutoff, int n, int kt) {
        Rig r; r.init(); r.set(kMix1, 0); r.set(kEmph, emph); r.set(kCutoff, cutoff); r.set(kKbTrack, (float)kt); r.on(n); r.run(2.0); return r.take(1.0); };
    const float c1k = (float)(std::log10(1000.0 / 20) / 3 * 10);
    double lv[4]; const float es[4] = { 6.5f, 7.0f, 7.6f, 10.0f };
    for (int i = 0; i < 4; ++i) lv[i] = dB(rms(ring(es[i], c1k, 60, 0)));
    check("self oscillation starts a little past 7", lv[0] < -55 && lv[2] > -40 && lv[3] > lv[2], F("rms %.0f / %.0f / %.0f / %.0f dB at 6.5 / 7 / 7.6 / 10", lv[0], lv[1], lv[2], lv[3]));
    auto x = ring(9, c1k, 60, 0);
    const double hz = findHz(x, 44100, 1000, 600);
    check("self oscillation pitch near the cutoff", std::fabs(1200 * std::log2(hz / 1000)) < 100, F("%.0f Hz at cutoff 1000 Hz (%.0f cents)", hz, 1200 * std::log2(hz / 1000)));
    const char* kn[4] = { "off", "1/3", "2/3", "full" };
    for (int kt = 0; kt < 4; ++kt)
    {
        const double a = findHz(ring(9, c1k, 48, kt), 44100, 1000 * std::pow(2.0, -kt / 3.0), 600);
        const double b = findHz(ring(9, c1k, 72, kt), 44100, 1000 * std::pow(2.0, kt / 3.0), 600);
        const double oct = std::log2(b / a) / 2.0;
        check(F("keyboard track %.0f/3", kt).c_str(), std::fabs(oct - kt / 3.0) < 0.07, F("%.2f octaves of cutoff per octave of keys", oct));
        (void)kn;
    }
}

void testContours()
{
    const float k[4] = { 0, 3, 7, 10 };
    for (float kk : k)
    {
        Rig r(44100, 32); r.init(); r.set(kAA, kk); r.on(60);
        double t = 0; while (V(r, 0).aenv.v < 0.999f && t < 15) { r.step(32); t += 32 / 44100.0; }
        const double want = attackSeconds(kk);
        check(F("attack knob %.0f", kk).c_str(), std::fabs(t - want) < want * 0.06 + 0.003, F("%.4f s, law %.4f s", t, want));
    }
    for (float kk : k)
    {
        Rig r(44100, 32); r.init(); r.set(kAA, 0); r.set(kAD, kk); r.set(kAS, 0); r.set(kAR, kk); r.on(60); r.run(0.004);
        double t = 0; while (V(r, 0).aenv.v > 0.01f && t < 40) { r.step(32); t += 32 / 44100.0; }
        const double want = decaySeconds(kk);
        check(F("decay knob %.0f (to 1 %%)", kk).c_str(), std::fabs(t - want) < want * 0.08 + 0.004, F("%.4f s, law %.4f s", t, want));
        Rig q(44100, 32); q.init(); q.set(kAR, kk); q.on(60); q.run(0.1); q.off(60); t = 0;
        do { q.step(32); t += 32 / 44100.0; } while (V(q, 0).aenv.v > 0.01f && t < 40);
        check(F("release knob %.0f (to 1 %%)", kk).c_str(), std::fabs(t - want) < want * 0.08 + 0.004, F("%.4f s, law %.4f s", t, want));
    }
    // return to zero: strike again while the attack is still running
    for (int rtz = 0; rtz < 2; ++rtz)
    {
        Rig r(44100, 16); r.init(); r.set(kAA, 8); r.set(kAR, 8); r.set(kRtz, (float)rtz); r.set(kPoly, 2); r.on(60); r.run(2.0); r.off(60); r.run(0.05);
        const float before = V(r, 0).aenv.v; r.on(60); r.run(0.003);
        const float after = V(r, 0).aenv.v;
        if (rtz) check("return to zero on: a new strike starts from nothing", after < 0.05f, F("%.3f -> %.3f", before, after));
        else check("return to zero off: a new strike goes on from the level", after >= before * 0.95f, F("%.3f -> %.3f", before, after));
    }
    for (int u = 0; u < 2; ++u)
    {
        Rig r(44100, 32); r.init(); r.set(kAA, 7); r.set(kUncond, (float)u); r.set(kAR, 5); r.on(60); r.run(0.05); r.off(60);
        double peakV = 0; for (int i = 0; i < 1500; ++i) { r.step(32); peakV = std::max(peakV, (double)V(r, 0).aenv.v); }
        if (u) check("unconditional on: a tap finishes the attack", peakV > 0.999, F("peak %.3f", peakV));
        else check("unconditional off: a tap releases at once", peakV < 0.3, F("peak %.3f", peakV));
    }
    {
        double t[3]; const int ns[3] = { 36, 60, 84 };
        for (int i = 0; i < 3; ++i)
        {
            Rig r(44100, 32); r.init(); r.set(kAA, 6); r.set(kKbFollow, 1); r.on(ns[i]); double tt = 0; while (V(r, 0).aenv.v < 0.999f && tt < 15) { r.step(32); tt += 32 / 44100.0; } t[i] = tt;
        }
        check("keyboard follow: low keys slower, high keys faster", t[0] > t[1] * 1.5 && t[2] < t[1] * 0.7, F("attack %.3f / %.3f / %.3f s at C2 / C4 / C6", t[0], t[1], t[2]));
    }
    for (int rel = 0; rel < 2; ++rel)
    {
        Rig r(44100, 32); r.init(); r.set(kAR, 7); r.set(kRelease, (float)rel); r.on(60); r.run(0.2); r.off(60); r.run(0.05);
        const float v = V(r, 0).aenv.v;
        if (rel) check("release switch on: the release is heard", v > 0.5f, F("%.3f after 50 ms", v));
        else check("release switch off: the note stops at once", v < 0.001f, F("%.4f after 50 ms", v));
    }
    // filter contour audibly moves the filter
    Rig r; r.init(); r.set(kCutoff, 3); r.set(kContour, 8); r.set(kFD, 6); r.set(kFS, 0); r.on(48); r.run(0.05); auto a = r.take(0.1); r.run(2.0); auto b = r.take(0.5);
    check("filter contour sweeps the cutoff", dB(rms(a) / std::max(1e-9, rms(b))) > 4, F("%.1f dB brighter at the start", dB(rms(a) / std::max(1e-9, rms(b)))));
}

void testModulation()
{
    auto base = [](Rig& r) { r.init(); r.set(kMix1, 3); r.set(kMix2, 3); r.set(kO1Wave, 4); r.set(kO2Wave, 4); r.set(kCutoff, 7); r.set(kO3Wave, 1); r.set(kO3Freq, 0.4f); };
    const int dest[5] = { kVmO1, kVmO2, kVmPw1, kVmPw2, kVmFilt };
    const char* dn[5] = { "osc 1 frequency", "osc 2 frequency", "pulse width 1", "pulse width 2", "filter" };
    Rig d; base(d); auto dry = note(d, 48);
    for (int src = 0; src < 2; ++src)
        for (int i = 0; i < 5; ++i)
        {
            Rig r; base(r); r.set(dest[i], 1); r.set(src ? kVmEnv : kVmOsc3, 6); if (src) { r.set(kFS, 6); }
            auto x = note(r, 48);
            const double ch = diffRms(x, dry) / rms(dry);
            check((std::string(src ? "contour" : "osc 3") + " to " + dn[i]).c_str(), ch > 0.08, F("changes the sound by %.0f %%", ch * 100));
        }
    // no destination: nothing changes
    { Rig r; base(r); r.set(kVmOsc3, 9); r.set(kVmEnv, 9); auto x = note(r, 48); check("amounts without a destination do nothing", diffRms(x, dry) < 1e-6, F("difference %.2g", diffRms(x, dry))); }
    // osc 3 at audio rate: exponential FM, so the carrier moves up and sidebands stand one osc 3 frequency apart
    {
        Rig r; r.init(); r.set(kO3Wave, 1); r.set(kO3Freq, 0); r.set(kO3Oct, 2); r.set(kVmOsc3, 5); r.set(kVmO1, 1); r.set(kO1Wave, 1); auto x = note(r, 69);
        const size_t n = 32768; std::vector<double> re(n), im(n, 0.0);
        for (size_t i = 0; i < n; ++i) re[i] = x[x.size() - n + i] * (0.5 - 0.5 * std::cos(6.283185307 * i / (n - 1)));
        fft(re, im);
        size_t best = 2; for (size_t k = 2; k < n / 2; ++k) if (re[k] * re[k] + im[k] * im[k] > re[best] * re[best] + im[best] * im[best]) best = k;
        const double f1 = best * r.fs / n, up = tone(x, r.fs, findHz(x, r.fs, f1 + 880, 6)) , down = tone(x, r.fs, findHz(x, r.fs, std::fabs(f1 - 880), 6)), main_ = tone(x, r.fs, findHz(x, r.fs, f1, 6));
        check("osc 3 modulates at audio rate (sidebands 880 Hz apart)", std::max(up, down) > main_ * 0.03, F("carrier %.0f Hz, sidebands %.0f / %.0f dB", f1, dB(up / main_), dB(down / main_)));
    }
    // contoured: the depth follows the contour; inverted: it runs the other way (energy moved off the carrier's harmonics)
    for (int inv = 0; inv < 2; ++inv)
    {
        Rig r; r.init(); r.set(kO1Wave, 1); r.set(kO3Wave, 1); r.set(kO3Freq, -0.2f); r.set(kVmO1, 1); r.set(kVmOsc3, 8); r.set(kVmContoured, 1); r.set(kVmInvert, (float)inv); r.set(kFA, 8); r.set(kFS, 10);
        r.on(72); r.run(0.02); r.clear(); r.run(0.2);
        const double early = offFraction(r.L, r.fs, noteHz(72)); r.run(5.0); r.clear(); r.run(0.2);
        const double late = offFraction(r.L, r.fs, noteHz(72));
        if (!inv) check("contoured osc 3: depth grows with the contour", late > 0.1 && early < late * 0.3, F("sidebands %.1f %% early, %.1f %% late", early * 100, late * 100));
        else check("contoured + invert: depth falls as the contour rises", early > 0.1 && late < early * 0.1, F("sidebands %.1f %% early, %.1f %% late", early * 100, late * 100));
    }
    {   // invert flips osc 3: with a saw as modulator the pitch sweeps the other way
        auto run = [&](int inv) { Rig r; base(r); r.set(kMix2, 0); r.set(kO1Wave, 2); r.set(kVmO1, 1); r.set(kVmOsc3, 5); r.set(kVmInvert, (float)inv); r.set(kO3Wave, 2); r.set(kO3Low, 1); r.set(kO3Freq, 0); r.set(kO3Kbd, 0); return note(r, 57, 1.0); };
        auto a = run(0), b = run(1);
        check("invert flips osc 3", diffRms(a, b) > 0.3 * rms(a), F("differs by %.0f %%", diffRms(a, b) / rms(a) * 100));
    }
}

void testLfo()
{
    auto base = [](Rig& r) { r.init(); r.set(kMix1, 3); r.set(kMix2, 3); r.set(kMix3, 3); r.set(kCutoff, 7); for (int i = 0; i < 3; ++i) r.set(kLfoO1 + i, 0); };
    for (int w : { kO1Wave, kO2Wave, kO3Wave }) (void)w;
    const int dest[7] = { kLfoO1, kLfoO2, kLfoO3, kLfoPw1, kLfoPw2, kLfoPw3, kLfoFilt };
    const char* dn[7] = { "osc 1", "osc 2", "osc 3", "PW 1", "PW 2", "PW 3", "filter" };
    for (int i = 0; i < 7; ++i)
    {
        Rig r, c; base(r); base(c);
        for (Rig* q : { &r, &c }) { q->set(kO1Wave, 4); q->set(kO2Wave, 4); q->set(kO3Wave, 4); q->set(kModAmt, 5); }
        r.set(dest[i], 1); auto a = note(r, 48), b = note(c, 48);
        check((std::string("LFO to ") + dn[i]).c_str(), diffRms(a, b) / rms(b) > 0.08, F("changes the sound by %.0f %%", diffRms(a, b) / rms(b) * 100));
    }
    {   // amount = programmed + wheel
        Rig r, c; base(r); base(c); r.set(kLfoO1, 1); c.set(kLfoO1, 1); r.cc(1, 127); auto a = note(r, 57), b = note(c, 57);
        check("mod wheel adds to the programmed amount", diffRms(a, b) / rms(b) > 0.2, F("%.0f %%", diffRms(a, b) / rms(b) * 100));
    }
    for (float k : { 0.0f, 10.0f }) check(F("LFO rate at knob %.0f", k).c_str(), std::fabs(lfoHz(k) - (k ? 100 : 0.1)) < 0.01, F("%.2f Hz", lfoHz(k)));
    // shapes, seen through a filter sweep: square and S&H jump, the saws are not symmetric
    const char* sn[5] = { "triangle", "saw up", "saw down", "square", "S&H" };
    std::vector<std::vector<float>> sh;
    for (int w = 0; w < 5; ++w) { Rig r; base(r); r.set(kModAmt, 6); r.set(kLfoFilt, 1); r.set(kCutoff, 4); r.set(kLfoWave, (float)w); r.set(kLfoRate, 4); sh.push_back(note(r, 48, 2.0)); }
    int same = 0; for (int a = 0; a < 5; ++a) for (int b = a + 1; b < 5; ++b) if (diffRms(sh[a], sh[b]) < 0.1 * rms(sh[a])) { ++same; std::printf("    %s ~ %s\n", sn[a], sn[b]); }
    check("five LFO shapes all differ", same == 0, F("%.0f alike", same));
}

void testGlide()
{
    Rig r(44100, 32); r.init(); r.set(kGlideOn, 1); r.set(kGlide, 10); r.set(kMono, 1); r.set(kVoices, 1); r.on(36); r.run(0.1); r.off(36); r.on(96);
    std::vector<double> p; for (int i = 0; i < (int)(10.5 * 44100 / 32); ++i) { r.step(32); if (i % 138 == 0) p.push_back(V(r, 0).pitch); }
    double worst = 0; for (int i = 1; i < 95 && i < (int)p.size(); ++i) worst = std::max(worst, std::fabs(p[i] - (36 + 6.0 * i * 139 * 32 / 44100.0)) );
    double t = 0; { Rig q(44100, 32); q.init(); q.set(kGlideOn, 1); q.set(kGlide, 10); q.set(kMono, 1); q.on(36); q.run(0.1); q.off(36); q.on(96); while (V(q, 0).pitch < 95.99f && t < 20) { q.step(32); t += 32 / 44100.0; } }
    double mid1 = 0; { Rig q(44100, 32); q.init(); q.set(kGlideOn, 1); q.set(kGlide, 10); q.set(kMono, 1); q.on(36); q.run(0.1); q.off(36); q.on(96); q.run(2.5); const double a = V(q, 0).pitch; q.run(2.5); const double b = V(q, 0).pitch; q.run(2.5); mid1 = (b - a) - (V(q, 0).pitch - b); }
    check("glide 10: five octaves in 10 s", std::fabs(t - 10) < 0.2, F("%.2f s", t));
    check("glide is linear", std::fabs(mid1) < 0.3, F("the two quarters differ by %.3f semitones", mid1));
    Rig q(44100, 32); q.init(); q.set(kGlideOn, 1); q.set(kGlide, 5); q.on(48); q.run(0.2); q.off(48); q.on(60); q.run(0.1);
    check("glide works in poly too", q.s.engine().voice(1).pitch > 47.9f || V(q, 0).pitch < 59.9f, F("voice pitch %.1f on the way", std::min(V(q, 1).pitch, V(q, 0).pitch)));
}

void testModes()
{
    auto assign = [](int mode, std::vector<std::vector<int>> chords) {
        Rig r(44100, 64); r.init(); r.set(kPoly, (float)mode); std::vector<std::vector<int>> out;
        for (auto& ch : chords) { for (int n : ch) { r.on(n); r.run(0.005); } std::vector<int> v; for (int n : ch) v.push_back(voiceOf(r, n)); out.push_back(v); for (int n : ch) r.off(n); r.run(0.02); }
        return out; };
    auto str = [](const std::vector<std::vector<int>>& a) { std::string s; for (auto& c : a) { s += "["; for (int v : c) s += char('A' + v); s += "]"; } return s; };
    const std::vector<std::vector<int>> same = { { 60, 64, 67 }, { 60, 64, 67 }, { 67, 72, 76 } };
    auto m0 = assign(0, same), m1 = assign(1, same), m2 = assign(2, same), m3 = assign(3, same);
    check("cyclic: the next voices every time", str(m0) == "[ABC][DEF][ABC]", str(m0));
    check("cyclic with memory: a note returns to its voice", m1[0] == m1[1] && m1[2][0] == m1[0][2] && m1[2][1] != m1[0][0], str(m1));
    check("reset: starts at voice A after all keys are up", str(m2) == "[ABC][ABC][ABC]", str(m2));
    check("reset with memory: A first, others remembered", m3[1] == m3[0] && m3[2][0] == 0, str(m3));
    { Rig r; r.init(); for (int n = 60; n < 67; ++n) { r.on(n); r.run(0.01); } check("six voices; the seventh takes the oldest", r.s.engine().activeVoices() == 6 && voiceOf(r, 60) < 0 && voiceOf(r, 66) >= 0, F("%.0f voices", r.s.engine().activeVoices())); }
    const char* pn[3] = { "last", "low", "high" };
    for (int prio = 0; prio < 3; ++prio)
    {
        Rig r; r.init(); r.set(kMono, 1); r.set(kPrio, (float)prio); r.on(60); r.run(0.02); r.on(72); r.run(0.02); r.on(48); r.run(0.02); r.on(65); r.run(0.02);
        const int want = prio == 0 ? 65 : prio == 1 ? 48 : 72;
        const int got = V(r, 0).note;
        r.off(65); r.run(0.02); const int after = V(r, 0).note; const int want2 = prio == 0 ? 48 : prio == 1 ? 48 : 72;
        check((std::string("mono priority ") + pn[prio]).c_str(), got == want && after == want2, F("plays %.0f, after letting 65 go %.0f", got, after));
    }
    for (int v = 1; v <= 6; ++v)
    {
        Rig r; r.init(); r.set(kMono, 1); r.set(kVoices, (float)v); r.set(kMix2, 3); r.set(kMix3, 3); r.on(48); r.on(55); r.run(0.05);
        int gate = 0; for (int i = 0; i < 6; ++i) gate += V(r, i).gate && V(r, i).note == 55;
        check(F("mono with %.0f voices stacked (%.0f oscillators)", v, 3 * v).c_str(), gate == v && r.s.engine().activeVoices() == v, F("%.0f voices on the note", gate));
    }
    for (int multi = 0; multi < 2; ++multi)
    {
        Rig r; r.init(); r.set(kMono, 1); r.set(kAA, 0); r.set(kAD, 5); r.set(kAS, 3); r.set(kMulti, (float)multi); r.on(60); r.run(1.5); r.on(62); r.run(0.004);
        const float v = V(r, 0).aenv.v;
        if (multi) check("multiple trigger on: a legato note strikes again", v > 0.8f, F("contour %.2f", v));
        else check("multiple trigger off: legato keeps the contour", v < 0.35f, F("contour %.2f", v));
        Rig q; q.init(); q.set(kAD, 5); q.set(kAS, 3); q.set(kMulti, (float)multi); q.on(60); q.run(1.5); q.on(62); q.run(0.004);
        const float w = V(q, 0).aenv.v;
        if (multi) check("poly multiple trigger on: held notes strike again", w > 0.8f, F("first voice %.2f", w));
        else check("poly multiple trigger off: only the new voice", w < 0.35f, F("first voice %.2f", w));
    }
    { Rig r; r.init(); r.cc(64, 127); r.on(60); r.run(0.05); r.off(60); r.run(0.05); const bool held = V(r, 0).gate; r.cc(64, 0); r.run(0.02); check("sustain pedal holds and lets go", held && !V(r, 0).gate, F("%.0f", held)); }
    { Rig r; r.init(); r.set(kMono, 1); r.set(kVoices, 6); r.on(60); r.run(0.05); r.set(kMono, 0); r.run(0.05); r.off(60); r.run(0.5); int g = 0; for (int i = 0; i < 6; ++i) g += V(r, i).gate; check("no hanging note after switching mono off", g == 0, F("%.0f gates", g)); }
}

void testChord()
{
    auto notes = [](Rig& r) { std::vector<int> v; for (int i = 0; i < 6; ++i) if (V(r, i).gate) v.push_back(V(r, i).note); std::sort(v.begin(), v.end()); std::string s; for (int n : v) s += std::to_string(n) + " "; return s; };
    Rig r; r.init(); r.on(60); r.on(64); r.on(67); r.run(0.05);
    r.set(kChord, 2); r.run(0.05); r.off(60); r.off(64); r.off(67); r.run(0.05);
    check("hold a chord, switch to PLAY: learned", r.s.getInt(kChordN) == 3, F("%.0f notes, offsets %.0f %.0f %.0f", r.s.getInt(kChordN), r.s.getInt(kC1), r.s.getInt(kC2), r.s.getInt(kC3)));
    r.on(72); r.run(0.05); check("one key plays the chord, from the last note played", notes(r) == "65 69 72 ", notes(r));
    r.off(72); r.run(0.05); check("letting the key go releases it", notes(r).empty(), notes(r));
    r.set(kChord, 0); r.run(0.05); r.set(kChord, 1); r.run(0.02);
    for (int n : { 36, 52, 67, 84 }) { r.on(n); r.run(0.02); r.off(n); r.run(0.02); }
    check("BUILD keeps notes played one at a time", notes(r) == "36 52 67 84 ", notes(r));
    r.set(kChord, 2); r.run(0.05); r.on(96); r.run(0.05); check("a wide chord, transposed", notes(r) == "48 64 79 96 ", notes(r)); r.off(96); r.run(0.05);
    // state: save the whole chunk and give it to a fresh instance
    std::vector<uint8_t> chunk = r.s.internalSaveState();
    Rig q; q.s.internalLoadState(chunk.data(), chunk.size()); q.s.reset(); q.run(0.05);
    q.on(96); q.run(0.05); check("chord memory is kept in the project state", notes(q) == "48 64 79 96 ", notes(q)); q.off(96); q.run(0.05);
    q.s.setProgram(17); q.run(0.05); q.on(96); q.run(0.05); check("a program change keeps the chord and the switch", notes(q) == "48 64 79 96 ", notes(q));
}

void testArp()
{
    auto seq = [](int mode, int latch, int steps) {
        Rig r(44100, 32); r.init(); r.set(kArp, (float)mode); r.set(kLatch, (float)latch); r.set(kLfoRate, 6.0f); r.run(0.01);
        r.on(64); r.on(60); r.on(67); std::vector<int> out; bool was = false;
        for (int i = 0; i < 40000 && (int)out.size() < steps; ++i) { r.step(32); if (latch && out.size() == 2) { r.off(60); r.off(64); r.off(67); } const bool g = V(r, 0).gate; if (g && !was) out.push_back(V(r, 0).note); was = g; }
        std::string s; for (int n : out) s += std::to_string(n) + " "; return s; };
    check("arpeggio up", seq(1, 0, 6) == "60 64 67 60 64 67 ", seq(1, 0, 6));
    check("arpeggio down", seq(2, 0, 6) == "67 64 60 67 64 60 ", seq(2, 0, 6));
    check("arpeggio up-down", seq(3, 0, 8) == "60 64 67 64 60 64 67 64 ", seq(3, 0, 8));
    check("latched: goes on after the keys", seq(1, 1, 6) == "60 64 67 60 64 67 ", seq(1, 1, 6));
    { Rig r; r.init(); r.set(kArp, 1); r.on(60); r.run(0.5); r.off(60); r.run(0.5); int g = 0; for (int i = 0; i < 6; ++i) g += V(r, i).gate; check("unlatched: stops with the keys", g == 0 && rms(r.take(0.5)) < 0.01, F("%.0f gates", g)); }
    // five minutes: LFO clock and MPC clock
    for (int sync = 0; sync < 2; ++sync)
    {
        Rig r(44100, 128); r.init(); r.set(kArp, 1); r.set(kLfoRate, 6.0f); r.playing = sync; r.bpm = 137; if (sync) r.set(kArpSync, 4); r.on(60); r.on(64);
        long count = 0; bool was = false; double first = -1, last = 0; double t = 0;
        while (t < 300.0) { r.step(64); r.L.clear(); r.R.clear(); t += 64 / 44100.0; const bool g = V(r, 0).gate; if (g && !was) { ++count; if (first < 0) first = t; last = t; } was = g; }
        const double step = sync ? 60.0 / 137 / 4 : 1.0 / lfoHz(6.0f);
        const double got = (last - first) / (count - 1);
        check(sync ? "arpeggio on the MPC's 1/16 for 5 minutes" : "arpeggio on the LFO clock for 5 minutes", std::fabs(got - step) / step < 2e-4 && std::fabs(count - 300.0 / step) < 3, F("%.0f steps, %.6f s each (want %.6f)", (double)count, got, step));
    }
    { Rig r; r.init(); r.set(kMono, 1); r.set(kArp, 1); r.set(kPrio, 2); r.set(kLfoRate, 6); r.on(60); r.on(72); r.on(64); int strikes = 0; bool was = false; int bad = 0; for (int i = 0; i < 700; ++i) { r.step(64); const bool g = V(r, 0).gate; if (g && !was) { ++strikes; bad += V(r, 0).note != 72; } was = g; } check("mono + arpeggio: the priority note strikes again and again", strikes > 3 && bad == 0, F("%.0f strikes on the highest key", strikes)); }
}

void testSound()
{
    // stealing: the seventh note must not click
    {
        Rig r(44100, 64); r.init(); r.set(kCutoff, 6); r.set(kAR, 4); r.set(kO1Wave, 1);
        for (int n = 48; n < 54; ++n) r.on(n); r.run(0.5); auto a = r.take(0.3); r.on(70); auto b = r.take(0.3);
        check("voice stealing does not click", maxStep(b) < maxStep(a) * 2.0, F("largest bend %.4f, held chord %.4f", maxStep(b), maxStep(a)));
    }
    // moving the knobs while a note sounds
    const int ids[] = { kVolume, kCutoff, kEmph, kContour, kMix1, kMix2, kNoise, kO1Pw, kO2Freq, kProgVol, kSpread, kChoMix, kDlyMix, kRevMix, kTune };
    for (int id : ids)
    {
        auto setup = [&](Rig& r) { r.init(); r.set(kO1Wave, 1); r.set(kO2Wave, 1); r.set(kCutoff, 6); r.set(kMix2, 2); r.set(kFS, 8); r.on(45); r.run(0.6); };
        const Def& d = kDefs[id];
        const float lo = d.lo + 0.2f * (d.hi - d.lo), hi = d.lo + 0.8f * (d.hi - d.lo);
        double still = 0;
        for (float v : { lo, hi }) { Rig r; setup(r); r.set(id, v); r.run(0.4); still = std::max(still, maxStep(r.take(0.4))); }
        Rig r(44100, 64); setup(r); r.set(id, lo); r.run(0.4); r.clear();
        for (int i = 0; i < 20; ++i) { r.set(id, i & 1 ? hi : lo); r.run(0.05); }
        check((std::string("no click: ") + d.name + " jumped to and fro").c_str(), maxStep(r.L) < still * 2.5 + 0.002, F("%.4f moving, %.4f still", maxStep(r.L), still));
    }
    // block size and sample rate
    {
        Rig a(44100, 1), b(44100, 512);
        for (Rig* r : { &a, &b }) { r->init(); r->set(kCutoff, 5); r->set(kContour, 5); r->set(kFS, 2); r->on(52); r->run(1.0); }
        check("blocks of 1 and of 512 give the same sound", diffRms(a.L, b.L) < 0.02 * rms(a.L), F("difference %.1f dB under", dB(rms(a.L) / std::max(1e-12, diffRms(a.L, b.L)))));
        double lv[3]; const double rates[3] = { 44100, 48000, 96000 };
        for (int i = 0; i < 3; ++i) { Rig r(rates[i], 128); r.init(); r.set(kCutoff, 6); r.on(52); r.run(0.5); lv[i] = dB(rms(r.take(1.0))); }
        check("44.1 / 48 / 96 kHz sound alike", std::fabs(lv[0] - lv[1]) < 0.3 && std::fabs(lv[0] - lv[2]) < 0.6, F("%.2f %.2f %.2f dB", lv[0], lv[1], lv[2]));
    }
    {
        Rig r; r.init(); r.run(1.0); const double silent = peak(r.L);
        r.on(60); r.run(0.5); r.off(60); r.run(2.0); auto x = r.take(1.0);
        check("no notes, no sound (and the tail ends)", silent < 1e-6 && peak(x) < 1e-5, F("before %.2g, after %.2g", silent, peak(x)));
    }
    {   // everything at once stays finite and under full scale
        Rig r; r.init(); for (int i = 1; i < kNumSound; ++i) { const Def& d = kDefs[i]; r.set(i, d.hi); }
        r.set(kMono, 0); r.set(kArp, 0); for (int n = 30; n < 100; n += 11) r.on(n); r.run(3.0);
        bool fin = true; for (float v : r.L) fin = fin && std::isfinite(v);
        check("every control at the top: finite, below full scale", fin && peak(r.L) < 1.0, F("peak %.2f", peak(r.L)));
        for (int i = 1; i < kNumSound; ++i) r.set(i, kDefs[i].lo); r.run(1.0); fin = true; for (float v : r.L) fin = fin && std::isfinite(v); check("every control at the bottom: finite", fin, "");
    }
}

int core()
{
    testPitch(); testWaves(); testSyncAlias(); testDrive(); testFilter(); testContours(); testModulation(); testLfo();
    testGlide(); testModes(); testChord(); testArp(); testSound();
    return fails != 0;
}

void writeWav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int sr)
{
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    const uint32_t n = (uint32_t)l.size();
    std::fwrite("RIFF", 1, 4, f); u32(36 + n * 4); std::fwrite("WAVEfmt ", 1, 8, f); u32(16); u16(1); u16(2); u32((uint32_t)sr); u32((uint32_t)sr * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(n * 4);
    for (uint32_t i = 0; i < n; ++i) for (float v : { l[i], r[i] }) u16((uint16_t)(int16_t)std::lround(std::max(-1.0f, std::min(1.0f, v)) * 32767.0f));
    std::fclose(f);
}
std::vector<int> phrase(int k)
{
    if (k >= 16 && k < 26) return { 36 };
    if (kPrograms[k].v[kMono] > 0.5f) return { 60 };
    return { 48, 55, 60, 64 };
}
int programs(bool wav)
{
    std::FILE* lv = std::fopen("build/levels.txt", "wb");
    double lo = 100, hi = -200, top = 0, worstDc = 0, worstClick = 0; int silent = 0, bad = 0; std::string loName, hiName, topName;
    for (int k = 0; k < kNumPrograms; ++k)
    {
        Rig r; r.s.setProgram(k); r.s.reset(); r.playing = true; r.run(0.05); r.clear();
        const auto notes = phrase(k);
        for (int n : notes) r.on(n);
        r.run(6.0); const size_t held = r.L.size();
        for (int n : notes) r.off(n);
        r.run(1.5);
        double best = 0; const size_t w = (size_t)(0.4 * r.fs);
        for (size_t a = 0; a + w <= held; a += w / 4) best = std::max(best, rms(r.L, a, a + w));
        const double pk = std::max(peak(r.L), peak(r.R)), db = dB(best);
        double dc = 0; for (size_t i = 0; i < held; ++i) dc += r.L[i]; dc = std::fabs(dc / held);
        for (float v : r.L) if (!std::isfinite(v)) { ++bad; break; }
        if (db < -45) ++silent;
        if (db < lo) lo = db, loName = kPrograms[k].name;
        if (db > hi) hi = db, hiName = kPrograms[k].name;
        if (pk > top) top = pk, topName = kPrograms[k].name;
        worstDc = std::max(worstDc, dc);
        std::fprintf(lv, "%s\t%.2f\t%.2f\n", kPrograms[k].name, db, dB(pk));
        if (wav && (k == 16 || k == 26 || k == 8 || k == 36 || k == 0 || k == 44)) writeWav("build/demos/" + std::to_string(k + 1) + " " + kPrograms[k].name + ".wav", r.L, r.R, 44100);
    }
    std::fclose(lv);
    check("every program sounds", silent == 0 && bad == 0, F("%.0f silent, %.0f not finite", silent, bad));
    check("programs level (within 5 dB from lowest to highest)", hi - lo <= 5.0, F("%.1f .. %.1f dB", lo, hi) + "  " + loName + " / " + hiName);
    check("peaks under the limiter ceiling with the test phrase", top < 0.99, F("%.2f ", top) + topName);
    check("no DC", worstDc < 0.004, F("%.4f", worstDc));
    return fails != 0;
}
// The panel's keypad and wave keys, pressed as the MPC does it: the key goes to 1, the plugin takes it back.
int panel()
{
    Rig r; r.s.setProgram(0); r.s.reset(); r.run(0.1);
    auto press = [&](int id) { r.set(id, 1); r.run(0.02); };
    auto is = [&](int id) { return (int)std::lround(r.s.get(id)); };
    check("number and name follow the program", is(kLed) == 1 && r.s.displayText(kNameOnly) == kPrograms[0].name, r.s.displayText(kNameOnly));
    press(kKey0 + 4); const int a = is(kLed);
    press(kKey0 + 4); const int b = is(kLed), still = is(kScreen);
    check("the same digit twice types 44, sound unchanged", a == 4 && b == 44 && still == 0 && is(kKey0 + 4) == 0, F("%.0f %.0f", a, b));
    press(kKeyEnter);
    bool same = true;
    for (int i = 1; i < kNumSound; ++i) same = same && std::fabs(r.s.get(i) - kPrograms[43].v[i]) < 1e-3;
    check("ENTER calls program 44 up", is(kScreen) == 43 && same && r.s.displayText(kNameOnly) == kPrograms[43].name, r.s.displayText(kNameOnly));
    press(kKey0 + 7); press(kKey0 + 9); press(kKeyEnter);
    check("79 is not a program: nothing changes", is(kScreen) == 43 && is(kLed) == 44, F("%.0f", is(kLed)));
    press(kKey0); press(kKeyEnter);
    check("0 is not a program: nothing changes", is(kScreen) == 43 && is(kLed) == 44, F("%.0f", is(kLed)));
    press(kKey0 + 2); press(kKeyClear);
    check("CLEAR forgets the digits", is(kLed) == 44, F("%.0f", is(kLed)));
    r.set(kCutoff, 1.3f); r.run(0.02); press(kKeyEnter);
    check("ENTER alone brings the stored program back", std::fabs(r.s.get(kCutoff) - kPrograms[43].v[kCutoff]) < 1e-3, F("%.2f", r.s.get(kCutoff)));
    press(kKey0 + 6); press(kKey0 + 4); press(kKeyEnter); press(kNext);
    check("NEXT after 64 is 1", is(kScreen) == 0 && is(kLed) == 1, F("%.0f", is(kLed)));
    bool waves = true;
    const int id[3] = { kO1Wave, kO2Wave, kO3Wave };
    for (int o = 0; o < 3; ++o)
        for (int w = 0; w < 3; ++w)
        {
            const int before = is(id[o]), o2 = is(id[(o + 1) % 3]);
            press(kWaveKey0 + o * 3 + w);
            waves = waves && is(id[o]) == (before ^ (1 << w)) && is(id[(o + 1) % 3]) == o2 && is(kWaveKey0 + o * 3 + w) == 0;
            press(kWaveKey0 + o * 3 + w);
            waves = waves && is(id[o]) == before;
        }
    check("each wave key flips its own wave, twice is as before", waves, "9 keys");
    press(kKey0 + 3); r.run(7.5); const int early = is(kLed); r.run(1.0);
    check("half-typed digits go away after 8 s", early == 3 && is(kLed) == 1, F("%.0f %.0f", early, is(kLed)));
    press(kKey0 + 3); r.s.reset(); r.run(0.05);
    check("a reset drops half-typed digits", is(kLed) == 1, F("%.0f", is(kLed)));
    return fails != 0;
}
int show()
{
    Rig r; r.s.setProgram(0);
    for (int i = 0; i < kNumParams; ++i) std::printf("%d\t%.4f\t%s\n", i, r.s.get(i), r.s.displayText(i).c_str());
    std::printf("ok\n");
    return 0;
}

int speed()
{
    // worst case: 6 voices x 3 oscillators with every wave, sync, audio-rate modulation to everything, drive at 10
    struct Case { const char* name; int mono; bool mod, fx; };
    const Case cases[] = { { "6 voices, plain saws", 0, false, false }, { "6 voices, all waves + audio-rate mod + drive", 0, true, false },
                           { "18 oscillator mono stack, mod + drive", 1, true, false }, { "6 voices, mod + drive + chorus, delay, reverb", 0, true, true } };
    for (const Case& c : cases)
    {
        double best = 1e9;
        for (int rep = 0; rep < 5; ++rep)
        {
            Rig r;
            r.init();
            if (c.mod)
            {
                for (int id : { kO1Wave, kO2Wave, kO3Wave }) r.set(id, 7);
                for (int id : { kMix1, kMix2, kMix3 }) r.set(id, 10);
                r.set(kNoise, 3); r.set(kSync, 1); r.set(kVmOsc3, 5); r.set(kVmEnv, 3);
                for (int id : { kVmO1, kVmO2, kVmPw1, kVmPw2, kVmFilt }) r.set(id, 1);
                r.set(kCutoff, 6); r.set(kEmph, 6); r.set(kModAmt, 3);
            }
            if (c.fx) { r.set(kChoMix, 60); r.set(kDlyMix, 30); r.set(kRevMix, 30); }
            r.set(kMono, (float)c.mono);
            for (int n : { 48, 52, 55, 60, 64, 67 }) r.on(n);
            r.run(0.2);
            const auto t0 = std::chrono::steady_clock::now();
            r.clear(); r.run(4.0);
            const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            best = std::min(best, sec / 4.0 * 100.0);
        }
        check(c.name, best < 3.0, F("%.2f %% of one core (best of 5, 44.1 kHz, blocks of 128)", best));
    }
    {
        double worst = 0; int which = 0;
        for (int k = 0; k < kNumPrograms; ++k)
        {
            Rig r; r.s.setProgram(k); r.s.reset(); r.playing = true; r.run(0.05);
            for (int n : { 48, 52, 55, 60, 64, 67 }) r.on(n);
            r.run(0.2); r.clear();
            const auto t0 = std::chrono::steady_clock::now(); r.run(1.0);
            const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 100;
            if (sec > worst) worst = sec, which = k;
        }
        for (int rep = 0; rep < 4; ++rep)
        {
            Rig r; r.s.setProgram(which); r.s.reset(); r.playing = true; r.run(0.05);
            for (int n : { 48, 52, 55, 60, 64, 67 }) r.on(n);
            r.run(0.2); r.clear();
            const auto t0 = std::chrono::steady_clock::now(); r.run(1.0);
            worst = std::min(worst, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 100);
        }
        check("the dearest program, six notes", worst < 3.0, F("%.2f %% ", worst) + kPrograms[which].name);
    }
    return fails != 0;
}

int main(int argc, char** argv)
{
    const std::string part = argc > 1 ? argv[1] : "core";
    int r = 0;
    if (part == "speed") r = speed();
    if (part == "core") r = core();
    if (part == "programs") r = programs(argc > 2);
    if (part == "panel") r = panel();
    if (part == "show") return show();
    std::printf("%d checks, %d failed\n", checks, fails);
    return r;
}
