// SPDX-License-Identifier: MIT
// Exercise the distributed native ABI, not a second wrapper or an SDK mock.
#include "../core/instrument.h"
#include "mpc_vst2_abi.h"
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif
static VstIntPtr host(AEffect*,VstInt32 op,VstInt32,VstIntPtr,void*,float) {
    return op==audioMasterVersion?2400:0;
}
static void check(bool result,const char* why) {
    if(!result) { std::fprintf(stderr,"FAIL: %s\n",why);std::exit(1); }
}
int main(int argc,char** argv) {
    using namespace chipcore;
    check(argc==2,"pass native library path");
#ifdef _WIN32
    auto handle=LoadLibraryA(argv[1]);
    auto entry=reinterpret_cast<AEffect*(*)(audioMasterCallback)>(GetProcAddress(handle,"VSTPluginMain"));
#else
    auto handle=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    auto entry=reinterpret_cast<AEffect*(*)(audioMasterCallback)>(handle?dlsym(handle,"VSTPluginMain"):nullptr);
#endif
    check(handle&&entry,"load entry");
    auto* a=entry(host);
    check(a&&a->numParams==kParamCount&&a->numPrograms==kProgramCount,"shared patch schema");
    auto dispatch=[&](int op,int ix=0,VstIntPtr v=0,void* data=nullptr,float f=0) {
        return a->dispatcher(a,op,ix,v,data,f);
    };
    dispatch(effOpen);dispatch(effSetSampleRate,0,0,nullptr,44100);
    dispatch(effSetBlockSize,0,128);dispatch(effMainsChanged,0,1);dispatch(effStartProcess);
    float l[128],r[128],ref[128],refR[128];float* outs[]={l,r};
    for(int p=0;p<kProgramCount;++p) {
        dispatch(effSetProgram,0,p);
        char name[256]={};dispatch(effGetProgramName,0,0,name);
        check(!std::strcmp(programs[p].name,name),"program label");
        auto core=std::make_unique<Instrument>();
        for(int j=0;j<kParamCount;++j) core->setParam(j,programs[p].values[j]);
        core->prepare(44100);
        // State is restored into the real plugin after every parameter has been
        // overwritten. Re-check the audio, not just the text or chunk bytes.
        void* state=nullptr;auto bytes=dispatch(effGetChunk,0,0,&state);
        check(bytes>12&&bytes<16384&&state,"bounded chunk");
        std::vector<uint8_t> saved((uint8_t*)state,(uint8_t*)state+bytes);
        for(int j=0;j<kParamCount;++j) a->setParameter(a,j,.5f);
        dispatch(effSetChunk,0,bytes,saved.data());
        VstMidiEvent on{},off{};
        on.type=off.type=kVstMidiType;on.byteSize=off.byteSize=sizeof(on);
        on.midiData[0]=char(0x90);on.midiData[1]=60;on.midiData[2]=104;on.deltaFrames=31;
        off.midiData[0]=char(0x80);off.midiData[1]=60;off.deltaFrames=79;
        VstEvents events{};events.numEvents=1;events.events[0]=reinterpret_cast<VstEvent*>(&on);
        dispatch(effProcessEvents,0,0,&events);
        core->render(ref,refR,31);core->noteOn(60,104);core->render(ref+31,refR+31,97);
        for(int block=0;block<80;++block) {
            if(block==79) {
                events.events[0]=reinterpret_cast<VstEvent*>(&off);
                dispatch(effProcessEvents,0,0,&events);
                core->render(ref,refR,79);core->noteOff(60);core->render(ref+79,refR+79,49);
            } else if(block) core->render(ref,refR,128);
            a->processReplacing(a,nullptr,outs,128);
            for(int j=0;j<128;++j) {
                // KEYGEN (chip 6) is stereo; so is any chip through a ping-pong echo.
                // Every other case is one mono image on both pins.
                const bool mono=programs[p].values[Chip]!=6 && !(programs[p].values[Echo]>0 && programs[p].values[DPong]>0);
                if(!std::isfinite(l[j])||!std::isfinite(r[j])||(mono&&r[j]!=l[j])||
                   std::abs(l[j]-ref[j])>1e-5f||std::abs(r[j]-refR[j])>1e-5f) {
                    std::fprintf(stderr,"%s block %d sample %d got %.9g expected %.9g\n",name,block,j,l[j],ref[j]);
                    check(false,"restored native program/MIDI offsets disagree with portable DSP");
                }
            }
        }
    }
    dispatch(effStopProcess);dispatch(effMainsChanged);dispatch(effClose);
#ifdef _WIN32
    FreeLibrary(handle);
#else
    dlclose(handle);
#endif
    std::printf("PASS: %d factory programs, edited-then-restored chunks and offset MIDI through actual plugin\n",kProgramCount);
}
