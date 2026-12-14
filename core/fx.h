// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// The FX bus after every chip (0.2.0: KEYGEN only; 0.3.0: all chips).
// Order: DAC (crush, downsample) -> low-pass with resonance -> tick-locked echo
// with damping -> optional "LED" 2-pole low-pass at 3.3 kHz -> clip to +-1.
// With every new control at its default this is exactly the 0.2.0 KEYGEN bus.
// Realtime: buffers allocated in prepare(); filter coefficients are recomputed
// only when Cutoff or Resonance change (control rate), never per sample.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace chipcore {

struct FxSettings {
    float echo = 0.f;        // 0..1
    double delay = 1.;       // samples
    bool pong = false, led = false;
    float feedback = -1.f;   // < 0: automatic (0.72 x echo, the 0.2.0 law); else 0..1
    float damp = 0.f;        // 0..1, low-pass inside the echo loop
    int crush = 0;           // 0 off, else 16 - n bits
    int downsample = 0;      // 0 off, else hold n + 1 samples
    float cutoff = 100.f;    // %, 100 = filter off
    float reso = 0.f;        // %
    bool any() const { return echo > 0.f || led || crush || downsample || cutoff < 100.f; }
};

class FxBus {
    std::vector<float> l_, r_;
    uint32_t mask_ = 0, pos_ = 0;
    bool used_ = true;
    double rate_ = 44100;
    float b0_ = 0, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
    float zl_[2] = {}, zr_[2] = {};
    // DAC
    int holdLeft_ = 0; float holdL_ = 0, holdR_ = 0;
    // resonant low-pass (TPT state variable), smoothed coefficient
    float lastCut_ = -1, lastRes_ = -1, gT_ = 1, k_ = 2, g_ = 1;
    float s1l_ = 0, s2l_ = 0, s1r_ = 0, s2r_ = 0;
    // echo damping
    float dl_ = 0, dr_ = 0;
    float biquad(float x, float* z) {
        const float y = b0_ * x + z[0];
        z[0] = b1_ * x - a1_ * y + z[1];
        z[1] = b2_ * x - a2_ * y;
        return y;
    }
    float svf(float x, float& s1, float& s2) {
        const float a1 = 1.f / (1.f + g_ * (g_ + k_)), a2 = g_ * a1, a3 = g_ * a2;
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.f * v1 - s1; s2 = 2.f * v2 - s2;
        return v2;
    }
public:
    void prepare(double rate) {
        rate_ = rate >= 8000. && rate <= 768000. ? rate : 44100.;
        uint32_t n = 1;
        while (n < uint32_t(rate_ * 1.5)) n <<= 1;        // >= 1.5 s of echo
        l_.assign(n, 0.f); r_.assign(n, 0.f); mask_ = n - 1;
        // 2-pole Butterworth low-pass at 3.3 kHz (the classic "LED" filter corner).
        const double w = 2 * 3.141592653589793 * 3300. / rate_, c = std::cos(w), s = std::sin(w);
        const double q = .70710678, alpha = s / (2 * q), a0 = 1 + alpha;
        b0_ = float((1 - c) / 2 / a0); b1_ = float((1 - c) / a0); b2_ = b0_;
        a1_ = float(-2 * c / a0); a2_ = float((1 - alpha) / a0);
        lastCut_ = lastRes_ = -1;
        reset();
    }
    void reset() {
        // Only touch the buffer if an echo ever ran (reset can come from the audio thread).
        if (used_) { std::fill(l_.begin(), l_.end(), 0.f); std::fill(r_.begin(), r_.end(), 0.f); }
        used_ = false;
        pos_ = 0; zl_[0] = zl_[1] = zr_[0] = zr_[1] = 0;
        holdLeft_ = 0; holdL_ = holdR_ = 0;
        s1l_ = s2l_ = s1r_ = s2r_ = 0; lastCut_ = lastRes_ = -1;
        dl_ = dr_ = 0;
    }
    void process(float& l, float& r, const FxSettings& f) {
        if (f.downsample > 0) {                            // sample-and-hold: a slower DAC clock
            if (holdLeft_-- <= 0) { holdL_ = l; holdR_ = r; holdLeft_ = f.downsample; }
            l = holdL_; r = holdR_;
        }
        if (f.crush > 0) {                                 // fewer DAC bits
            const float q = float(1 << (15 - (f.crush > 15 ? 15 : f.crush)));
            const float iq = 1.f / q;
            l = float(int(l * q + (l >= 0 ? .5f : -.5f))) * iq;
            r = float(int(r * q + (r >= 0 ? .5f : -.5f))) * iq;
        }
        if (f.cutoff < 100.f) {
            if (f.cutoff != lastCut_ || f.reso != lastRes_) {
                const bool first = lastCut_ < 0;
                lastCut_ = f.cutoff; lastRes_ = f.reso;
                const double fc = std::min(40. * std::pow(450., f.cutoff * .01), rate_ * .45);
                gT_ = float(std::tan(3.141592653589793 * fc / rate_));
                k_ = 2.f - 1.9f * (f.reso * .01f);
                if (first) g_ = gT_;                       // switching the filter in: no sweep from open
            }
            g_ += (gT_ - g_) * .005f;
            l = svf(l, s1l_, s2l_); r = svf(r, s1r_, s2r_);
        } else if (lastCut_ >= 0) {
            lastCut_ = -1; s1l_ = s2l_ = s1r_ = s2r_ = 0;
        }
        if (f.echo > 0.f && mask_) {
            used_ = true;
            uint32_t d = uint32_t(f.delay < 1 ? 1 : f.delay);
            if (d > mask_) d = mask_;
            float el = l_[(pos_ - d) & mask_], er = r_[(pos_ - d) & mask_];
            if (f.damp > 0.f) {
                const float a = 1.f - .92f * f.damp;
                dl_ += a * (el - dl_); dr_ += a * (er - dr_);
                el = dl_; er = dr_;
            }
            const float fb = f.feedback < 0.f ? .72f * f.echo : .95f * f.feedback;
            if (f.pong) { l_[pos_] = .5f * (l + r) + fb * er; r_[pos_] = fb * el; }
            else { l_[pos_] = l + fb * el; r_[pos_] = r + fb * er; }
            pos_ = (pos_ + 1) & mask_;
            const float wet = .55f * f.echo;
            l += wet * el; r += wet * er;
        } else if (mask_) {
            l_[pos_] = r_[pos_] = 0.f; pos_ = (pos_ + 1) & mask_;
        }
        if (f.led) { l = biquad(l, zl_); r = biquad(r, zr_); }
        l = l > 1.f ? 1.f : l < -1.f ? -1.f : l;
        r = r > 1.f ? 1.f : r < -1.f ? -1.f : r;
    }
};
using KeygenBus = FxBus;
} // namespace chipcore
