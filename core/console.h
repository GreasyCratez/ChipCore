// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez. See docs/console-engine.md for the model and licenses.
// One physical chip: native dividers -> digital DAC codes -> chip mixer -> mono HPF.
#pragma once
#include "console/nes_units.h"
#include <array>
#include <cstdint>

namespace chipcore {
namespace console_detail {
constexpr int bounded(int v, int lo, int hi) noexcept { return v < lo ? lo : v > hi ? hi : v; }
constexpr int least(int a, int b) noexcept { return a < b ? a : b; }
constexpr int gbDuty(int shape, int phase) noexcept {
    constexpr int mask[] = {0x80,0x81,0xe1,0x7e}; // bit 0 is first in time
    return (mask[shape] >> phase) & 1;
}
constexpr std::uint16_t gbNoiseStep(std::uint16_t state, bool narrow) noexcept {
    // Pan Docs' XNOR representation: reset to zero, direct (not inverted) bit 0.
    unsigned fb = 1u ^ ((state ^ (state >> 1)) & 1u);
    unsigned next = (state >> 1) | (fb << 14);
    if (narrow) next = (next & ~64u) | (fb << 6);
    return std::uint16_t(next);
}
template<int Size>
constexpr std::array<float,Size> mixerTable(float a, float b) noexcept {
    std::array<float,Size> table{};
    for (int i=1;i<Size;++i) table[i] = a*i/(b+100.f*i);
    return table;
}
inline constexpr auto pulseMix = mixerTable<31>(95.52f,8128.f);
inline constexpr auto tndMix = mixerTable<203>(163.67f,24329.f);

constexpr auto patchWaves() noexcept {
    // Four original instrument patches, not boot ROM data. Only one 16-byte image plays.
    // Bank 4 holds the WAVE RAM register's custom wave (0.3.0).
    std::array<std::array<std::uint8_t,16>,5> out{};
    for (int i=0;i<32;++i) {
        int values[] = {triangle(i), i/2, i<16 ? 15 : 0, (i/2 + ((i*3)&15))/2};
        for (int w=0;w<4;++w) out[w][i/2] |= std::uint8_t(values[w] << ((i&1)?0:4));
    }
    return out;
}
// Fifteen more original 4-bit, 32-sample waves for the WAVE RAM register (1..15).
constexpr int sin32[32] = {8,9,11,12,13,14,15,15,15,15,15,14,13,12,11,9,8,6,4,3,2,1,0,0,0,0,0,1,2,3,4,6};
constexpr int customWave(int n, int i) noexcept {
    const int s = sin32[i&31], s2 = sin32[(2*i)&31], s3 = sin32[(3*i)&31];
    switch (n) {
        case 1: return s;                                   // sine
        case 2: return i < 16 ? s : 8;                      // half sine
        case 3: return 2*sin32[i&15]-15;                    // rectified sine
        case 4: return i < 16 ? 15 : 0;                     // square
        case 5: return 15 - i/2;                            // saw down
        case 6: return i < 8 ? 15 : 0;                      // pulse 25 %
        case 7: return (s + s2) / 2;                        // organ
        case 8: return (i/8)*5;                             // four steps
        case 9: return (triangle(i) + (i < 16 ? 15 : 0)) / 2; // triangle + square
        case 10: return 15 - (i%16);                        // saw, two cycles
        case 11: return i < 4 ? 15 : 0;                     // thin pulse (clav)
        case 12: return (s + s3) / 2;                       // vox
        case 13: return (s * sin32[(5*i)&31]) / 15;         // bell-ish product
        case 14: return (i%8 < 2) ? 0 : 15 - i/2;           // notched saw (buzz)
        default: return int((std::uint32_t(i*2654435761u) >> 28) & 15u); // fixed noise wave
    }
}
} // namespace console_detail

class ConsoleBank {
    struct Channel {
        bool routed=false, on=false, ticking=false, firstDuty=true;
        int reg=0, interval=1, left=1, phase=0, level=0, shape=0;
        int lengthSetting=-1, length=0, envPace=-1, volume=0, envLeft=0;
        bool envUp=false;
        console_detail::NesEnvelope nesEnv{};
        int sweepPace=-1, shift=0, sweepLeft=0, shadow=0;
        bool subtract=true, sweepReload=false, gbSweepEnabled=false, usedSubtract=false;
        double lastHz=-1;
    };
    Channel c_[4]{};
    int profile_=0, frame_=0, frameLeft_=7457, linearSetting_=127;
    console_detail::TriangleLinear linear_{};
    double clock_=236250000./132., hpKeep_=.987, cap_=0;
    std::uint64_t clockStep_=0; // 32.32 chip clocks per host sample
    std::uint32_t fraction_=0;
    std::uint16_t lfsr_=1;
    bool shortNoise_=false;
    std::array<std::array<std::uint8_t,16>,5> waves_=console_detail::patchWaves();
    int waveBank_=0, waveBuffer_=0, fetchAge_=8, customWave_=0;

    static constexpr int dmcCapacity_=4081;
    std::array<std::uint8_t,dmcCapacity_> dmcBytes_{};
    int dmcSize_=0, dmcPos_=0, dmcShift_=0, dmcBits_=0, dmcValue_=0;
    int dmcLeft_=428, dmcPeriod_=428;
    bool dmcRun_=false, dmcLoop_=false;
    static constexpr bool slotOK(int i) noexcept { return unsigned(i)<4u; }
    bool gb() const noexcept { return profile_>=2; }

    void setInterval(int i) noexcept {
        auto& c=c_[i];
        c.interval=gb() ? (2048-c.reg)*(i==2?2:4) : (1+c.reg)*(i==2?1:2);
    }
    void pitch(int i, double hz) noexcept {
        auto& c=c_[i];
        if (hz>0 && hz==c.lastHz) return; // identical macro writes must not undo a running sweep
        c.lastHz=hz;
        double div=gb() ? clock_/(i==2?64.:32.) : clock_/(i==2?32.:16.);
        // Also bounds zero, infinities and NaNs before any conversion to integer.
        int n=!(hz>div/2048.) ? 2048 : hz>=div ? 1 : int(div/hz+.5);
        c.reg=gb() ? 2048-n : n-1;
        setInterval(i);
    }
    int sweepTarget(int i) const noexcept {
        const auto& c=c_[i]; int base=gb()?c.shadow:c.reg, d=base>>c.shift;
        return c.subtract ? base-d-(!gb() && i==0) : base+d;
    }
    void sweepClock(int i) noexcept {
        auto& c=c_[i];
        if (gb()) {
            if (--c.sweepLeft>0) return;
            c.sweepLeft=c.sweepPace>0?c.sweepPace:8;
            if (!c.gbSweepEnabled || c.sweepPace<=0 || !c.on) return;
            int v=sweepTarget(i);
            c.usedSubtract|=c.subtract;
            if (v>2047) { c.on=false; return; }
            if (!c.shift) return;
            c.shadow=c.reg=v;
            setInterval(i);
            if (sweepTarget(i)>2047) c.on=false; // second overflow check, no writeback
        } else {
            if (c.sweepLeft==0 && c.sweepPace>=0 && c.shift && c.reg>=8) {
                int target=sweepTarget(i);
                if (target>=0 && target<=2047) { c.reg=target; setInterval(i); }
            }
            if (c.sweepReload || c.sweepLeft==0) {
                c.sweepReload=false; c.sweepLeft=c.sweepPace<0?0:c.sweepPace;
            } else --c.sweepLeft;
        }
    }
    void tickLength(int i) noexcept {
        auto& c=c_[i];
        if (c.lengthSetting>=0 && c.length>0 && --c.length==0 && gb()) c.on=false;
    }
    void frameTick() noexcept {
        if (gb()) {
            if (!(frame_&1)) for (int i=0;i<4;++i) tickLength(i);
            if ((frame_&3)==2) sweepClock(0);
            if (frame_==7) for (int i : {0,1,3}) {
                auto& c=c_[i];
                if (c.on && c.envPace>0 && --c.envLeft<=0) {
                    c.envLeft=c.envPace;
                    c.volume=console_detail::bounded(c.volume+(c.envUp?1:-1),0,15);
                }
            }
            frame_=(frame_+1)&7; frameLeft_=8192;
        } else {
            for (int i : {0,1,3}) {
                auto& c=c_[i];
                c.nesEnv.quarter(c.envPace<0?c.level:c.envPace,c.lengthSetting<0);
            }
            linear_.quarter(linearSetting_,c_[2].lengthSetting<0);
            if (frame_&1) {
                for (int i=0;i<4;++i) tickLength(i);
                sweepClock(0); sweepClock(1);
            }
            constexpr int gaps[2][4]={{7456,7458,7458,7458},{8314,8312,8314,8314}};
            frameLeft_=gaps[profile_][frame_]; frame_=(frame_+1)&3;
        }
    }
    template<bool GB> int code(int i) const noexcept {
        const auto& c=c_[i];
        if (!c.routed || !c.on) return 0;
        if (i==2) {
            if constexpr (!GB) return c.level ? console_detail::triangle(c.phase) : 0;
            const int s=(waveBuffer_ >> ((c.phase&1)?0:4)) & 15;
            return c.level==0?0:s>>(c.level>=11?0:c.level>=6?1:2);
        }
        if (!GB && !c.length) return 0;
        int v=c.envPace<0 ? c.level : (GB?c.volume:c.nesEnv.volume);
        if (i==3) return ((lfsr_&1)==(GB?1:0))?v:0;
        if constexpr (GB) return !c.firstDuty && console_detail::gbDuty(c.shape,c.phase)?v:0;
        if (c.reg<8 || sweepTarget(i)>2047) return 0;
        return console_detail::nesDuty(c.shape,c.phase)?v:0;
    }
    template<bool GB> float mix() const noexcept {
        if constexpr (GB) {
            int sum=0;
            for (int i=0;i<4;++i) {
                const auto& c=c_[i];
                if (c.routed && (c.level || (i!=2 && c.envUp && c.envPace>0)))
                    sum+=15-2*code<true>(i); // negative DAC slope; headroom for HPF transients
            }
            return float(sum)*(1.f/120.f);
        } else {
            return console_detail::pulseMix[code<false>(0)+code<false>(1)]
                +console_detail::tndMix[3*code<false>(2)+2*code<false>(3)+dmcValue_];
        }
    }
    template<bool GB> void clockChannel(int i) noexcept {
        auto& c=c_[i];
        c.left=c.interval;
        if (i<2) { c.phase=(c.phase+1)&7; c.firstDuty=false; }
        else if (i==2) {
            if constexpr (GB) {
                if (!c.on) return;
                c.phase=(c.phase+1)&31;
                waveBuffer_=waves_[waveBank_][c.phase/2]; fetchAge_=0;
            } else if (c.on && c.length && linear_.value) c.phase=(c.phase+1)&31;
        } else {
            if constexpr (GB) lfsr_=console_detail::gbNoiseStep(lfsr_,shortNoise_);
            else lfsr_=console_detail::nesNoiseStep(lfsr_,shortNoise_);
        }
    }
    void clockDmc() noexcept {
        if (!dmcBits_) { dmcShift_=dmcBytes_[dmcPos_++]; dmcBits_=8; }
        dmcValue_=console_detail::dmcStep(dmcValue_,unsigned(dmcShift_));
        dmcShift_>>=1; --dmcBits_; dmcLeft_=dmcPeriod_;
        if (dmcBits_==0 && dmcPos_==dmcSize_) {
            if (dmcLoop_) dmcPos_=0; else dmcRun_=false;
        }
    }
    template<bool GB> float render(int clocks) noexcept {
        float area=0;
        int todo=clocks;
        while (todo>0) {
            int hop=console_detail::least(todo,frameLeft_);
            for (const auto& c:c_) if (c.ticking) hop=console_detail::least(hop,c.left);
            if (!GB && dmcRun_) hop=console_detail::least(hop,dmcLeft_);
            area+=mix<GB>()*float(hop);
            if (GB) fetchAge_=console_detail::least(8,fetchAge_+hop);
            for (int i=0;i<4;++i)
                if (c_[i].ticking && (c_[i].left-=hop)==0) clockChannel<GB>(i);
            if (!GB && dmcRun_ && (dmcLeft_-=hop)==0) clockDmc();
            if ((frameLeft_-=hop)==0) frameTick();
            todo-=hop;
        }
        if (!c_[0].routed && !c_[1].routed && !c_[2].routed && !c_[3].routed
                && (GB || (!dmcRun_ && !dmcValue_ && area==0))) {
            cap_=0; return 0.f;
        }
        const double x=double(area)/clocks, y=x-cap_;
        cap_=x-hpKeep_*y;
        if (cap_<1e-20 && cap_>-1e-20) cap_=0; // avoid denormals
        return static_cast<float>(y*.995);
    }
    int loadedLength(int i) const noexcept {
        int v=c_[i].lengthSetting;
        if (gb()) return (i==2?256:64)-(v<0?0:v);
        return console_detail::lengthTable[v<0?1:v];
    }
    int busOffset(int offset) const noexcept {
        if (!gb() || unsigned(offset)>=16u) return -1;
        if (!c_[2].on) return offset;
        if (profile_==2 && fetchAge_>=2) return -1;
        return c_[2].phase/2;
    }
public:
    void prepare(int profile, double hostRate) noexcept {
        profile_=console_detail::bounded(profile,0,3);
        if (!(hostRate>=22050. && hostRate<=192000.)) hostRate=44100.;
        clock_=gb()?4194304.:profile_==1?26601712.5/16.:236250000./132.;
        clockStep_=std::uint64_t(clock_/hostRate*4294967296.+.5);
        // [2/2] Pade approximation of exp(-k/Fs). k=-4194304*ln(chargeFactor)
        // for the two handhelds; 2*pi*90 for NES. No math-library calls, even in prepare().
        double k=gb()?(profile_==2?176.1645:4435.724):565.4867;
        double a=k/hostRate, b=1.+a*a/12.;
        hpKeep_=(b-a*.5)/(b+a*.5);
        reset();
    }
    void reset() noexcept {
        for (auto& c:c_) c=Channel{};
        frame_=0; frameLeft_=gb()?8192:profile_==0?7457:8313;
        fraction_=0; cap_=0; linear_={}; linearSetting_=127;
        lfsr_=gb()?0:1; shortNoise_=false;
        waveBank_=waveBuffer_=0; fetchAge_=8;
        dmcRun_=dmcLoop_=false; dmcValue_=dmcPos_=dmcShift_=dmcBits_=0;
    }
    void voice(int slot,int lane,double hz,int level,int shape,int noise,bool trigger) noexcept {
        if (!slotOK(slot) || lane!=(slot<2?0:slot-1)) return;
        auto& c=c_[slot]; bool running=c.ticking;
        c.level=console_detail::bounded(level,0,15); c.shape=console_detail::bounded(shape,0,3);
        if (slot==3) {
            noise=console_detail::bounded(noise,0,15); shortNoise_=(c.shape&1)!=0;
            if (gb()) {
                // 16 musically spaced native NR43 rates, ordered fast -> slow.
                constexpr int nr43[]={0,1,2,3,4,5,6,7,0x14,0x24,0x34,0x44,0x54,0x64,0x74,0x84};
                setGbNoise(nr43[noise] | (shortNoise_?8:0));
            } else c.interval=console_detail::noisePeriods[profile_][noise];
        } else {
            if (trigger) c.lastHz=-1; // note-on restores tuned period after sweep
            pitch(slot,hz);
            if (gb() && slot==2) waveBank_=customWave_?4:c.shape;
        }
        if (!trigger) return;
        c.routed=c.on=c.ticking=true;
        c.length=loadedLength(slot);
        // First allocation starts a deterministic timer. NES high-register writes
        // reset pulse sequence but not its current divider; DMG/CGB reset divider instead.
        if (gb() || !running) c.left=c.interval;
        if (gb()) {
            c.volume=c.level; c.envLeft=(c.envPace>0?c.envPace:8)+(frame_==7?1:0);
            if (slot==3) lfsr_=0;
            if (slot==2) { c.phase=0; fetchAge_=8; } // retain byte latch
            if (slot==0) {
                c.shadow=c.reg; c.sweepLeft=c.sweepPace>0?c.sweepPace:8;
                c.gbSweepEnabled=c.sweepPace>=0 && (c.sweepPace || c.shift);
                c.usedSubtract=false;
                if (c.gbSweepEnabled && c.shift) {
                    c.usedSubtract=c.subtract;
                    if (sweepTarget(0)>2047) c.on=false;
                }
            }
        } else {
            if (slot<2) c.phase=0;
            if (slot==2) linear_.reload=true; else c.nesEnv.start=true;
        }
    }
    void silence(int slot) noexcept {
        if (!slotOK(slot)) return;
        auto& c=c_[slot];
        c.routed=c.on=false; c.length=0;
        // Keep pulse duty and the NES noise divider/shift register free-running.
        if (slot==2 || (slot==3 && gb())) c.ticking=false;
        if (slot==2 && !gb()) linear_.reload=false;
    }
    float sample() noexcept {
        const std::uint64_t t=clockStep_+fraction_;
        fraction_=std::uint32_t(t);
        const int clocks=int(t>>32);
        if (!clocks) return 0.f;
        return gb()?render<true>(clocks):render<false>(clocks);
    }

    // Optional native controls; the normal voice() path uses held length and constant volume.
    void setEnvelope(int slot,int pace,bool rising=false) noexcept {
        if (!slotOK(slot) || slot==2) return;
        c_[slot].envPace=console_detail::bounded(pace,-1,gb()?7:15); c_[slot].envUp=rising;
    }
    void setLength(int slot,int reg) noexcept {
        if (!slotOK(slot)) return;
        c_[slot].lengthSetting=console_detail::bounded(reg,-1,gb()?(slot==2?255:63):31);
        if (reg>=0) c_[slot].length=loadedLength(slot);
    }
    void setTriangleLinear(int value) noexcept { linearSetting_=console_detail::bounded(value,0,127); }
    void setSweep(int slot,int pace,int shift,bool subtract) noexcept {
        if (unsigned(slot)>=(gb()?1u:2u)) return;
        auto& c=c_[slot];
        if (gb() && c.usedSubtract && !subtract && pace>=0) c.on=false;
        c.sweepPace=console_detail::bounded(pace,-1,7);
        c.shift=pace<0?0:console_detail::bounded(shift,0,7); c.subtract=pace<0 || subtract;
        c.sweepReload=true;
    }
    void setGbNoise(int nr43) noexcept {
        if (!gb()) return;
        unsigned v=unsigned(nr43)&255u, div=v&7, shift=v>>4;
        shortNoise_=(v&8)!=0;
        // A stopped polynomial has no clocks until an ordinary rate is restored.
        auto& c=c_[3];
        if (shift>=14) { c.ticking=false; return; }
        c.interval=int((div?16*div:8)<<shift);
        if (c.on && !c.ticking) c.ticking=true;
    }
    // WAVE RAM register (0.3.0): 0 = the Shape's patch wave, 1..15 = an original custom wave.
    void setCustomWave(int n) noexcept {
        n=console_detail::bounded(n,0,15);
        if (n==customWave_) return;
        customWave_=n;
        if (n) for (int b=0;b<16;++b)
            waves_[4][b]=std::uint8_t((console_detail::customWave(n,2*b)<<4)|console_detail::customWave(n,2*b+1));
    }
    void setWaveByte(int offset,std::uint8_t value) noexcept {
        if (unsigned(offset)<16u) waves_[waveBank_][offset]=value;
    }
    std::uint8_t waveByte(int offset) const noexcept {
        return unsigned(offset)<16u?waves_[waveBank_][offset]:0xff;
    }
    void writeWaveBus(int offset,std::uint8_t value) noexcept {
        int address=busOffset(offset); if (address>=0) setWaveByte(address,value);
    }
    std::uint8_t readWaveBus(int offset) const noexcept { return waveByte(busOffset(offset)); }
    int loadDmc(const std::uint8_t* bytes,int count) noexcept {
        dmcRun_=false; dmcSize_=bytes?console_detail::bounded(count,0,dmcCapacity_):0;
        for (int i=0;i<dmcSize_;++i) dmcBytes_[i]=bytes[i];
        return dmcSize_;
    }
    void setDmcDac(int value) noexcept { if (!gb()) dmcValue_=console_detail::bounded(value,0,127); }
    void startDmc(int rateIndex,int initialDac,bool loop=false) noexcept {
        if (gb() || !dmcSize_) return;
        dmcPeriod_=console_detail::dmcPeriods[profile_][console_detail::bounded(rateIndex,0,15)];
        dmcLeft_=dmcPeriod_; dmcPos_=dmcBits_=0;
        setDmcDac(initialDac); dmcRun_=true; dmcLoop_=loop;
    }
    void stopDmc() noexcept { dmcRun_=false; } // DAC holds the last level
    // Read-only digital taps, before the mixer/filter; useful for offline vector comparison.
    int digitalOutput(int slot) const noexcept {
        return !slotOK(slot)?0:gb()?code<true>(slot):code<false>(slot);
    }
    int timerRegister(int slot) const noexcept { return unsigned(slot)<3u?c_[slot].reg:0; }
    std::uint16_t noiseRegister() const noexcept { return lfsr_; }
    int dmcDac() const noexcept { return dmcValue_; }
};
} // namespace chipcore
