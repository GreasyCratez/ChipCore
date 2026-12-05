// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez. Independent executable; no MPC SDK/ROM required.
#include "../core/console.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>
#include <type_traits>

using chipcore::ConsoleBank;
namespace unit=chipcore::console_detail;
static int fails=0, checks=0;
static bool auditAlloc=false;
static unsigned allocations=0;
void* operator new(std::size_t n) {
    if (auditAlloc) ++allocations;
    if (void* p=std::malloc(n?n:1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p,std::size_t) noexcept { std::free(p); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p,std::size_t) noexcept { std::free(p); }
#define CHECK(expr) do { ++checks; if (!(expr)) { std::printf("FAIL line %d: %s\n",__LINE__,#expr); ++fails; } } while (0)
constexpr double ntsc=236250000./132., pal=26601712.5/16.;
static void advance(ConsoleBank& b,int n) { while (n-->0) b.sample(); }
static int highest(ConsoleBank& b,int i,int n) {
    int peak=0; while (n-->0) { b.sample(); int v=b.digitalOutput(i); if (v>peak) peak=v; } return peak;
}

static void feedback() {
    // Independent hand/bit-recurrence vectors at selected shifts: NESdev APU Noise,
    // Pan Docs Audio Details CH4. Column order: NES long/short, GB long/short.
    constexpr int steps[]={0,1,7,8,14,15,16,30,31};
    constexpr unsigned v[][4]={{1,1,0,0},{0x4000,0x4000,0x4000,0x4040},
        {0x100,0x100,0x7f00,0x3f3f},{0x80,0x80,0x7f80,0x5fdf},
        {2,0x402,0x7ffe,0x1f1f},{0x4001,0x201,0x3fff,0x4fcf},
        {0x6000,0x4100,0x5fff,0x67e7},{0x2001,0x1009,0x1fff,0x61e1},
        {0x5000,0x4804,0x4fff,0x30b0}};
    for (int type=0;type<4;++type) {
        std::uint16_t reg=type<2?1:0; int index=0;
        for (int t=0;t<=31;++t) {
            if (t==steps[index]) { CHECK(reg==v[index][type]); ++index; }
            reg=type<2?unit::nesNoiseStep(reg,(type&1)!=0):unit::gbNoiseStep(reg,(type&1)!=0);
        }
        ConsoleBank b; bool gb=type>=2;
        // NES index 3 = 32 CPU clocks. GB index 2 = 32 dots.
        b.prepare(gb?2:0,(gb?4194304.:ntsc)/32);
        b.voice(3,2,0,15,type&1,gb?2:3,true); index=0;
        for (int t=0;t<=31;++t) {
            if (t==steps[index]) { CHECK(b.noiseRegister()==v[index][type]); ++index; }
            b.sample();
        }
        const auto before=b.noiseRegister(); b.voice(3,2,0,12,type&1,gb?2:3,true);
        CHECK(b.noiseRegister()==(gb?0:before));
    }
    for (int mode=0;mode<2;++mode) {
        std::uint16_t state=1; int ticks=0;
        do { state=unit::nesNoiseStep(state,mode!=0); ++ticks; } while (state!=1 && ticks<65536);
        CHECK(ticks==(mode?93:32767));
    }
    // Region-specific counter at index $F.
    for (int p=0;p<2;++p) {
        ConsoleBank b; b.prepare(p,(p?pal:ntsc)/16); b.voice(3,2,100,15,0,15,true);
        advance(b,p?236:254); CHECK(b.noiseRegister()==1); b.sample(); CHECK(b.noiseRegister()==0x4000);
    }
    ConsoleBank gb; gb.prepare(3,131072); gb.voice(3,2,1,15,0,2,true);
    advance(gb,9); auto reg=gb.noiseRegister(); gb.setGbNoise(0xe0); advance(gb,2700);
    CHECK(gb.noiseRegister()==reg); gb.setGbNoise(2); gb.sample(); CHECK(gb.noiseRegister()!=reg);
}

static void waveforms() {
    const char* nes[]={"01000000","01100000","01111000","10011111"};
    const char* gb[]={"00000001","10000001","10000111","01111110"};
    for (int p=0;p<4;++p) for (int shape=0;shape<4;++shape) {
        ConsoleBank b; double f=p==0?ntsc:p==1?pal:4194304.;
        b.prepare(p,f/32); b.voice(0,0,f/256,15,shape,0,true);
        for (int n=0;n<16;++n) {
            bool high=(p>=2?gb:nes)[shape][n&7]=='1';
            if (p>=2 && n==0) high=false;
            CHECK(b.digitalOutput(0)==(high?15:0)); b.sample();
        }
        advance(b,3); b.voice(0,0,f/256,15,shape,0,true);
        CHECK(b.digitalOutput(0)==(((p>=2?gb[shape][3]:nes[shape][0])=='1')?15:0));
    }
    // Triangle contains repeated extrema, no amplitude DAC or pulse-phase reset.
    ConsoleBank t; t.prepare(0,ntsc/32); t.voice(2,1,ntsc/(32*32),1,0,0,true);
    for (int i=0;i<234;++i) t.sample(); // 7488 cycles: first quarter at 7457, transition at 7488
    for (int n=1;n<=64;++n) {
        int j=n&31; CHECK(t.digitalOutput(2)==(j<16?15-j:j-16)); t.sample();
    }
    int held=t.digitalOutput(2); t.voice(2,1,ntsc/(32*32),15,3,7,true);
    CHECK(t.digitalOutput(2)==held); t.voice(2,1,400,0,0,0,false); CHECK(t.digitalOutput(2)==0);
    for (int p=2;p<=3;++p) {
        ConsoleBank b; b.prepare(p,131072.); b.setWaveByte(0,0xab); b.setWaveByte(1,0xcd);
        b.voice(2,1,2048,15,0,0,true); CHECK(b.digitalOutput(2)==0);
        b.sample(); // 32 dots; between trigger and fetch at dot 64
        CHECK(b.readWaveBus(12)==(p==2?0xff:0xab));
        b.writeWaveBus(12,0x9b); CHECK(b.waveByte(0)==(p==2?0xab:0x9b));
        b.sample(); CHECK(b.digitalOutput(2)==11); CHECK(b.readWaveBus(12)==b.waveByte(0));
        b.setWaveByte(0,0x25); CHECK(b.digitalOutput(2)==11); // buffered, not live read
        advance(b,2); CHECK(b.digitalOutput(2)==12);
        b.voice(2,1,2048,6,0,0,false); CHECK(b.digitalOutput(2)==6);
        b.voice(2,1,2048,5,0,0,false); CHECK(b.digitalOutput(2)==3);
        b.voice(2,1,2048,15,0,0,true); CHECK(b.digitalOutput(2)==12); // retained high nibble
        b.silence(2); b.writeWaveBus(12,0x91); CHECK(b.readWaveBus(12)==0x91);
        b.reset(); CHECK(b.waveByte(12)==0x91);
    }
}

static void sequencer() {
    for (int p=0;p<2;++p) {
        double clk=p?pal:ntsc;
        ConsoleBank b; b.prepare(p,clk/16); b.setEnvelope(0,0); b.setEnvelope(1,0);
        b.voice(0,0,clk/256,12,2,0,true); advance(b,91);
        b.voice(1,0,clk/256,3,2,0,true); advance(b,(p?519:466)-91);
        CHECK(b.digitalOutput(0)==0 && b.digitalOutput(1)==0);
        // Shared quarter clock, not a local envelope timer started at each note.
        ConsoleBank copy=b;
        CHECK(highest(b,0,24)==15 && highest(copy,1,24)==15);
        advance(b,(p?1039:932)-(p?519:466)-24);
        CHECK(highest(b,0,24)==14);
        b.reset(); b.setSweep(0,0,2,true); b.setSweep(1,0,2,true);
        b.voice(0,0,clk/(16*101),15,2,0,true); b.voice(1,0,clk/(16*101),15,2,0,true);
        advance(b,p?1039:932); CHECK(b.timerRegister(0)==100);
        b.sample(); CHECK(b.timerRegister(0)==74 && b.timerRegister(1)==75);
        b.voice(0,0,clk/(16*101),12,2,0,false); CHECK(b.timerRegister(0)==74);
    }
    ConsoleBank g; g.prepare(2,131072); g.setEnvelope(0,1,true); g.setEnvelope(1,1,false);
    g.voice(0,0,4096,3,2,0,true); advance(g,500); g.voice(1,0,4096,9,2,0,true);
    CHECK(highest(g,0,32)==3); advance(g,2048-532);
    ConsoleBank same=g; CHECK(highest(g,0,32)==4 && highest(same,1,32)==8);
    g.reset(); g.setSweep(0,1,2,false); g.voice(0,0,128.,15,2,0,true); // GB reg=1024
    advance(g,767); CHECK(g.timerRegister(0)==1024); g.sample(); CHECK(g.timerRegister(0)==1280);
    advance(g,1024); CHECK(g.timerRegister(0)==1600);
    advance(g,1024); CHECK(g.timerRegister(0)==2000); CHECK(highest(g,0,64)==0); // lookahead overflow
    g.reset(); g.setLength(1,63); g.voice(1,0,4096,15,2,0,true);
    CHECK(highest(g,1,128)==15); advance(g,128); CHECK(highest(g,1,1024)==0);
}

static void dmc() {
    for (int p=0;p<2;++p) {
        constexpr int rates[2]={54,50};
        ConsoleBank b; b.prepare(p,(p?pal:ntsc)/rates[p]); std::uint8_t blob=0x95;
        CHECK(b.loadDmc(&blob,1)==1); b.startDmc(15,64); blob=0; // source copied
        const int dac[]={66,64,66,64,66,64,62,64};
        for (int v:dac) { b.sample(); CHECK(b.dmcDac()==v); }
        advance(b,30); CHECK(b.dmcDac()==64);
        b.loadDmc(&blob,1); b.startDmc(15,3,true); advance(b,12); CHECK(b.dmcDac()==1);
        blob=0xff; b.loadDmc(&blob,1); b.startDmc(15,123,true); advance(b,12); CHECK(b.dmcDac()==127);
        b.stopDmc(); b.setDmcDac(10); advance(b,40); CHECK(b.dmcDac()==10);
        CHECK(b.loadDmc(nullptr,200)==0); b.startDmc(0,100); CHECK(b.dmcDac()==10);
        // Shared TND DAC: a DC DMC level reduces the gain of a triangle step.
        CHECK(unit::tndMix[45] > unit::tndMix[127+45]-unit::tndMix[127]);
        CHECK(std::abs(unit::pulseMix[15]-0.1488)<.001 && std::abs(unit::tndMix[45]-.2555)<.001);
    }
}

static void integration() {
    constexpr double rates[]={22050,32000,44100,47999.75,48000,88200,96000,192000};
    for (double rate:rates) for (int p=0;p<4;++p) {
        ConsoleBank b; b.prepare(p,rate);
        b.voice(2,0,440,15,2,3,true); b.voice(4,0,440,15,2,3,true);
        CHECK(b.sample()==0); // no extra physical pulse channels
        b.voice(1,0,440,15,2,0,true);
        int n=int(rate*.24), crossings=0; float prev=0;
        for (int j=0;j<n;++j) { float x=b.sample(); if (j>0 && prev<=0 && x>0) ++crossings; prev=x; }
        int reg=b.timerRegister(1);
        double truth=p<2?(p?pal:ntsc)/(16*(reg+1)):131072./(2048-reg);
        CHECK(std::abs(truth-440)<1.2 && std::abs(crossings-n*truth/rate)<2.);
        // A release persists across non-trigger writes, even when the data changes.
        b.silence(1); b.voice(1,0,880,9,0,8,false);
        CHECK(b.sample()==0 && b.digitalOutput(1)==0);
        for (int i=0;i<4;++i) b.voice(i,i<2?0:i-1,440+3*i,15,2,8,true);
        ConsoleBank copy=b;
        bool identical=true,bounded=true;
        for (int j=0;j<8000;++j) {
            int i=j&3; copy.voice(i,i<2?0:i-1,440+3*i,15,2,8,false);
            float x=b.sample(), y=copy.sample(); identical &= x==y;
            bounded &= std::isfinite(x) && std::abs(x)<=1;
        }
        CHECK(identical && bounded);
        b.silence(1); CHECK(b.digitalOutput(1)==0 && highest(b,0,1200)==15);
        static constexpr double bad[]={-1.,0.,1.e-300,1.e20,std::numeric_limits<double>::quiet_NaN()};
        for (double f:bad) { b.voice(0,0,f,100,99,-4,true); CHECK(std::isfinite(b.sample())); }
        b.voice(0,0,2,15,2,0,true); CHECK(b.timerRegister(0)==(p<2?2047:0));
        b.voice(0,0,1e12,15,2,0,true);
        CHECK(b.timerRegister(0)==(p<2?0:2047));
        if (p<2) CHECK(highest(b,0,50)==0); // NES high-frequency pulse cutoff
        b.reset(); copy.reset(); b.voice(3,2,440,15,1,3,true); copy.voice(3,2,440,15,1,3,true);
        bool repeat=true; for (int j=0;j<500;++j) repeat &= b.sample()==copy.sample();
        CHECK(repeat);
    }
    // Different high-pass charge constants; DC drop across 1 ms must be much faster on CGB.
    float tail[2]{};
    for (int p=2;p<=3;++p) {
        ConsoleBank b; b.prepare(p,48000.); for (int j=0;j<16;++j) b.setWaveByte(j,0);
        b.voice(2,1,440,15,0,0,true); b.sample(); advance(b,46); tail[p-2]=b.sample();
    }
    CHECK(tail[0]>.09f && tail[1]<.003f && tail[1]>0);
    static_assert(sizeof(ConsoleBank)<5120 && std::is_trivially_copyable_v<ConsoleBank>);
    ConsoleBank b;
    auditAlloc=true;
    for (int p=0;p<4;++p) {
        b.prepare(p,22050.);
        for (int i=0;i<4;++i) b.voice(i,i<2?0:i-1,80000,15,1,0,true);
        advance(b,22050); b.silence(1); b.reset();
    }
    auditAlloc=false; CHECK(allocations==0);
}

int main(int argc,char**) {
    feedback(); waveforms(); sequencer(); dmc(); integration();
    if (argc>1) for (int p=0;p<4;++p) {
        ConsoleBank b; b.prepare(p,48000.);
        for (int i=0;i<4;++i) b.voice(i,i<2?0:i-1,440+20*i,15,1,8,true);
        auto start=std::chrono::steady_clock::now(); double sum=0;
        for (int i=0;i<480000;++i) sum+=b.sample();
        std::printf("profile %d: %.2f ms / 10 s audio, checksum %.4f\n",p,
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count(),sum);
    }
    std::printf("console: %d checks, %d failures; bank %zu bytes, render allocations %u\n",
        checks,fails,sizeof(ConsoleBank),allocations);
    return fails?1:0;
}
