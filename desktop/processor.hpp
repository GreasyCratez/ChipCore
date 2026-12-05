// SPDX-License-Identifier: MIT
#pragma once
#include "patch_state.hpp"
#include "../core/instrument.h"

namespace desktop {
// One writer per mailbox. The audio thread never waits for a preset restore.
struct Mailbox {
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> seq{0}, program{0};
    std::array<std::atomic<float>,kParamCount> v{};
    unsigned store(const PatchState& s) {
        ++seq; program=s.program;
        for (int i=0;i<kParamCount;++i) v[i]=s.values[i];
        return ++seq;
    }
    bool read(PatchState& s,unsigned& version) const {
        version=seq.load(); if (version&1) return false;
        s.program=int(program.load());
        for (int i=0;i<kParamCount;++i) s.values[i]=v[i].load();
        return version==seq.load();
    }
};

class Processor final : public Object {
    Instrument synth;
    PatchState patch;
    Mailbox incoming, published;
    std::atomic<unsigned> applied{0};
    double rate=44100.;
    bool dirty=false, audioEnabled=true, eventsEnabled=true;
    // One instance is an omni instrument, not 16 separate voice allocators.
    void clearNotes() { synth.reset(); }
    void applyAll() { for (int i=0;i<kParamCount;++i) synth.setParam(i,patch.values[i]); }
    void restoreIfNeeded() {
        if (incoming.seq.load()==applied.load()) return;
        unsigned version; PatchState next;
        if (incoming.read(next,version)) {
            patch=next; applyAll(); clearNotes(); published.store(patch); applied=version;
        }
    }
    void change(v3_param_id id,double norm) {
        if (!std::isfinite(norm)) return;
        const auto v=plain(id,norm);
        if (id<kParamCount) { patch.values[id]=float(v); synth.setParam(id,float(v)); dirty=true; return; }
        switch(id) {
            case ProgramId: patch.select(int(v)); applyAll(); clearNotes(); dirty=true; break;
            case Wheel: synth.bendWheel(float(v*2.-1.)); break;
            case Sustain: synth.sustain(v>=0.5); break;
            case ResetCC: synth.sustain(false); synth.bendWheel(0.f); break;
            case SoundOff: case NotesOff: clearNotes(); break;
        }
    }
    void note(const v3_event& e) {
        if (e.bus_index!=0 || !eventsEnabled) return;
        const bool on=e.type==V3_EVENT_NOTE_ON;
        if (!on && e.type!=V3_EVENT_NOTE_OFF) return;
        const int n=on ? e.note_on.pitch : e.note_off.pitch;
        if (n<0 || n>=128) return;
        if (on && std::isfinite(e.note_on.velocity) && e.note_on.velocity>0.f) {
            synth.noteOn(n,std::max(1,int(std::lround(std::min(1.f,e.note_on.velocity)*127.f))));
        } else synth.noteOff(n);
    }
    struct Queue {
        v3_param_value_queue** src=nullptr;
        int next=0,count=0,frame=0; double value=0; v3_param_id id=0;
        void advance(int frames) {
            while (next<count) {
                if (v3_cpp_obj(src)->get_point(src,next++,&frame,&value)==V3_OK) {
                    frame=std::clamp(frame,0,frames); return;
                }
            }
            src=nullptr;
        }
    };
    v3_result render(v3_process_data& d) {
        if (d.symbolic_sample_size!=V3_SAMPLE_32 || d.nframes<0) return V3_INVALID_ARG;
        restoreIfNeeded();
        if (d.ctx && (d.ctx->state & V3_PROCESS_CTX_TEMPO_VALID) && std::isfinite(d.ctx->bpm) && d.ctx->bpm>0)
            synth.tempo(d.ctx->bpm);
        else synth.tempo(120.);
        float **stereo=nullptr;
        if (d.num_output_buses && d.outputs && d.outputs[0].num_channels==2)
            stereo=d.outputs[0].channel_buffers_32;
        // VST3 allows zero-sample control flushes and disconnected audio buses.
        // Keep the voices moving even if a host supplies no output.
        std::array<Queue,hostCount> qs{};
        int nq=0;
        if (auto pq=d.input_params) {
            const int count=v3_cpp_obj(pq)->get_param_count(pq);
            if(count<0 || count>128) return V3_INVALID_ARG;
            int budget=16384; // cap the host callbacks due to one malformed block
            for (int i=0;i<count && nq<hostCount;++i) {
                auto q=v3_cpp_obj(pq)->get_param_data(pq,i); if (!q) continue;
                const auto id=v3_cpp_obj(q)->get_param_id(q);
                if (!known(id)) continue;
                const int points=v3_cpp_obj(q)->get_point_count(q);
                if(points<0 || points>budget) return V3_INVALID_ARG;
                budget-=points;
                qs[nq]={q,0,points,0,0.,id};
                qs[nq].advance(d.nframes); if (qs[nq].src) ++nq;
            }
        }
        auto ev=d.input_events; const int ne=ev ? v3_cpp_obj(ev)->get_event_count(ev) : 0;
        if(ne<0 || ne>16384) return V3_INVALID_ARG;
        int ei=0; v3_event event{};
        auto nextEvent=[&] {
            while (ei<ne) if (v3_cpp_obj(ev)->get_event(ev,ei++,&event)==V3_OK) {
                event.sample_offset=std::clamp(event.sample_offset,0,d.nframes); return true;
            }
            return false;
        };
        bool haveEvent=nextEvent();
        for (int pos=0;;) {
            // Same-frame ordering: recall patch, apply edits/controllers, trigger notes.
            for (int pass=0;pass<2;++pass) for (int i=0;i<nq;++i) {
                auto& q=qs[i]; if ((q.id==ProgramId)!=(pass==0)) continue;
                while (q.src && q.frame<=pos) { change(q.id,q.value); q.advance(d.nframes); }
            }
            while (haveEvent && event.sample_offset<=pos) { note(event); haveEvent=nextEvent(); }
            if (pos==d.nframes) break;
            int end=haveEvent ? event.sample_offset : d.nframes;
            for (int i=0;i<nq;++i) if (qs[i].src) end=std::min(end,qs[i].frame);
            if (audioEnabled && stereo && stereo[0] && stereo[1])
                synth.render(stereo[0]+pos,stereo[1]+pos,end-pos);
            else {
                synth.render(nullptr,nullptr,end-pos);
                if (stereo) for (int ch=0;ch<2;++ch) if (stereo[ch]) std::fill(stereo[ch]+pos,stereo[ch]+end,0.f);
            }
            pos=end;
        }
        if (d.num_output_buses && d.outputs) d.outputs[0].channel_silence_bitset=audioEnabled ? 0 : 3;
        if (dirty) { published.store(patch); dirty=false; }
        return V3_OK;
    }
    static Processor& p(void* s) { return owner<Processor>(s); }
    static v3_result V3_API controller(void*,v3_tuid id) { std::memcpy(id,controllerId,16); return V3_OK; }
    static v3_result V3_API mode(void*,int32_t) { return V3_OK; }
    static int32_t V3_API buses(void*,int32_t t,int32_t dir) {
        return (t==V3_AUDIO && dir==V3_OUTPUT) || (t==V3_EVENT && dir==V3_INPUT);
    }
    static v3_result V3_API bus(void* s,int32_t t,int32_t dir,int32_t i,v3_bus_info* out) {
        if (!out || i || !buses(s,t,dir)) return V3_INVALID_ARG;
        *out={}; out->media_type=t; out->direction=dir; out->channel_count=t==V3_AUDIO ? 2 : 16;
        out->flags=V3_DEFAULT_ACTIVE; out->bus_type=V3_MAIN; text16(out->bus_name,t==V3_AUDIO?"Stereo":"MIDI");
        return V3_OK;
    }
    static v3_result V3_API route(void*,v3_routing_info*,v3_routing_info*) { return V3_NOT_IMPLEMENTED; }
    static v3_result V3_API activateBus(void* s,int t,int dir,int i,v3_bool on) {
        if (i || !buses(s,t,dir)) return V3_INVALID_ARG;
        (t==V3_AUDIO ? p(s).audioEnabled : p(s).eventsEnabled)=bool(on); return V3_OK;
    }
    static v3_result V3_API active(void* s,v3_bool on) {
        auto& self=p(s);
        if (on) self.synth.prepare(self.rate);
        self.clearNotes(); self.restoreIfNeeded(); self.applyAll(); return V3_OK;
    }
    static v3_result V3_API setState(void* s,v3_bstream** stream) {
        PatchState next;
        if (!transfer(stream,next,true)) return V3_INVALID_ARG;
        p(s).incoming.store(next); return V3_OK;
    }
    static v3_result V3_API getState(void* s,v3_bstream** stream) {
        auto& me=p(s); PatchState tmp; unsigned version;
        auto& box=me.incoming.seq.load()!=me.applied.load() ? me.incoming : me.published;
        while (!box.read(tmp,version)) {} // non-audio host state callback
        return transfer(stream,tmp,false) ? V3_OK : V3_INTERNAL_ERR;
    }
    static v3_result V3_API arrangements(void*,v3_speaker_arrangement*,int32_t ni,v3_speaker_arrangement* out,int32_t no) {
        return !ni && no==1 && out && *out==3 ? V3_OK : V3_FALSE;
    }
    static v3_result V3_API arrangement(void*,int32_t dir,int32_t i,v3_speaker_arrangement* out) {
        if (dir!=V3_OUTPUT || i || !out) return V3_INVALID_ARG;
        *out=3; return V3_OK;
    }
    static v3_result V3_API size(void*,int32_t sz) { return sz==V3_SAMPLE_32 ? V3_OK : V3_FALSE; }
    static uint32_t V3_API zero(void*) { return 0; }
    static v3_result V3_API setup(void* s,v3_process_setup* cfg) {
        if (!cfg || cfg->symbolic_sample_size!=V3_SAMPLE_32 || !std::isfinite(cfg->sample_rate) ||
            cfg->sample_rate<22050 || cfg->sample_rate>192000 || cfg->max_block_size<=0) return V3_INVALID_ARG;
        p(s).rate=cfg->sample_rate; return V3_OK;
    }
    static v3_result V3_API processing(void* s,v3_bool on) {
        if (!on) { p(s).clearNotes(); p(s).applyAll(); } return V3_OK;
    }
    static v3_result V3_API process(void* s,v3_process_data* data) { return data?p(s).render(*data):V3_INVALID_ARG; }
    static uint32_t V3_API context(void*) { return V3_PROCESS_CTX_NEED_TEMPO; }
    inline static const v3_component_cpp compTable{unknown,base,
        {controller,mode,buses,bus,route,activateBus,active,setState,getState}};
    inline static const v3_audio_processor_cpp audioTable{unknown,
        {arrangements,arrangement,size,zero,setup,processing,process,zero}};
    inline static const v3_process_context_requirements_cpp ctxTable{unknown,{context}};
    Face compFace{&compTable,this}, audioFace{&audioTable,this}, ctxFace{&ctxTable,this};
public:
    Processor() { published.store(patch); }
    Face* interface(const v3_tuid id) override {
        if (v3_tuid_match(id,v3_component_iid) || v3_tuid_match(id,v3_plugin_base_iid) ||
            v3_tuid_match(id,v3_funknown_iid)) return &compFace;
        if (v3_tuid_match(id,v3_audio_processor_iid)) return &audioFace;
        if (v3_tuid_match(id,v3_process_context_requirements_iid)) return &ctxFace;
        return nullptr;
    }
};
} // namespace desktop
