// mz_params.h - the parameter contract of Mammothz. The ORDER is permanent: append, never insert.
// SPDX-License-Identifier: MIT
#pragma once

namespace mm {

enum Id {
    kVolume,
    kO1Oct, kO1Wave, kO1Pw, kSync,
    kO2Oct, kO2Wave, kO2Pw, kO2Freq,
    kO3Oct, kO3Wave, kO3Pw, kO3Freq, kO3Low, kO3Kbd,
    kMix1, kMix2, kMix3, kNoise,
    kKbTrack, kCutoff, kEmph, kContour,
    kFA, kFD, kFS, kFR, kAA, kAD, kAS, kAR,
    kRtz, kUncond, kKbFollow, kRelease,
    kVmOsc3, kVmEnv, kVmContoured, kVmInvert, kVmO1, kVmO2, kVmPw1, kVmPw2, kVmFilt,
    kLfoRate, kLfoWave, kModAmt, kLfoO1, kLfoO2, kLfoO3, kLfoPw1, kLfoPw2, kLfoPw3, kLfoFilt,
    kGlideOn, kGlide, kMono, kVoices, kPrio, kPoly, kMulti, kArp, kLatch, kArpSync, kBend,
    kVelF, kVelA, kVintage, kSpread, kChoMix, kChoRate, kDlyMix, kDlyTime, kDlyFbk, kRevMix, kRevSize, kRevTone,
    kProgVol,
    kPrev, kNext, kScreen,                       // program keys and name (a built-in program covers 0 .. kScreen)
    kOctave, kTune, kChord, kChordN, kC1, kC2, kC3, kC4, kC5, kC6,      // performance: a program change keeps them
    kLamp0,                                      // 18 lamps, voice by voice: v * 3 + oscillator
    kLed = kLamp0 + 18, kNameOnly,               // the red number (what is typed, else the program) and the name display
    kKey0, kKeyEnter = kKey0 + 10, kKeyClear,    // the keypad: momentary, the plugin lets each one go again
    kWaveKey0,                                   // momentary: oscillator * 3 + (triangle, saw, pulse) flips that wave
    kNumParams = kWaveKey0 + 9
};
constexpr int kNumSound = kPrev;                 // what a program sets and the programmer keys write

enum class K { Float, Int, Bool, Choice };
struct Def { const char* id; const char* name; K kind; float lo, hi, def; const char* unit; int dec; const char* choices; bool automatable; };

#define MZ_WAVES "OFF|TRI|SAW|TRI+SAW|PULSE|TRI+PUL|SAW+PUL|ALL"
#define MZ_OCT "16'|8'|4'|2'"
#define MZ_KEY(n, t) { n, t, K::Bool, 0, 1, 0, "", 0, "", false }
#define MZ_LAMP(n, t) { n, t, K::Int, 0, 7, 0, "", 0, "", false }

inline const Def kDefs[kNumParams] = {
    { "volume",   "Volume",       K::Float, 0, 100, 70, "", 0, "", true },
    { "o1_oct",   "Osc1 Octave",  K::Choice, 0, 3, 1, "", 0, MZ_OCT, true },
    { "o1_wave",  "Osc1 Wave",    K::Choice, 0, 7, 2, "", 0, MZ_WAVES, true },
    { "o1_pw",    "Osc1 PW",      K::Float, 0, 100, 50, "%", 0, "", true },
    { "sync",     "Sync 2 to 1",  K::Bool, 0, 1, 0, "", 0, "", true },
    { "o2_oct",   "Osc2 Octave",  K::Choice, 0, 3, 1, "", 0, MZ_OCT, true },
    { "o2_wave",  "Osc2 Wave",    K::Choice, 0, 7, 2, "", 0, MZ_WAVES, true },
    { "o2_pw",    "Osc2 PW",      K::Float, 0, 100, 50, "%", 0, "", true },
    { "o2_freq",  "Osc2 Freq",    K::Float, -1, 1, 0, "", 2, "", true },
    { "o3_oct",   "Osc3 Octave",  K::Choice, 0, 3, 1, "", 0, MZ_OCT, true },
    { "o3_wave",  "Osc3 Wave",    K::Choice, 0, 7, 2, "", 0, MZ_WAVES, true },
    { "o3_pw",    "Osc3 PW",      K::Float, 0, 100, 50, "%", 0, "", true },
    { "o3_freq",  "Osc3 Freq",    K::Float, -1, 1, 0, "", 2, "", true },
    { "o3_low",   "Osc3 Low",     K::Bool, 0, 1, 0, "", 0, "", true },
    { "o3_kbd",   "Osc3 Keys",    K::Bool, 0, 1, 1, "", 0, "", true },
    { "mix1",     "Mix Osc1",     K::Float, 0, 10, 4, "", 1, "", true },
    { "mix2",     "Mix Osc2",     K::Float, 0, 10, 4, "", 1, "", true },
    { "mix3",     "Mix Osc3",     K::Float, 0, 10, 0, "", 1, "", true },
    { "noise",    "Mix Noise",    K::Float, 0, 10, 0, "", 1, "", true },
    { "kbtrack",  "KB Track",     K::Choice, 0, 3, 1, "", 0, "OFF|1/3|2/3|FULL", true },
    { "cutoff",   "Cutoff",       K::Float, 0, 10, 6, "", 1, "", true },
    { "emph",     "Emphasis",     K::Float, 0, 10, 2, "", 1, "", true },
    { "contour",  "Contour Amt",  K::Float, 0, 10, 3, "", 1, "", true },
    { "f_a",      "Filt Attack",  K::Float, 0, 10, 0, "", 1, "", true },
    { "f_d",      "Filt Decay",   K::Float, 0, 10, 5, "", 1, "", true },
    { "f_s",      "Filt Sustain", K::Float, 0, 10, 4, "", 1, "", true },
    { "f_r",      "Filt Release", K::Float, 0, 10, 3, "", 1, "", true },
    { "a_a",      "Amp Attack",   K::Float, 0, 10, 0, "", 1, "", true },
    { "a_d",      "Amp Decay",    K::Float, 0, 10, 5, "", 1, "", true },
    { "a_s",      "Amp Sustain",  K::Float, 0, 10, 8, "", 1, "", true },
    { "a_r",      "Amp Release",  K::Float, 0, 10, 3, "", 1, "", true },
    { "rtz",      "Return Zero",  K::Bool, 0, 1, 0, "", 0, "", true },
    { "uncond",   "Uncondition",  K::Bool, 0, 1, 0, "", 0, "", true },
    { "kfollow",  "KB Follow",    K::Bool, 0, 1, 0, "", 0, "", true },
    { "release",  "Release",      K::Bool, 0, 1, 1, "", 0, "", true },
    { "vm_osc3",  "Mod Osc3",     K::Float, 0, 10, 0, "", 1, "", true },
    { "vm_env",   "Mod Contour",  K::Float, 0, 10, 0, "", 1, "", true },
    { "vm_cont",  "Contoured",    K::Bool, 0, 1, 0, "", 0, "", true },
    { "vm_inv",   "Invert",       K::Bool, 0, 1, 0, "", 0, "", true },
    { "vm_o1",    "To Osc1",      K::Bool, 0, 1, 0, "", 0, "", true },
    { "vm_o2",    "To Osc2",      K::Bool, 0, 1, 0, "", 0, "", true },
    { "vm_pw1",   "To PW1",       K::Bool, 0, 1, 0, "", 0, "", true },
    { "vm_pw2",   "To PW2",       K::Bool, 0, 1, 0, "", 0, "", true },
    { "vm_filt",  "To Filter",    K::Bool, 0, 1, 0, "", 0, "", true },
    { "lfo_rate", "LFO Rate",     K::Float, 0, 10, 5.6, "", 1, "", true },
    { "lfo_wave", "LFO Shape",    K::Choice, 0, 4, 0, "", 0, "TRI|SAW UP|SAW DN|SQUARE|S/H", true },
    { "mod_amt",  "Mod Amount",   K::Float, 0, 10, 0, "", 1, "", true },
    { "lfo_o1",   "LFO Osc1",     K::Bool, 0, 1, 1, "", 0, "", true },
    { "lfo_o2",   "LFO Osc2",     K::Bool, 0, 1, 1, "", 0, "", true },
    { "lfo_o3",   "LFO Osc3",     K::Bool, 0, 1, 0, "", 0, "", true },
    { "lfo_pw1",  "LFO PW1",      K::Bool, 0, 1, 0, "", 0, "", true },
    { "lfo_pw2",  "LFO PW2",      K::Bool, 0, 1, 0, "", 0, "", true },
    { "lfo_pw3",  "LFO PW3",      K::Bool, 0, 1, 0, "", 0, "", true },
    { "lfo_filt", "LFO Filter",   K::Bool, 0, 1, 0, "", 0, "", true },
    { "glide_on", "Glide On",     K::Bool, 0, 1, 0, "", 0, "", true },
    { "glide",    "Glide",        K::Float, 0, 10, 3, "", 1, "", true },
    { "mono",     "Mono",         K::Bool, 0, 1, 0, "", 0, "", true },
    { "voices",   "Mono Voices",  K::Int, 1, 6, 6, "", 0, "", true },
    { "prio",     "Mono Priority",K::Choice, 0, 2, 0, "", 0, "LAST|LOW|HIGH", true },
    { "poly",     "Poly Mode",    K::Choice, 0, 3, 0, "", 0, "CYCLIC|CYC MEM|RESET|RST MEM", true },
    { "multi",    "Multi Trig",   K::Bool, 0, 1, 0, "", 0, "", true },
    { "arp",      "Arpeggio",     K::Choice, 0, 3, 0, "", 0, "OFF|UP|DOWN|UP/DOWN", true },
    { "latch",    "Arp Latch",    K::Bool, 0, 1, 0, "", 0, "", true },
    { "arp_sync", "Arp Clock",    K::Choice, 0, 6, 0, "", 0, "LFO|1/4|1/8|1/8T|1/16|1/16T|1/32", true },
    { "bend",     "Bend Range",   K::Int, 0, 12, 2, "st", 0, "", true },
    { "vel_f",    "Vel Filter",   K::Float, 0, 100, 0, "%", 0, "", true },
    { "vel_a",    "Vel Level",    K::Float, 0, 100, 0, "%", 0, "", true },
    { "vintage",  "Vintage",      K::Float, 0, 100, 0, "%", 0, "", true },
    { "spread",   "Pan Spread",   K::Float, 0, 100, 0, "%", 0, "", true },
    { "cho_mix",  "Chorus Mix",   K::Float, 0, 100, 0, "%", 0, "", true },
    { "cho_rate", "Chorus Rate",  K::Float, 0, 10, 4, "", 1, "", true },
    { "dly_mix",  "Delay Mix",    K::Float, 0, 100, 0, "%", 0, "", true },
    { "dly_time", "Delay Time",   K::Choice, 0, 6, 4, "", 0, "1/16|1/8T|1/8|1/8D|1/4|1/4D|1/2", true },
    { "dly_fbk",  "Feedback",     K::Float, 0, 90, 30, "%", 0, "", true },
    { "rev_mix",  "Reverb Mix",   K::Float, 0, 100, 0, "%", 0, "", true },
    { "rev_size", "Reverb Size",  K::Float, 0, 100, 50, "%", 0, "", true },
    { "rev_tone", "Reverb Tone",  K::Float, 0, 100, 50, "%", 0, "", true },
    { "prog_vol", "Prog Volume",  K::Float, 0, 10, 7, "", 1, "", true },
    { "prev",     "Prev Program", K::Bool, 0, 1, 0, "", 0, "", false },
    { "next",     "Next Program", K::Bool, 0, 1, 0, "", 0, "", false },
    { "screen",   "Program",      K::Int, 0, 63, 0, "", 0, "", false },
    { "octave",   "Octave",       K::Choice, 0, 2, 1, "", 0, "-1|0|+1", true },
    { "tune",     "Tune",         K::Float, -300, 300, 0, "ct", 0, "", true },
    { "chord",    "Chord Hold",   K::Choice, 0, 2, 0, "", 0, "OFF|BUILD|PLAY", true },
    { "chord_n",  "Chord Notes",  K::Int, 0, 6, 0, "", 0, "", false },
    { "c1",       "Chord 1",      K::Int, -60, 60, 0, "st", 0, "", false },
    { "c2",       "Chord 2",      K::Int, -60, 60, 0, "st", 0, "", false },
    { "c3",       "Chord 3",      K::Int, -60, 60, 0, "st", 0, "", false },
    { "c4",       "Chord 4",      K::Int, -60, 60, 0, "st", 0, "", false },
    { "c5",       "Chord 5",      K::Int, -60, 60, 0, "st", 0, "", false },
    { "c6",       "Chord 6",      K::Int, -60, 60, 0, "st", 0, "", false },
    MZ_LAMP("l11", "Lamp 1-1"), MZ_LAMP("l12", "Lamp 1-2"), MZ_LAMP("l13", "Lamp 1-3"),
    MZ_LAMP("l21", "Lamp 2-1"), MZ_LAMP("l22", "Lamp 2-2"), MZ_LAMP("l23", "Lamp 2-3"),
    MZ_LAMP("l31", "Lamp 3-1"), MZ_LAMP("l32", "Lamp 3-2"), MZ_LAMP("l33", "Lamp 3-3"),
    MZ_LAMP("l41", "Lamp 4-1"), MZ_LAMP("l42", "Lamp 4-2"), MZ_LAMP("l43", "Lamp 4-3"),
    MZ_LAMP("l51", "Lamp 5-1"), MZ_LAMP("l52", "Lamp 5-2"), MZ_LAMP("l53", "Lamp 5-3"),
    MZ_LAMP("l61", "Lamp 6-1"), MZ_LAMP("l62", "Lamp 6-2"), MZ_LAMP("l63", "Lamp 6-3"),
    { "led",      "Number",       K::Int, 0, 99, 1, "", 0, "", false },
    { "pname",    "Program Name", K::Int, 0, 63, 0, "", 0, "", false },
    MZ_KEY("key0", "Key 0"), MZ_KEY("key1", "Key 1"), MZ_KEY("key2", "Key 2"), MZ_KEY("key3", "Key 3"), MZ_KEY("key4", "Key 4"),
    MZ_KEY("key5", "Key 5"), MZ_KEY("key6", "Key 6"), MZ_KEY("key7", "Key 7"), MZ_KEY("key8", "Key 8"), MZ_KEY("key9", "Key 9"),
    MZ_KEY("enter", "Enter"), MZ_KEY("clear", "Clear"),
    MZ_KEY("w1t", "Osc1 Tri Key"), MZ_KEY("w1s", "Osc1 Saw Key"), MZ_KEY("w1p", "Osc1 Pulse Key"),
    MZ_KEY("w2t", "Osc2 Tri Key"), MZ_KEY("w2s", "Osc2 Saw Key"), MZ_KEY("w2p", "Osc2 Pulse Key"),
    MZ_KEY("w3t", "Osc3 Tri Key"), MZ_KEY("w3s", "Osc3 Saw Key"), MZ_KEY("w3p", "Osc3 Pulse Key"),
};

}  // namespace mm
