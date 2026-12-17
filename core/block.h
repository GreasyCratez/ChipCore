// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// BLOCK 25: the sound of a block-building game's note blocks. ORIGINAL synthesis,
// no samples. The game plays short instrument sounds, so this chip copies the
// game's limits rather than any recording:
//   * a pitched block covers 25 keys (two octaves, F#3 to F#5). Notes outside
//     that window fold back in (RANGE register 0); each instrument sits at its
//     own octave in the game, so the same 25 keys sound higher or lower per shape;
//   * the game runs at 20 ticks per second and sounds start on a tick: TICK LOCK
//     holds each new note until the next 50 ms boundary (redstone timing);
//   * notes are one-shots: releasing the key does not stop the ring (except the
//     breathy flute).
// Lanes: TONE = harp, bass, bell, flute; COLOR = chime, xylophone, pling, guitar;
//        NOISE = kick, snare, click, hat.
// Realtime: tables in prepare(); per sample only lookups, multiplies and adds.
#pragma once
#include <cmath>
#include <cstdint>

namespace chipcore {

struct BlockSettings { int range = 0, tickLock = 0, ring = 0, tone = 0; };

class BlockBank {
    static constexpr int kSine = 1024;
    struct Inst { float octave, ratio, index, decay, indexDecay; bool sustain; };
    // [lane 0..1][shape 0..3]: octave shift, FM ratio, FM index, ring (s), index fall (s)
    static constexpr Inst insts[2][4] = {
        {{1.f, 1.f, .9f, 1.1f, .12f, false}, {.25f, 1.f, 1.4f, .8f, .08f, false},
         {4.f, 3.5f, 1.2f, 1.9f, .4f, false}, {2.f, 1.f, .25f, .25f, 1.f, true}},
        {{4.f, 7.f, .9f, 2.3f, .5f, false}, {4.f, 3.9f, .8f, .35f, .06f, false},
         {1.f, 1.f, 2.4f, 1.3f, .35f, false}, {.5f, 2.f, 1.6f, .7f, .1f, false}},
    };
    struct Voice {
        bool on = false, pending = false, held = false;
        int lane = 0, shape = 0;
        float amp = 0, ampMul = 1, idx = 0, idxMul = 1, level = 0, pitch = 1, pitchMul = 1, breath = 0;
        uint32_t phase = 0, inc = 0, mphase = 0, minc = 0, lfsr = 0xBEEFu;
        float hp = 0;
        double hz = 0;
        float rise = 0;                  // >0: amp climbs to 1 by this much per sample (retrigger of a sounding voice)
        int pendLane = 0, pendShape = 0; // strike waiting for the next game tick
        double pendHz = 0;
    };
    Voice v_[4];
    BlockSettings s_;
    double rate_ = 44100;
    float sine_[kSine] = {};
    int tickLen_ = 2205, tickLeft_ = 2205;

    static int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
    float decayFor(double s) const { return float(std::exp(-6.9 / (s * rate_))); }   // s = time to -60 dB
    void start(Voice& v) {
        // A strike on a voice that is still sounding keeps its phases and amplitude and rises
        // from where it is over a few ms (no one-sample step); a silent voice starts from zero.
        const bool was = v.on;
        if (v.pending) { v.lane = v.pendLane; v.shape = v.pendShape; v.hz = v.pendHz; }
        v.pending = false; v.on = true;
        if (!was) v.phase = v.mphase = 0;
        if (v.lane == 2) {
            if (was) { v.rise = float(1. / (.003 * rate_)); } else v.amp = 1;
            v.lfsr = 0xBEEFu; v.hp = 0;
            static constexpr double len[4] = {.22, .14, .02, .05};
            v.ampMul = decayFor(len[v.shape] * (s_.ring ? .25 + s_.ring * .12 : 1.));
            v.pitch = v.shape == 0 ? 3.f : 1.f; v.pitchMul = decayFor(.03);
            const double inc = v.hz / rate_ * 4294967296.0 * (v.shape == 0 ? .5 : 1.);
            v.inc = uint32_t(inc > 2147483647.0 ? 2147483647.0 : inc);
            return;
        }
        const Inst& in = insts[v.lane][v.shape];
        double hz = v.hz;
        if (!s_.range && hz > 0) {                           // fold into F#3 .. F#5
            while (hz < 184.997) hz *= 2.;
            while (hz > 739.989) hz *= .5;
        }
        hz *= in.octave;
        double inc = hz / rate_ * 4294967296.0;
        v.inc = uint32_t(inc > 2147483647.0 ? 2147483647.0 : inc);
        inc *= in.ratio;
        v.minc = uint32_t(inc > 2147483647.0 ? 2147483647.0 : inc);
        const double ring = s_.ring ? .25 * std::pow(1.25, s_.ring) : 1.;
        v.rise = 0;
        if (in.sustain) v.amp = 0.f;
        else if (was) v.rise = float(1. / (.003 * rate_));
        else v.amp = 1.f;
        v.ampMul = decayFor(in.decay * ring);
        v.idx = in.index * (s_.tone ? s_.tone / 7.5f : 1.f);
        v.idxMul = decayFor(in.indexDecay * ring);
        v.breath = in.sustain ? 1.f : 0.f;
    }

public:
    void prepare(double hostRate) {
        rate_ = hostRate >= 8000. && hostRate <= 768000. ? hostRate : 44100.;
        for (int i = 0; i < kSine; ++i) sine_[i] = float(std::sin(6.283185307179586 * i / kSine));
        tickLen_ = int(rate_ / 20.);
        reset();
    }
    void reset() { for (auto& v : v_) v = Voice{}; tickLeft_ = tickLen_; }
    void configure(const BlockSettings& s) { s_ = s; }
    void voice(int slot, int lane, double hz, int level, int shape, int, bool trigger) {
        if (slot < 0 || slot > 3 || lane < 0 || lane > 2) return;
        Voice& v = v_[slot];
        v.level = clampi(level, 0, 15) / 15.f;
        if (!trigger) return;                                // one-shots: pitch is fixed at the strike
        v.pendLane = lane; v.pendShape = clampi(shape, 0, 3);
        v.pendHz = hz > 0 && std::isfinite(hz) ? hz : 0;
        v.held = true;
        v.pending = true;                                    // a sounding voice rings on until the strike lands
        if (s_.tickLock) start(v);
    }
    void silence(int slot) {
        if (slot < 0 || slot > 3) return;
        Voice& v = v_[slot];
        v.held = false;                                      // a pending strike still sounds on its tick
        if (v.lane == 0 && v.shape == 3) v.ampMul = decayFor(.12);   // the flute stops breathing
    }
    bool busy() const { for (const auto& v : v_) if (v.on || v.pending) return true; return false; }
    static void rise(Voice& v) {
        if (v.rise > 0.f) { v.amp += v.rise; if (v.amp >= 1.f) { v.amp = 1.f; v.rise = 0.f; } }
        else v.amp *= v.ampMul;
    }
    float sample() {
        if (--tickLeft_ <= 0) {                              // game tick: start notes waiting for it
            tickLeft_ = tickLen_;
            for (auto& v : v_) if (v.pending) start(v);
        }
        float out = 0;
        for (auto& v : v_) {
            if (!v.on) continue;
            float y;
            if (v.lane == 2) {
                uint32_t b = ((v.lfsr >> 0) ^ (v.lfsr >> 2) ^ (v.lfsr >> 3) ^ (v.lfsr >> 5)) & 1u;
                v.lfsr = (v.lfsr >> 1) | (b << 15);
                const float n = (v.lfsr & 1u) ? 1.f : -1.f;
                if (v.pitch > 1.f) v.pitch = 1.f + (v.pitch - 1.f) * v.pitchMul;
                v.phase += uint32_t(float(v.inc) * v.pitch);
                const float t = sine_[v.phase >> 22];
                switch (v.shape) {
                    case 0: y = t; break;
                    case 1: y = .55f * n + .35f * t; break;
                    case 2: y = n; break;
                    default: { const float d = n - v.hp; v.hp = n; y = .5f * d; break; }
                }
                rise(v);
            } else {
                if (v.breath > 0) {                          // flute: soft attack, held while the key is down
                    if (v.held && v.amp < 1.f) v.amp += .0006f; else if (!v.held) v.amp *= v.ampMul;
                    v.phase += v.inc;
                    uint32_t b = ((v.lfsr >> 0) ^ (v.lfsr >> 2) ^ (v.lfsr >> 3) ^ (v.lfsr >> 5)) & 1u;
                    v.lfsr = (v.lfsr >> 1) | (b << 15);
                    y = sine_[v.phase >> 22] + .12f * sine_[(v.phase >> 21) & (kSine - 1)]
                        + ((v.lfsr & 1u) ? .03f : -.03f);
                } else {
                    v.mphase += v.minc; v.phase += v.inc;
                    const float m = sine_[v.mphase >> 22] * v.idx;
                    y = sine_[(int(v.phase >> 22) + int(m * 163.f)) & (kSine - 1)];
                    rise(v); v.idx *= v.idxMul;
                }
            }
            out += y * v.amp * v.level;
            if (v.amp < 1e-4f && !(v.breath > 0 && v.held)) { v.amp = 0; v.on = false; }
        }
        return out * .2f;
    }
};
} // namespace chipcore
