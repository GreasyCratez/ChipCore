// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// KEYGEN: a four-channel tracker voice in the spirit of the 1990s cracktro /
// keygen players (AHX-style soft-synth instruments played by a 50 Hz replay).
// It is an ORIGINAL, architecture-inspired engine (validation level 0): no
// tracker, replayer or synth source was copied. What it shares with those
// players is the *method*:
//
//   * each channel plays a short 8-bit single-cycle table with no
//     interpolation (4..64 bytes, shorter tables for higher notes);
//   * the table is rebuilt once per replay tick, never per sample: pulse width
//     (PWM) and a one-pole "filter" sweep up and down between limits, so the
//     timbre moves at the tick rate, which is the sound of those players;
//   * a seeded performance list (the "Serial") changes wave and pitch on the
//     first ticks of a note (noise attacks, octave blips, fifth flutters);
//   * channel volume is 0..64 and channels pan L R R L with 25 % bleed;
//   * percussion is procedural: pitch-dropped triangle kick, tone + noise snare,
//     differentiated-noise hat and a falling square "zap";
//   * an optional echo repeats the bus a whole number of replay ticks later and
//     an optional 2-pole "LED" low-pass sits at 3.3 kHz.
//
// Realtime: no allocation after prepare(), no locks, no I/O, no per-sample
// transcendental maths (the sine table, semitone ratios and filter coefficients
// are computed in prepare()). Everything that moves the timbre runs per tick.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace chipcore {

struct KeygenSettings {
    int serial = 0;         // 0 = no performance list, 1..255 = generated list
    float pwm = 40.f;       // 0..100 % sweep depth of the duty / phase warp
    float filter = 30.f;    // 0..100 % sweep depth of the table low-pass
    int sweepTicks = 8;     // ticks per half sweep (filter runs 3:2 slower)
    bool keySync = true;    // restart sweeps on every note
    float corrupt = 0.f;    // BENT Data Line hits wave RAM (0 when Bend is off)
    int pins = 0;           // BENT Pins: which data bit the bad line flips
};

namespace keygen_detail {
constexpr int kMaxLen = 64;
inline uint32_t xorshift(uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
} // namespace keygen_detail

class KeygenBank {
public:
    struct Entry { int8_t semis = 0; int8_t wave = -1; };   // wave -1 = the patch shape, 4 = noise

private:
    struct Voice {
        bool on = false, noiseTick = false;
        int lane = 0, shape = 0, level = 0, noise = 0, vol = 0;
        int len = 64, shift = 26;
        int t = 0, listT = 0;          // sweep clock (free or synced) / performance-list clock
        double hz = 0;
        uint32_t phase = 0, inc = 0, phase2 = 0, inc2 = 0;
        int8_t table[keygen_detail::kMaxLen] = {};
        // procedural drums
        float amp = 0, ampMul = 1, body = 0, bodyMul = 1, pitch = 1, pitchMul = 1, pitchFloor = 1;
        float hp = 0;
        uint32_t lfsr = 0xACE1u;
    };
    Voice v_[4];
    KeygenSettings s_;
    Entry list_[8];
    int listLen_ = 0, loopFrom_ = -1, builtSerial_ = -1;
    double rate_ = 44100;
    float sine_[256] = {};
    float semi_[49] = {};               // 2^(k/12), k = -24..24
    uint32_t rng_ = 0x2545F491u;        // BENT wave-RAM corruption only

    static int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
    float decayFor(double seconds) const {
        // exp(-1/(seconds*rate)) without per-sample maths; called at control rate.
        return float(std::exp(-1.0 / (seconds * rate_)));
    }

    void buildList(int serial) {
        builtSerial_ = serial;
        listLen_ = 0; loopFrom_ = -1;
        if (serial <= 0) return;
        uint32_t r = uint32_t(serial) * 2654435761u + 0x9E3779B9u;
        for (int i = 0; i < 4; ++i) keygen_detail::xorshift(r);
        const int n = 2 + int(keygen_detail::xorshift(r) % 5u);      // 2..6 entries
        for (int e = 0; e < n - 1; ++e) {
            Entry x;
            switch (keygen_detail::xorshift(r) % 7u) {
                case 0: x.wave = 4; break;                               // noise attack
                case 1: x.semis = 12; break;                             // octave blip
                case 2: x.semis = 24; break;                             // two-octave chirp
                case 3: x.semis = 7; x.wave = int8_t(keygen_detail::xorshift(r) % 4u); break;
                case 4: x.semis = -12; x.wave = 1; break;                // saw drop
                case 5: x.semis = 5; x.wave = 2; break;                  // fourth, pulse
                default: x.semis = 12; x.wave = 4; break;                // bright noise click
            }
            list_[listLen_++] = x;
        }
        list_[listLen_++] = Entry{};                                     // settle on the patch
        if (keygen_detail::xorshift(r) % 4u == 0u) {                    // flutter: loop last two
            list_[listLen_++] = Entry{12, -1};
            loopFrom_ = listLen_ - 2;
        }
    }

    const Entry& entry(const Voice& v) const {
        static const Entry none{};
        if (!listLen_) return none;
        int i = v.listT;
        if (i >= listLen_) i = loopFrom_ >= 0 ? loopFrom_ + (i - loopFrom_) % (listLen_ - loopFrom_) : listLen_ - 1;
        return list_[i];
    }

    static float tri01(int t, int period) {        // 0..1..0 over `period` ticks
        if (period < 2) return 0.f;
        const int m = t % period;
        const float x = float(m) / float(period);
        return x < .5f ? 2.f * x : 2.f - 2.f * x;
    }

    void setPitch(Voice& v) {
        const Entry& e = entry(v);
        const double hz = v.hz * semi_[clampi(e.semis, -24, 24) + 24];
        // AHX-style wave length: the longest table that still steps at <= 1.5x the host rate.
        int len = 64, shift = 26;
        while (len > 4 && hz * len > rate_ * 1.5) { len >>= 1; ++shift; }
        v.len = len; v.shift = shift;
        double inc = hz / rate_ * 4294967296.0;
        if (inc > 2147483647.0) inc = 2147483647.0;
        if (!(inc > 0)) inc = 0;
        v.inc = uint32_t(inc);
        v.inc2 = uint32_t(inc * 1.0041);           // +7 cents: the Unison partner
    }

    void buildTable(Voice& v) {
        const Entry& e = entry(v);
        v.noiseTick = e.wave == 4;
        const int shape = e.wave >= 0 && e.wave < 4 ? e.wave : v.shape;
        const int T = s_.sweepTicks < 1 ? 1 : s_.sweepTicks;
        const float pw = (s_.pwm * .01f) * tri01(v.t, 2 * T);
        const float fl = (s_.filter * .01f) * tri01(v.t, 3 * T);
        const float width = .5f - .47f * pw;       // duty 50 % .. 3 %
        float buf[keygen_detail::kMaxLen];
        const int n = v.len;
        for (int j = 0; j < n; ++j) {
            const float x = (j + .5f) / float(n);
            // Phase warp (the same "width" bends triangle, saw and FM too).
            const float w = x < width ? .5f * x / width : .5f + .5f * (x - width) / (1.f - width);
            float y;
            switch (shape) {
                case 0: y = w < .5f ? 4.f * w - 1.f : 3.f - 4.f * w; break;
                case 1: y = 2.f * w - 1.f; break;
                case 2: y = x < width ? 1.f : -1.f; break;
                default: {                                  // 2:1 phase modulation, "metal"
                    const float index = .6f + 3.f * pw;
                    const int m = int(x * 512.f) & 255;
                    const float ph = x + index * sine_[m] * (1.f / 6.2831853f);
                    y = sine_[int((ph - std::floor(ph)) * 256.f) & 255];
                }
            }
            buf[j] = y;
        }
        if (fl > 0.f) {                                     // circular one-pole low-pass
            const float a = 1.f - .93f * fl;
            float z = buf[n - 1];
            for (int pass = 0; pass < 2; ++pass)
                for (int j = 0; j < n; ++j) { z += a * (buf[j] - z); if (pass) buf[j] = z; }
            float peak = 0;                                 // keep the level, as the
            for (int j = 0; j < n; ++j) peak = std::fmax(peak, std::fabs(buf[j]));  // players' normalised waves did
            if (peak > 1e-3f) for (int j = 0; j < n; ++j) buf[j] /= peak;
        }
        for (int j = 0; j < n; ++j) {
            int q = int(std::lround(buf[j] * 127.f));
            v.table[j] = int8_t(clampi(q, -128, 127));
        }
        if (s_.corrupt > 0.f) {                             // BENT: a bad data line in wave RAM
            const int hits = 1 + int(s_.corrupt * .08f);
            const int bit = s_.pins == 0 ? 5 : s_.pins == 1 ? 6 : 7;
            for (int h = 0; h < hits; ++h) {
                uint32_t r = keygen_detail::xorshift(rng_);
                if ((r & 255u) < uint32_t(s_.corrupt * 2.55f))
                    v.table[(r >> 8) % uint32_t(n)] ^= int8_t(1 << bit);
            }
        }
    }

    void triggerDrum(Voice& v) {
        // Shape picks the kit piece; Noise Rate (0..15) stretches its tail.
        const double tail = 1.0 + v.noise / 5.0;
        v.pitch = 1; v.pitchMul = 1; v.pitchFloor = 1; v.body = 0; v.bodyMul = 1; v.hp = 0;
        v.phase = 0; v.lfsr = 0xACE1u;
        switch (v.shape) {
            case 0: v.amp = 1; v.ampMul = decayFor(.16 * tail);        // kick
                    v.pitch = 6; v.pitchMul = decayFor(.022); v.pitchFloor = 1; break;
            case 1: v.amp = 1; v.ampMul = decayFor(.11 * tail);        // snare: noise + body
                    v.body = 1; v.bodyMul = decayFor(.035);
                    v.pitch = 2; v.pitchMul = decayFor(.05); v.pitchFloor = 1.5f; break;
            case 2: v.amp = 1; v.ampMul = decayFor(.028 * tail); break; // hat
            default: v.amp = 1; v.ampMul = decayFor(.14 * tail);        // zap
                     v.pitch = 8; v.pitchMul = decayFor(.06); v.pitchFloor = .5f; break;
        }
    }

    int drumSample(Voice& v) {
        const float pf = v.pitch > v.pitchFloor ? (v.pitch *= v.pitchMul) : v.pitchFloor;
        v.phase += uint32_t(double(v.inc) * pf > 4294967295.0 ? 4294967295.0 : double(v.inc) * pf);
        uint32_t bit = ((v.lfsr >> 0) ^ (v.lfsr >> 2) ^ (v.lfsr >> 3) ^ (v.lfsr >> 5)) & 1u;
        v.lfsr = (v.lfsr >> 1) | (bit << 15);
        const float noise = (v.lfsr & 1u) ? 1.f : -1.f;
        const float tone = sine_[(v.phase >> 24) & 255];
        float y;
        switch (v.shape) {
            case 0: y = tone * v.amp; break;
            case 1: y = .7f * noise * v.amp + .9f * tone * v.body; v.body *= v.bodyMul; break;
            case 2: { const float d = noise - v.hp; v.hp = noise; y = .5f * d * v.amp; break; }
            default: y = ((v.phase & 0x80000000u) ? .8f : -.8f) * v.amp; break;
        }
        v.amp *= v.ampMul;
        if (v.amp < 1e-4f) { v.amp = 0; v.on = false; }
        return int(y * 127.f);
    }

public:
    void prepare(double hostRate) {
        rate_ = hostRate >= 8000. && hostRate <= 768000. ? hostRate : 44100.;
        for (int i = 0; i < 256; ++i) sine_[i] = float(std::sin(6.283185307179586 * i / 256.));
        for (int k = -24; k <= 24; ++k) semi_[k + 24] = float(std::exp2(k / 12.));
        reset();
    }
    void reset() {
        for (auto& v : v_) v = Voice{};
        rng_ = 0x2545F491u;
        builtSerial_ = -1;
        buildList(s_.serial);
    }
    void configure(const KeygenSettings& s) {
        s_ = s;
        if (s_.serial != builtSerial_) buildList(s_.serial);
    }
    void voice(int slot, int lane, double hz, int level, int shape, int noise, bool trigger) {
        if (slot < 0 || slot > 3 || lane < 0 || lane > 2) return;
        Voice& v = v_[slot];
        const bool reshape = v.shape != shape || v.lane != lane;
        v.lane = lane; v.shape = clampi(shape, 0, 3); v.noise = clampi(noise, 0, 15);
        v.level = clampi(level, 0, 15); v.vol = (v.level * 64 + 7) / 15;
        v.hz = hz > 0 && std::isfinite(hz) ? hz : 0;
        if (trigger) {
            v.on = true; v.listT = 0;
            if (s_.keySync) v.t = 0;
            v.phase = v.phase2 = 0;
        }
        if (lane == 2) {
            const double inc = v.hz / rate_ * 4294967296.0;
            v.inc = uint32_t(inc > 4294967295.0 ? 4294967295.0 : inc);
            if (trigger) triggerDrum(v);
            return;
        }
        setPitch(v);
        if (trigger || reshape) buildTable(v);
    }
    // One replay tick for this channel: advance sweeps and the performance list.
    void advance(int slot) {
        if (slot < 0 || slot > 3) return;
        Voice& v = v_[slot];
        if (!v.on || v.lane == 2) return;
        ++v.t; ++v.listT;
        if (v.t > 1 << 24) v.t = 0;
        if (v.listT > 1 << 20) v.listT = loopFrom_ >= 0 ? loopFrom_ : listLen_;
        setPitch(v);
        buildTable(v);
    }
    void silence(int slot) { if (slot >= 0 && slot < 4) { v_[slot].on = false; v_[slot].amp = 0; } }
    bool sounding(int slot) const { return slot >= 0 && slot < 4 && v_[slot].on; }

    // Stereo, L R R L. `wide` false folds to centre. Output roughly +-1 at full load.
    void sample(float& l, float& r, bool wide) {
        int sum[2] = {0, 0};
        for (int i = 0; i < 4; ++i) {
            Voice& v = v_[i];
            if (!v.on || !v.vol) continue;
            int s;
            if (v.lane == 2) s = drumSample(v);
            else if (v.noiseTick) {
                uint32_t bit = ((v.lfsr >> 0) ^ (v.lfsr >> 2) ^ (v.lfsr >> 3) ^ (v.lfsr >> 5)) & 1u;
                v.lfsr = (v.lfsr >> 1) | (bit << 15);
                s = (v.lfsr & 1u) ? 100 : -100;
            } else {
                v.phase += v.inc;
                s = v.table[(v.phase >> v.shift) & uint32_t(v.len - 1)];
                if (v.lane == 1) {                          // Unison: two detuned readers
                    v.phase2 += v.inc2;
                    s = (s + v.table[(v.phase2 >> v.shift) & uint32_t(v.len - 1)]) / 2;
                }
            }
            sum[(i == 1 || i == 2) ? 1 : 0] += s * v.vol;
        }
        constexpr float k = 1.f / (127.f * 64.f * 5.5f);  // levelled against the console chips
        // L R R L, but softened to 100 / 60: a one-finger lead always lands on channel 1, and
        // hard Amiga-style panning would park it in the left speaker. Mono folds at equal power.
        if (wide) {
            l = (float(sum[0]) + .6f * float(sum[1])) * k;
            r = (float(sum[1]) + .6f * float(sum[0])) * k;
        } else l = r = (float(sum[0]) + float(sum[1])) * .82f * k;
    }

    int listLength() const { return listLen_; }
    const Entry& listEntry(int i) const { return list_[i < 0 ? 0 : i > 7 ? 7 : i]; }
    int tableLength(int slot) const { return v_[slot & 3].len; }
    int8_t tableAt(int slot, int j) const { return v_[slot & 3].table[j & 63]; }
};

// The bus after the channels: tick-locked echo and the optional LED low-pass.
class KeygenBus {
    std::vector<float> l_, r_;
    uint32_t mask_ = 0, pos_ = 0;
    bool used_ = true;
    double rate_ = 44100;
    float b0_ = 0, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
    float zl_[2] = {}, zr_[2] = {};
    float biquad(float x, float* z) {
        const float y = b0_ * x + z[0];
        z[0] = b1_ * x - a1_ * y + z[1];
        z[1] = b2_ * x - a2_ * y;
        return y;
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
        reset();
    }
    void reset() {
        // Only touch the buffer if an echo ever ran (reset can come from the audio thread).
        if (used_) { std::fill(l_.begin(), l_.end(), 0.f); std::fill(r_.begin(), r_.end(), 0.f); }
        used_ = false;
        pos_ = 0; zl_[0] = zl_[1] = zr_[0] = zr_[1] = 0;
    }
    // echo 0..1, delaySamples > 0, pong swaps the repeats between sides.
    void process(float& l, float& r, float echo, double delaySamples, bool pong, bool led) {
        if (echo > 0.f && mask_) {
            used_ = true;
            uint32_t d = uint32_t(delaySamples < 1 ? 1 : delaySamples);
            if (d > mask_) d = mask_;
            const float el = l_[(pos_ - d) & mask_], er = r_[(pos_ - d) & mask_];
            const float fb = .72f * echo;
            if (pong) { l_[pos_] = .5f * (l + r) + fb * er; r_[pos_] = fb * el; }
            else { l_[pos_] = l + fb * el; r_[pos_] = r + fb * er; }
            pos_ = (pos_ + 1) & mask_;
            const float wet = .55f * echo;
            l += wet * el; r += wet * er;
        } else if (mask_) {
            l_[pos_] = r_[pos_] = 0.f; pos_ = (pos_ + 1) & mask_;
        }
        if (led) { l = biquad(l, zl_); r = biquad(r, zr_); }
        l = l > 1.f ? 1.f : l < -1.f ? -1.f : l;
        r = r > 1.f ? 1.f : r < -1.f ? -1.f : r;
    }
};
} // namespace chipcore
