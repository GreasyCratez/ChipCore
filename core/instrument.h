// SPDX-License-Identifier: MIT
// A musical driver, not a second implementation of any chip. MIDI reserves a
// physical lane; macro ticks write its registers. A second chip exists only
// when Dual is explicitly selected. No SDK, UI or filesystem here.
//
// 0.3.0 adds: four chips (2612 FM, 6581, Beeper, Block 25), the CHIP page
// registers (Chip A..H, meaning per chip, see chip_controls.h), the FX bus on
// every chip (fx.h) and the console-style arpeggiator (Arp Mode / Arp Order).
// Rule: with every 0.3.0 parameter at its default, the 0.2.0 chips render
// exactly as 0.2.0 did.
#pragma once
#include "patch.h"
#include "chip_controls.h"
#include "console.h"
#include "psg.h"
#include "keygen.h"
#include "fm.h"
#include "sid.h"
#include "beeper.h"
#include "block.h"
#include "fx.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace chipcore {
class Instrument {
    enum Profile { PAy = 4, PSn = 5, PKeygen = 6, PFm = 7, PSid = 8, PBeeper = 9, PBlock = 10 };
    struct Key {
        int note=-1, row=0, ticks=0, decayTicks=0, lostLevel=0;
        int vel=127;
        bool released=false;
        double phase=0; // elapsed fraction of this voice's tick
        uint64_t age=0;
        uint32_t bendBits=0;
        int vibPhase=0, life=0, dir=1; // 0.2.0 driver state: vibrato, ramp-in, bounce
        float glide=0;                 // semitones still to slide (Glide DIP)
        // 0.3.0
        int dutyStep=0, tremPhase=0;
        float drop=0;                  // PITCH DROP: semitones above the note, shrinking per tick
    };
    std::array<Key,8> keys{};
    std::array<unsigned,128> held{};
    std::array<float,kParamCount> p=programs[0].values;
    // Both instances of a selected architecture are prepared outside render.
    // Inactive chips consume storage but no DSP cycles.
    ConsoleBank console[4][2];
    PsgBank psg[2][2];
    KeygenBank keygen[2];
    FmBank fm[2];
    SidBank sid[2];
    BeeperBank beeper[2];
    BlockBank block[2];
    FxBus bus;
    float hist2[8]{};
    float trimL=1.f,trimR=1.f;      // KEYGEN pan trim of the current factory program (patch.h kPanTrim)
    bool trimStale=true;
    int lastNote=-1;
    std::array<double,176> hz{}; // MIDI -24 .. 151
    double rate=44100,bpm=120,pitchFactor=1,tickInc=50./44100,tickHz=50;
    float gain=.75f,smoothing=.004f,history[8]{};
    int hist=0,profile=0,lane=0,banks=1;
    bool prepared=false,dirty=false,pedal=false;
    bool regsTouched[2]{};          // console registers written since the last reset
    uint64_t counter=0;
    // Retrigger bridge: when a key that is still sounding is struck again, the chip's new
    // output may start somewhere else on the waveform. The first new sample is pinned to the
    // last one sent and the difference fades out over kBridge samples (~0.5 ms), so a hard
    // repeat is never a one-sample step. Chips also keep their own phase/envelope (see
    // keygen.h / fm.h / beeper.h / block.h voice()).
    static constexpr int kBridge=24;
    bool bridgePending=false;
    int bridgeLeft=0;
    float bridgeL=0,bridgeR=0,lastL=0,lastR=0;
    uint32_t rng=0x9e3779b9u;       // used exclusively by BENT
    uint32_t arpRng=0x6d2b79f5u;    // Arp Order: Random
    // Chord arpeggio: held notes in the order they were played.
    int chord[16]{}, chordCount=0, chordPos=0, chordDir=1, chordSlot=-1;
    unsigned chordReleased=0;       // bitmask over chord[]: let go while the pedal was down

    static int limit(int x,int a,int b) { return x<a?a:x>b?b:x; }
    int pi(Index i) const {return static_cast<int>(p[i]);}
    int reg(int k) const {return pi(static_cast<Index>(ChipA+k));}
    bool bent() const {return p[Bend]!=0;}
    uint32_t random() {rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; return rng;}
    uint32_t arpRandom() {arpRng^=arpRng<<13; arpRng^=arpRng>>17; arpRng^=arpRng<<5; return arpRng;}
    bool kg() const {return profile==PKeygen;}
    int family() const {return familyOf(profile);}
    bool chordMode() const {return pi(Run) && pi(ArpMode)>0;}
    bool oneShot() const {return lane==2 && profile>=PKeygen && profile!=PFm;} // drum hits ring on after key up
    void bankReset(int b) {
        switch(profile) {
            case PAy: case PSn: psg[profile-4][b].reset(); break;
            case PKeygen: keygen[b].reset(); break;
            case PFm: fm[b].reset(); break;
            case PSid: sid[b].reset(); break;
            case PBeeper: beeper[b].reset(); break;
            case PBlock: block[b].reset(); break;
            default: console[profile][b].reset();
        }
        regsTouched[b]=false;
    }
    void chipSilence(int i) {
        const int b=i/4, s=i%4;
        switch(profile) {
            case PAy: case PSn: psg[profile-4][b].silence(s); break;
            case PKeygen: keygen[b].silence(s); break;
            case PFm: fm[b].silence(s); break;
            case PSid: sid[b].silence(s); break;
            case PBeeper: beeper[b].silence(s); break;
            case PBlock: block[b].silence(s); break;
            default: console[profile][b].silence(s);
        }
    }
    void mute(int i) { chipSilence(i); keys[i]=Key{}; }
    bool tails() const { // chips whose sound outlives the key (releases, one-shot drums)
        for(int b=0;b<banks;++b) {
            if(profile==PFm && fm[b].busy()) return true;
            if(profile==PSid && sid[b].busy()) return true;
            if(profile==PBeeper && beeper[b].busy()) return true;
            if(profile==PBlock && block[b].busy()) return true;
        }
        return false;
    }
    KeygenSettings kgSettings() const {
        KeygenSettings s;
        s.serial=pi(Serial); s.pwm=p[PwmDepth]; s.filter=p[FilterSweep]; s.sweepTicks=pi(SweepTime);
        s.keySync=p[DKeySync]!=0; s.corrupt=bent()?p[DataLine]:0.f; s.pins=pi(Pins);
        s.unison=reg(4); s.bits=reg(5); s.listSpeed=reg(6); s.drumTune=reg(7);
        return s;
    }
    FxSettings fx() const {
        FxSettings f;
        f.echo=p[Echo]*.01f; f.delay=pi(EchoTicks)/tickInc; f.pong=p[DPong]!=0; f.led=p[DLed]!=0;
        f.feedback=p[EchoFeedback]>0?p[EchoFeedback]*.01f:-1.f; f.damp=p[EchoDamp]*.01f;
        f.crush=pi(Crush); f.downsample=pi(Downsample); f.cutoff=p[Cutoff]; f.reso=p[Resonance];
        return f;
    }
    // Instrument/region settings, not CPU synchronisation. PAL and NTSC here
    // are intentionally nominal tracker clocks (50/60), not PPU frame rates.
    void setClock() {
        static constexpr double fixed[6]={50.,60.,0.,100.,20.,10.};
        const int c=limit(pi(Clock),0,5);
        tickHz=c==2?bpm*.4:fixed[c];
        tickInc=tickHz/rate*(bent()?1.-.0075*p[TickDrag]:1.);
    }
    bool eligible(int i) const {
        if(profile<4) return lane==0?i<2:i==lane+1;
        if(profile==PSid) return i<3;
        if(profile>=PKeygen) return i<4;
        if(profile==PAy) return i<3;
        return lane==0?i<3:i==3;
    }
    // ---- CHIP page registers on the console chips (NES / Pocket). All zero: never written.
    void consoleRegisters(int i,bool trigger,int& level) {
        auto& cb=console[profile][i/4];
        const int slot=i%4, b=i/4;
        const bool any=reg(1)||reg(2)||reg(4)||reg(5);
        if(!any && !regsTouched[b]) return;
        regsTouched[b]=true;
        const bool nes=profile<2;
        const int env=reg(1), sweep=reg(2), rate=reg(3), length=reg(4), f=reg(5);
        if(slot!=2) {                       // hardware volume envelope
            if(env==0||env==8) cb.setEnvelope(slot,-1);
            else if(nes) cb.setEnvelope(slot,(env&7)*2-2);
            else {
                cb.setEnvelope(slot,env&7,env>8);
                if(env>8 && trigger) level=0;   // a swell starts from silence
            }
        }
        if(!trigger) return;
        // length counter: LENGTH, else a one-shot FADE / LINEAR needs the counter running.
        // (On the 2A03 the envelope LOOP flag and the length halt flag are the same bit.)
        if(nes) {
            int idx=-1;
            if(length) idx=ctl::nesLength[length];
            else if((slot!=2 && env>0 && env<8) || (slot==2 && f)) idx=1;
            cb.setLength(slot,idx);
            if(slot==2) cb.setTriangleLinear(ctl::nesLinear[f]);
        } else {
            const int units=ctl::gbLength[length];
            cb.setLength(slot,length?(slot==2?256:64)-units:-1);
            if(slot==2) cb.setCustomWave(f);
        }
        if(slot==0 || (nes && slot==1)) {   // pitch sweep (Pocket: channel 1 only)
            if(sweep==0||sweep==8) cb.setSweep(slot,-1,0,true);
            else {
                const bool up=sweep<8;
                const int shift=sweep&7;
                const int pace=nes?rate/2:std::max(1,rate/2);
                cb.setSweep(slot,pace,shift,nes?up:!up);
            }
        }
    }
    // ---- 0.4.0 macro lanes. A lane is 8 steps; step = life / Macro Speed ticks. Once holds step 8,
    // Loop n jumps back to step n. Returns -1 when the lane is off. life restarts with every note.
    int macroStep(const Key& k,int mode) const {
        if(mode<=0) return -1;
        const int pos=k.life/std::max(1,pi(MacroSpeed));
        if(pos<8) return pos;
        if(mode==1) return 7;
        const int start=mode-2;
        return start+(pos-8)%(8-start);
    }
    bool macrosOn() const { return pi(VolMode)>0 || pi(PitchMode)>0 || pi(ShapeMode)>0; }
    int macroSig(const Key& k) const {   // changes whenever any lane moves to a new step
        return (macroStep(k,pi(VolMode))+1) | ((macroStep(k,pi(PitchMode))+1)<<4) | ((macroStep(k,pi(ShapeMode))+1)<<8);
    }
    int shapeNow(const Key& k) const {
        const int s=macroStep(k,pi(ShapeMode));
        return s>=0 ? pi(static_cast<Index>(ShapeStep1+s)) : pi(Shape);
    }
    int dutyNow(const Key& k) const {
        if(pi(ShapeMode)>0) return shapeNow(k);
        const auto& seq=ctl::dutySeqs[limit(reg(0),0,15)];
        if(!seq.n) return pi(Shape);
        const int s=seq.hold?std::min(k.dutyStep,seq.n-1):k.dutyStep%seq.n;
        return seq.step[s];
    }
    void configureChip(int b) {
        switch(profile) {
            case PAy: psg[0][b].configureAy({reg(0),reg(1),reg(2),reg(3)}); break;
            case PKeygen: keygen[b].configure(kgSettings()); break;
            case PFm: fm[b].configure({reg(0),reg(1),reg(2),reg(3),reg(4),reg(5),reg(6),reg(7)}); break;
            case PSid: {
                SidSettings s{reg(0),reg(1),reg(2),reg(3),reg(4),reg(5),reg(6),reg(7)};
                s.tickHz=tickHz; sid[b].configure(s); break;
            }
            case PBeeper: { BeeperSettings s{reg(0),reg(1),reg(2),reg(3)}; s.tickHz=tickHz; beeper[b].configure(s); break; }
            case PBlock: block[b].configure({reg(0),reg(1),reg(2),reg(3)}); break;
            default: break;
        }
    }
    bool hasDrop() const { const int f=family(); return f<=FamSn || f==FamBeeper; }
    bool hasTremolo() const { return family()<=FamSn; }
    void drive(int i,bool trigger) {
        auto& k=keys[i];
        int row=k.row%pi(Length), level=pi(Level)-k.lostLevel;
        if(banks==2) level=(limit(level,0,15)*k.vel+63)/127;
        // The AY selects *either* R8..10 fixed volume *or* its envelope.
        // No independently variable VCA per channel in the single-chip patch.
        else if(profile==4 && lane==1) level=level>0?15:0;
        else if(p[DVelocity]!=0) level=(limit(level,0,15)*k.vel+63)/127; // Velocity DIP
        if(hasTremolo() && reg(7)>0) {      // TREMOLO: a triangle over 8 ticks
            const int ph=k.tremPhase&7, tri=ph<4?ph:8-ph;
            level-=((reg(7)+1)/2)*tri/4;
        }
        if(profile==PSn && reg(0)>0)        // SN ATTACK: software volume ramp
            level=level*std::min(k.life+1,reg(0)+1)/(reg(0)+1);
        const uint32_t bits=k.bendBits;
        const int pin=pi(Pins);
        if(bent() && (bits&255u)<p[RowShort]*2.55f)
            row=(row^(1+pin))%pi(Length);
        { const int vs=macroStep(k,pi(VolMode)); if(vs>=0) level=(level*pi(static_cast<Index>(VolStep1+vs))+7)/15; }
        const bool table=pi(Run) && !chordMode();
        int note=k.note+(table?pi(static_cast<Index>(Step1+row)):0);
        { const int ps=macroStep(k,pi(PitchMode)); if(ps>=0) note+=pi(static_cast<Index>(PitchStep1+ps)); }
        double frequency=hz[limit(note+24,0,175)]*pitchFactor;
        // Tracker-style pitch effects, written to the chip once per tick (control rate).
        // At their defaults (no vibrato, no glide) the frequency is untouched.
        if(k.glide!=0.f || (p[Vibrato]>0 && k.life>0) || k.drop>0.f) {
            const double ramp=std::min(1.,k.life/8.);
            const double vib=p[Vibrato]>0?p[Vibrato]*.125*ramp*std::sin(k.vibPhase*(6.283185307179586/64.)):0.;
            frequency*=std::exp2((k.glide+vib+k.drop)/12.);
        }
        if(bent()) {
            frequency*=1./(1.+p[ClockLift]*.03);
            if(level>0 && ((bits>>8)&255u)<p[DataLine]*2.55f)
                level&=~(pin==0?1:1<<(pin+1)); // ground D0 / D2 / D3; other bits remain intact
            if(((bits>>16)&255u)<p[GateTear]*2.30f) level=0;
        }
        level=limit(level,0,15);
        const int b=i/4, s=i%4;
        const int shapeV=shapeNow(k);
        switch(profile) {
            case PAy: case PSn:
                if(profile==PAy) configureChip(b);
                psg[profile-4][b].voice(s,lane,frequency,level,shapeV,pi(Noise),trigger); break;
            case PKeygen: configureChip(b); keygen[b].voice(s,lane,frequency,level,shapeV,pi(Noise),trigger); break;
            case PFm: configureChip(b); fm[b].voice(s,lane,frequency,level,shapeV,pi(Noise),trigger); break;
            case PSid: configureChip(b); sid[b].voice(s,lane,frequency,level,shapeV,pi(Noise),trigger); break;
            case PBeeper: configureChip(b); beeper[b].voice(s,lane,frequency,level,shapeV,pi(Noise),trigger); break;
            case PBlock: configureChip(b); block[b].voice(s,lane,frequency,level,shapeV,pi(Noise),trigger); break;
            default: {
                consoleRegisters(i,trigger,level);
                const int shape=(s<2 && lane==0)?dutyNow(k):shapeV;
                console[profile][b].voice(s,lane,frequency,level,shape,pi(Noise),trigger);
            }
        }
    }
    // Which factory program are the settings? Exact match on every parameter. Once the user
    // edits a knob there is no match and the last program's trim stays (a KEYGEN patch keeps
    // its centring); any other chip has none.
    void resolveTrim() {
        trimStale=false;
        float db=-1.f;
        for(int i=0;i<kProgramCount && db<0.f;++i) {
            bool same=true;
            for(int j=0;j<kParamCount && same;++j)   // host round trips are 0..1 floats: allow a hair
                same=std::fabs(programs[i].values[j]-p[j])<=1e-3f*(params[j].max-params[j].min)+1e-6f;
            if(same) db=kPanTrim[i];
        }
        if(db<0.f) {
            if(profile!=PKeygen) {trimL=trimR=1.f;}
            return;
        }
        const double gl=std::pow(10.,-db/40.), gr=std::pow(10.,db/40.);
        const double n=std::sqrt(1.36/(gl*gl+.36*gr*gr));  // a lone lead keeps its level
        trimL=float(gl*n); trimR=float(gr*n);
    }
    void sync() {
        if(trimStale) resolveTrim();
        if(profile!=pi(Chip)||lane!=pi(Lane)||banks!=1+pi(Stack)) {
            // Routing changes kill old voices, but a pedal or wheel event at the
            // very same MIDI offset still applies to the *new* chip.
            const auto pitch=pitchFactor;
            const auto sustainDown=pedal;
            profile=pi(Chip); lane=pi(Lane); banks=1+pi(Stack); reset();
            pitchFactor=pitch; pedal=sustainDown;
        }
        if(dirty) {
            for(int b=0;b<banks;++b) configureChip(b);
            for(int i=0;i<4*banks;++i) if(keys[i].note>=0) drive(i,false);
            dirty=false;
        }
    }
    // ---- Chord arpeggio: the held notes take turns on one channel, the way 3-channel
    // chips played chords (one note per tick group, no retrigger).
    int chordLength() const { return chordCount*(pi(ArpMode)>=1?pi(ArpMode):1); }
    int chordNote(int pos) const {
        // pos indexes the expanded list: notes in order (sorted for Up/Down/UpDown), then +12, +24.
        if(!chordCount) return -1;
        int order[16]; for(int j=0;j<chordCount;++j) order[j]=chord[j];
        if(pi(ArpOrder)!=3) std::sort(order,order+chordCount);
        const int oct=pos/chordCount, idx=pos%chordCount;
        return order[idx]+12*oct;
    }
    int chordStart() const {
        const int n=chordLength();
        return pi(ArpOrder)==1?n-1:0;
    }
    void chordStep(Key& k) {
        const int n=chordLength();
        if(n<=0) return;
        switch(pi(ArpOrder)) {
            case 1: chordPos=(chordPos-1+n)%n; break;
            case 2:
                if(n<2) chordPos=0;
                else { int q=chordPos+chordDir; if(q>=n){chordDir=-1;q=n-2;} else if(q<0){chordDir=1;q=1;} chordPos=q; }
                break;
            case 4: chordPos=int(arpRandom()%uint32_t(n)); break;
            default: chordPos=(chordPos+1)%n;
        }
        k.note=limit(chordNote(chordPos),0,127);
    }
    void chordAdd(int note) {
        for(int j=0;j<chordCount;++j) if(chord[j]==note) { chordReleased&=~(1u<<j); return; }
        if(chordCount<16) chord[chordCount++]=note;
    }
    void chordRemove(int note) {
        for(int j=0;j<chordCount;++j) if(chord[j]==note) {
            for(int m=j;m<chordCount-1;++m) chord[m]=chord[m+1];
            const unsigned low=chordReleased&((1u<<j)-1u), high=(chordReleased>>(j+1))<<j;
            chordReleased=low|high;
            --chordCount;
            break;
        }
        const int n=chordLength();
        if(n>0) chordPos%=n;
    }
    void chordClear() { chordCount=0; chordPos=0; chordDir=1; chordReleased=0; chordSlot=-1; }
    void tick(int i) {
        auto& k=keys[i];
        bool rewrite=false;
        if(pi(Run) && ++k.ticks>=pi(Ticks)) {
            k.ticks=0; rewrite=true;
            if(chordMode() && i==chordSlot) chordStep(k);
            else if(!chordMode()) {
                const int n=pi(Length);
                const int order=pi(ArpOrder);
                if(order==4 && n>1) k.row=int(arpRandom()%uint32_t(n));
                else if(order==1) k.row=(k.row%n-1+n)%n;
                else if((p[DBounce]==0 && order!=2) || n<2) k.row=(k.row+1)%n;
                else { // Bounce DIP / Up/Down: 0 1 2 3 2 1 0 1 ...
                    int r=k.row%n+k.dir;
                    if(r>=n) {k.dir=-1; r=n-2;} else if(r<0) {k.dir=1; r=1;}
                    k.row=r;
                }
            }
        }
        const int macroBefore=macrosOn()?macroSig(k):0;
        if(k.life<1000000) ++k.life;
        if(macrosOn() && macroSig(k)!=macroBefore) rewrite=true;
        if(p[Vibrato]>0) {k.vibPhase=(k.vibPhase+pi(VibSpeed))&63; rewrite=true;}
        if(k.glide!=0.f) { // portamento: half a semitone per tick
            k.glide=k.glide>0?std::max(0.f,k.glide-.5f):std::min(0.f,k.glide+.5f);
            rewrite=true;
        }
        if(k.drop>0.f) { k.drop=k.drop>.1f?k.drop*.55f:0.f; rewrite=true; }
        if(profile<4 && reg(0)>0) { ++k.dutyStep; rewrite=true; }
        if(hasTremolo() && reg(7)>0) { ++k.tremPhase; rewrite=true; }
        if(profile==PSn && reg(0)>0 && k.life<=reg(0)+1) rewrite=true;
        if(kg()) keygen[i/4].advance(i%4);
        if(pi(Decay)>0 && ++k.decayTicks>=pi(Decay)) {
            k.decayTicks=0; ++k.lostLevel; rewrite=true;
            if(k.lostLevel>=pi(Level)) {mute(i); if(i==chordSlot) chordSlot=-1; return;}
        }
        if(bent() && (p[GateTear]||p[DataLine]||p[RowShort])) {
            k.bendBits=random(); rewrite=true;
        }
        if(rewrite) drive(i,false);
    }
    float chipSample(int b) {
        switch(profile) {
            case PAy: case PSn: return psg[profile-4][b].sample();
            case PFm: return fm[b].sample();
            case PSid: return sid[b].sample();
            case PBeeper: return beeper[b].sample();
            case PBlock: return block[b].sample();
            default: return console[profile][b].sample();
        }
    }
    float next() {
        float x=chipSample(0);
        if(banks==2) {
            float y=chipSample(1);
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
    void nextKeygen(float& l,float& r,const FxSettings& f) {
        const bool wide=p[DWide]!=0;
        keygen[0].sample(l,r,wide);
        if(banks==2) {
            float a,b; keygen[1].sample(a,b,wide);
            l=(l+a)*.5f; r=(r+b)*.5f;
        }
        if(wide) {l*=trimL; r*=trimR;}
        if(bent() && p[BusBleed]>0) {
            int d=(1<<(pi(Pins)+1))-1;
            float a=p[BusBleed]*.0065f;
            float ol=history[(hist+8-d)&7], orr=hist2[(hist+8-d)&7];
            history[hist]=l; hist2[hist]=r; hist=(hist+1)&7;
            l=(l-a*ol)/(1.f+a); r=(r-a*orr)/(1.f+a);
        }
        bus.process(l,r,f);
    }
    int claim(int note,bool mono) {
        int best=-1;
        for(int i=0;i<4*banks;++i) {
            if(!eligible(i%4)) continue;
            if(mono) {best=i;break;} // Mono DIP: one tracker channel
            if(keys[i].note==note) {best=i;break;}
            if(best<0 || (keys[best].note>=0 && (keys[i].note<0||keys[i].age<keys[best].age))) best=i;
        }
        return best;
    }
    void start(int best,int note,int velocity,float from) {
        auto& k=keys[best];
        if(k.note>=0) bridgePending=true;   // struck while still sounding: bridge the output
        k=Key{}; k.note=note;k.vel=limit(velocity,1,127); k.age=++counter;
        k.glide=std::clamp(from,-48.f,48.f);
        if(hasDrop() && reg(6)>0) k.drop=2.f*reg(6);
        if(bent()) k.bendBits=random();
        drive(best,true);
    }
    void release(int i) {
        if(oneShot()) keys[i]=Key{};       // drums are one-shots: let the tail ring
        else mute(i);
    }
public:
    // What the screen's moving lights show: the steps the newest sounding note is on, 1-based, 0 = dark.
    // Read only: nothing here touches the sound.
    struct Lights { int arp=0,vol=0,pitch=0,shape=0; };
    Lights lights() const {
        int best=-1;
        for(int i=0;i<4*banks;++i)
            if(keys[i].note>=0 && (best<0||keys[i].age>keys[best].age)) best=i;
        Lights out;
        if(best<0) return out;
        const Key& k=keys[best];
        if(pi(Run)) out.arp=chordMode()?(best==chordSlot?chordPos%4+1:0):k.row%std::max(1,pi(Length))+1;
        out.vol=macroStep(k,pi(VolMode))+1;
        out.pitch=macroStep(k,pi(PitchMode))+1;
        out.shape=macroStep(k,pi(ShapeMode))+1;
        return out;
    }
    void prepare(double sr) {
        rate=std::isfinite(sr)&&sr>=22050&&sr<=192000?sr:44100.;
        for(int i=0;i<176;++i) hz[i]=440.*std::exp2((i-24-69)/12.);
        for(int j=0;j<6;++j) for(int b=0;b<2;++b) {
            if(j<4) console[j][b].prepare(j,rate); else psg[j-4][b].prepare(j,rate);
        }
        for(auto& k:keygen) k.prepare(rate);
        for(auto& c:fm) c.prepare(rate);
        for(auto& c:sid) c.prepare(rate);
        for(auto& c:beeper) c.prepare(rate);
        for(auto& c:block) c.prepare(rate);
        bus.prepare(rate);
        smoothing=static_cast<float>(1.-std::exp(-1./(.004*rate)));
        prepared=true; profile=pi(Chip);lane=pi(Lane);banks=1+pi(Stack);
        reset();
    }
    void reset() {
        for(auto& k:keys) k=Key{};
        bridgePending=false; bridgeLeft=0; lastL=lastR=0;
        held.fill(0); counter=0; pedal=false; pitchFactor=1; rng=0x9e3779b9u; arpRng=0x6d2b79f5u;
        hist=0; for(auto& h:history) h=0; for(auto& h:hist2) h=0;
        lastNote=-1; chordClear();
        setClock();
        if(prepared) {for(int b=0;b<banks;++b) {bankReset(b); configureChip(b);} bus.reset();}
        gain=p[Volume]*.01f; dirty=false;
    }
    void tempo(double value) {
        if(std::isfinite(value) && value>=1 && value<=1000 && bpm!=value) {
            bpm=value;setClock();
            if(profile==PSid||profile==PBeeper) dirty=true; // their own replay clocks follow Host x24
        }
    }
    void setParam(int i,float v) {
        if(i<0||i>=kParamCount||!std::isfinite(v)) return;
        const auto& d=params[i]; v=std::clamp(v,d.min,d.max);
        if(d.steps) v=std::round(v);
        if(v==p[i]) return;
        p[i]=v; trimStale=true;
        if(i==Bend || i==BusBleed) {for(auto& h:history) h=0; for(auto& h:hist2) h=0; hist=0;}
        if(i==Clock||i==TickDrag||i==Bend) setClock();
        if(i==ArpMode || (i==Run && chordCount)) { // switching arp style: start the chord afresh
            for(int k=0;k<8;++k) if(keys[k].note>=0) mute(k);
            chordClear();
        }
        if(i>=EchoFeedback && i<=Resonance) return;   // bus only, read per sample
        if(i!=Volume && (i<ClockLift || i>Bend || bent() || i==Bend)) dirty=true;
    }
    void bendWheel(float bipolar) {
        if(!std::isfinite(bipolar)) return;
        pitchFactor=std::exp2(std::clamp(bipolar,-1.f,1.f)/6.);
        dirty=true;
    }
    void sustain(bool down) {
        pedal=down;
        if(down) return;
        if(chordMode()) {
            for(int j=chordCount-1;j>=0;--j) if(chordReleased&(1u<<j)) chordRemove(chord[j]);
            chordReleased=0;
            if(!chordCount && chordSlot>=0) { release(chordSlot); chordSlot=-1; }
            return;
        }
        for(int i=0;i<4*banks;++i) if(keys[i].released) release(i);
    }
    void noteOn(int note,int velocity) {
        if(!prepared||note<0||note>127) return;
        if(velocity<=0) {noteOff(note);return;}
        sync();
        if(held[note]!=std::numeric_limits<unsigned>::max()) ++held[note];
        if(chordMode()) {
            chordAdd(note);
            if(chordSlot>=0 && keys[chordSlot].note>=0) return;   // joins the running chord
            chordSlot=claim(note,true);
            chordPos=chordStart(); chordDir=1;
            start(chordSlot,limit(chordNote(chordPos),0,127),velocity,0.f);
            lastNote=note;
            return;
        }
        const bool mono=p[DMono]!=0, glide=p[DGlide]!=0;
        int best=claim(note,mono);
        auto& k=keys[best];
        if(mono && glide && k.note>=0 && !oneShot()) {
            // Legato: no retrigger, slide from where the channel is now.
            k.glide=std::clamp(float(k.note-note)+k.glide,-48.f,48.f);
            k.note=note; k.vel=limit(velocity,1,127); k.age=++counter; k.released=false;
            lastNote=note; drive(best,false);
            return;
        }
        const float from=glide && lastNote>=0 && !oneShot()?float(lastNote-note):0.f;
        lastNote=note;
        start(best,note,velocity,from);
    }
    void noteOff(int note) {
        if(note<0||note>127||!held[note]) return;
        if(--held[note]) return;
        if(chordMode()) {
            if(pedal) {
                for(int j=0;j<chordCount;++j) if(chord[j]==note) chordReleased|=1u<<j;
                return;
            }
            chordRemove(note);
            if(!chordCount && chordSlot>=0) { release(chordSlot); chordSlot=-1; }
            return;
        }
        for(int i=0;i<4*banks;++i) if(keys[i].note==note) {
            if(pedal) keys[i].released=true;
            else release(i);
        }
    }
    int activeVoices() const {
        int n=0;for(auto& k:keys) n+=k.note>=0; return n;
    }
    void render(float* l,float* r,int n) {
        if(n<=0) return;
        if(prepared) sync();
        const FxSettings f=fx();
        const bool fxOn=f.any();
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
            if(!active && profile>=PFm) active=tails();
            const float target=p[Volume]*.01f;
            for(int j=0;j<span;++j) {
                gain+=(target-gain)*smoothing;
                if(std::abs(target-gain)<1e-7f) gain=target;
                float x=0.f, y=0.f;
                if(kg()) nextKeygen(x,y,f); // runs while idle too: echo tails and drum tails ring on
                else {
                    if(active) y=x=next();
                    if(fxOn) bus.process(x,y,f);
                }
                x*=gain; y*=gain;
                if(bridgePending) {bridgePending=false; bridgeL=lastL-x; bridgeR=lastR-y; bridgeLeft=kBridge;}
                if(bridgeLeft>0) {
                    const float w=float(bridgeLeft--)/kBridge;
                    x+=bridgeL*w; y+=bridgeR*w;
                }
                lastL=x; lastR=y;
                if(l) l[pos+j]=x;
                if(r) r[pos+j]=y;
            }
            for(int i=0;i<4*banks;++i) if(keys[i].note>=0) keys[i].phase+=span*tickInc;
            pos+=span;
        }
    }
};
} // namespace chipcore
