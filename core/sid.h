// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// 6581: an ORIGINAL three-voice synth in the spirit of the 8-bit home computer
// sound chip of 1982 (validation level 0: architecture-inspired, nothing copied).
// What it shares with that chip:
//   * three voices only, each a 24-bit phase accumulator driving triangle, saw,
//     pulse (12-bit width) or a 23-bit LFSR noise clocked by accumulator bit 19;
//   * "combined" waveforms, made by ANDing two waveform outputs (COLOR lane);
//   * ring modulation (triangle XOR another oscillator's top bit);
//   * a 4-bit ADSR per voice using the data-sheet rate table
//     (attack 2 ms .. 8 s, decay and release 3x as long);
//   * one shared resonant filter (12 dB low-pass) for all voices;
//   * percussion played the way trackers did it: a different waveform and
//     pitch on each replay tick (NOISE lane, advance()).
// Realtime: rate and filter tables built in prepare(); the filter coefficient
// is smoothed per sample with one division, no transcendental maths.
#pragma once
#include "chip_controls.h"
#include <cmath>
#include <cstdint>

namespace chipcore {

struct SidSettings {  // Chip A..H register values
    int pw = 0, pwm = 0, cutoff = 0, res = 0, a = 0, d = 0, s = 0, r = 0;
    double tickHz = 50;   // the replay clock: drum rows and the PWM sweep step on it
};

class SidBank {
    enum Wave { Tri = 1, Saw = 2, Pulse = 4, Noise = 8, Ring = 16 };
    struct Voice {
        bool on = false, gate = false;
        int lane = 0, shape = 0, wave = Tri, tick = 0, level = 15;
        uint32_t acc = 0, inc = 0, accR = 0, incR = 0;
        uint32_t lfsr = 0x7FFFF8u;
        bool lastBit = false;
        float env = 0, pitch = 1;
        int stage = 0;               // 0 idle 1 attack 2 decay/sustain 3 release
        int pwOffset = 0;
        double hz = 0;
    };
    Voice v_[3];
    SidSettings s_;
    double rate_ = 44100;
    float att_[16] = {}, dec_[16] = {};
    float gTable_[16] = {};
    float g_ = 0, ic1_ = 0, ic2_ = 0;
    int tickLeft_ = 882;

    static int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
    void setInc(Voice& v) {
        double inc = v.hz * v.pitch / rate_ * 4294967296.0;
        v.inc = uint32_t(inc > 2147483647.0 ? 2147483647.0 : inc < 0 ? 0 : inc);
        double r = inc * 2.37;
        v.incR = uint32_t(r > 2147483647.0 ? 2147483647.0 : r);
    }
    int pulseWidth(const Voice& v) const {                 // 12-bit compare value
        int pw = 2048 - s_.pw * 123 + v.pwOffset;
        return clampi(pw, 64, 4032);
    }
    // 12-bit waveform outputs, 0..4095.
    static int tri(uint32_t acc, bool ringBit) {
        uint32_t a = acc ^ (ringBit ? 0x80000000u : 0u);
        uint32_t t = (a & 0x80000000u) ? ~a : a;
        return int((t >> 19) & 0xFFFu);
    }
    int out(Voice& v) {
        const int saw = int(v.acc >> 20);
        const bool ring = (v.wave & Ring) && (v.accR & 0x80000000u);
        const int t = tri(v.acc, ring);
        const int pul = saw >= pulseWidth(v) ? 0xFFF : 0;
        // noise: clock the 23-bit LFSR on the rising edge of accumulator bit 19 (of 24)
        const bool bit = (v.acc >> 27) & 1u;
        if (bit && !v.lastBit) {
            const uint32_t fb = ((v.lfsr >> 22) ^ (v.lfsr >> 17)) & 1u;
            v.lfsr = ((v.lfsr << 1) | fb) & 0x7FFFFFu;
        }
        v.lastBit = bit;
        const int noise = int(((v.lfsr >> 22) & 1) << 11 | ((v.lfsr >> 20) & 1) << 10 | ((v.lfsr >> 16) & 1) << 9 |
                              ((v.lfsr >> 13) & 1) << 8 | ((v.lfsr >> 11) & 1) << 7 | ((v.lfsr >> 7) & 1) << 6 |
                              ((v.lfsr >> 4) & 1) << 5 | ((v.lfsr >> 2) & 1) << 4);
        int y = 0xFFF;
        bool any = false;
        if (v.wave & (Tri | Ring)) { y &= t; any = true; }
        if (v.wave & Saw) { y &= saw; any = true; }
        if (v.wave & Pulse) { y &= pul; any = true; }
        if (v.wave & Noise) { y &= noise; any = true; }
        return any ? y : 0x800;
    }
    void setWave(Voice& v) {
        static constexpr int tone[4] = {Tri, Saw, Pulse, Noise};
        static constexpr int combo[4] = {Tri | Saw, Pulse | Saw, Pulse | Tri, Ring};
        v.wave = v.lane == 1 ? combo[v.shape] : tone[v.shape];
    }
    // Drum programs: one row per replay tick, {wave, pitch multiple}. Last row holds.
    struct Row { int wave; float pitch; };
    static constexpr Row kit[4][6] = {
        {{Noise, 8.f}, {Pulse, 1.f}, {Tri, .7f}, {Tri, .5f}, {Tri, .38f}, {Tri, .3f}},       // kick
        {{Pulse, 1.5f}, {Noise, 6.f}, {Noise, 5.f}, {Noise, 4.6f}, {Noise, 4.3f}, {Noise, 4.f}}, // snare
        {{Noise, 14.f}, {Noise, 14.f}, {Noise, 13.f}, {Noise, 13.f}, {Noise, 12.f}, {Noise, 12.f}}, // hat
        {{Noise, 4.f}, {Tri, 1.2f}, {Tri, 1.f}, {Tri, .9f}, {Tri, .82f}, {Tri, .76f}},       // tom
    };
    void drumRow(Voice& v) {
        const Row& r = kit[v.shape][v.tick < 5 ? v.tick : 5];
        v.wave = r.wave; v.pitch = r.pitch; setInc(v);
    }

public:
    void prepare(double hostRate) {
        rate_ = hostRate >= 8000. && hostRate <= 768000. ? hostRate : 44100.;
        for (int i = 0; i < 16; ++i) {
            const double a = ctl::sidAttackMs[i] * .001;
            att_[i] = float(1.0 / (a * rate_));
            dec_[i] = float(std::exp(-6.9 / (3.0 * a * rate_)));  // 3x longer, exponential like the chip's
        }
        for (int i = 0; i < 16; ++i) {
            const double fc = i ? ctl::sidCutoffHz[i] : 16000.;
            gTable_[i] = float(std::tan(3.141592653589793 * std::fmin(fc, rate_ * .45) / rate_));
        }
        reset();
    }
    void reset() {
        for (auto& v : v_) v = Voice{};
        g_ = gTable_[0]; ic1_ = ic2_ = 0; tickLeft_ = 1;
    }
    void configure(const SidSettings& s) { s_ = s; }
    void voice(int slot, int lane, double hz, int level, int shape, int, bool trigger) {
        if (slot < 0 || slot > 2 || lane < 0 || lane > 2) return;
        Voice& v = v_[slot];
        v.lane = lane; v.shape = clampi(shape, 0, 3); v.level = clampi(level, 0, 15);
        v.hz = hz > 0 && std::isfinite(hz) ? hz : 0;
        if (trigger) {
            v.on = v.gate = true; v.stage = 1; v.tick = 0; v.pwOffset = 0; v.pitch = 1;
            if (lane == 2) { v.env = 0; v.acc = 0; }
        }
        if (lane == 2) drumRow(v);
        else { setWave(v); setInc(v); }
    }
    // One replay tick: drum rows and the PWM sweep. The chip keeps its own replay clock, so
    // drums finish their rows after the key is released.
    void advance(int slot) {
        if (slot < 0 || slot > 2) return;
        Voice& v = v_[slot];
        if (!v.on) return;
        ++v.tick;
        if (v.lane == 2) { drumRow(v); if (v.tick == 3) { v.gate = false; v.stage = 3; } return; }
        if (s_.pwm) {
            const int period = 34 - 2 * s_.pwm;              // ticks per sweep
            const int ph = v.tick % period;
            const int tri = ph < period / 2 ? ph : period - ph;
            v.pwOffset = -tri * 1800 / (period / 2 > 0 ? period / 2 : 1);
        }
    }
    void silence(int slot) {
        if (slot < 0 || slot > 2) return;
        if (v_[slot].on) { v_[slot].gate = false; v_[slot].stage = 3; }
    }
    bool busy() const { for (const auto& v : v_) if (v.on) return true; return false; }
    float sample() {
        if (--tickLeft_ <= 0) {
            tickLeft_ = int(rate_ / (s_.tickHz > 1 ? s_.tickHz : 50.));
            for (int i = 0; i < 3; ++i) advance(i);
        }
        float mix = 0;
        const int sus = 15 - s_.s;
        for (auto& v : v_) {
            if (!v.on) continue;
            v.acc += v.inc; v.accR += v.incR;
            switch (v.stage) {
                case 1: v.env += att_[s_.a]; if (v.env >= 1.f) { v.env = 1.f; v.stage = 2; } break;
                case 2: { const float target = sus / 15.f; v.env = target + (v.env - target) * dec_[s_.d]; break; }
                case 3: v.env *= dec_[s_.r]; if (v.env < 1e-4f) { v.env = 0; v.stage = 0; v.on = false; } break;
                default: break;
            }
            const float w = (out(v) - 2048) * (1.f / 2048.f);
            mix += w * v.env * (v.level / 15.f);
        }
        float y = mix;
        if (s_.cutoff) {
            // Shared 12 dB filter (topology-preserving state variable), coefficient glides.
            g_ += (gTable_[s_.cutoff] - g_) * .002f;
            const float k = 2.f - 1.85f * (s_.res / 15.f);
            const float a1 = 1.f / (1.f + g_ * (g_ + k)), a2 = g_ * a1, a3 = g_ * a2;
            const float v3 = mix - ic2_;
            const float v1 = a1 * ic1_ + a2 * v3;
            const float v2 = ic2_ + a2 * ic1_ + a3 * v3;
            ic1_ = 2.f * v1 - ic1_; ic2_ = 2.f * v2 - ic2_;
            y = v2;
        } else { ic1_ = ic2_ = 0; g_ = gTable_[0]; }
        return y * .2f;
    }
};
} // namespace chipcore
