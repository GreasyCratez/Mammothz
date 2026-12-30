// Mammothz - a six voice polysynth with three oscillators per voice (eighteen in all) for the MPC.
//
// Signal flow:  keys -> assigner (poly modes, mono stack, chord memory, arpeggiator) -> 6 voices at twice the rate:
//               osc 3 / osc 1 / osc 2 (sync 2 to 1) + pink noise -> mixer with its overdrive -> ladder low-pass -> VCA
//               -> chorus -> delay -> reverb -> volume.
// Modulation:   per voice, audio rate: osc 3 and the filter contour.  Panel wide: one LFO (amount + mod wheel).
// Files: mz_params.h (parameters), mz_engine.h (voices and assigner), mz_fx.h (effects),
//        mz_programs.h (64 programs, written by tools/bank.py).
// SPDX-License-Identifier: MIT. All code written for this project.
#include "mpc_plugin.h"
#include "gc_preset_report.h"

#include <cstdio>

#include "mz_params.h"
#include "mz_engine.h"
#include "mz_fx.h"
#include "mz_programs.h"

using namespace mm;

class Mammothz : public mpc::Plugin
{
public:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "Mammothz";
        i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('M', 'm', 't', 'h');   // == "uid" in plugin.json; never changes
        i.version = 1000;
        i.isInstrument = true;
        i.numInputs = 0;
        i.numOutputs = 2;
        return i;
    }

    Mammothz() : mpc::Plugin(makeInfo())
    {
        for (int i = 0; i < kNumParams; ++i)
        {
            const Def& d = kDefs[i];
            mpc::Param p;
            if (d.kind == K::Float) p = mpc::floatParam(d.id, d.name, d.lo, d.hi, d.def, d.unit, d.dec);
            else if (d.kind == K::Int) p = mpc::intParam(d.id, d.name, (int)d.lo, (int)d.hi, (int)d.def, d.unit);
            else if (d.kind == K::Bool) p = mpc::boolParam(d.id, d.name, d.def > 0.5f);
            else
            {
                std::vector<std::string> c(1);
                for (const char* s = d.choices; *s; ++s) if (*s == '|') c.emplace_back(); else c.back() += *s;
                p = mpc::choiceParam(d.id, d.name, c, (int)d.def);
            }
            p.automatable = d.automatable;
            addParam(p);
        }
        for (int k = 0; k < kNumPrograms; ++k) addProgram(kPrograms[k].name, programValues(k));
    }

    // A program covers the sound, the two program keys and the name. Octave, tune, the chord memory and the lamps come
    // after it, so picking a program leaves them alone.
    static std::vector<float> programValues(int k)
    {
        std::vector<float> v(kScreen + 1);
        for (int i = 0; i <= kScreen; ++i) v[(size_t)i] = kDefs[i].def;
        for (int i = 1; i < kNumSound; ++i) v[(size_t)i] = kPrograms[k].v[i];
        v[kScreen] = (float)k;
        return v;
    }

    void prepare(double sampleRate, int /*maxBlockSize*/) override
    {
        const double fs = sampleRate > 1000.0 ? sampleRate : 44100.0;
        fs_ = (float)fs;
        engine_.prepare(fs_);
        fx_.prepare(fs_);
        resetPending_.store(true, std::memory_order_release);
    }
    void saveExtraState(std::vector<uint8_t>& out) override { out.push_back(1); }      // one byte, so a loaded project can be told from a reset
    void loadExtraState(const uint8_t*, size_t) override { stateLoaded_.store(true, std::memory_order_release); }
    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override
    {
        const bool wasReset = resetPending_.exchange(false, std::memory_order_acq_rel);
        if (wasReset)
        {
            engine_.reset(); fx_.reset();
            quietUntil_ = clock_ + (uint64_t)(2.0f * fs_);        // no host reports while a project or program loads
            for (bool& r : report_) r = false;
            lastMono_ = getBool(kMono); lastArp_ = getInt(kArp) != 0; lastLatch_ = getBool(kLatch); lastChord_ = getInt(kChord);
            lastPrev_ = getBool(kPrev); lastNext_ = getBool(kNext);
            for (int i = 0; i < kNumKeys; ++i) lastKey_[i] = getBool(kKey0 + i);
            // a project saved with half-typed digits comes back as it was; any other reset drops them
            typed_ = stateLoaded_.exchange(false, std::memory_order_acq_rel) && getInt(kLed) != getInt(kScreen) + 1 ? getInt(kLed) : -1;
            typedLeft_ = (int)(8.0f * fs_);
            gain_ = -1.0f;
        }
        programKeys();
        panelKeys(ctx.numFrames);
        readParams();

        // ---- the switches that change what held keys do ----
        const bool mono = getBool(kMono), arp = getInt(kArp) != 0, latch = getBool(kLatch);
        const int chord = getInt(kChord);
        if (mono != lastMono_ || arp != lastArp_) engine_.modeChanged();
        else if (latch != lastLatch_) engine_.latchChanged();
        if (chord != lastChord_) engine_.chordMode(lastChord_, chord);
        lastMono_ = mono; lastArp_ = arp; lastLatch_ = latch; lastChord_ = chord;
        writeChord();

        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        const auto& t = ctx.transport;
        const bool playing = t.valid && t.playing && t.ppqValid;
        const double bpm = t.tempoValid && t.bpm > 1.0 ? t.bpm : 120.0;
        const double ppq = t.ppqValid ? t.ppqPos : 0.0;
        fx_.p.dlySeconds = std::min(2.0f, kDelayBeats[getInt(kDlyTime)] * 60.0f / (float)bpm);

        const float vol = get(kVolume) * 0.01f;
        const float target = vol * vol * kOutGain;
        if (gain_ < 0.0f) gain_ = target;

        int pos = 0, e = 0;
        while (pos < ctx.numFrames)
        {
            while (e < ctx.numMidiEvents && ctx.midi[e].sampleOffset <= pos) midi(ctx.midi[e++]);
            const int end = e < ctx.numMidiEvents ? std::min(ctx.midi[e].sampleOffset, ctx.numFrames) : ctx.numFrames;
            // the engine works in control blocks of 16; a shorter one only where a note or the block ends
            const int n = std::max(1, std::min(end - pos, kBlock - phase_));
            engine_.render(bufL_, bufR_, n, playing, ppq + (double)pos * bpm / 60.0 / (double)fs_, bpm);
            phase_ = (phase_ + n) % kBlock;
            fx_.process(bufL_, bufR_, n);
            for (int i = 0; i < n; ++i)
            {
                gain_ += 0.004f * (target - gain_);
                outL[pos + i] = limit(bufL_[i] * gain_);
                const float r = limit(bufR_[i] * gain_);
                if (outR) outR[pos + i] = r; else outL[pos + i] = 0.5f * (outL[pos + i] + r);
            }
            pos += n;
        }
        while (e < ctx.numMidiEvents) midi(ctx.midi[e++]);
        writeChord();
        clock_ += (uint64_t)ctx.numFrames;
        lamps(ctx.numFrames);
        sendReports();
    }

    bool formatValue(int index, float plain, std::string& out) override
    {
        char buf[48];
        const int iv = (int)std::lround(plain);
        auto time = [&](float s) {
            if (s < 0.9995f) std::snprintf(buf, sizeof buf, "%.0f ms", s * 1000.0f);
            else std::snprintf(buf, sizeof buf, "%.1f s", s);
        };
        if (index == kCutoff)
        {
            const float hz = cutoffHz(plain);
            if (hz < 999.5f) std::snprintf(buf, sizeof buf, "%.0f Hz", hz); else std::snprintf(buf, sizeof buf, "%.1f kHz", hz * 0.001f);
        }
        else if (index == kFA || index == kAA) time(attackSeconds(plain));
        else if (index == kFD || index == kFR || index == kAD || index == kAR) time(decaySeconds(plain));
        else if (index == kLfoRate)
        {
            const float hz = lfoHz(plain);
            std::snprintf(buf, sizeof buf, hz < 9.95f ? "%.2f Hz" : "%.1f Hz", hz);
        }
        else if (index == kGlide) time(glideSeconds(plain));
        else if (index == kO2Freq) std::snprintf(buf, sizeof buf, "%+.2f st", plain * 8.0f);
        else if (index == kO3Freq) std::snprintf(buf, sizeof buf, "%+.2f st", plain * osc3Range(getBool(kO3Low), getBool(kO3Kbd)));
        else if (index >= kC1 && index <= kC6)
        {
            if (index - kC1 >= getInt(kChordN)) std::snprintf(buf, sizeof buf, "--"); else std::snprintf(buf, sizeof buf, "%+d", iv);
        }
        else if (index == kNameOnly) std::snprintf(buf, sizeof buf, "%s", kPrograms[std::max(0, std::min(kNumPrograms - 1, iv))].name);
        else if (index == kScreen)
        {
            const int k = std::max(0, std::min(kNumPrograms - 1, iv));
            std::snprintf(buf, sizeof buf, "%02d  %s", k + 1, kPrograms[k].name);
        }
        else return false;
        out = buf;
        return true;
    }

    Engine& engine() { return engine_; }        // for tests/probe.cpp

private:
    static constexpr float kOutGain = 3.38f;
    static constexpr int kNumKeys = kNumParams - kKey0;        // keypad, enter, clear, nine wave keys
    static constexpr float kDelayBeats[7] = { 0.25f, 1.0f / 3.0f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };

    static float limit(float x)
    {
        const float a = std::fabs(x);
        if (a <= 0.8f) return x;
        const float o = (a - 0.8f) / 0.19f;
        const float y = 0.8f + 0.19f * o / std::sqrt(1.0f + o * o);
        return x < 0 ? -y : y;
    }
    void midi(const mpc::MidiEvent& m)
    {
        if (m.isNoteOn()) engine_.noteOn(m.note(), m.velocity());
        else if (m.isNoteOff()) engine_.noteOff(m.note());
        else if (m.isPitchBend()) engine_.pitchBend(m.pitchBend());
        else if (m.isAllNotesOff()) engine_.allNotesOff();
        else if (m.isController() && m.controller() == 1) engine_.modWheel(m.controllerValue());
        else if (m.isController() && m.controller() == 64) engine_.sustainPedal(m.controllerValue() >= 64);
    }
    void readParams()
    {
        Params& p = engine_.p;
        const int octId[3] = { kO1Oct, kO2Oct, kO3Oct }, waveId[3] = { kO1Wave, kO2Wave, kO3Wave }, pwId[3] = { kO1Pw, kO2Pw, kO3Pw };
        for (int i = 0; i < 3; ++i) { p.oct[i] = getInt(octId[i]); p.wave[i] = getInt(waveId[i]); p.pw[i] = get(pwId[i]); }
        p.freq2 = get(kO2Freq); p.freq3 = get(kO3Freq);
        p.sync = getBool(kSync); p.low3 = getBool(kO3Low); p.kbd3 = getBool(kO3Kbd);
        for (int i = 0; i < 4; ++i) p.mix[i] = get(kMix1 + i);
        p.kbtrack = getInt(kKbTrack); p.cutoff = get(kCutoff); p.emph = get(kEmph); p.contour = get(kContour);
        p.fa = get(kFA); p.fd = get(kFD); p.fs = get(kFS); p.fr = get(kFR);
        p.aa = get(kAA); p.ad = get(kAD); p.as = get(kAS); p.ar = get(kAR);
        p.rtz = getBool(kRtz); p.uncond = getBool(kUncond); p.kfollow = getBool(kKbFollow); p.release = getBool(kRelease);
        p.vmOsc3 = get(kVmOsc3); p.vmEnv = get(kVmEnv); p.vmContoured = getBool(kVmContoured); p.vmInvert = getBool(kVmInvert);
        p.vmO1 = getBool(kVmO1); p.vmO2 = getBool(kVmO2); p.vmPw1 = getBool(kVmPw1); p.vmPw2 = getBool(kVmPw2); p.vmFilt = getBool(kVmFilt);
        p.lfoRate = get(kLfoRate); p.lfoWave = getInt(kLfoWave); p.modAmt = get(kModAmt);
        for (int i = 0; i < 3; ++i) { p.lfoO[i] = getBool(kLfoO1 + i); p.lfoPw[i] = getBool(kLfoPw1 + i); }
        p.lfoFilt = getBool(kLfoFilt);
        p.glideOn = getBool(kGlideOn); p.glide = get(kGlide); p.mono = getBool(kMono); p.voices = getInt(kVoices);
        p.prio = getInt(kPrio); p.poly = getInt(kPoly); p.multi = getBool(kMulti);
        p.arp = getInt(kArp); p.latch = getBool(kLatch); p.arpSync = getInt(kArpSync); p.bend = getInt(kBend);
        p.velF = get(kVelF); p.velA = get(kVelA); p.vintage = get(kVintage); p.spread = get(kSpread); p.progVol = get(kProgVol);
        p.octave = getInt(kOctave); p.tune = get(kTune); p.chord = getInt(kChord);
        if (!engine_.chordDirty)
        {
            p.chordN = getInt(kChordN);
            for (int i = 0; i < 6; ++i) p.iv[i] = getInt(kC1 + i);
        }
        FxParams& f = fx_.p;
        f.choMix = get(kChoMix); f.choRate = get(kChoRate); f.dlyMix = get(kDlyMix); f.dlyFbk = get(kDlyFbk);
        f.revMix = get(kRevMix); f.revSize = get(kRevSize); f.revTone = get(kRevTone);
    }
    void writeChord()
    {
        if (!engine_.chordDirty) return;
        engine_.chordDirty = false;
        write(kChordN, (float)engine_.p.chordN);
        for (int i = 0; i < 6; ++i) write(kC1 + i, (float)engine_.p.iv[i]);
        refresh_ = true;
    }
    // The two program keys step through the 64 programs, as the advance and backstep switches do.
    void programKeys()
    {
        const bool prev = getBool(kPrev), next = getBool(kNext);
        int step = 0;
        if (next && !lastNext_) step = 1;
        if (prev && !lastPrev_) step = -1;
        lastPrev_ = prev; lastNext_ = next;
        if (step == 0) return;
        typed_ = -1;
        pick((getInt(kScreen) + step + kNumPrograms) % kNumPrograms);
        write(kPrev, 0.0f); write(kNext, 0.0f);
        lastPrev_ = lastNext_ = false;
    }
    void pick(int k)
    {
        for (int i = 1; i < kNumSound; ++i) write(i, kPrograms[k].v[i]);
        write(kScreen, (float)k);
        refresh_ = true;
    }
    // The keypad: one or two digits show in the red window, ENTER calls that program up. ENTER with nothing typed brings
    // the current program back as it was stored; CLEAR forgets the digits. The wave keys each flip one wave of one oscillator.
    void panelKeys(int frames)
    {
        if (typed_ >= 0 && (typedLeft_ -= frames) <= 0) typed_ = -1;      // 8 s without a key: back to the program's number
        for (int i = 0; i < kNumKeys; ++i)
        {
            const bool now = getBool(kKey0 + i), hit = now && !lastKey_[i];
            lastKey_[i] = now;
            if (!hit) continue;
            typedLeft_ = (int)(8.0f * fs_);
            if (i < 10) typed_ = typed_ < 0 || typed_ > 9 ? i : typed_ * 10 + i;
            else if (kKey0 + i == kKeyEnter)
            {
                if (typed_ < 0) pick(getInt(kScreen));
                else if (typed_ >= 1 && typed_ <= kNumPrograms) pick(typed_ - 1);
                typed_ = -1;
            }
            else if (kKey0 + i == kKeyClear) typed_ = -1;
            else
            {
                const int w = kKey0 + i - kWaveKey0, osc = w / 3;
                const int id = osc == 0 ? kO1Wave : osc == 1 ? kO2Wave : kO3Wave;
                write(id, (float)(getInt(id) ^ (1 << (w % 3))));
            }
            write(kKey0 + i, 0.0f);
            lastKey_[i] = false;
            refresh_ = true;
        }
        write(kLed, (float)(typed_ >= 0 ? typed_ : getInt(kScreen) + 1));
        write(kNameOnly, (float)getInt(kScreen));
    }
    void write(int i, float plain)
    {
        const float before = getNormalised(i);
        set(i, plain);
        if (std::fabs(getNormalised(i) - before) > 1e-6f) report_[i] = true;
    }
    void lamps(int frames)
    {
        sinceLamp_ += frames;
        if (sinceLamp_ < (int)(fs_ * 0.09f) || clock_ < quietUntil_) return;
        sinceLamp_ = 0;
        for (int v = 0; v < kVoices6; ++v)
            for (int o = 0; o < 3; ++o) write(kLamp0 + v * 3 + o, (float)engine_.lamp(v, o));
    }
    void sendReports()      // at most eight a block
    {
        if (clock_ < quietUntil_) return;
        int sent = 0;
        bool left = false;
        for (int i = 0; i < kNumParams; ++i)
        {
            const int k = (cursor_ + i) % kNumParams;
            if (!report_[k]) continue;
            if (sent >= 8) { left = true; cursor_ = k; break; }
            report_[k] = false; ++sent;
            notifyHostParameterChanged(k);
        }
        if (refresh_ && !left) { refresh_ = false; requestDisplayUpdate(); }
    }

    Engine engine_;
    Fx fx_;
    float fs_ = 44100.0f, gain_ = -1.0f;
    float bufL_[kBlock] = {}, bufR_[kBlock] = {};
    std::atomic<bool> resetPending_{ true }, stateLoaded_{ false };
    uint64_t clock_ = 0, quietUntil_ = 0;
    bool report_[kNumParams] = {}, refresh_ = false, lastArp_ = false, lastLatch_ = false, lastMono_ = false;
    bool lastPrev_ = false, lastNext_ = false, lastKey_[kNumKeys] = {};
    int typedLeft_ = 0, typed_ = -1;                             // digits typed so far, -1 = none
    int lastChord_ = 0, sinceLamp_ = 0, phase_ = 0, cursor_ = 0;
};

GC_PLUGIN_ENTRY(Mammothz)
