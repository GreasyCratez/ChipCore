// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
// One physical mono PSG. Voice events write registers, not host-rate oscillators.
#pragma once
#include "../third_party/psg/ay8910.h"
#include "../third_party/psg/sn76489.h"
#include "chip_controls.h"

namespace chipcore {

// 0.3.0 AY registers from the CHIP page. All zero = 0.2.0 behaviour.
struct AySettings { int shape = 0, envMs = 0, noiseMix = 0, buzz = 0; };

class PsgBank {
public:
    void configureAy(const AySettings& a) { ays_ = a; }
    void prepare(int profile, double hostRate) {
        profile_ = profile;
        const double rate = hostRate >= 8000. && hostRate <= 768000. ? hostRate : 44100.;
        frame_ = profile_ == 4 ? 2000000. : 3579545.;
        tick_ = rate * (profile_ == 4 ? 8. : 16.);
        invFrame_ = 1. / frame_;
        dcCoeff_ = 50.2654824574 / (rate + 50.2654824574); // 8 Hz coupling
        reset();
    }
    void reset() {
        ay_ = psg_detail::Ay8910{};
        sn_ = psg_detail::Sn76489{};
        ay_.write(13, 8);
        for (int c = 0; c < 3; ++c) {
            lastNoise_[c] = -1;
            lastEnv_[c] = -1;
        }
        sounding_ = claimed_ = 0;
        borrowedPeriod_ = 1024;
        dc_ = 0.;
        untilTick_ = tick_;
    }
    void voice(int slot, int lane, double hz, int level, int shape, int noise, bool trigger) {
        if (lane < 0 || lane > 2 || slot < 0 || slot > 3) return;
        level = bound(level, 15);
        shape = bound(shape, 3);
        noise = bound(noise, 15);
        if (profile_ == 4 && slot < 3) {
            const int tone = divisor(2000000. / 16., hz, 4095);
            ay_.write(2*slot, tone);
            ay_.write(2*slot+1, tone >> 8);
            const bool color = lane == 1;
            const bool envTone = lane == 0 && ays_.envMs > 0;   // fixed-rate envelope shapes the tone
            const bool mixNoise = lane == 0 && ays_.noiseMix > 0;
            const bool useNoise = lane == 2 || (color && noise != 0) || mixNoise;
            const unsigned gates = (lane == 2 ? 1u : 0u) | (!useNoise ? 8u : 0u);
            ay_.write(7, (ay_.reg[7] & ~(9u << slot)) | (gates << slot));
            const int nval = mixNoise ? bound(ays_.noiseMix, 15) : noise;
            if (useNoise && (trigger || lastNoise_[slot] != nval))
                ay_.write(6, 1 + 2*nval);
            lastNoise_[slot] = useNoise ? nval : -1;
            if (color || envTone) {
                // Key-track an envelope ramp at one eighth of the note frequency (BUZZ TUNE scales
                // it), or run it at a fixed rate (ENV RATE). There is one envelope for all three
                // channels: a new note restarts it for every channel that uses it.
                int ep;
                if (ays_.envMs > 0) {
                    const int ms = ctl::ayEnvMs[bound(ays_.envMs, 15)];
                    ep = static_cast<int>(ms * 2000000. / (1000. * 4096.) + .5);
                    ep = ep < 1 ? 1 : ep > 65535 ? 65535 : ep;
                } else ep = divisor(2000000. / 32. / ctl::ayBuzz[bound(ays_.buzz, 15)], hz, 65535);
                if (trigger || lastEnv_[slot] != ep) {
                    ay_.write(11, ep);
                    ay_.write(12, ep >> 8);
                }
                lastEnv_[slot] = ep;
                static constexpr unsigned shapes[4] = {8,10,12,0};
                const unsigned r13 = ays_.shape > 0 ? unsigned(ctl::ayShapes[ays_.shape > 8 ? 8 : ays_.shape])
                                                    : shapes[shape];
                if (trigger) ay_.write(13, r13); // an actual R13 write always restarts
            } else lastEnv_[slot] = -1;
            ay_.trim[slot] = (color || envTone) ? psg_detail::Ay8910::dac(level) : 1.f;
            ay_.write(8+slot, (color || envTone) ? 16 : level);
        } else if (profile_ == 5 && ((slot < 3 && lane == 0) || (slot == 3 && lane != 0))) {
            if (slot < 3) {
                sn_.setPeriod(slot, divisor(3579545. / 32., hz, 1024));
            } else {
                const unsigned rate = static_cast<unsigned>(noise >> 2);
                const unsigned control = rate | (lane == 2 ? 4u : 0u);
                // In linked mode the real tone-3 register is used, never a fourth
                // independent tone generator. A sounding/claimed tone wins.
                if (rate == 3) {
                    borrowedPeriod_ = divisor(3579545. / (lane == 1 ? 480. : 32.), hz, 1024);
                    if (!(claimed_ & 4u)) sn_.setPeriod(2, borrowedPeriod_);
                }
                // Continuous controls are setters; only a genuine trigger strobes
                // the LFSR. The low-level write() method has raw silicon semantics.
                sn_.setNoise(control, trigger);
            }
            sn_.setAttenuation(slot, 15-level);
        } else return;
        claimed_ |= 1u << slot;
        if (level) sounding_ |= 1u << slot;
        else sounding_ &= ~(1u << slot);
    }
    void silence(int slot) {
        if (slot < 0 || slot > 3) return;
        claimed_ &= ~(1u << slot);
        sounding_ &= ~(1u << slot);
        if (!sounding_) dc_ = 0.; // also clear if the host skips silent frames
        if (profile_ == 4 && slot < 3) {
            ay_.write(8+slot, 0);
            lastEnv_[slot] = lastNoise_[slot] = -1;
        } else if (profile_ == 5) {
            sn_.setAttenuation(slot, 15);
            if (slot == 2 && (claimed_ & 8u) && (sn_.reg[6] & 3) == 3)
                sn_.setPeriod(2, borrowedPeriod_);
        }
    }
    float sample() {
        double input;
        if (profile_ == 4) input = integrate(ay_);
        else if (profile_ == 5) input = integrate(sn_);
        else return 0.f;
        if (!sounding_) { dc_ = 0.; return 0.f; }
        const double ac = input - dc_;
        dc_ += dcCoeff_ * ac;
        return static_cast<float>(ac);
    }
private:
    static int bound(int n, int high) { return n < 0 ? 0 : (n > high ? high : n); }
    static int divisor(double numerator, double hz, int high) {
        if (!(hz > 0.)) return high;
        double n = numerator / hz;
        return n >= high ? high : (n <= 1. ? 1 : static_cast<int>(n+.5));
    }
    template <class Chip> double integrate(Chip& chip) {
        // Exact rectangular aperture, including both fractional chip-tick ends.
        // Units are scaled by the host rate: integer rates accumulate exactly.
        double left = frame_, area = 0.;
        while (left >= untilTick_) {
            area += untilTick_ * chip.output();
            left -= untilTick_;
            chip.tick();
            untilTick_ = tick_;
        }
        area += left * chip.output();
        untilTick_ -= left;
        return area * invFrame_;
    }
    AySettings ays_;
    psg_detail::Ay8910 ay_;
    psg_detail::Sn76489 sn_;
    int profile_ = -1, lastNoise_[3] = {-1,-1,-1}, lastEnv_[3] = {-1,-1,-1};
    int borrowedPeriod_ = 1024;
    unsigned claimed_ = 0, sounding_ = 0;
    double frame_ = 1., tick_ = 1., untilTick_ = 1., invFrame_ = 1., dc_ = 0., dcCoeff_ = 0.;
};

} // namespace chipcore
