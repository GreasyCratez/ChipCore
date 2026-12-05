// SPDX-License-Identifier: MIT
// Standalone register/waveform tests; no SDK, audio device, ROM, or test framework.
#include "../core/psg.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

using chipcore::PsgBank;
using chipcore::psg_detail::Ay8910;
using chipcore::psg_detail::Sn76489;

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)
template<class C> static void ticks(C& c, int n) { while (n-- > 0) c.tick(); }
static bool close(double a, double b, double error = 1.e-6) { return std::abs(a-b) < error; }

#if defined(CHIPCORE_AYUMI_ORACLE)
// Optional developer-only differential test. Exact, unmodified upstream C
// source is verified in a temporary directory by verify_upstream.py.
#include "ayumi.c"
static void ayOracle() {
    Ay8910 a;
    ayumi ref{};
    ayumi_configure(&ref,0,2000000.,44100);
    for (int c=0;c<3;++c) ayumi_set_pan(&ref,c,0.,0);
    for (unsigned shape=0;shape<16;++shape) {
        int ep=shape+1;
        a.write(11,ep); a.write(13,shape);
        ayumi_set_envelope(&ref,ep); ayumi_set_envelope_shape(&ref,shape);
        for (int j=0;j<8192;++j) {
            if ((j&255)==0) {
                unsigned mix=(shape*7+j/256)&63;
                unsigned np=(shape+j/256)&31;
                a.write(7,mix); a.write(6,np); ayumi_set_noise(&ref,np);
                for(int c=0;c<3;++c) {
                    int n=(j/8+13*c)%305, v=(j/256+7*c+shape)&31;
                    a.write(c*2,n); a.write(c*2+1,n>>8); a.write(8+c,v);
                    ayumi_set_tone(&ref,c,n); ayumi_set_volume(&ref,c,v);
                    ayumi_set_mixer(&ref,c,(mix>>c)&1,(mix>>(c+3))&1,(v>>4)&1);
                }
            }
            update_mixer(&ref); a.tick();
            CHECK(static_cast<unsigned>(ref.noise)==a.lfsr);
            CHECK(static_cast<unsigned>(ref.envelope>>1)==a.envelope);
            for(int c=0;c<3;++c) CHECK(ref.channels[c].tone==a.tone[c]);
            CHECK(close(a.output(),ref.left/3.,1.e-7));
        }
    }
    std::puts("PASS: 131072 chip ticks vs unmodified pinned Ayumi");
}
#endif

static void ayRegisters() {
    Ay8910 a;
    a.write(0,0x1c); a.write(1,0xf1);
    CHECK(a.period[0]==284 && a.reg[1]==1);
    ticks(a,283); CHECK(a.tone[0]==0); a.tick(); CHECK(a.tone[0]==1);
    ticks(a,284); CHECK(a.tone[0]==0);
    a.write(0,0); a.write(1,0); CHECK(a.period[0]==1);
    // Both gates disabled passes DC; enabled sources AND together, never sum.
    a.write(8,0xff); CHECK(a.reg[8]==31);
    a.write(8,7);
    for (unsigned m=0;m<4;++m) for (int t=0;t<2;++t) for (unsigned n=0;n<2;++n) {
        a.tone[0]=t; a.lfsr=n; a.write(7,(m&1) | ((m&2)<<2));
        CHECK(close(a.output(), ((t||(m&1)) && (n||(m&2))) ? .107362478065/3.:0.));
    }
    a=Ay8910{};
    a.write(6,0xe3); CHECK(a.noiseTicks==6);
    ticks(a,5); CHECK(a.lfsr==1); a.tick(); CHECK(a.lfsr==0x10000);
    ticks(a,6*13); CHECK(a.lfsr==0x8);
    ticks(a,6); CHECK(a.lfsr==0x10004); ticks(a,6*3); CHECK(a.lfsr==0x12000);
    a=Ay8910{}; a.write(6,1);
    for(int i=1;i<=131071;++i) {
        ticks(a,2);
        CHECK((a.lfsr==1)==(i==131071));
    }
    // Two noise-only voices see the same bit. Drawing the second voice must
    // not advance the global LFSR; a disabled tone bit is logical one.
    a.write(8,15); a.write(9,15); a.write(7,7);
    for (int i=0;i<100;++i) {
        CHECK(close(a.output(),(a.lfsr&1)?2./3.:0.)); a.tick();
    }
    static const char* const shapes[16] = {
        "D00","D00","D00","D00","U00","U00","U00","U00",
        "DDD","D00","DUD","DFF","UUU","UFF","UDU","U00"
    };
    a.write(11,2); a.write(12,0); // Four CLK/8 ticks for each of the 16 DAC steps.
    for (unsigned s=0;s<16;++s) {
        a.write(13,s);
        for(unsigned j=0;j<48;++j) {
            const char segment=shapes[s][j/16];
            const unsigned v=segment=='D'?15-(j&15):segment=='U'?(j&15):segment=='F'?15:0;
            for(int sub=0;sub<4;++sub) { CHECK(a.envelope==v); a.tick(); }
        }
    }
    a.write(11,0); a.write(13,12); a.tick(); CHECK(a.envelope==1);
    a.write(11,0xab); a.write(12,0xcd); CHECK(a.envTicks==2*0xcdab);
    a.write(7,0x3f); a.write(8,16); a.write(9,31); a.write(10,0);
    a.write(11,1); a.write(12,0); a.write(13,12); ticks(a,14);
    CHECK(close(a.output(),.107362478065*2./3.)); // M ignores all four level bits
    a.write(13,12); CHECK(a.output()==0.f); // even an identical shape write strobes
}

static void snRegisters() {
    Sn76489 s;
    s.write(0x8e); s.write(0x0f); CHECK(s.reg[0]==254 && s.period[0]==254);
    s.tick(); CHECK(s.bit[0]==1);
    ticks(s,250); s.write(0x80); s.write(0); CHECK(s.period[0]==1024);
    ticks(s,3); CHECK(s.bit[0]==1); s.tick(); CHECK(s.bit[0]==0 && s.remaining[0]==1024);
    s.write(0x90); s.write(0x04); CHECK(s.reg[1]==4 && close(s.gain[0],.398107171));
    for (unsigned i=0;i<15;++i) {
        s.write(static_cast<unsigned char>(0x90|i));
        CHECK(close(s.gain[0],std::pow(10.,-static_cast<double>(i)*.1)));
    }
    s.write(0x9f); CHECK(s.gain[0]==0);
    s.write(0xc0); s.write(1); s.write(0xe3); CHECK(s.period[3]==32);
    s.write(0xc4); CHECK(s.period[3]==40);
    for (int r=0;r<3;++r) { s.write(static_cast<unsigned char>(0xe4|r)); CHECK(s.period[3]==(32<<r)); }
    s=Sn76489{}; s.write(0xe4); s.tick(); CHECK(s.lfsr==0x2000);
    ticks(s,32*13); CHECK(s.lfsr==0x4001); ticks(s,32); CHECK(s.lfsr==0x6000);
    int countdown=s.remaining[3];
    s.write(0xe4); CHECK(s.lfsr==0x4000 && s.remaining[3]==countdown);
    ticks(s,32); CHECK(s.lfsr==0x2000);
    s.setNoise(5,false); CHECK(s.lfsr==0x2000 && s.remaining[3]==32);
    s=Sn76489{}; s.write(0xe4);
    for (int i=1;i<=32767;++i) {
        ticks(s,i==1?1:32); CHECK((s.lfsr==0x4000)==(i==32767));
    }
    s=Sn76489{}; s.write(0xe0); s.write(0xf0);
    for(int i=1;i<=45;++i) {
        ticks(s,i==1?1:32);
        CHECK(s.output()==(i%15==14?-.25f:0.f));
    }
}

static double measured(int profile, int lane, double rate, double hz, int noise) {
    PsgBank b; b.prepare(profile,rate); b.voice(lane?3:0,lane,hz,15,0,noise,true);
    int edges=0, first=0, last=0;
    float prev=0;
    for(int i=0;i<static_cast<int>(rate);++i) {
        float a=b.sample();
        if (i>rate*.05 && a>0.f && prev<=0.f) { if (!edges++) first=i; last=i; }
        prev=a;
    }
    CHECK(edges>10);
    return rate*(edges-1)/(last-first);
}

static double crossingRate(PsgBank& b) {
    float prev=0;
    int start=0,end=0,n=0;
    for(int i=0;i<48000;++i) {
        float s=b.sample();
        if(i>4000 && prev<=0 && s>0) { if(!n++) start=i; end=i; }
        prev=s;
    }
    CHECK(n>10); return 48000.*(n-1)/(end-start);
}
static void sharedRegisters() {
    PsgBank a,b; a.prepare(4,48000); b.prepare(4,48000);
    for (PsgBank* p : {&a,&b}) {
        p->voice(0,1,440.,15,0,3,true);
        // Even a silent envelope user legitimately programs the global registers.
        p->voice(1,1,220.,0,1,14,true);
    }
    for(int i=0;i<2000;++i) {
        a.voice(0,1,440.,15,0,3,false); // old intent must not steal back EP/NP
        CHECK(a.sample()==b.sample());
    }
    a.prepare(5,48000);
    a.voice(2,0,500.,0,0,0,true); // claimed, but muted, to isolate the noise output
    a.voice(3,1,440.,15,0,15,true);
    CHECK(close(crossingRate(a),3579545./(32.*224*15),.015));
    a.silence(2);
    CHECK(close(crossingRate(a),3579545./(32.*17*15),.04));
}

static void program(PsgBank& b,int profile) {
    b.voice(0,0,440.,15,0,0,true);
    b.voice(1,profile==4?1:0,235.,11,1,7,true);
    b.voice(2,profile==4?2:0,659.,13,3,11,true);
    if(profile==5) b.voice(3,2,330.,13,0,15,true);
}
static void multirate(int profile,int rate) {
    // Recover unipolar DAC averages before each bank's host-rate coupling
    // stage; one full aperture equals its four adjacent quarter apertures.
    PsgBank base,fast; base.prepare(profile,rate); fast.prepare(profile,4.*rate);
    program(base,profile); program(fast,profile);
    double d1=0.,d4=0.;
    const double k1=50.2654824574/(rate+50.2654824574);
    const double k4=50.2654824574/(4.*rate+50.2654824574);
    for (int i=0;i<4000;++i) {
        if(i==83) {
            base.voice(0,0,997.,11,3,9,false);
            fast.voice(0,0,997.,11,3,9,false);
        }
        double ac=base.sample(), slow=ac+d1, sum=0.;
        CHECK(std::abs(ac)<=1.);
        d1+=k1*ac;
        for(int j=0;j<4;++j) {
            ac=fast.sample(); CHECK(std::abs(ac)<=1.);
            sum+=ac+d4; d4+=k4*ac;
        }
        CHECK(close(slow,sum*.25,1.e-7));
    }
}
static void events(int profile,int lane,int rate) {
    const int slot=profile==5 && lane?3:1;
    PsgBank a,b; a.prepare(profile,rate); b.prepare(profile,rate);
    for(int pass=0;pass<2;++pass) {
        if(pass) { a.reset(); b.prepare(profile,rate); }
        a.voice(slot,lane,392.,15,1,7,true); b.voice(slot,lane,392.,15,1,7,true);
        for(int i=0;i<2000;++i) {
            // Repeated continuous events with no parameter changes are inaudible.
            if (i==530) {
                // Change settings then restore before the next chip clock.
                // Even this must preserve timer, LFSR and envelope state.
                const int other=profile==5 && slot==3 ? 3-lane : lane;
                a.voice(slot,other,674.,6,3,14,false);
            }
            a.voice(slot,lane,392.,15,1,7,false);
            CHECK(a.sample()==b.sample());
        }
        a.silence(slot); CHECK(a.sample()==0.);
    }
}
static void bounds() {
    for (int profile : {4,5}) {
        PsgBank b; b.prepare(profile, std::numeric_limits<double>::quiet_NaN());
        b.silence(-1); b.silence(4);
        b.voice(4,0,440.,15,2,10,true); b.voice(-1,1,440.,15,2,10,true);
        CHECK(b.sample()==0.f);
        for(double hz : {0.,-1.,1.e-300,1.e300,std::numeric_limits<double>::quiet_NaN()}) {
            for (int s=0;s<3;++s) b.voice(s,0,hz,99,999,-500,true);
            b.voice(3,2,hz,99,-2,99,true);
            for(int i=0;i<100;++i) CHECK(std::abs(b.sample())<=1.f);
        }
    }
}
int main() {
#if defined(CHIPCORE_AYUMI_ORACLE)
    ayOracle();
#endif
    ayRegisters(); snRegisters(); bounds(); sharedRegisters();
    for (int rate : {22050,44100,48000,96000,192000}) {
        CHECK(close(measured(4,0,rate,440.,0),2000000./(16.*284),.04));
        CHECK(close(measured(5,0,rate,440.,0),3579545./(32.*254),.04));
        CHECK(close(measured(5,1,rate,440.,0),3579545./(512.*15),.05));
        CHECK(close(measured(5,1,rate,440.,15),3579545./(32.*17*15),.05));
        for(int p : {4,5}) {
            multirate(p,rate);
            for(int lane=0;lane<3;++lane) events(p,lane,rate);
        }
    }
    std::puts("PASS: AY/SN register, divider, LFSR, envelope, mixer, event and multirate vectors");
}
