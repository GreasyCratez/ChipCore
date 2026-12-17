// SPDX-License-Identifier: MIT
// 0.4.0 macro lanes: volume, pitch and shape lanes of 8 steps, played per note.
#include "../core/instrument.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
using namespace chipcore;
namespace {
int checks;
void check(bool v,const char* what) {
    if(!v){std::fprintf(stderr,"FAIL: %s\n",what);std::exit(1);} ++checks;
}
auto make(int chip,int lane=0) {
    auto i=std::make_unique<Instrument>();
    i->setParam(Chip,float(chip)); i->setParam(Lane,float(lane)); i->prepare(44100); return i;
}
std::vector<float> render(Instrument& i,int n) {
    std::vector<float> l(n),r(n);
    for(int p=0;p<n;p+=128) i.render(l.data()+p,r.data()+p,std::min(128,n-p));
    for(float v:l) if(!std::isfinite(v)||std::abs(v)>1.00001f) check(false,"finite, bounded audio");
    for(float v:r) if(!std::isfinite(v)||std::abs(v)>1.00001f) check(false,"finite, bounded audio (right)");
    return l;
}
// RMS of the middle of macro step n (speed ticks per step at the 50 Hz replay clock)
double stepRms(const std::vector<float>& x,int n,int speed) {
    const double span=speed*44100./50.;
    const int a=int((n+.25)*span), b=int((n+.85)*span);
    double s=0; for(int k=a;k<b;++k) s+=double(x[k])*x[k];
    return std::sqrt(s/(b-a));
}
double stepHz(const std::vector<float>& x,int n,int speed) {
    const double span=speed*44100./50.;
    const int a=int((n+.25)*span), b=int((n+.85)*span);
    double m=0; for(int k=a;k<b;++k) m+=x[k]; m/=(b-a);
    int cross=0; for(int k=a+1;k<b;++k) if((x[k-1]-m<0)!=(x[k]-m<0)) ++cross;
    return cross/2.0/((b-a)/44100.);
}
void offIsStock() {
    // Every chip and lane: with all three modes Off the step values change nothing, bit for bit.
    for(int chip=0;chip<kChipCount;++chip) for(int lane=0;lane<3;++lane) {
        auto a=make(chip,lane), b=make(chip,lane);
        for(int k=0;k<8;++k) {
            b->setParam(VolStep1+k,float(k*2%16)); b->setParam(PitchStep1+k,float(k*5-17)); b->setParam(ShapeStep1+k,float(k%4));
        }
        b->setParam(MacroSpeed,1);
        a->noteOn(57,110); b->noteOn(57,110); a->noteOn(64,110); b->noteOn(64,110);
        check(render(*a,22050)==render(*b,22050),"macro lanes Off leave the sound untouched");
    }
}
void volumeLane() {
    for(int chip : {0,2,4,5}) {
        auto i=make(chip); i->setParam(Level,15);
        i->setParam(VolMode,1); i->setParam(MacroSpeed,5);
        const int v[8]={0,15,8,0,15,4,0,15};
        for(int k=0;k<8;++k) i->setParam(VolStep1+k,float(v[k]));
        i->noteOn(57,127);
        auto x=render(*i,44100*2);
        double full=stepRms(x,7,5);       // last step (15), held by Once
        check(full>.005,"volume lane: a full step sounds");
        for(int k=0;k<8;++k) {
            const double r=stepRms(x,k,5);
            if(v[k]==0) check(r<full*.02,"volume lane: a zero step is silent");
            else if(v[k]==15) check(r>full*.8&&r<full*1.25,"volume lane: step 15 is the full level");
            else check(r>full*.05&&r<full*.95,"volume lane: a middle step is between silence and full");
        }
        check(stepRms(x,12,5)>full*.8,"volume lane: Once holds the last step");
    }
}
void loopMode() {
    auto i=make(0); i->setParam(Level,15);
    i->setParam(VolMode,2+2);          // Loop 3
    i->setParam(MacroSpeed,2);
    const int v[8]={15,15,15,0,15,0,0,0};
    for(int k=0;k<8;++k) i->setParam(VolStep1+k,float(v[k]));
    i->noteOn(57,127);
    auto x=render(*i,44100*2);
    // steps 3..8 repeat: positions 8,9,10,... map to 2,3,4,5,6,7,2,3,...
    const int expect[]={15,0,15,0,0,0,15,0};  // pos 8..15 → steps 3,4,5,6,7,8,3,4 (1-based)
    (void)expect;
    for(int pos=8;pos<30;++pos) {
        const int step=2+(pos-8)%6;
        const bool loud=v[step]>0;
        const double r=stepRms(x,pos,2);
        if(loud) check(r>.005,"loop: a loud step sounds on the next pass");
        else check(r<.0005,"loop: a silent step is silent on the next pass");
    }
}
void pitchLane() {
    auto i=make(0); i->setParam(Shape,2); i->setParam(Level,15);
    i->setParam(PitchMode,1); i->setParam(MacroSpeed,5);
    const int st[8]={0,12,-12,7,0,0,0,0};
    for(int k=0;k<8;++k) i->setParam(PitchStep1+k,float(st[k]));
    i->noteOn(57,127);      // A3, 220 Hz
    auto x=render(*i,44100*2);
    for(int k=0;k<4;++k) {
        const double want=220.*std::exp2(st[k]/12.), got=stepHz(x,k,5);
        check(std::abs(got-want)<want*.04+4,"pitch lane: the step shifts the pitch by its semitones");
    }
}
void shapeLane() {
    auto i=make(0); i->setParam(Level,15);
    i->setParam(ShapeMode,1); i->setParam(MacroSpeed,5);
    const int sh[8]={0,3,0,3,0,3,0,3};
    for(int k=0;k<8;++k) i->setParam(ShapeStep1+k,float(sh[k]));
    i->noteOn(45,127);
    auto x=render(*i,44100);
    // the output is DC-blocked, so read the duty from the share of positive samples: 12.5 % vs 75 %
    auto duty=[&](int n){const double span=5*882.;int a=int((n+.3)*span),b=int((n+.9)*span),c=0;for(int k=a;k<b;++k)c+=x[k]>0;return double(c)/(b-a);};
    check(duty(0)<.2 && duty(1)>.65,"shape lane: the shape step changes the pulse duty");
    check(std::abs(duty(0)-duty(2))<.03 && std::abs(duty(1)-duty(3))<.03,"shape lane: equal steps give an equal waveform");
}
void sweep() {
    // every chip, lane, stack and Q-sized clock with all three lanes busy: finite, bounded, silent after release
    for(int chip=0;chip<kChipCount;++chip) for(int lane=0;lane<3;++lane) for(int stack=0;stack<2;++stack) {
        auto i=make(chip,lane); i->setParam(Stack,float(stack));
        i->setParam(VolMode,3); i->setParam(PitchMode,2); i->setParam(ShapeMode,4); i->setParam(MacroSpeed,1);
        for(int k=0;k<8;++k) {
            i->setParam(VolStep1+k,float((k*5)%16)); i->setParam(PitchStep1+k,float(k*7-24)); i->setParam(ShapeStep1+k,float(k%4));
        }
        for(int n=0;n<6;++n) i->noteOn(40+n*3,100);
        render(*i,22050);
        for(int n=0;n<6;++n) i->noteOff(40+n*3);
        render(*i,44100*4);
        check(i->activeVoices()==0,"macro lanes never keep a released voice alive");
    }
}
void factory() {
    for(int p=kProgramCount-8;p<kProgramCount;++p) {
        auto i=make(0);
        for(int k=0;k<kParamCount;++k) i->setParam(k,programs[p].values[k]);
        i->noteOn(57,110);
        auto x=render(*i,44100);
        double peak=0; for(float v:x) peak=std::max(peak,double(std::abs(v)));
        check(peak>.01,"every macro factory program makes sound");
    }
}
}
int main() {
    offIsStock(); volumeLane(); loopMode(); pitchLane(); shapeLane(); sweep(); factory();
    std::printf("PASS: %d macro-lane assertions\n",checks);
}
