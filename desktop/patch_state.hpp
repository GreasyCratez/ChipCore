// SPDX-License-Identifier: MIT
#pragma once
#include "abi.hpp"
#include "../core/patch.h"
#include <array>
#include <cmath>
#include <limits>

namespace desktop {
using namespace chipcore;
// Core parameter indexes are permanent, including when parameters are appended.
enum : v3_param_id { ProgramId=0x10000, Wheel, Sustain, SoundOff, ResetCC, NotesOff, End };
constexpr int hostCount = kParamCount + int(End-ProgramId);
inline v3_param_id idFor(int i) { return i < kParamCount ? v3_param_id(i) : ProgramId+(i-kParamCount); }
inline bool known(v3_param_id id) { return id < kParamCount || (id >= ProgramId && id < End); }
inline double normalized(v3_param_id id, double plain) {
    if (id < kParamCount) return std::clamp((plain-params[id].min)/(params[id].max-params[id].min), 0., 1.);
    if (id == ProgramId) return std::clamp(plain / (kProgramCount-1), 0., 1.);
    return std::clamp(plain, 0., 1.);
}
inline double plain(v3_param_id id, double norm) {
    norm = std::clamp(norm, 0., 1.);
    if (id < kParamCount) {
        const auto& p = params[id];
        if (p.steps > 1) norm = std::round(norm*(p.steps-1))/(p.steps-1);
        return p.min + norm*(p.max-p.min);
    }
    return id == ProgramId ? std::round(norm*(kProgramCount-1)) : norm;
}
struct PatchState {
    int program = 0;
    std::array<float,kParamCount> values = programs[0].values;
    void select(int p) { program=p; values=programs[p].values; }
};

// Fixed little-endian wire format. Short reads/writes are legal for an IBStream.
// Commit a complete temporary state only; an invalid state leaves the old one intact.
inline bool u32(v3_bstream** s, uint32_t& v, bool reading) {
    uint8_t b[4]; for (unsigned i=0;i<4;++i) b[i]=uint8_t(v>>(8*i));
    for (int i=0,n;i<4;i+=n) {
        n=0;
        auto* t=v3_cpp_obj(s);
        auto r=reading ? t->read(s,b+i,4-i,&n) : t->write(s,b+i,4-i,&n);
        if (r != V3_OK || n<=0 || n>4-i) return false;
    }
    if (reading) v=uint32_t(b[0]) | uint32_t(b[1])<<8 | uint32_t(b[2])<<16 | uint32_t(b[3])<<24;
    return true;
}
inline bool transfer(v3_bstream** s, PatchState& state, bool reading) {
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    if (!s || !*s) return false;
    uint32_t magic=0x31504343, count=kParamCount, prog=state.program; // "CCP1"
    if (!u32(s,magic,reading) || magic!=0x31504343 || !u32(s,count,reading) ||
        count>4096 || !u32(s,prog,reading) || prog>=kProgramCount) return false;
    PatchState tmp=state;
    if (reading) tmp.select(prog);
    for (unsigned i=0;i<count;++i) {
        uint32_t bits=0;
        if (!reading) std::memcpy(&bits,&tmp.values[i],4);
        if (!u32(s,bits,reading)) return false;
        if (reading && i<kParamCount) {
            float value; std::memcpy(&value,&bits,4);
            if (!std::isfinite(value)) return false;
            tmp.values[i]=float(plain(i,normalized(i,value)));
        }
    }
    if (reading) state=tmp;
    return true;
}
} // namespace desktop
