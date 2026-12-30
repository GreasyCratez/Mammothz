// probe_util.h - the test rig: the real plugin class driven in blocks, and a few meters.
#pragma once
int fails = 0, checks = 0;
void check(const char* what, bool ok, const std::string& detail)
{
    ++checks; if (!ok) ++fails;
    std::printf("%s %-58s %s\n", ok ? "ok  " : "FAIL", what, detail.c_str());
}
std::string F(const char* fmt, double a, double b = 0, double c = 0, double d = 0)
{
    char s[200]; std::snprintf(s, sizeof s, fmt, a, b, c, d); return s;
}

struct Rig
{
    Mammothz s;
    double fs;
    int block;
    double ppq = 0, bpm = 120;
    bool playing = false;
    std::vector<mpc::MidiEvent> queue;
    std::vector<float> L, R;
    explicit Rig(double rate = 44100.0, int blk = 128) : fs(rate), block(blk) { s.prepare(rate, 512); run(0.01); clear(); }
    void set(int i, float v) { s.set(i, v); }
    void init()     // a plain saw, filter open, full sustain
    {
        for (int i = 1; i < kNumSound; ++i) set(i, kDefs[i].def);
        set(kCutoff, 10); set(kEmph, 0); set(kContour, 0); set(kAS, 10); set(kFS, 10); set(kAR, 1); set(kKbTrack, 0);
        set(kMix1, 3); set(kMix2, 0); set(kMix3, 0); set(kNoise, 0); set(kProgVol, 7);
        set(kOctave, 1); set(kTune, 0); set(kChord, 0); set(kVolume, 70);
    }
    void on(int n, int v = 100) { queue.push_back(mpc::MidiEvent::noteOn(0, n, v)); }
    void off(int n) { queue.push_back(mpc::MidiEvent::noteOff(0, n)); }
    void cc(int c, int v) { queue.push_back(mpc::MidiEvent::cc(0, c, v)); }
    void clear() { L.clear(); R.clear(); }
    void step(int n)
    {
        std::vector<float> l((size_t)n), r((size_t)n);
        float* out[2] = { l.data(), r.data() };
        mpc::ProcessContext c;
        c.outputs = out; c.numOutputs = 2; c.numFrames = n; c.sampleRate = fs;
        c.midi = queue.data(); c.numMidiEvents = (int)queue.size();
        c.transport.valid = true; c.transport.playing = playing; c.transport.tempoValid = true; c.transport.ppqValid = true;
        c.transport.bpm = bpm; c.transport.ppqPos = ppq;
        s.process(c);
        queue.clear();
        if (playing) ppq += n / fs * bpm / 60.0;
        L.insert(L.end(), l.begin(), l.end()); R.insert(R.end(), r.begin(), r.end());
    }
    void run(double seconds) { long n = (long)(seconds * fs); while (n > 0) { const int k = (int)std::min<long>(n, block); step(k); n -= k; } }
    std::vector<float> take(double seconds) { clear(); run(seconds); return L; }
};

double rms(const std::vector<float>& x, size_t a = 0, size_t b = (size_t)-1)
{
    b = std::min(b, x.size()); double s = 0; for (size_t i = a; i < b; ++i) s += (double)x[i] * x[i];
    return std::sqrt(s / std::max<size_t>(1, b - a));
}
double peak(const std::vector<float>& x) { double p = 0; for (float v : x) p = std::max(p, (double)std::fabs(v)); return p; }
double dB(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }
// amplitude of the component at f (Hann window)
double tone(const std::vector<float>& x, double fs, double f)
{
    const size_t n = x.size(); double re = 0, im = 0, w = 0;
    for (size_t i = 0; i < n; ++i)
    {
        const double h = 0.5 - 0.5 * std::cos(6.283185307 * i / (n - 1));
        re += h * x[i] * std::cos(6.283185307 * f * i / fs); im += h * x[i] * std::sin(6.283185307 * f * i / fs); w += h;
    }
    return 2.0 * std::sqrt(re * re + im * im) / w;
}
// the frequency near f0 (within +-span cents) with the most energy
double findHz(const std::vector<float>& x, double fs, double f0, double span = 80)
{
    double best = 0, at = 0;
    for (double c = -span; c <= span; c += 4) { const double a = tone(x, fs, f0 * std::pow(2.0, c / 1200)); if (a > best) best = a, at = c; }
    double lo = at - 4, hi = at + 4;
    for (int i = 0; i < 30; ++i)
    {
        const double m1 = lo + (hi - lo) / 3, m2 = hi - (hi - lo) / 3;
        if (tone(x, fs, f0 * std::pow(2.0, m1 / 1200)) < tone(x, fs, f0 * std::pow(2.0, m2 / 1200))) lo = m1; else hi = m2;
    }
    return f0 * std::pow(2.0, 0.5 * (lo + hi) / 1200);
}
