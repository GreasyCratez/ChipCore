// SPDX-License-Identifier: MIT
// A musical driver, not a second implementation of any chip. MIDI reserves a
// physical lane; macro ticks write its registers. A second chip exists only
// when Dual is explicitly selected. No SDK, UI or filesystem here.
#pragma once
#include "patch.h"
#include "console.h"
#include "psg.h"
#include "keygen.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace chipcore {
class Instrument {
    struct Key {
        int note=-1, row=0, ticks=0, decayTicks=0, lostLevel=0;
        int vel=127;
        bool released=false;
        double phase=0; // elapsed fraction of this voice's tick
        uint64_t age=0;
        uint32_t bendBits=0;
        int vibPhase=0, life=0, dir=1; // 0.2.0 driver state: vibrato, ramp-in, bounce
        float glide=0;                 // semitones still to slide (Glide DIP)
    };
    std::array<Key,8> keys{};
    std::array<unsigned,128> held{};
    std::array<float,kParamCount> p=programs[0].values;
    // Both instances of a selected architecture are prepared outside render.
    // Inactive chips consume storage but no DSP cycles.
    ConsoleBank console[4][2];
    PsgBank psg[2][2];
    KeygenBank keygen[2];
    KeygenBus bus;
    float hist2[8]{};
    int lastNote=-1;
    std::array<double,176> hz{}; // MIDI -24 .. 151
    double rate=44100,bpm=120,pitchFactor=1,tickInc=50./44100;
    float gain=.75f,smoothing=.004f,history[8]{};
    int hist=0,profile=0,lane=0,banks=1;
    bool prepared=false,dirty=false,pedal=false;
    uint64_t counter=0;
    uint32_t rng=0x9e3779b9u; // used exclusively by BENT
    static int limit(int x,int a,int b) { return x<a?a:x>b?b:x; }
    int pi(Index i) const {return static_cast<int>(p[i]);}
    bool bent() const {return p[Bend]!=0;}
    uint32_t random() {rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; return rng;}
    bool kg() const {return profile==6;}
    void bankReset(int b) {
        if(profile<4) console[profile][b].reset();
        else if(kg()) keygen[b].reset();
        else psg[profile-4][b].reset();
    }
    void mute(int i) {
        if(profile<4) console[profile][i/4].silence(i%4);
        else if(kg()) keygen[i/4].silence(i%4);
        else psg[profile-4][i/4].silence(i%4);
        keys[i]=Key{};
    }
    KeygenSettings kgSettings() const {
        KeygenSettings s;
        s.serial=pi(Serial); s.pwm=p[PwmDepth]; s.filter=p[FilterSweep]; s.sweepTicks=pi(SweepTime);
        s.keySync=p[DKeySync]!=0; s.corrupt=bent()?p[DataLine]:0.f; s.pins=pi(Pins);
        return s;
    }
    // Instrument/region settings, not CPU synchronisation. PAL and NTSC here
    // are intentionally nominal tracker clocks (50/60), not PPU frame rates.
    void setClock() {
        const double f=pi(Clock)==0?50.:pi(Clock)==1?60.:pi(Clock)==2?bpm*.4:100.;
        tickInc=f/rate*(bent()?1.-.0075*p[TickDrag]:1.);
    }
    bool eligible(int i) const {
        if(profile<4) return lane==0?i<2:i==lane+1;
        if(kg()) return i<4;
        if(profile==4) return i<3;
        return lane==0?i<3:i==3;
    }
    void drive(int i,bool trigger) {
        auto& k=keys[i];
        int row=k.row%pi(Length), level=pi(Level)-k.lostLevel;
        if(banks==2) level=(limit(level,0,15)*k.vel+63)/127;
        // The AY selects *either* R8..10 fixed volume *or* its envelope.
        // No independently variable VCA per channel in the single-chip patch.
        else if(profile==4 && lane==1) level=level>0?15:0;
        else if(p[DVelocity]!=0) level=(limit(level,0,15)*k.vel+63)/127; // Velocity DIP
        const uint32_t bits=k.bendBits;
        const int pin=pi(Pins);
        if(bent() && (bits&255u)<p[RowShort]*2.55f)
            row=(row^(1+pin))%pi(Length);
        int note=k.note+(pi(Run)?pi(static_cast<Index>(Step1+row)):0);
        double frequency=hz[limit(note+24,0,175)]*pitchFactor;
        // Tracker-style pitch effects, written to the chip once per tick (control rate).
        // At their defaults (no vibrato, no glide) the frequency is untouched.
        if(k.glide!=0.f || (p[Vibrato]>0 && k.life>0)) {
            const double ramp=std::min(1.,k.life/8.);
            const double vib=p[Vibrato]*.125*ramp*std::sin(k.vibPhase*(6.283185307179586/64.));
            frequency*=std::exp2((k.glide+vib)/12.);
        }
        if(bent()) {
            frequency*=1./(1.+p[ClockLift]*.03);
            if(level>0 && ((bits>>8)&255u)<p[DataLine]*2.55f)
                level&=~(pin==0?1:1<<(pin+1)); // ground D0 / D2 / D3; other bits remain intact
            if(((bits>>16)&255u)<p[GateTear]*2.30f) level=0;
        }
        level=limit(level,0,15);
        if(profile<4) console[profile][i/4].voice(i%4,lane,frequency,level,pi(Shape),pi(Noise),trigger);
        else if(kg()) {
            keygen[i/4].configure(kgSettings());
            keygen[i/4].voice(i%4,lane,frequency,level,pi(Shape),pi(Noise),trigger);
        }
        else psg[profile-4][i/4].voice(i%4,lane,frequency,level,pi(Shape),pi(Noise),trigger);
    }
    void sync() {
        if(profile!=pi(Chip)||lane!=pi(Lane)||banks!=1+pi(Stack)) {
            // Routing changes kill old voices, but a pedal or wheel event at the
            // very same MIDI offset still applies to the *new* chip.
            const auto pitch=pitchFactor;
            const auto sustainDown=pedal;
            profile=pi(Chip); lane=pi(Lane); banks=1+pi(Stack); reset();
            pitchFactor=pitch; pedal=sustainDown;
        }
        if(dirty) {
            for(int i=0;i<4*banks;++i) if(keys[i].note>=0) drive(i,false);
            dirty=false;
        }
    }
    void tick(int i) {
        auto& k=keys[i];
        bool rewrite=false;
        if(pi(Run) && ++k.ticks>=pi(Ticks)) {
            k.ticks=0; rewrite=true;
            const int n=pi(Length);
            if(p[DBounce]==0 || n<2) k.row=(k.row+1)%n;
            else { // Bounce DIP: 0 1 2 3 2 1 0 1 ...
                int r=k.row%n+k.dir;
                if(r>=n) {k.dir=-1; r=n-2;} else if(r<0) {k.dir=1; r=1;}
                k.row=r;
            }
        }
        if(k.life<1000000) ++k.life;
        if(p[Vibrato]>0) {k.vibPhase=(k.vibPhase+pi(VibSpeed))&63; rewrite=true;}
        if(k.glide!=0.f) { // portamento: half a semitone per tick
            k.glide=k.glide>0?std::max(0.f,k.glide-.5f):std::min(0.f,k.glide+.5f);
            rewrite=true;
        }
        if(kg()) keygen[i/4].advance(i%4);
        if(pi(Decay)>0 && ++k.decayTicks>=pi(Decay)) {
            k.decayTicks=0; ++k.lostLevel; rewrite=true;
            if(k.lostLevel>=pi(Level)) {mute(i); return;}
        }
        if(bent() && (p[GateTear]||p[DataLine]||p[RowShort])) {
            k.bendBits=random(); rewrite=true;
        }
        if(rewrite) drive(i,false);
    }
    float next() {
        float x=profile<4?console[profile][0].sample():psg[profile-4][0].sample();
        if(banks==2) {
            float y=profile<4?console[profile][1].sample():psg[profile-4][1].sample();
            x=(x+y)*.5f;
        }
        if(bent() && p[BusBleed]>0) {
            // Artistic output tap: inverted delayed data leaking onto the bus;
            // its delay is 1, 3 or 7 host samples, not a measured board model.
            int d=(1<<(pi(Pins)+1))-1;
            float a=p[BusBleed]*.0065f;
            float old=history[(hist+8-d)&7]; history[hist]=x; hist=(hist+1)&7;
            x=(x-a*old)/(1.f+a);
        }
        return x;
    }
    // KEYGEN: stereo channels, then the tick-locked echo and LED filter bus.
    void nextKeygen(float& l,float& r) {
        const bool wide=p[DWide]!=0;
        keygen[0].sample(l,r,wide);
        if(banks==2) {
            float a,b; keygen[1].sample(a,b,wide);
            l=(l+a)*.5f; r=(r+b)*.5f;
        }
        if(bent() && p[BusBleed]>0) {
            int d=(1<<(pi(Pins)+1))-1;
            float a=p[BusBleed]*.0065f;
            float ol=history[(hist+8-d)&7], orr=hist2[(hist+8-d)&7];
            history[hist]=l; hist2[hist]=r; hist=(hist+1)&7;
            l=(l-a*ol)/(1.f+a); r=(r-a*orr)/(1.f+a);
        }
        bus.process(l,r,p[Echo]*.01f,p[EchoTicks]/tickInc,p[DPong]!=0,p[DLed]!=0);
    }
public:
    void prepare(double sr) {
        rate=std::isfinite(sr)&&sr>=22050&&sr<=192000?sr:44100.;
        for(int i=0;i<176;++i) hz[i]=440.*std::exp2((i-24-69)/12.);
        for(int j=0;j<6;++j) for(int b=0;b<2;++b) {
            if(j<4) console[j][b].prepare(j,rate); else psg[j-4][b].prepare(j,rate);
        }
        for(auto& k:keygen) k.prepare(rate);
        bus.prepare(rate);
        smoothing=static_cast<float>(1.-std::exp(-1./(.004*rate)));
        prepared=true; profile=pi(Chip);lane=pi(Lane);banks=1+pi(Stack);
        reset();
    }
    void reset() {
        for(auto& k:keys) k=Key{};
        held.fill(0); counter=0; pedal=false; pitchFactor=1; rng=0x9e3779b9u;
        hist=0; for(auto& h:history) h=0; for(auto& h:hist2) h=0;
        lastNote=-1;
        if(prepared) {for(int b=0;b<banks;++b) bankReset(b); bus.reset();}
        gain=p[Volume]*.01f; dirty=false; setClock();
    }
    void tempo(double value) {
        if(std::isfinite(value) && value>=1 && value<=1000 && bpm!=value) {bpm=value;setClock();}
    }
    void setParam(int i,float v) {
        if(i<0||i>=kParamCount||!std::isfinite(v)) return;
        const auto& d=params[i]; v=std::clamp(v,d.min,d.max);
        if(d.steps) v=std::round(v);
        if(v==p[i]) return;
        p[i]=v;
        if(i==Bend || i==BusBleed) {for(auto& h:history) h=0; for(auto& h:hist2) h=0; hist=0;}
        if(i==Clock||i==TickDrag||i==Bend) setClock();
        if(i!=Volume && (i<ClockLift || i>Bend || bent() || i==Bend)) dirty=true;
    }
    void bendWheel(float bipolar) {
        if(!std::isfinite(bipolar)) return;
        pitchFactor=std::exp2(std::clamp(bipolar,-1.f,1.f)/6.);
        dirty=true;
    }
    void sustain(bool down) {
        pedal=down;
        if(!down) for(int i=0;i<4*banks;++i) if(keys[i].released) {
            if(kg() && lane==2) keys[i]=Key{}; else mute(i);
        }
    }
    void noteOn(int note,int velocity) {
        if(!prepared||note<0||note>127) return;
        if(velocity<=0) {noteOff(note);return;}
        sync();
        if(held[note]!=std::numeric_limits<unsigned>::max()) ++held[note];
        int best=-1;
        const bool mono=p[DMono]!=0, glide=p[DGlide]!=0;
        for(int i=0;i<4*banks;++i) {
            if(!eligible(i%4)) continue;
            if(mono) {best=i;break;} // Mono DIP: one tracker channel
            if(keys[i].note==note) {best=i;break;}
            if(best<0 || (keys[best].note>=0 && (keys[i].note<0||keys[i].age<keys[best].age))) best=i;
        }
        auto& k=keys[best];
        if(mono && glide && k.note>=0 && !(kg() && lane==2)) {
            // Legato: no retrigger, slide from where the channel is now.
            k.glide=std::clamp(float(k.note-note)+k.glide,-48.f,48.f);
            k.note=note; k.vel=limit(velocity,1,127); k.age=++counter; k.released=false;
            lastNote=note; drive(best,false);
            return;
        }
        const float from=glide && lastNote>=0 && !(kg() && lane==2)?float(lastNote-note):0.f;
        k=Key{}; k.note=note;k.vel=limit(velocity,1,127); k.age=++counter;
        k.glide=std::clamp(from,-48.f,48.f);
        if(bent()) k.bendBits=random();
        lastNote=note;
        drive(best,true);
    }
    void noteOff(int note) {
        if(note<0||note>127||!held[note]) return;
        if(--held[note]) return;
        for(int i=0;i<4*banks;++i) if(keys[i].note==note) {
            if(pedal) keys[i].released=true;
            else if(kg() && lane==2) keys[i]=Key{}; // KEYGEN drums are one-shots: let the tail ring
            else mute(i);
        }
    }
    int activeVoices() const {
        int n=0;for(auto& k:keys) n+=k.note>=0; return n;
    }
    void render(float* l,float* r,int n) {
        if(n<=0) return;
        if(prepared) sync();
        int pos=0;
        while(pos<n) {
            int span=n-pos;
            bool active=false;
            for(int i=0;i<4*banks;++i) if(keys[i].note>=0) {
                if(keys[i].phase>=1.-1e-10) {keys[i].phase=std::max(0.,keys[i].phase-1.);tick(i);}
                if(keys[i].note<0) continue;
                active=true;
                span=std::min(span,std::max(1,int(std::ceil((1.-keys[i].phase)/tickInc-1e-10))));
            }
            const float target=p[Volume]*.01f;
            for(int j=0;j<span;++j) {
                gain+=(target-gain)*smoothing;
                if(std::abs(target-gain)<1e-7f) gain=target;
                float x=0.f, y=0.f;
                if(kg()) nextKeygen(x,y); // runs while idle too: echo tails and drum tails ring on
                else if(active) y=x=next();
                x*=gain; y*=gain;
                if(l) l[pos+j]=x;
                if(r) r[pos+j]=y;
            }
            for(int i=0;i<4*banks;++i) if(keys[i].note>=0) keys[i].phase+=span*tickInc;
            pos+=span;
        }
    }
};
} // namespace chipcore
