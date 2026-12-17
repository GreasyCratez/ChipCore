// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// BEEPER: the one-bit speaker of early home computers and PCs. ORIGINAL code.
// The limit is the whole point: the speaker is either pushed out or pulled in.
// There is ONE output bit, no volume and no mixer, so a chord cannot exist. The
// programmers of the day faked polyphony in two ways, and the two lanes are those
// two ways:
//   TONE  = time multiplexing: the bit plays one held note at a time and hops to
//           the next every MUX RATE replay ticks (the classic "chord arpeggio").
//   COLOR = pin pulses: every held note fires a very short pulse at its own
//           frequency and the pulses are ORed onto the one bit. It sounds like
//           real polyphony with a buzzy, thin edge.
//   NOISE = a one-bit random stream, gated short (clicks, hats, snare-ish ticks).
// Level does nothing here except 0 = silent: there is no volume to set.
// The SPEAKER register models how tiny the cone was (high-pass plus a dull top).
#pragma once
#include <cmath>
#include <cstdint>

namespace chipcore {

struct BeeperSettings { int mux = 0, pin = 0, click = 0, cone = 0; double tickHz = 50; };

class BeeperBank {
    struct Slot { bool on = false; int lane = 0, shape = 0, level = 0; uint32_t phase = 0, inc = 0; int noiseLeft = 0; };
    Slot s_[4];
    BeeperSettings c_;
    double rate_ = 44100;
    int current_ = 0, muxLeft_ = 0, clickLeft_ = 0;
    uint32_t lfsr_ = 0xACE1u, noisePhase_ = 0;
    float hp_ = 0, hpIn_ = 0, lp_ = 0, hpK_[16] = {}, lpK_[16] = {};

    static int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
    bool highBit(const Slot& s) const {
        static constexpr uint32_t duty[4] = {0x80000000u, 0x40000000u, 0x20000000u, 0x10000000u};
        if (c_.pin) {  // fixed-length pin pulse: width in microseconds, not a fraction of the period
            const double us = 12.0 * c_.pin;
            const double frac = us * 1e-6 * (double(s.inc) / 4294967296.0) * rate_;
            const uint32_t w = uint32_t(frac >= .5 ? 2147483648.0 : frac * 4294967296.0);
            return s.phase < (w ? w : 1u);
        }
        return s.phase < duty[s.shape];
    }
    int samplesPerTick() const { return int(rate_ / (c_.tickHz > 1 ? c_.tickHz : 50.)); }

public:
    void prepare(double hostRate) {
        rate_ = hostRate >= 8000. && hostRate <= 768000. ? hostRate : 44100.;
        for (int i = 0; i < 16; ++i) {
            const double hp = i ? 120. + 60. * i : 20., lp = i ? 9000. - 420. * i : 18000.;
            hpK_[i] = float(std::exp(-6.283185307179586 * hp / rate_));
            lpK_[i] = float(1.0 - std::exp(-6.283185307179586 * std::fmin(lp, rate_ * .45) / rate_));
        }
        reset();
    }
    void reset() {
        for (auto& s : s_) s = Slot{};
        current_ = 0; muxLeft_ = 0; clickLeft_ = 0; lfsr_ = 0xACE1u; noisePhase_ = 0;
        hp_ = hpIn_ = lp_ = 0;
    }
    void configure(const BeeperSettings& c) { c_ = c; }
    void voice(int slot, int lane, double hz, int level, int shape, int noise, bool trigger) {
        if (slot < 0 || slot > 3 || lane < 0 || lane > 2) return;
        Slot& s = s_[slot];
        s.lane = lane; s.shape = clampi(shape, 0, 3); s.level = level;
        double inc = (hz > 0 && std::isfinite(hz) ? hz : 0) / rate_ * 4294967296.0;
        if (lane == 2) inc *= 4.0 + noise;                   // noise: the key sets the clock of the random bit
        s.inc = uint32_t(inc > 2147483647.0 ? 2147483647.0 : inc);
        if (trigger) {
            if (!s.on) s.phase = 0;      // retrigger keeps the phase
            s.on = true;
            if (lane == 2) s.noiseLeft = int(rate_ * (.012 * (1 << s.shape)));
            clickLeft_ = c_.click ? int(rate_ * 1e-4 * c_.click) : 0;
            if (lane == 0) { current_ = slot; muxLeft_ = samplesPerTick() * (c_.mux + 1); }
        }
    }
    void silence(int slot) { if (slot >= 0 && slot < 4) s_[slot].on = false; }
    bool busy() const { for (const auto& s : s_) if (s.on) return true; return clickLeft_ > 0; }
    float sample() {
        bool bit = false;
        bool any = false;
        for (int i = 0; i < 4; ++i) {
            Slot& s = s_[i];
            if (!s.on || !s.level) continue;
            any = true;
            if (s.lane == 1) { s.phase += s.inc; bit |= highBit(s); }
            else if (s.lane == 2) {
                const uint32_t before = s.phase; s.phase += s.inc;
                if (s.phase < before) {                         // clock the random bit
                    const uint32_t b = ((lfsr_ >> 0) ^ (lfsr_ >> 2) ^ (lfsr_ >> 3) ^ (lfsr_ >> 5)) & 1u;
                    lfsr_ = (lfsr_ >> 1) | (b << 15);
                }
                bit |= (lfsr_ & 1u) != 0;
                if (--s.noiseLeft <= 0) s.on = false;
            }
        }
        // TONE lane: only the current note owns the bit; hop every MUX RATE ticks.
        if (--muxLeft_ <= 0) {
            muxLeft_ = samplesPerTick() * (c_.mux + 1);
            for (int k = 1; k <= 4; ++k) {
                const int j = (current_ + k) & 3;
                if (s_[j].on && s_[j].lane == 0 && s_[j].level) { current_ = j; break; }
            }
        }
        Slot& cur = s_[current_];
        if (cur.on && cur.lane == 0 && cur.level) { cur.phase += cur.inc; bit |= highBit(cur); any = true; }
        if (clickLeft_ > 0) { --clickLeft_; bit = true; any = true; }
        const float x = any ? (bit ? 1.f : -1.f) : 0.f;
        // the speaker: a small cone does not move air below a few hundred Hz, and rolls off the top
        hp_ = hpK_[c_.cone] * (hp_ + x - hpIn_); hpIn_ = x;
        lp_ += lpK_[c_.cone] * (hp_ - lp_);
        return lp_ * .16f;
    }
};
} // namespace chipcore
