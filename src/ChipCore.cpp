// SPDX-License-Identifier: MIT
// The MPC wrapper is deliberately thin: atomic host controls -> musical driver
// -> clocked chip bank -> optional BENT output tap -> stereo pair.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../core/instrument.h"
#include "mpc_plugin.h"
#include "gc_preset_report.h"   // the MPC's knobs follow a preset pick
#include <atomic>

class ChipCore : public mpc::Plugin {
    chipcore::Instrument engine;
    static mpc::PluginInfo identity() {
        mpc::PluginInfo i;
        i.name="ChipCore"; i.vendor="GreasyCratez";
        i.uniqueId=MPC_FOURCC('G', 'x', 'b', 'f');
        i.version=5000; i.isInstrument=true; i.numInputs=0; i.numOutputs=2;
        return i;
    }
    // ---- The screen (0.5.0). Five values after the 84 controls that only move pictures: the step lights and the
    // help line. They are not automatable, no program sets them and the engine never sees them, so a project, a
    // preset or an automation lane from an older version is untouched (tests/compat.py).
    enum Screen { UiArp=chipcore::kParamCount, UiVol, UiPitch, UiShape, UiHelp, kAll };
    static constexpr int kScreen=kAll-UiArp;
    float seen[chipcore::kParamCount]{};     // the controls as they were, to notice the one being turned
    int shown[kScreen]{};
    bool stale[kScreen]{};                   // put out by a reset the MPC has not been told about yet
    int helpWanted=0, tickLeft=0, quietLeft=0, helpHold=0, nextLight=0;
    double hostRate=44100.;
    std::atomic<bool> restart{true};

    // Help line number: 1 + the control's index; for Chip A..H 100 + 8 x chip family + slot (their job depends on it).
    int helpFor(int i) const {
        if(i<chipcore::ChipA||i>chipcore::ChipH) return i+1;
        return 100+8*chipcore::familyOf(static_cast<int>(get(chipcore::Chip)+.5f))+i-chipcore::ChipA;
    }
    void put(int light,int v,bool tell) {
        shown[light]=v; set(UiArp+light,float(v));
        if(tell) notifyHostParameterChanged(UiArp+light);
    }
    // Audio thread, once a block. At most two reports 20 times a second, none for 2 s after a load or a program.
    void screen(int frames) {
        if(restart.exchange(false,std::memory_order_acq_rel)) {
            for(int i=0;i<chipcore::kParamCount;++i) seen[i]=get(i);
            for(int i=0;i<kScreen;++i) { stale[i]=stale[i]||shown[i]!=0; put(i,0,false); }
            helpWanted=0; helpHold=0; quietLeft=int(2*hostRate); tickLeft=0;
        }
        for(int i=0;i<chipcore::kParamCount;++i)
            if(const float v=get(i); v!=seen[i]) { seen[i]=v; helpWanted=helpFor(i); }
        if(helpHold>0) helpHold-=frames;
        if(quietLeft>0) { quietLeft-=frames; helpWanted=shown[4]; return; }
        if((tickLeft-=frames)>0) return;
        tickLeft=int(hostRate/20);
        const auto l=engine.lights();
        const int want[kScreen]={l.arp,l.vol,l.pitch,l.shape,helpHold>0?shown[4]:helpWanted};
        for(int n=0,sent=0;n<kScreen&&sent<2;++n) {
            const int j=(nextLight+n)%kScreen;
            if(want[j]==shown[j]&&!stale[j]) continue;
            stale[j]=false; put(j,want[j],true);
            if(j==4) helpHold=int(hostRate*.6);      // two automated knobs must not make the line flicker
            if(++sent==2) nextLight=(j+1)%kScreen;
        }
    }
    void controls() {
        for(int i=0;i<chipcore::kParamCount;++i) engine.setParam(i,get(i));
    }
public:
    ChipCore():Plugin(identity()) {
        for(const auto& d:chipcore::params) {
            if(d.labels==chipcore::onOff)
                addParam(mpc::boolParam(d.id,d.name,d.def!=0));
            else if(d.labels)
                addParam(mpc::choiceParam(d.id,d.name,{d.labels,d.labels+d.steps},int(d.def)));
            else if(d.steps)
                addParam(mpc::intParam(d.id,d.name,int(d.min),int(d.max),int(d.def),d.unit));
            else addParam(mpc::floatParam(d.id,d.name,d.min,d.max,d.def,d.unit,1));
        }
        auto light=[this](const char* id,const char* name,int top) {
            auto p=mpc::intParam(id,name,0,top,0); p.automatable=false; addParam(p);
        };
        light("ui_arp","Arp Light",4); light("ui_vol","Vol Light",8); light("ui_pitch","Pitch Light",8);
        light("ui_shape","Shape Light",8); light("ui_help","Help Line",255);
        for(const auto& program:chipcore::programs)
            addProgram(program.name,{program.values.begin(),program.values.end()});
    }
    // Chip A..H read differently per chip: "SWEEP UP 3", "ALG 4", "FADE 2"...
    bool formatValue(int index,float plain,std::string& out) override {
        if(index>=UiArp) { out.clear(); return true; }      // pictures: no value text
        if(index<chipcore::ChipA || index>chipcore::ChipH) return false;
        char text[32];
        const int chip=static_cast<int>(get(chipcore::Chip)+.5f);
        chipcore::macroText(chip,index-chipcore::ChipA,static_cast<int>(plain+.5f),text,sizeof text);
        out=text;
        return true;
    }
    void prepare(double rate,int) override {
        controls(); engine.prepare(rate); hostRate=rate>=16000&&rate<=192000?rate:44100.; restart=true;
    }
    void reset() override { controls(); engine.reset(); restart=true; }
    void process(mpc::ProcessContext& c) override {
        controls(); engine.tempo(c.transport.tempoValid?c.transport.bpm:120.);
        auto* l=c.numOutputs>0?c.outputs[0]:nullptr;
        auto* r=c.numOutputs>1?c.outputs[1]:nullptr;
        int pos=0;
        auto renderTo=[&](int end) {
            engine.render(l?l+pos:nullptr,r?r+pos:nullptr,end-pos); pos=end;
        };
        for(int i=0;i<c.numMidiEvents;++i) {
            const auto& e=c.midi[i];
            renderTo(std::clamp(e.sampleOffset,pos,c.numFrames));
            if(e.isNoteOn()) engine.noteOn(e.note(),e.velocity());
            else if(e.isNoteOff()) engine.noteOff(e.note());
            else if(e.isPitchBend()) engine.bendWheel(e.pitchBend()/8192.f);
            else if(e.isAllNotesOff()) engine.reset();
            else if(e.isController() && e.controller()==64) engine.sustain(e.controllerValue()>=64);
        }
        renderTo(c.numFrames);
        screen(c.numFrames);
    }
};
// The five screen values stay out of the saved state: cut them off its end, so a project saved here is byte for byte what
// 0.4.1 would have saved. State: "MPCP", u32 version, u32 count, count x { u8 length, id, f32, f32 }, u32 0 (no extra).
static VstIntPtr chipcoreDispatcher(AEffect* e, VstInt32 op, VstInt32 index, VstIntPtr value, void* ptr, float opt) {
    const VstIntPtr size=gc::PresetReporting<ChipCore>::dispatcher(e,op,index,value,ptr,opt);
    if(op!=effGetChunk||ptr==nullptr||size<16) return size;
    auto* d=*static_cast<uint8_t**>(ptr);
    VstIntPtr at=12;
    for(int i=0;i<chipcore::kParamCount;++i) { if(at>=size) return size; at+=9+d[at]; }
    if(at+4>size) return size;
    d[8]=uint8_t(chipcore::kParamCount); d[9]=d[10]=d[11]=0;
    for(int i=0;i<4;++i) d[at+i]=0;
    return at+4;
}
template <> inline AEffect* gc::PresetReporting<ChipCore>::create(audioMasterCallback host) {      // the shared one + the cut
    if(host!=nullptr && host(nullptr,audioMasterVersion,0,0,nullptr,0.f)==0) return nullptr;
    AEffect* e=mpc::detail::createEffect(new PresetReporting<ChipCore>(),host);
    if(e!=nullptr) e->dispatcher=&chipcoreDispatcher;
    return e;
}
GC_PLUGIN_ENTRY(ChipCore)
