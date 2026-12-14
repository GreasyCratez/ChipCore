// SPDX-License-Identifier: MIT
// Count C++ heap traffic specifically in the musical/audio path, including
// patch automation. All test allocations, setup and reporting are outside it.
#include "../core/instrument.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
static bool watching=false;
static unsigned long allocations=0, frees=0;
void* operator new(std::size_t n) {
    if(watching) ++allocations;
    if(void* p=std::malloc(n?n:1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) {return ::operator new(n);}
void operator delete(void* p) noexcept {if(watching&&p) ++frees; std::free(p);}
void operator delete[](void* p) noexcept {::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept {::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept {::operator delete(p);}
int main() {
    using namespace chipcore;
    auto i=std::make_unique<Instrument>();
    float l[512],r[512]; uint32_t rng=0x5badf00du; bool finite=true, mono=true; int chip=0;
    float echoVal=0; bool echo=false; // Echo's value, and whether an echo ran since the bus was last reset
    auto next=[&] {rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    for(int sr:{22050,44100,48000,88200,96000,192000}) {
        i->setParam(Chip,params[Chip].def); i->setParam(Echo,0); // the test models these from a known start
        i->prepare(sr); chip=int(params[Chip].def); watching=true; echoVal=0; echo=false;
        for(int b=0;b<3000;++b) {
            const int j=int(next()%kParamCount);
            const float v=params[j].min+(params[j].max-params[j].min)*(next()%65536)/65535.f;
            i->setParam(j,v);
            if(j==Chip && int(std::round(v))!=chip) {chip=int(std::round(v)); echo=echoVal>0;} // a chip change resets the bus
            if(j==Echo) {echoVal=v; echo=echo||v>0;} // KEYGEN (6) is stereo; so is any chip after a ping-pong echo
            if(!(b%7)) i->noteOn(int(next()%128),int(next()%128));
            if(!(b%11)) i->noteOff(int(next()%128));
            if(!(b%23)) i->sustain((b&1)!=0);
            if(!(b%41)) i->bendWheel((int(next()%16384)-8192)/8192.f);
            if(!(b%97)) i->tempo(1+next()%1000);
            if(!(b%131)) {i->reset(); echo=echoVal>0;}
            int n=1+next()%512;
            i->render(l,r,n);
            for(int s=0;s<n;++s)
            {
                if(!std::isfinite(l[s])||!std::isfinite(r[s])||std::abs(r[s])>1.00001f||std::abs(l[s])>1.00001f) finite=false;
                if(chip!=6 && !echo && l[s]!=r[s]) mono=false;
            }
        }
        watching=false;
    }
    std::printf("18,000 variable blocks: %lu C++ allocations, %lu frees; bounded: %s; mono chips mono: %s\n",
                allocations,frees,finite?"yes":"NO",mono?"yes":"NO");
    return allocations||frees||!finite||!mono;
}
