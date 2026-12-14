// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// The CHIP page: eight 4-bit registers (parameters Chip A..H, 0..15) whose meaning
// follows the selected chip, the way a tracker's instrument editor changes with the
// sound chip. This header is the single source of truth for what each register
// does and how its value reads: the engine uses the tables, the MPC wrapper shows
// macroText() as the value text, and tools/dump_controls.cpp writes the same text
// to build/chip_controls.json for the skin generator.
//
// Rule for every chip that existed in 0.2.0: register value 0 is "as 0.2.0", so
// old projects (which load these new parameters at 0) sound exactly as before.
#pragma once
#include <cstdio>
#include <cstring>

namespace chipcore {

// Families: chips that share one register layout.
enum Family { FamNes, FamPocket, FamAy, FamSn, FamKeygen, FamFm, FamSid, FamBeeper, FamBlock, kFamilyCount };
inline constexpr int familyOf(int chip) {
    constexpr int f[] = {FamNes, FamNes, FamPocket, FamPocket, FamAy, FamSn, FamKeygen,
                         FamFm, FamSid, FamBeeper, FamBlock};
    return chip < 0 ? FamNes : chip > 10 ? FamBlock : f[chip];
}

namespace ctl {
// Duty sequences (NES / Pocket pulses). Duty index 0..3 = 12.5 / 25 / 50 / 75 %.
// Up to 8 steps, one per tick; hold = stay on the last step instead of looping.
struct DutySeq { const char* name; int n; int step[8]; bool hold; };
inline constexpr DutySeq dutySeqs[16] = {
    {"SHAPE", 0, {}, false},
    {"12/25", 2, {0,1}, false},          {"25/50", 2, {1,2}, false},
    {"12-25-50", 4, {0,1,2,1}, false},   {"WAH", 8, {0,0,1,1,2,2,1,1}, false},
    {"50>12", 3, {2,1,0}, true},         {"12>50", 3, {0,1,2}, true},
    {"50/75", 2, {2,3}, false},          {"75/12", 2, {3,0}, false},
    {"RAMP", 4, {0,1,2,3}, false},       {"BOUNCE", 6, {0,1,2,3,2,1}, false},
    {"PING", 4, {2,0,0,0}, true},        {"PLUCK", 4, {3,2,1,0}, true},
    {"FLUTTER", 3, {1,1,2}, false},      {"TWANG", 5, {0,0,1,2,2}, true},
    {"WOBBLE", 8, {2,2,2,1,1,0,1,1}, false},
};
// NES length counter indices for register values 1..15 (half-frames 2..160).
inline constexpr int nesLength[16] = {-1, 3,5,7,9,0,13,12,17,2,18,30,4,10,22,8};
inline constexpr int nesLengthHalfFrames[16] = {0, 2,4,6,8,10,12,14,16,20,24,32,40,60,96,160};
// Triangle linear counter reloads (quarter frames at 240 Hz).
inline constexpr int nesLinear[16] = {127, 1,2,3,4,6,8,10,12,16,20,24,32,48,64,96};
// Pocket length (in 1/256 s units) for register values 1..15.
inline constexpr int gbLength[16] = {0, 2,3,4,6,8,10,12,16,20,24,32,40,48,56,64};
// AY: envelope shapes (R13) for register values 1..8; 9..15 repeat the last.
inline constexpr int ayShapes[9] = {-1, 8, 10, 12, 14, 0, 4, 11, 13};
inline constexpr const char* ayShapeNames[9] = {"SHAPE", "SAW DN", "TRI", "SAW UP", "TRI UP",
                                                 "DECAY", "ATTACK", "DEC HOLD", "ATK HOLD"};
// AY fixed envelope rates in milliseconds per cycle, register values 1..15.
inline constexpr int ayEnvMs[16] = {0, 20,30,45,60,80,110,150,200,280,400,550,750,1000,1400,2000};
// AY key-tracked envelope ratio (envelope cycle / tone cycle), value 0 = 0.2.0.
inline constexpr float ayBuzz[16] = {1.f, 2.f, .5f, 4.f, .25f, 1.5f, 3.f, .75f, 1.01f, 2.02f, .99f, 6.f, 8.f, 1.333f, .667f, .125f};
inline constexpr const char* ayBuzzNames[16] = {"X1", "X2", "/2", "X4", "/4", "X1.5", "X3", "X0.75", "X1 BEAT",
                                                "X2 BEAT", "X1 DRIFT", "X6", "X8", "X4/3", "X2/3", "/8"};
// FM operator ratio sets for MOD RATIO 1..15 (modulator multiple).
inline constexpr float fmRatios[16] = {0, .5f,1,1.5f,2,3,4,5,6,7,8,9,10,11,12,14};
// SID envelope tables (ms), as printed in the 6581 data sheet. Decay/release are 3x.
inline constexpr int sidAttackMs[16] = {2,8,16,24,38,56,68,80,100,250,500,800,1000,3000,5000,8000};
// Cutoff for the SID / bus low-pass, register 1..15 (Hz).
inline constexpr int sidCutoffHz[16] = {0, 120,170,240,340,480,680,960,1360,1900,2700,3800,5400,7600,9600,12000};

inline void msText(char* o, int n, int ms) {
    if (ms >= 1000) std::snprintf(o, n, ms % 1000 ? "%d.%dS" : "%dS", ms / 1000, (ms % 1000) / 100);
    else std::snprintf(o, n, "%dMS", ms);
}
} // namespace ctl

struct MacroLabel { const char* name; const char* hint; };
// Slot labels per family (A..H). nullptr = not wired on this chip ("no register").
inline constexpr MacroLabel macroLabels[kFamilyCount][8] = {
    /* NES */    {{"DUTY SEQ","DUTY PER TICK"},{"HW ENVELOPE","FADE / LOOP"},{"SWEEP","PULSE PITCH SWEEP"},
                  {"SWEEP RATE","SWEEP PERIOD"},{"LENGTH","AUTO NOTE CUT"},{"LINEAR","TRIANGLE STACCATO"},
                  {"PITCH DROP","ATTACK BLIP"},{"TREMOLO","VOLUME WOBBLE"}},
    /* Pocket */ {{"DUTY SEQ","DUTY PER TICK"},{"HW ENVELOPE","FADE / SWELL"},{"SWEEP","CH1 PITCH SWEEP"},
                  {"SWEEP RATE","SWEEP PERIOD"},{"LENGTH","AUTO NOTE CUT"},{"WAVE RAM","16 NIBBLE WAVES"},
                  {"PITCH DROP","ATTACK BLIP"},{"TREMOLO","VOLUME WOBBLE"}},
    /* AY */     {{"ENV SHAPE","R13 ENVELOPE"},{"ENV RATE","KEY = BUZZER"},{"NOISE MIX","TONE + NOISE"},
                  {"BUZZ TUNE","ENV / TONE RATIO"},{nullptr,nullptr},{nullptr,nullptr},
                  {"PITCH DROP","ATTACK BLIP"},{"TREMOLO","VOLUME WOBBLE"}},
    /* SN */     {{"ATTACK","VOLUME RAMP IN"},{nullptr,nullptr},{nullptr,nullptr},{nullptr,nullptr},
                  {nullptr,nullptr},{nullptr,nullptr},{"PITCH DROP","ATTACK BLIP"},{"TREMOLO","VOLUME WOBBLE"}},
    /* KEYGEN */ {{nullptr,nullptr},{nullptr,nullptr},{nullptr,nullptr},{nullptr,nullptr},
                  {"UNISON","COLOR LANE DETUNE"},{"WAVE BITS","TABLE RESOLUTION"},{"LIST SPEED","TICKS PER STEP"},
                  {"DRUM TUNE","NOISE LANE PITCH"}},
    /* FM */     {{"ALGORITHM","OPERATOR ROUTING"},{"FEEDBACK","OP1 SELF-MOD"},{"MOD LEVEL","BRIGHTNESS"},
                  {"MOD RATIO","MODULATOR MULTIPLE"},{"ATTACK","ATTACK RATE"},{"DECAY","DECAY RATE"},
                  {"RELEASE","RELEASE RATE"},{"LFO","VIBRATO + TREMOLO"}},
    /* SID */    {{"PULSE WIDTH","PULSE WAVE DUTY"},{"PWM","WIDTH SWEEP"},{"CUTOFF","FILTER, 0 = OFF"},
                  {"RESONANCE","FILTER PEAK"},{"ATTACK","ADSR"},{"DECAY","ADSR"},{"SUSTAIN","ADSR"},{"RELEASE","ADSR"}},
    /* BEEPER */ {{"MUX RATE","TICKS PER NOTE"},{"PIN WIDTH","PULSE WIDTH"},{"KEY CLICK","ATTACK CLICK"},
                  {"SPEAKER","CONE SIZE"},{nullptr,nullptr},{nullptr,nullptr},{"PITCH DROP","ATTACK BLIP"},
                  {nullptr,nullptr}},
    /* BLOCK */  {{"RANGE","25 KEYS OR FREE"},{"TICK LOCK","GAME TICK TIMING"},{"RING","DECAY LENGTH"},
                  {"TONE","BRIGHTNESS"},{nullptr,nullptr},{nullptr,nullptr},{nullptr,nullptr},
                  {nullptr,nullptr}},
};

// Value text for register `slot` (0..7) at value v (0..15) on `chip`. Returns false if unwired.
inline bool macroText(int chip, int slot, int v, char* o, int n) {
    if (slot < 0 || slot > 7 || n < 2) return false;
    v = v < 0 ? 0 : v > 15 ? 15 : v;
    const int fam = familyOf(chip);
    if (!macroLabels[fam][slot].name) { std::snprintf(o, n, "--"); return false; }
    auto off = [&](const char* zero) { if (v == 0) { std::snprintf(o, n, "%s", zero); return true; } return false; };
    auto num = [&](const char* fmt, int x) { std::snprintf(o, n, fmt, x); return true; };
    const char* nm = macroLabels[fam][slot].name;
    if (!std::strcmp(nm, "PITCH DROP")) return off("OFF") || num("+%d ST", 2 * v);
    if (!std::strcmp(nm, "TREMOLO")) return off("OFF") || num("DEPTH %d", v);
    switch (fam) {
    case FamNes: case FamPocket:
        switch (slot) {
        case 0: std::snprintf(o, n, "%s", ctl::dutySeqs[v].name); return true;
        case 1:
            if (v == 0 || v == 8) { std::snprintf(o, n, "HOLD"); return true; }
            if (v < 8) return num("FADE %d", v);
            return fam == FamNes ? num("LOOP %d", v - 8) : num("SWELL %d", v - 8);
        case 2: if (v == 0 || v == 8) { std::snprintf(o, n, "OFF"); return true; }
                return v < 8 ? num("UP %d", v) : num("DOWN %d", v - 8);
        case 3: return fam == FamNes ? num("RATE %d", v / 2) : num("RATE %d", v < 2 ? 1 : v / 2);
        case 4: if (off("HELD")) return true;
                ctl::msText(o, n, fam == FamNes ? ctl::nesLengthHalfFrames[v] * 1000 / 120 : ctl::gbLength[v] * 1000 / 256);
                return true;
        case 5: if (fam == FamNes) { if (off("HELD")) return true; ctl::msText(o, n, ctl::nesLinear[v] * 1000 / 240); return true; }
                return off("SHAPE") || num("WAVE %d", v);
        }
        break;
    case FamAy:
        switch (slot) {
        case 0: std::snprintf(o, n, "%s", ctl::ayShapeNames[v > 8 ? 8 : v]); return true;
        case 1: if (off("KEY")) return true; ctl::msText(o, n, ctl::ayEnvMs[v]); return true;
        case 2: return off("OFF") || num("NOISE %d", v);
        case 3: std::snprintf(o, n, "%s", ctl::ayBuzzNames[v]); return true;
        }
        break;
    case FamSn: return off("OFF") || num("%d TK", v);
    case FamKeygen:
        switch (slot) {
        case 4: return num("%d CENT", 7 + 3 * v);
        case 5: return num("%d BIT", 8 - v / 2);
        case 6: return num("%d TK", v + 1);
        case 7: return off("0 ST") || num("%+d ST", v <= 8 ? v : v - 16);
        }
        break;
    case FamFm:
        switch (slot) {
        case 0: return off("PATCH") || num("ALG %d", (v > 8 ? 8 : v) - 1);
        case 1: return off("PATCH") || num("FB %d", (v - 1) / 2);
        case 2: return off("PATCH") || num("LVL %d", v);
        case 3: if (off("PATCH")) return true;
                if (v == 1) std::snprintf(o, n, "X0.5"); else if (v == 3) std::snprintf(o, n, "X1.5");
                else std::snprintf(o, n, "X%d", int(ctl::fmRatios[v]));
                return true;
        case 4: case 5: case 6: return off("PATCH") || num("RATE %d", v);
        case 7: return off("OFF") || num("LFO %d", v);
        }
        break;
    case FamSid:
        switch (slot) {
        case 0: return num("%d%%", 50 - 3 * v);
        case 1: return off("OFF") || num("PWM %d", v);
        case 2: return off("OPEN") || (ctl::sidCutoffHz[v] >= 1000 ? num("%dK", ctl::sidCutoffHz[v] / 1000)
                                                                   : num("%dHZ", ctl::sidCutoffHz[v]));
        case 3: return num("RES %d", v);
        case 4: ctl::msText(o, n, ctl::sidAttackMs[v]); return true;
        case 5: case 7: ctl::msText(o, n, ctl::sidAttackMs[v] * 3); return true;
        case 6: return num("S %d", 15 - v);
        }
        break;
    case FamBeeper:
        switch (slot) {
        case 0: return num("%d TK", v + 1);
        case 1: return off("SHAPE") || num("PIN %d", v);
        case 2: return off("OFF") || num("CLICK %d", v);
        case 3: return off("RAW") || num("CONE %d", v);
        }
        break;
    case FamBlock:
        switch (slot) {
        case 0: std::snprintf(o, n, v ? "FREE" : "25 KEYS"); return true;
        case 1: std::snprintf(o, n, v ? "OFF" : "20 HZ"); return true;
        case 2: case 3: return off("PATCH") || num("%d", v);
        }
        break;
    }
    return false;
}

} // namespace chipcore
