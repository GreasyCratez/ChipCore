// SPDX-License-Identifier: MIT
#include "../core/instrument.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>
using namespace chipcore;
namespace {
int checks;
void check(bool v,const char* what) {
    if(!v){std::fprintf(stderr,"FAIL: %s\n",what);std::exit(1);} ++checks;
}
auto make(int profile=0,int lane=0,double sr=44100) {
    auto i=std::make_unique<Instrument>();
    i->setParam(Chip,float(profile)); i->setParam(Lane,float(lane)); i->prepare(sr); return i;
}
std::vector<float> lastRight;
auto render(Instrument& i,int n,int block=128,bool mono=true) {
    std::vector<float> l(n),r(n);
    for(int p=0;p<n;p+=block) i.render(l.data()+p,r.data()+p,std::min(block,n-p));
    if(mono) check(l==r,"mono hardware image to both pins");
    for(float v:r) if(!std::isfinite(v)||std::abs(v)>1.00001f) check(false,"finite right channel");
    lastRight=r;
    for(float v:l) if(!std::isfinite(v)||std::abs(v)>1.00001f) check(false,"finite audio/headroom");
    return l;
}
float range(const std::vector<float>& x) {
    auto mm=std::minmax_element(x.begin(),x.end());return *mm.second-*mm.first;
}
void limits() {
    for(int p=0;p<kChipCount;++p) for(int lane=0;lane<3;++lane) for(int dual=0;dual<2;++dual) {
        int per=p==8?3:p>=6?4:p<4?(lane==0?2:1):p==4||lane==0?3:1;
        const bool mono=p!=6, oneShot=(p>=6&&p!=7&&lane==2), tail=p>=7;
        auto i=make(p,lane); i->setParam(Stack,float(dual));
        for(int k=0;k<12;++k) i->noteOn(50+k,120);
        check(i->activeVoices()==per*(dual+1),"physical lane cap, including explicit chip stacking");
        check(range(render(*i,4410,128,mono))>.0005f,"every profile and lane makes changing audio");
        i->noteOff(50);
        check(i->activeVoices()==per*(dual+1),"stale off cannot release a stolen lane");
        i->sustain(true);
        for(int k=1;k<12;++k) i->noteOff(50+k);
        check(i->activeVoices()==per*(dual+1),"pedal retains released voices");
        i->sustain(false); check(i->activeVoices()==0,"pedal up releases voices");
        if(!oneShot && !tail) check(range(render(*i,256,128,mono))==0,"no post-gate noise");
        if(tail) { render(*i,44100*3,512,mono); check(range(render(*i,256,128,mono))<1e-3f,"releases end"); }
        i->noteOn(64,100);i->noteOn(64,100);i->noteOff(64);
        check(i->activeVoices()==1,"overlapping identical note is not ended early");
        i->noteOn(64,0);check(i->activeVoices()==0,"zero-velocity off balances key count");
    }
}
void bypass() {
    for(int profile=0;profile<kChipCount;++profile) {
        auto clean=make(profile), mod=make(profile);
        clean->setParam(Run,1);mod->setParam(Run,1);
        for(int j=ClockLift;j<=Pins;++j) mod->setParam(j,params[j].max);
        clean->noteOn(60,121);mod->noteOn(60,121);
        auto a=render(*clean,22050,32,profile!=6), b=render(*mod,22050,193,profile!=6);
        check(std::memcmp(a.data(),b.data(),a.size()*sizeof(float))==0,
              "all bend controls defeated and block partition bit-identical");
    }
    for(int knob=ClockLift;knob<=BusBleed;++knob) {
        auto clean=make(), mod=make();
        for(auto* i:{clean.get(),mod.get()}) {i->setParam(Run,1);i->setParam(Bend,1);}
        mod->setParam(knob,90);clean->noteOn(67,100);mod->noteOn(67,100);
        check(render(*clean,30000)!=render(*mod,30000),params[knob].name);
    }
}
void macroTiming() {
    for(int sr:{22050,44100,48000,96000,192000}) for(int clk=0;clk<4;++clk) {
        auto a=make(0,0,sr), b=make(0,0,sr);
        double freq[]={50,60,137.*.4,100};
        const int boundary=int(std::ceil(3.*sr/freq[clk]-1e-10));
        for(auto* i:{a.get(),b.get()}) {
            i->tempo(137);i->setParam(Clock,float(clk));i->setParam(Ticks,3);i->setParam(Run,1);
            i->setParam(Step1,0);i->setParam(Step2,12);
        }
        a->setParam(Length,2);b->setParam(Length,1);
        a->noteOn(59,127);b->noteOn(59,127);
        check(render(*a,boundary,96)==render(*b,boundary,37),"first macro write not early");
        b->setParam(Step1,12); // independent scheduled register change as reference
        check(render(*a,250,33)==render(*b,250,128),"first macro write at expected sample");
    }
}
void library() {
    auto quiet=make(4,1), loud=make(4,1);
    quiet->setParam(Level,1);loud->setParam(Level,15);
    quiet->noteOn(69,127);loud->noteOn(69,127);
    check(render(*quiet,4000)==render(*loud,4000),"single AY envelope owns channel amplitude");
    for(const auto& program:programs) {
        auto i=make();
        for(int j=0;j<kParamCount;++j) {
            const float v=program.values[j];check(v>=params[j].min&&v<=params[j].max,"program in range");
            i->setParam(j,v);
        }
        const bool mono=program.values[Chip]!=6 && !(program.values[Echo]>0 && program.values[DPong]>0);
        i->noteOn(57,110);
        auto a=render(*i,16000,129,mono);
        check(range(a)>.0005f,program.name);
        i->reset();i->noteOn(57,110);
        check(a==render(*i,16000,127,mono),"preset restart deterministic across host block sizes");
    }
    auto i=make(); i->noteOn(-1,127);i->noteOn(128,127);
    check(!i->activeVoices(),"out-of-range MIDI ignored");
    i->setParam(Chip,NAN);i->setParam(-2,INFINITY);i->tempo(NAN);i->bendWheel(NAN);
    i->prepare(NAN);i->noteOn(60,127);check(range(render(*i,1024))>.001f,"invalid numbers are contained");
}
}
// Zero-crossing pitch estimate (rising edges).
double pitchOf(const std::vector<float>& x,double sr,int skip) {
    int first=-1,last=-1,count=0;
    for(int j=skip+1;j<int(x.size());++j) if(x[j-1]<0.f && x[j]>=0.f) {
        if(first<0) first=j; last=j; ++count;
    }
    return count>1?(count-1)*sr/double(last-first):0.;
}
void keygen() {
    // 1. Pitch: the table reader is in tune at the notes a lead plays.
    for(int note:{45,57,69,81,93}) for(int shape:{1,2}) {
        auto i=make(6); i->setParam(Shape,float(shape)); i->setParam(PwmDepth,0); i->setParam(FilterSweep,0);
        i->setParam(DWide,0); i->noteOn(note,127);
        auto a=render(*i,44100,128);
        const double want=440.*std::exp2((note-69)/12.), got=pitchOf(a,44100,2000);
        check(std::abs(got/want-1.)<.006,"KEYGEN pitch within 10 cents");
    }
    // 2. Keygen-only controls never touch the six console / PSG chips.
    for(int profile=0;profile<6;++profile) {
        auto a=make(profile), b=make(profile);
        for(auto* i:{a.get(),b.get()}) {i->setParam(Run,1);i->setParam(Length,3);}
        // (0.3.0: Echo and LED Filter moved to the FX bus of every chip.)
        const Index only[]={Serial,PwmDepth,FilterSweep,SweepTime,EchoTicks,DKeySync,DWide,DPong};
        for(Index j:only) b->setParam(j,params[j].max==1?1-params[j].def:params[j].max*.7f);
        a->noteOn(62,100);b->noteOn(62,100);
        check(render(*a,20000,64)==render(*b,20000,111),"keygen controls leave other chips bit-identical");
    }
    // 3. Serial: deterministic, and different serials make different attacks.
    auto serial=[&](int s) {
        auto i=make(6); i->setParam(Serial,float(s)); i->setParam(Shape,1); i->noteOn(64,127);
        return render(*i,6000,128,false);
    };
    check(serial(23)==serial(23),"same serial, same performance list");
    check(serial(23)!=serial(0) && serial(23)!=serial(140),"serials differ from each other and from off");
    // 4. Stereo: L R R L. Wide folds to the centre when off.
    {
        auto w=make(6), c=make(6); c->setParam(DWide,0);
        w->noteOn(60,127); c->noteOn(60,127);
        auto l=render(*w,4000,128,false); check(l!=lastRight,"Wide: one channel sits left");
        render(*c,4000,128,true);
    }
    // 5. Echo rings after the key is released; without echo the bus is silent.
    for(float e:{0.f,60.f}) {
        auto i=make(6); i->setParam(Echo,e); i->setParam(EchoTicks,4);
        i->noteOn(60,127); render(*i,4410,128,false); i->noteOff(60);
        auto tail=render(*i,8820,128,false);
        if(e==0) check(range(tail)==0,"no echo, no tail");
        else check(range(tail)>.01f,"echo tail after note-off");
    }
    // 6. Drums are one-shots: releasing the key keeps the tail.
    {
        auto i=make(6,2); i->setParam(Shape,0); i->noteOn(48,127);
        render(*i,64,64,false); i->noteOff(48);
        check(range(render(*i,2000,128,false))>.01f && i->activeVoices()==0,"kick rings after a short pad hit");
    }
    // 7. BENT Data Line corrupts KEYGEN wave RAM only while Bend is up.
    {
        auto a=make(6), b=make(6);
        for(auto* i:{a.get(),b.get()}) {i->setParam(Bend,1);i->setParam(Shape,1);}
        b->setParam(DataLine,100); b->setParam(Pins,2);
        a->noteOn(60,127); b->noteOn(60,127);
        check(render(*a,20000,128,false)!=render(*b,20000,128,false),"bad data line audible on KEYGEN");
    }
}
void driver() {
    // Vibrato and glide move the pitch; at zero they are absent (covered by the bit-identity tests).
    for(int profile:{0,2,4,6}) {
        auto a=make(profile), b=make(profile);
        b->setParam(Vibrato,8);
        a->noteOn(64,100); b->noteOn(64,100);
        check(render(*a,22050,128,profile<6)!=render(*b,22050,128,profile<6),"vibrato audible");
    }
    {   // Mono: one channel, whatever is played. Mono + Glide: legato, no retrigger.
        auto i=make(0); i->setParam(DMono,1); i->setParam(DGlide,1);
        i->noteOn(60,100); i->noteOn(64,100); i->noteOn(67,100);
        check(i->activeVoices()==1,"Mono DIP keeps one channel");
        i->noteOff(60); i->noteOff(64); check(i->activeVoices()==1,"old legato keys do not end the slide");
        i->noteOff(67); check(i->activeVoices()==0,"last key ends it");
    }
    {   // Bounce: 0 1 2 3 2 1 differs from 0 1 2 3 0 1 once the pattern turns.
        auto a=make(2), b=make(2);
        for(auto* i:{a.get(),b.get()}) {
            i->setParam(Run,1);i->setParam(Ticks,1);i->setParam(Length,4);
            i->setParam(Step1,0);i->setParam(Step2,5);i->setParam(Step3,9);i->setParam(Step4,14);
        }
        b->setParam(DBounce,1);
        a->noteOn(60,100); b->noteOn(60,100);
        auto x=render(*a,int(44100*.07)), y=render(*b,int(44100*.07));
        check(x==y,"Bounce identical until the turn");
        check(render(*a,8000)!=render(*b,8000),"Bounce changes the order after the turn");
    }
    {   // Velocity DIP scales a single chip's level.
        auto a=make(0), b=make(0); b->setParam(DVelocity,1);
        a->noteOn(60,30); b->noteOn(60,30);
        check(range(render(*b,8000))<range(render(*a,8000)),"Velocity DIP softens a soft hit");
    }
}
void v030() {
    // 1. Chord arpeggio: held notes share ONE channel and take turns; key-up ends it.
    {
        auto i=make(0); i->setParam(Run,1); i->setParam(ArpMode,1); i->setParam(Ticks,1);
        i->noteOn(60,100); i->noteOn(64,100); i->noteOn(67,100);
        check(i->activeVoices()==1,"chord arp plays on one channel");
        auto a=render(*i,8000);
        auto j=make(0); j->noteOn(60,100);
        check(a!=render(*j,8000),"chord arp moves between the held notes");
        i->noteOff(64); check(i->activeVoices()==1,"chord continues with the notes still held");
        i->noteOff(60); i->noteOff(67); check(i->activeVoices()==0,"last key ends the chord");
        i->sustain(true); i->noteOn(48,100); i->noteOff(48); check(i->activeVoices()==1,"pedal holds the chord");
        i->sustain(false); check(i->activeVoices()==0,"pedal up ends it");
    }
    for(int order=0;order<5;++order) {         // every order runs and differs from plain Up (except Played)
        auto a=make(2), b=make(2);
        for(auto* i:{a.get(),b.get()}) {i->setParam(Run,1);i->setParam(ArpMode,2);i->setParam(Ticks,1);}
        b->setParam(ArpOrder,float(order));
        for(auto* i:{a.get(),b.get()}) {i->noteOn(64,100);i->noteOn(60,100);i->noteOn(67,100);}
        auto x=render(*a,12000), y=render(*b,12000);
        check(range(y)>.001f,"arp order sounds");
        if(order==1||order==2||order==4) check(x!=y,"arp order changes the sequence");
    }
    // 2. New chips are in tune where the waveform allows a zero-crossing count.
    for(int note:{57,69,81}) {
        auto s=make(8); s->setParam(Shape,0); s->noteOn(note,127);   // 6581 triangle
        auto b=make(9); b->setParam(Shape,0); b->noteOn(note,127);   // beeper square
        const double want=440.*std::exp2((note-69)/12.);
        check(std::abs(pitchOf(render(*s,44100,128),44100,2000)/want-1.)<.006,"6581 in tune");
        check(std::abs(pitchOf(render(*b,44100,128),44100,2000)/want-1.)<.006,"Beeper in tune");
    }
    // 3. Every wired CHIP register on every chip changes the sound on some lane, and reads as text.
    for(int chip=0;chip<kChipCount;++chip) for(int slot=0;slot<8;++slot) {
        const int fam=familyOf(chip);
        char text[32];
        if(!macroLabels[fam][slot].name) { check(!macroText(chip,slot,9,text,32),"unwired register"); continue; }
        check(macroText(chip,slot,9,text,32) && text[0],"register value text");
        bool heard=false;
        for(int lane=0;lane<3 && !heard;++lane) {
            auto a=make(chip,lane), b=make(chip,lane);
            for(auto* i:{a.get(),b.get()}) {
                if(fam==FamSid && slot==3) i->setParam(ChipC,6);          // resonance needs the filter
                if(fam==FamSid && slot==5) i->setParam(ChipG,8);          // decay needs a sustain below full
                if((fam==FamNes||fam==FamPocket) && slot==3) i->setParam(ChipC,11); // rate needs a sweep (down: no overflow)
                if(fam==FamAy && slot==3) i->setParam(Lane,1);
                if(fam==FamKeygen) i->setParam(Serial,23);
            }
            b->setParam(ChipA+slot,9);
            for(auto* i:{a.get(),b.get()}) {i->noteOn(45,110);i->noteOn(64,110);i->noteOn(81,110);}
            auto x=render(*a,24000,128,chip!=6), y=render(*b,24000,128,chip!=6);
            for(auto* i:{a.get(),b.get()}) {i->noteOff(45);i->noteOff(64);i->noteOff(81);}
            heard=x!=y || render(*a,22050,128,chip!=6)!=render(*b,22050,128,chip!=6);
        }
        if(!heard) std::fprintf(stderr,"silent register: chip %d slot %d (%s)\n",chip,slot,macroLabels[fam][slot].name);
        check(heard,"CHIP register audible");
    }
    // 4. The FX bus works on a console chip, and its echo rings after key-up.
    {
        auto i=make(0); i->setParam(Echo,60); i->setParam(DPong,0);
        i->noteOn(60,127); render(*i,4410); i->noteOff(60);
        check(range(render(*i,8820))>.01f,"echo tail on 2A03");
        for(Index j:{Crush,Downsample,Cutoff}) {
            auto a=make(0), b=make(0); b->setParam(j,j==Cutoff?30.f:10.f);
            a->noteOn(60,127); b->noteOn(60,127);
            check(render(*a,8000)!=render(*b,8000),params[j].name);
        }
    }
}
int main() {
    limits();bypass();macroTiming();library();keygen();driver();v030();
    std::printf("PASS: %d instrument assertions (all %d chips)\n",checks,kChipCount);
}
