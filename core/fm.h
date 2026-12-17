// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// 2612 FM: an ORIGINAL four-operator FM voice in the spirit of the 16-bit console
// FM chip (validation level 0: architecture-inspired, no code or tables copied).
// What it shares with that chip is the method and its limits:
//   * four sine operators per channel, eight fixed routings ("algorithms"),
//     self-feedback on operator 1 only;
//   * frequency multiples per operator; envelopes as attack / decay / sustain /
//     release rates;
//   * one global LFO for vibrato and tremolo;
//   * output through a 9-bit DAC per channel (the grainy low end of the console);
//   * no noise generator: the console played drums through channel 6's 8-bit
//     DAC, so the NOISE lane here is procedural 8-bit drums at ~13 kHz.
// Lanes: TONE = the patch picked by Shape; COLOR = "channel 3 mode", operators
// on separate inharmonic frequencies (bells, metal); NOISE = DAC drums.
// Realtime: sine table and rate tables built in prepare(); per sample only table
// lookups, multiplies and adds.
#pragma once
#include "chip_controls.h"
#include <cmath>
#include <cstdint>

namespace chipcore {

struct FmSettings {   // register values 0..15 from Chip A..H; 0 = patch value
    int alg = 0, fb = 0, mod = 0, ratio = 0, ar = 0, dr = 0, rr = 0, lfo = 0;
};

class FmBank {
    static constexpr int kSine = 1024;
    struct Patch { int alg, fb; float mul[4]; float mod; int ar, dr, rr; float sus; };
    // Shape 0..3: BASS, LEAD, E.PIANO, BRASS. Rates use the register scale (higher = faster).
    static constexpr Patch patches[4] = {
        {4, 5, {2.f, 1.f, 1.f, .5f}, .62f, 15, 7, 12, .45f},
        {4, 6, {1.f, 1.f, 3.f, 1.f}, .48f, 14, 4, 10, .80f},
        {4, 0, {1.f, 1.f, 14.f, 1.f}, .40f, 15, 6, 9, .30f},
        {2, 7, {1.f, 1.f, 1.f, 1.f}, .55f, 10, 3, 10, .85f},
    };
    static constexpr bool carrier[8][4] = {
        {0,0,0,1},{0,0,0,1},{0,0,0,1},{0,0,0,1},{0,1,0,1},{0,1,1,1},{0,1,1,1},{1,1,1,1}};
    static constexpr int carriers[8] = {1,1,1,1,2,3,3,4};
    struct Op { uint32_t phase = 0, inc = 0; float env = 0; int stage = 0; }; // 0 off 1 att 2 dec 3 sus 4 rel
    struct Voice {
        Op op[4];
        bool on = false;
        int lane = 0, shape = 0;
        float amp = 0, fbPrev[2] = {0, 0};
        double hz = 0;
        // drums
        float dAmp = 0, dAmpMul = 1, dPitch = 1, dPitchMul = 1, dBody = 0, dBodyMul = 1;
        uint32_t lfsr = 0x1234u, dPhase = 0, dInc = 0;
        int hold = 0; float held = 0;
    };
    Voice v_[4];
    FmSettings s_;
    double rate_ = 44100;
    float sine_[kSine] = {};
    float attackInc_[16] = {}, decayMul_[16] = {};
    uint32_t lfoPhase_ = 0, lfoInc_ = 0;
    int dacHold_ = 3;

    static int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
    int alg(const Voice& v) const { return s_.alg ? clampi(s_.alg, 1, 8) - 1 : patches[v.shape].alg; }
    int fb(const Voice& v) const { return s_.fb ? (s_.fb - 1) / 2 : patches[v.shape].fb; }
    float modLevel(const Voice& v) const { return s_.mod ? s_.mod / 15.f : patches[v.shape].mod; }
    int ar(const Voice& v) const { return s_.ar ? s_.ar : patches[v.shape].ar; }
    int dr(const Voice& v) const { return s_.dr ? s_.dr : patches[v.shape].dr; }
    int rr(const Voice& v) const { return s_.rr ? s_.rr : patches[v.shape].rr; }
    float mul(const Voice& v, int i) const {
        static constexpr float metal[4] = {1.f, 1.414f, 2.828f, 3.95f};
        if (v.lane == 1) return metal[i];
        if (s_.ratio && !carrier[alg(v)][i]) return ctl::fmRatios[clampi(s_.ratio, 1, 15)];
        return patches[v.shape].mul[i];
    }
    void setIncs(Voice& v) {
        for (int i = 0; i < 4; ++i) {
            double inc = v.hz * mul(v, i) / rate_ * 4294967296.0;
            v.op[i].inc = uint32_t(inc > 2147483647.0 ? 2147483647.0 : inc < 0 ? 0 : inc);
        }
    }
    float sine(uint32_t phase, float mod) const {
        const int i = int(phase >> 22) + int(mod * float(kSine));
        return sine_[i & (kSine - 1)];
    }
    void stepEnv(const Voice& v, Op& o, bool isCarrier) const {
        switch (o.stage) {
            case 1: o.env += attackInc_[ar(v)]; if (o.env >= 1.f) { o.env = 1.f; o.stage = 2; } break;
            case 2: {
                const float sus = isCarrier ? patches[v.shape].sus : patches[v.shape].sus * .5f;
                const int d = isCarrier ? dr(v) : clampi(dr(v) + 2, 1, 15);
                o.env = sus + (o.env - sus) * decayMul_[d];
                break;
            }
            case 4: o.env *= decayMul_[rr(v)]; if (o.env < 1e-4f) { o.env = 0; o.stage = 0; } break;
            default: break;
        }
    }
    void triggerDrum(Voice& v) {
        v.dPhase = 0; v.lfsr = 0x1234u; v.dAmp = 1; v.hold = 0;
        auto decay = [&](double s) { return float(std::exp(-1.0 / (s * rate_))); };
        switch (v.shape) {
            case 0: v.dAmpMul = decay(.18); v.dPitch = 5; v.dPitchMul = decay(.025); v.dBody = 0; break;     // kick
            case 1: v.dAmpMul = decay(.12); v.dPitch = 2; v.dPitchMul = decay(.04); v.dBody = 1;
                    v.dBodyMul = decay(.05); break;                                                         // snare
            case 2: v.dAmpMul = decay(.25); v.dPitch = 2.5f; v.dPitchMul = decay(.08); v.dBody = 0; break;  // tom
            default: v.dAmpMul = decay(.045); v.dPitch = 1; v.dPitchMul = 1; v.dBody = 0; break;            // clap / hat
        }
        const double inc = v.hz / rate_ * 4294967296.0;
        v.dInc = uint32_t(inc > 4294967295.0 ? 4294967295.0 : inc);
    }
    float drum(Voice& v) {
        // 8-bit DAC, sample-and-hold at about 13 kHz.
        if (v.hold-- > 0) return v.held;
        v.hold = dacHold_ - 1;
        float y = 0;
        for (int k = 0; k < dacHold_; ++k) {             // advance the generators over the held period
            if (v.dPitch > 1.f) v.dPitch = 1.f + (v.dPitch - 1.f) * v.dPitchMul;
            v.dPhase += uint32_t(float(v.dInc) * v.dPitch);
            uint32_t bit = ((v.lfsr >> 0) ^ (v.lfsr >> 2) ^ (v.lfsr >> 3) ^ (v.lfsr >> 5)) & 1u;
            v.lfsr = (v.lfsr >> 1) | (bit << 15);
            v.dAmp *= v.dAmpMul; v.dBody *= v.dBodyMul;
        }
        const float noise = (v.lfsr & 1u) ? 1.f : -1.f;
        const float tone = sine_[(v.dPhase >> 22) & (kSine - 1)];
        switch (v.shape) {
            case 0: case 2: y = tone * v.dAmp; break;
            case 1: y = .6f * noise * v.dAmp + .8f * tone * v.dBody; break;
            default: y = .7f * noise * v.dAmp; break;
        }
        if (v.dAmp < 2e-4f) { v.dAmp = 0; v.on = false; }
        v.held = float(int(y * 127.f)) * (1.f / 127.f) * v.amp;
        return v.held;
    }

public:
    void prepare(double hostRate) {
        rate_ = hostRate >= 8000. && hostRate <= 768000. ? hostRate : 44100.;
        for (int i = 0; i < kSine; ++i) sine_[i] = float(std::sin(6.283185307179586 * i / kSine));
        for (int r = 0; r < 16; ++r) {
            const double t = 4.0 * std::pow(.6, r - 1);            // rate 1 = 4 s .. rate 15 = 3 ms
            attackInc_[r] = r ? float(1.0 / (t * .25 * rate_)) : 0.f;
            decayMul_[r] = r ? float(std::exp(-6.9 / (t * rate_))) : 1.f;
        }
        lfoInc_ = uint32_t(5.56 / rate_ * 4294967296.0);
        dacHold_ = rate_ > 13300. ? int(rate_ / 13300. + .5) : 1;
        reset();
    }
    void reset() { for (auto& v : v_) v = Voice{}; lfoPhase_ = 0; }
    void configure(const FmSettings& s) { s_ = s; }
    void voice(int slot, int lane, double hz, int level, int shape, int, bool trigger) {
        if (slot < 0 || slot > 3 || lane < 0 || lane > 2) return;
        Voice& v = v_[slot];
        v.lane = lane; v.shape = clampi(shape, 0, 3);
        v.hz = hz > 0 && std::isfinite(hz) ? hz : 0;
        v.amp = clampi(level, 0, 15) / 15.f;
        if (lane == 2) { if (trigger) { v.on = true; triggerDrum(v); } return; }
        setIncs(v);
        if (trigger) {
            // A retrigger of a sounding voice keeps its phases, feedback and envelope level and
            // attacks from where it is; only a silent voice starts from zero.
            const bool was = v.on;
            v.on = true;
            if (!was) v.fbPrev[0] = v.fbPrev[1] = 0;
            for (auto& o : v.op) { if (!was) { o.env = 0; o.phase = 0; } o.stage = 1; }
        }
    }
    void silence(int slot) {
        if (slot < 0 || slot > 3) return;
        for (auto& o : v_[slot].op) if (o.stage) o.stage = 4;
    }
    bool busy() const {
        for (const auto& v : v_) if (v.on) return true;
        return false;
    }
    float sample() {
        lfoPhase_ += lfoInc_;
        const float lfo = sine_[lfoPhase_ >> 22];
        const float vib = 1.f + s_.lfo * .0012f * lfo, trem = 1.f - s_.lfo * .025f * (.5f + .5f * lfo);
        float out = 0;
        for (auto& v : v_) {
            if (!v.on) continue;
            if (v.lane == 2) { out += .2f * drum(v); continue; }
            const int a = alg(v);
            const float m = modLevel(v) * 1.3f;           // modulation depth in cycles (x 2 pi rad)
            float o[4];
            for (int i = 0; i < 4; ++i) stepEnv(v, v.op[i], carrier[a][i]);
            const int f = fb(v);
            const float fbIn = f ? (v.fbPrev[0] + v.fbPrev[1]) * .5f * (float(1 << f) / 64.f) : 0.f;
            auto run = [&](int i, float mod) {
                Op& op = v.op[i];
                op.phase += s_.lfo ? uint32_t(float(op.inc) * vib) : op.inc;
                const float lvl = carrier[a][i] ? 1.f : m;
                return sine(op.phase, mod) * op.env * lvl;
            };
            o[0] = run(0, fbIn);
            v.fbPrev[1] = v.fbPrev[0]; v.fbPrev[0] = o[0];
            float y;
            switch (a) {
                case 0: o[1] = run(1, o[0]); o[2] = run(2, o[1]); o[3] = run(3, o[2]); y = o[3]; break;
                case 1: o[1] = run(1, 0); o[2] = run(2, o[0] + o[1]); o[3] = run(3, o[2]); y = o[3]; break;
                case 2: o[1] = run(1, 0); o[2] = run(2, o[1]); o[3] = run(3, o[0] + o[2]); y = o[3]; break;
                case 3: o[1] = run(1, o[0]); o[2] = run(2, 0); o[3] = run(3, o[1] + o[2]); y = o[3]; break;
                case 4: o[1] = run(1, o[0]); o[2] = run(2, 0); o[3] = run(3, o[2]); y = o[1] + o[3]; break;
                case 5: o[1] = run(1, o[0]); o[2] = run(2, o[0]); o[3] = run(3, o[0]); y = o[1] + o[2] + o[3]; break;
                case 6: o[1] = run(1, o[0]); o[2] = run(2, 0); o[3] = run(3, 0); y = o[1] + o[2] + o[3]; break;
                default: o[1] = run(1, 0); o[2] = run(2, 0); o[3] = run(3, 0); y = o[0] + o[1] + o[2] + o[3]; break;
            }
            y *= v.amp * (1.f / float(carriers[a])) * trem;
            y = float(int(y * 256.f + (y >= 0 ? .5f : -.5f))) * (1.f / 256.f);   // 9-bit channel DAC
            out += y * .22f;
            bool any = false;
            for (int i = 0; i < 4; ++i) if (carrier[a][i] && v.op[i].stage) any = true;
            if (!any) v.on = false;
        }
        return out;
    }
};
} // namespace chipcore
