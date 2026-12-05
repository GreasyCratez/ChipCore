// SPDX-License-Identifier: MIT
// Channel units translated/adapted from fogleman/nes, nes/apu.go,
// 3880f3400500b1ff2e89af4e12e90be46c73ae07, Copyright (C) 2015 Michael Fogleman.
// Full notice: ../../third_party/console/fogleman-nes-LICENSE.txt.
// C++ adaptation and regional timing: Copyright (c) 2026 GreasyCratez.
#pragma once
#include <cstdint>

namespace chipcore::console_detail {

struct NesEnvelope {
    bool start = false;
    int volume = 0, divider = 0;
    void quarter(int reload, bool loop) noexcept {
        if (start) {
            volume = 15;
            divider = reload;
            start = false;
        } else if (divider > 0) {
            --divider;
        } else {
            if (volume > 0) --volume;
            else if (loop) volume = 15;
            divider = reload;
        }
    }
};

struct TriangleLinear {
    bool reload = false;
    int value = 0;
    void quarter(int setting, bool hold) noexcept {
        if (reload) value = setting;
        else if (value) --value;
        if (!hold) reload = false;
    }
};

inline constexpr std::uint16_t nesNoiseStep(std::uint16_t state, bool shortTap) noexcept {
    const unsigned tap = shortTap ? 6 : 1;
    const unsigned feedback = (state ^ (state >> tap)) & 1;
    return std::uint16_t((state >> 1) | (feedback << 14));
}

inline constexpr int dmcStep(int value, unsigned bit) noexcept {
    if (bit & 1) { if (value <= 125) value += 2; }
    else if (value >= 2) value -= 2;
    return value;
}

inline constexpr int lengthTable[] = {
    10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,
    12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30
};
inline constexpr int noisePeriods[2][16] = {
    {4,8,16,32,64,96,128,160,202,254,380,508,762,1016,2034,4068},
    {4,8,14,30,60,88,118,148,188,236,354,472,708,944,1890,3778}
};
inline constexpr int dmcPeriods[2][16] = {
    {428,380,340,320,286,254,226,214,190,160,142,128,106,84,72,54},
    {398,354,316,298,276,236,210,198,176,148,132,118,98,78,66,50}
};
inline constexpr int nesDuty(int duty, int pos) noexcept {
    constexpr int mask[] = {0x02, 0x06, 0x1e, 0xf9};
    return (mask[duty] >> pos) & 1;
}
inline constexpr int triangle(int pos) noexcept { return pos < 16 ? 15-pos : pos-16; }

} // namespace chipcore::console_detail
