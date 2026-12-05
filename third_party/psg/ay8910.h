/* Author: Peter Sovietov */
// SPDX-License-Identifier: MIT
// Adapted from ayumi.c (AY digital core and DAC data); see NOTICES.txt.
// Register facade and mono, 16-level implementation: GreasyCratez, 2026.
#pragma once
#include <cstdint>

namespace chipcore { namespace psg_detail {

struct Ay8910 {
    // Ayumi represents each AY level twice in its shared AY/YM 32-step table.
    static float dac(unsigned v) {
        static constexpr float table[16] = {
            0.f, .00999465934234f, .0144502937362f, .0210574502174f,
            .0307011520562f, .0455481803616f, .0644998855573f, .107362478065f,
            .126588845655f, .20498970016f, .292210269322f, .372838941024f,
            .492530708782f, .635324635691f, .805584802014f, 1.f
        };
        return table[v & 15];
    }

    uint8_t reg[14] = {0,0,0,0,0,0,0,0x3f}; // digital sound registers only
    int period[3] = {1,1,1}, count[3] = {}, tone[3] = {};
    int noiseCount = 0, noiseTicks = 2, envCount = 0, envTicks = 1;
    uint32_t lfsr = 1;
    unsigned envelope = 15, position = 0; // 0..31, then held or repeated
    // Instrument-side VCA only; unity reproduces the raw DAC.
    float trim[3] = {1.f,1.f,1.f};

    static unsigned shapeLevel(unsigned shape, unsigned step) {
        const unsigned attack = (shape & 4) ? 15 : 0;
        if (step < 16) return (15 - step) ^ attack;
        if (!(shape & 8)) return 0;
        if (shape & 1) return ((shape & 2) ? 15u : 0u) ^ attack;
        const unsigned reverse = ((shape & 2) && (step & 16)) ? 15 : 0;
        return (15 - (step & 15)) ^ attack ^ reverse;
    }

    void write(unsigned r, unsigned data) {
        static constexpr uint8_t masks[] = {255,15,255,15,255,15,31,255,31,31,31,255,255,15};
        if (r >= 14) return;
        reg[r] = static_cast<uint8_t>(data & masks[r]);
        if (r < 6) {
            const int c = static_cast<int>(r >> 1);
            int n = reg[2*c] | reg[2*c+1] << 8;
            period[c] = n ? n : 1;
        } else if (r == 6) {
            noiseTicks = 2 * (reg[6] ? reg[6] : 1);
        } else if (r == 11 || r == 12) {
            int n = reg[11] | reg[12] << 8;
            envTicks = n ? 2*n : 1; // undocumented EP=0: half the EP=1 period
        } else if (r == 13) {
            envCount = 0;
            position = 0;
            envelope = shapeLevel(reg[13], 0);
        }
    }

    // One chip tick = 8 master clocks. Mixer logic is combinational.
    void tick() {
        for (int c = 0; c < 3; ++c) {
            if (++count[c] >= period[c]) { count[c] = 0; tone[c] ^= 1; }
        }
        if (++noiseCount >= noiseTicks) {
            noiseCount = 0;
            lfsr = (lfsr >> 1) | (((lfsr ^ (lfsr >> 3)) & 1u) << 16);
        }
        if (++envCount >= envTicks) {
            envCount = 0;
            if (++position == 32)
                position = (reg[13] & 8) && !(reg[13] & 1) ? 0u : 31u;
            envelope = shapeLevel(reg[13], position);
        }
    }
    float output() const {
        const unsigned mix = reg[7], noise = lfsr & 1u;
        float sum = 0.f;
        for (int c = 0; c < 3; ++c) {
            if ((tone[c] || (mix & (1u << c))) && (noise || (mix & (8u << c)))) {
                const unsigned a = reg[8+c];
                sum += dac((a & 16) ? envelope : a) * trim[c];
            }
        }
        return sum * (1.f / 3.f);
    }
};

}} // namespace chipcore::psg_detail
