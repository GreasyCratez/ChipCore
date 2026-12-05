// SPDX-License-Identifier: MIT
// The MPC wrapper is deliberately thin: atomic host controls -> musical driver
// -> clocked chip bank -> optional BENT output tap -> stereo pair.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../core/instrument.h"
#include "mpc_plugin.h"

class ChipCore final : public mpc::Plugin {
    chipcore::Instrument engine;
    static mpc::PluginInfo identity() {
        mpc::PluginInfo i;
        i.name="ChipCore"; i.vendor="GreasyCratez";
        i.uniqueId=MPC_FOURCC('G', 'x', 'b', 'f');
        i.version=200; i.isInstrument=true; i.numInputs=0; i.numOutputs=2;
        return i;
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
        for(const auto& program:chipcore::programs)
            addProgram(program.name,{program.values.begin(),program.values.end()});
    }
    void prepare(double rate,int) override { controls(); engine.prepare(rate); }
    void reset() override { controls(); engine.reset(); }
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
    }
};
MPC_PLUGIN_ENTRY(ChipCore)
