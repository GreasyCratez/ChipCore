// SPDX-License-Identifier: MIT
// A small host, NOT linked with ChipCore or its DSP. Load the packaged binary,
// discover every interface/ID through the factory and exercise actual host calls.
#include "travesty/audio_processor.h"
#include "travesty/component.h"
#include "travesty/edit_controller.h"
#include "travesty/factory.h"
#include "travesty/unit.h"
#include "../core/patch.h" // expected patch metadata only
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#ifdef _WIN32
# include <windows.h>
#else
# include <dlfcn.h>
#endif

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#expr); std::exit(1); } } while(false)
#define OK(expr) CHECK((expr)==V3_OK)
using namespace chipcore;
static std::string utf(const int16_t* in) { std::string s; while (*in) s+=char(*in++); return s; }
static double magnitude(const float* b,int begin,int end) {
    double peak=0; for (int i=begin;i<end;++i) { CHECK(std::isfinite(b[i])); peak=std::max(peak,std::abs(double(b[i]))); } return peak;
}

// Host-owned test objects, valid through their synchronous callbacks.
template<class T,class Table> struct Local {
    Table* table;
    T** ptr() { return reinterpret_cast<T**>(&table); }
};
struct Stream : Local<v3_bstream,v3_bstream_cpp> {
    std::vector<uint8_t> bytes; size_t pos=0;
    static v3_result V3_API read(void* s,void* p,int32_t n,int32_t* done) {
        auto& me=*static_cast<Stream*>(s);
        n=std::min({n,3,int(me.bytes.size()-me.pos)}); // force legal short reads
        if (n) std::memcpy(p,me.bytes.data()+me.pos,n);
        me.pos+=n; *done=n; return V3_OK;
    }
    static v3_result V3_API write(void* s,void* p,int32_t n,int32_t* done) {
        auto& me=*static_cast<Stream*>(s); n=std::min(n,2); auto* b=static_cast<uint8_t*>(p);
        me.bytes.insert(me.bytes.end(),b,b+n); *done=n; return V3_OK;
    }
    Stream() { static v3_bstream_cpp api{{},{read,write,nullptr,nullptr}}; table=&api; }
};
struct Events : Local<v3_event_list,v3_event_list_cpp> {
    std::vector<v3_event> entries;
    Events() {
        static v3_event_list_cpp api{{},{
            [](void* s) -> uint32_t { return uint32_t(static_cast<Events*>(s)->entries.size()); },
            [](void* s,int32_t i,v3_event* e) -> v3_result { *e=static_cast<Events*>(s)->entries.at(i); return V3_OK; },nullptr}};
        table=&api;
    }
    void note(int frame,bool on,int pitch=60) {
        v3_event e{}; e.type=on?V3_EVENT_NOTE_ON:V3_EVENT_NOTE_OFF; e.sample_offset=frame;
        if (on) { e.note_on.pitch=int16_t(pitch); e.note_on.velocity=0.83f; e.note_on.note_id=-1; }
        else { e.note_off.pitch=int16_t(pitch); e.note_off.note_id=-1; }
        entries.push_back(e);
    }
};
struct Queue : Local<v3_param_value_queue,v3_param_value_queue_cpp> {
    v3_param_id id; std::vector<std::pair<int,double>> points;
    Queue(v3_param_id i,std::initializer_list<std::pair<int,double>> p):id(i),points(p) {
        static v3_param_value_queue_cpp api{{},{
            [](void* s) -> v3_param_id { return static_cast<Queue*>(s)->id; },
            [](void* s) -> int32_t { return int32_t(static_cast<Queue*>(s)->points.size()); },
            [](void* s,int32_t p,int32_t* f,double* v) -> v3_result {
                auto point=static_cast<Queue*>(s)->points.at(p); *f=point.first; *v=point.second; return V3_OK;
            },nullptr}};
        table=&api;
    }
};
struct Changes : Local<v3_param_changes,v3_param_changes_cpp> {
    std::vector<Queue> queues;
    Changes() {
        static v3_param_changes_cpp api{{},{
            [](void* s) -> int32_t { return int32_t(static_cast<Changes*>(s)->queues.size()); },
            [](void* s,int32_t i) -> v3_param_value_queue** { return static_cast<Changes*>(s)->queues.at(i).ptr(); },nullptr}};
        table=&api;
    }
};
struct Instance {
    v3_component** comp{}; v3_audio_processor** proc{}; v3_edit_controller** ctrl{};
    v3_unit_information** units{}; v3_midi_mapping** midi{};
    std::array<v3_param_id,kParamCount> ids{}; v3_param_id program{};
    explicit Instance(v3_plugin_factory** f,const v3_tuid id,double rate) {
        auto* factory=v3_cpp_obj(f);
        OK(factory->create_instance(f,id,v3_component_iid,reinterpret_cast<void**>(&comp)));
        OK(v3_cpp_obj_initialize(comp,nullptr));
        auto* c=v3_cpp_obj(comp); v3_tuid ctl{};
        OK(c->get_controller_class_id(comp,ctl));
        OK(factory->create_instance(f,ctl,v3_edit_controller_iid,reinterpret_cast<void**>(&ctrl)));
        OK(v3_cpp_obj_initialize(ctrl,nullptr));
        OK(v3_cpp_obj_query_interface(comp,v3_audio_processor_iid,&proc));
        OK(v3_cpp_obj_query_interface(ctrl,v3_unit_information_iid,&units));
        OK(v3_cpp_obj_query_interface(ctrl,v3_midi_mapping_iid,&midi));
        CHECK(c->get_bus_count(comp,V3_AUDIO,V3_INPUT)==0 && c->get_bus_count(comp,V3_AUDIO,V3_OUTPUT)==1);
        CHECK(c->get_bus_count(comp,V3_EVENT,V3_INPUT)==1);
        v3_bus_info bi{}; OK(c->get_bus_info(comp,V3_AUDIO,V3_OUTPUT,0,&bi)); CHECK(bi.channel_count==2);
        auto* ed=v3_cpp_obj(ctrl); int n=0;
        for (int i=0;i<ed->get_parameter_count(ctrl);++i) {
            v3_param_info pi{}; OK(ed->get_parameter_info(ctrl,i,&pi));
            if (pi.flags & V3_PARAM_PROGRAM_CHANGE) { program=pi.param_id; continue; }
            if (pi.flags & V3_PARAM_IS_HIDDEN) continue;
            CHECK(n<kParamCount && utf(pi.title)==params[n].name);
            ids[n]=pi.param_id;
            CHECK(pi.step_count==std::max(0,params[n].steps-1));
            CHECK(std::abs(ed->normalised_parameter_to_plain(ctrl,ids[n],pi.default_normalised_value)-params[n].def)<0.0001);
            if (params[n].labels) {
                v3_str_128 text{}; OK(ed->get_parameter_string_for_value(ctrl,ids[n],1.,text));
                CHECK(utf(text)==params[n].labels[params[n].steps-1]); double round=-1.;
                OK(ed->get_parameter_value_for_string(ctrl,ids[n],text,&round)); CHECK(round==1.);
            }
            ++n;
        }
        CHECK(n==kParamCount); v3_program_list_info lst{}; auto* u=v3_cpp_obj(units);
        CHECK(u->get_unit_count(units)==1 && u->get_program_list_count(units)==1);
        OK(u->get_program_list_info(units,0,&lst)); CHECK(lst.programCount==kProgramCount);
        for (int i=0;i<lst.programCount;++i) { v3_str_128 text{}; OK(u->get_program_name(units,lst.id,i,text)); CHECK(utf(text)==programs[i].name); }
        v3_process_context_requirements** ctx{}; OK(v3_cpp_obj_query_interface(proc,v3_process_context_requirements_iid,&ctx));
        CHECK(v3_cpp_obj(ctx)->get_process_context_requirements(ctx)&V3_PROCESS_CTX_NEED_TEMPO); v3_cpp_obj_unref(ctx);
        auto* a=v3_cpp_obj(proc); v3_speaker_arrangement stereo=3;
        OK(a->set_bus_arrangements(proc,nullptr,0,&stereo,1)); OK(a->can_process_sample_size(proc,V3_SAMPLE_32));
        CHECK(a->can_process_sample_size(proc,V3_SAMPLE_64)!=V3_OK);
        v3_process_setup setup{V3_OFFLINE,V3_SAMPLE_32,512,rate}; OK(a->setup_processing(proc,&setup));
        OK(c->activate_bus(comp,V3_AUDIO,V3_OUTPUT,0,true)); OK(c->activate_bus(comp,V3_EVENT,V3_INPUT,0,true));
        OK(c->set_active(comp,true)); OK(a->set_processing(proc,true));
    }
    ~Instance() {
        OK(v3_cpp_obj(proc)->set_processing(proc,false)); OK(v3_cpp_obj(comp)->set_active(comp,false));
        v3_cpp_obj_unref(midi); v3_cpp_obj_unref(units); v3_cpp_obj_unref(proc);
        OK(v3_cpp_obj_terminate(ctrl)); v3_cpp_obj_unref(ctrl); OK(v3_cpp_obj_terminate(comp)); v3_cpp_obj_unref(comp);
    }
    v3_param_id cc(int number) {
        v3_param_id id{}; OK(v3_cpp_obj(midi)->get_midi_controller_assignment(midi,0,9,int16_t(number),&id)); return id;
    }
    bool stereoOK=false;
    std::array<float,512> run(int n,Events& ev,Changes& changes,double bpm=120.) {
        std::array<float,512> l,r; l.fill(NAN); r.fill(NAN); float* channels[]{l.data(),r.data()};
        v3_audio_bus_buffers bus{}; bus.num_channels=2; bus.channel_buffers_32=channels;
        v3_process_data d{}; d.process_mode=V3_OFFLINE; d.symbolic_sample_size=V3_SAMPLE_32; d.nframes=n;
        if (n) { d.num_output_buses=1; d.outputs=&bus; }
        d.input_events=ev.ptr(); d.input_params=changes.ptr();
        v3_process_context ctx{}; ctx.state=V3_PROCESS_CTX_TEMPO_VALID; ctx.bpm=bpm; d.ctx=&ctx;
        OK(v3_cpp_obj(proc)->process(proc,&d));
        // Every chip is one mono image on both pins except KEYGEN, which pans L R R L.
        for (int i=0;i<n;++i) CHECK(std::isfinite(l[i]) && std::isfinite(r[i]) && (stereoOK || l[i]==r[i]));
        return l;
    }
    void restore(Stream& st) {
        st.pos=0; OK(v3_cpp_obj(comp)->set_state(comp,st.ptr()));
        st.pos=0; OK(v3_cpp_obj(ctrl)->set_component_state(ctrl,st.ptr()));
    }
};

int main(int argc,char** argv) {
    CHECK(argc==2);
#ifdef _WIN32
    auto lib=LoadLibraryA(argv[1]); CHECK(lib);
    auto sym=[&](const char* n){ return GetProcAddress(lib,n); };
    auto enter=reinterpret_cast<bool(*)()>(sym("InitDll")); auto leave=reinterpret_cast<bool(*)()>(sym("ExitDll"));
    CHECK(enter && enter());
#else
    auto lib=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL); if (!lib) std::fprintf(stderr,"%s\n",dlerror()); CHECK(lib);
    auto sym=[&](const char* n){ return dlsym(lib,n); };
# ifdef __APPLE__
    const char* entry="bundleEntry"; const char* exit="bundleExit";
# else
    const char* entry="ModuleEntry"; const char* exit="ModuleExit";
# endif
    auto enter=reinterpret_cast<bool(*)(void*)>(sym(entry)); auto leave=reinterpret_cast<bool(*)()>(sym(exit)); CHECK(enter && enter(lib));
#endif
    auto factoryFn=reinterpret_cast<v3_plugin_factory**(V3_API*)()>(sym("GetPluginFactory")); CHECK(factoryFn);
    auto f=factoryFn(); CHECK(f); auto* fa=v3_cpp_obj(f); v3_factory_info fi{}; OK(fa->get_factory_info(f,&fi));
    CHECK(std::string(fi.vendor)=="GreasyCratez"); v3_tuid id{}; bool found=false;
    for (int i=0;i<fa->num_classes(f);++i) { v3_class_info ci{}; OK(fa->get_class_info(f,i,&ci));
        if (std::string(ci.category)=="Audio Module Class") { CHECK(std::string(ci.name)=="ChipCore"); std::memcpy(id,ci.class_id,16); found=true; } }
    CHECK(found); Events empty; Changes none; Stream saved; std::array<float,512> ref{};
    {
        Instance a(f,id,48000.);
        // A buggy host can report more work than a callback can reasonably
        // perform. Reject it, then use the same instance for normal playback.
        Events excessive; excessive.entries.resize(16385);
        v3_process_data bad{}; bad.symbolic_sample_size=V3_SAMPLE_32; bad.input_events=excessive.ptr();
        CHECK(v3_cpp_obj(a.proc)->process(a.proc,&bad)==V3_INVALID_ARG);
        Changes heavy; heavy.queues.emplace_back(a.ids[Volume],std::initializer_list<std::pair<int,double>>{});
        heavy.queues.back().points.resize(16385,{0,.2});
        bad.input_events=nullptr; bad.input_params=heavy.ptr();
        CHECK(v3_cpp_obj(a.proc)->process(a.proc,&bad)==V3_INVALID_ARG);
        Changes tooMany;
        for(int i=0;i<129;++i) tooMany.queues.emplace_back(a.ids[Volume],std::initializer_list<std::pair<int,double>>{});
        bad.input_params=tooMany.ptr();
        CHECK(v3_cpp_obj(a.proc)->process(a.proc,&bad)==V3_INVALID_ARG);
        for (int p=0;p<kProgramCount;++p) {
            double norm=double(p)/(kProgramCount-1);
            a.stereoOK=programs[p].values[Chip]==6;
            OK(v3_cpp_obj(a.ctrl)->set_parameter_normalised(a.ctrl,a.program,norm));
            for (int i=0;i<kParamCount;++i) {
                auto* ed=v3_cpp_obj(a.ctrl);
                CHECK(std::abs(ed->normalised_parameter_to_plain(a.ctrl,a.ids[i],
                    ed->get_parameter_normalised(a.ctrl,a.ids[i]))-programs[p].values[i])<1e-4);
            }
            Changes recall; recall.queues.emplace_back(a.program,std::initializer_list<std::pair<int,double>>{{0,norm}});
            Events struck; struck.note(16,true);
            auto rendered=a.run(512,struck,recall);
            double peak=magnitude(rendered.data(),16,512);
            // Some BENT gate patterns intentionally suppress the first musical tick.
            for (int j=0;j<24;++j) peak=std::max(peak,magnitude(a.run(512,empty,none).data(),0,512));
            if (peak<=.00001) std::fprintf(stderr,"Silent factory patch: %s\n",programs[p].name);
            CHECK(peak>.00001);
            Events release; release.note(0,false); a.run(1,release,none);
        }
    }
    for (double rate:{44100.,48000.,96000.}) {
        Instance a(f,id,rate);
        // Offsets span notes and multiple queues in deliberately non-chronological queue order.
        Events notes; notes.note(23,true); notes.note(110,false);
        Changes cc; cc.queues.emplace_back(a.cc(64),std::initializer_list<std::pair<int,double>>{{55,1.},{361,0.}});
        cc.queues.emplace_back(a.cc(129),std::initializer_list<std::pair<int,double>>{{80,.8}});
        auto out=a.run(512,notes,cc);
        CHECK(magnitude(out.data(),0,23)==0 && magnitude(out.data(),23,110)>.0001);
        CHECK(magnitude(out.data(),130,361)>.0001 && magnitude(out.data(),361,512)==0);
        // Same MIDI arriving in smaller blocks, with every change on a boundary.
        Instance b(f,id,rate);
        for (auto span: {std::pair<int,int>{0,23},{23,55},{55,80},{80,110},{110,361},{361,512}}) {
            int start=span.first,n=span.second-start; Events ev; Changes ch;
            if (start==23 || start==110) ev.note(0,start==23);
            if (start==55 || start==361) ch.queues.emplace_back(b.cc(64),std::initializer_list<std::pair<int,double>>{{0,start==55?1.:0.}});
            if (start==80) ch.queues.emplace_back(b.cc(129),std::initializer_list<std::pair<int,double>>{{0,.8}});
            auto segment=b.run(n,ev,ch); CHECK(std::equal(segment.begin(),segment.begin()+n,out.begin()+start));
        }
    }
    {
        Instance a(f,id,48000.); Changes change;
        // 0-frame parameter flush (no buses), deliberately edit before the patch in the list.
        change.queues.emplace_back(a.ids[Volume],std::initializer_list<std::pair<int,double>>{{0,.37}});
        change.queues.emplace_back(a.program,std::initializer_list<std::pair<int,double>>{{0,4./(kProgramCount-1)}});
        a.run(0,empty,change);
        OK(v3_cpp_obj(a.comp)->get_state(a.comp,saved.ptr())); CHECK(!saved.bytes.empty());
        // Reset to the saved timbre in a fresh processing epoch for deterministic note comparison.
        a.restore(saved); Events note; note.note(13,true); ref=a.run(512,note,none,147.);
        CHECK(magnitude(ref.data(),13,512)>.0001);
    }
    {
        Instance b(f,id,48000.); b.restore(saved);
        auto* ed=v3_cpp_obj(b.ctrl);
        CHECK(std::abs(ed->get_parameter_normalised(b.ctrl,b.program)-4./(kProgramCount-1))<1e-6);
        for (int i=0;i<kParamCount;++i) {
            double got=ed->normalised_parameter_to_plain(b.ctrl,b.ids[i],ed->get_parameter_normalised(b.ctrl,b.ids[i]));
            CHECK(std::abs(got-(i==Volume?37.:programs[4].values[i]))<1e-4);
        }
        Stream bad; bad.bytes=saved.bytes; bad.bytes.pop_back();
        CHECK(v3_cpp_obj(b.comp)->set_state(b.comp,bad.ptr())!=V3_OK);
        Events note; note.note(13,true); auto restored=b.run(512,note,none,147.); CHECK(restored==ref);
        Changes panic; panic.queues.emplace_back(b.cc(120),std::initializer_list<std::pair<int,double>>{{71,0.}});
        auto out=b.run(512,empty,panic); CHECK(magnitude(out.data(),71,512)==0.);
    }
    v3_cpp_obj_unref(f); CHECK(leave && leave());
#ifdef _WIN32
    CHECK(FreeLibrary(lib));
#else
    CHECK(!dlclose(lib));
#endif
    std::printf("PASS: binary lifecycle, stereo/MIDI buses, %d controls, %d named programs, "
                "sample offsets / split blocks / sustain / wheel at 44.1/48/96 kHz, "
                "panic, 0-frame automation, state reload and truncated-state rejection\n",kParamCount,kProgramCount);
}
