// license:BSD-3-Clause
// copyright-holders:Nicola Salmoria
// Adapted from MAME sn76496.cpp by Nicola Salmoria with contributions by others.
// Only its discrete SN76489 register, counter and shift-register model is used.
// Portable fixed-size mono implementation: GreasyCratez, 2026. See NOTICES.txt.
#pragma once
#include <cstdint>

namespace chipcore { namespace psg_detail {

struct Sn76489 {
    uint16_t reg[8] = {0,15,0,15,0,15,0,15}; // start muted for instrument use
    int period[4] = {1024,1024,1024,32}, remaining[4] = {1,1,1,1};
    int bit[3] = {};
    uint16_t lfsr = 0x4000;
    unsigned latched = 0;
    float gain[4] = {};

    static float attenuation(unsigned value) {
        // Nominal TI steps: 10^(-attenuation / 10); value 15 is OFF.
        static constexpr float table[16] = {
            1.f,.794328235f,.630957344f,.501187234f,
            .398107171f,.316227766f,.251188643f,.199526231f,
            .158489319f,.125892541f,.1f,.0794328235f,
            .0630957344f,.0501187234f,.0398107171f,0.f
        };
        return table[value & 15];
    }

    void setPeriod(unsigned c, unsigned value) {
        if (c >= 3) return;
        const unsigned n = value & 1023;
        reg[c*2] = static_cast<uint16_t>(n);
        period[c] = n ? static_cast<int>(n) : 1024;
        if (c == 2 && (reg[6] & 3) == 3) period[3] = 2 * period[2];
    }
    void setNoise(unsigned control, bool strobe) {
        reg[6] = static_cast<uint16_t>(control & 7);
        const unsigned rate = control & 3;
        period[3] = rate == 3 ? 2 * period[2] : static_cast<int>(32u << rate);
        if (strobe) lfsr = 0x4000; // noise write, NOT a divider reset
    }
    void setAttenuation(unsigned c, unsigned value) {
        if (c >= 4) return;
        reg[2*c+1] = static_cast<uint16_t>(value & 15);
        gain[c] = attenuation(value);
    }

    // TI bus encoding. Every actual noise-register write reseeds, even a repeat.
    void write(uint8_t data) {
        const bool latch = (data & 0x80) != 0;
        if (latch) latched = (data >> 4) & 7;
        if (latched & 1) setAttenuation(latched >> 1, data);
        else if (latched == 6) setNoise(data, true);
        else {
            const unsigned last = reg[latched];
            setPeriod(latched >> 1, latch ? ((last & 0x3f0) | (data & 15))
                                          : ((last & 15) | ((data & 63) << 4)));
        }
    }
    // One chip tick = 16 master clocks. Writes affect the *next* reload.
    void tick() {
        for (int c = 0; c < 3; ++c) {
            if (--remaining[c] == 0) { remaining[c] = period[c]; bit[c] ^= 1; }
        }
        if (--remaining[3] == 0) {
            remaining[3] = period[3];
            const unsigned extra = (reg[6] & 4) ? (lfsr >> 1) : 0;
            lfsr = static_cast<uint16_t>((lfsr >> 1) | (((lfsr ^ extra) & 1) << 14));
        }
    }
    float output() const {
        float s = (bit[0] ? gain[0] : 0.f) + (bit[1] ? gain[1] : 0.f)
                + (bit[2] ? gain[2] : 0.f) + ((lfsr & 1) ? gain[3] : 0.f);
        return -.25f * s; // original non-A TI variant has inverted output
    }
};

}} // namespace chipcore::psg_detail
