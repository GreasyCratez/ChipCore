// SPDX-License-Identifier: MIT
#pragma once
#include "patch_state.hpp"
#include <cstdlib>

namespace desktop {
class Controller final : public Object {
    PatchState state;
    v3_component_handler** handler=nullptr;
    static Controller& c(void* s) { return owner<Controller>(s); }
    static v3_result V3_API restore(void* s,v3_bstream** stream) {
        return transfer(stream,c(s).state,true) ? V3_OK : V3_INVALID_ARG;
    }
    static v3_result V3_API unusedState(void*,v3_bstream**) { return V3_NOT_IMPLEMENTED; }
    static int32_t V3_API count(void*) { return hostCount; }
    static v3_result V3_API info(void*,int32_t i,v3_param_info* p) {
        if (!p || i<0 || i>=hostCount) return V3_INVALID_ARG;
        *p={}; const auto id=p->param_id=idFor(i);
        const char* name="";
        p->flags=V3_PARAM_CAN_AUTOMATE;
        if (id<kParamCount) {
            const auto& spec=params[id];
            name=spec.name;
            p->step_count=std::max(0,spec.steps-1);
            p->default_normalised_value=normalized(id,spec.def);
            if (spec.labels) p->flags |= V3_PARAM_IS_LIST;
            text16(p->units,spec.unit);
        } else if (id==ProgramId) {
            name="Factory Patch";
            p->flags |= V3_PARAM_PROGRAM_CHANGE | V3_PARAM_IS_LIST;
            p->step_count=kProgramCount-1;
        } else {
            constexpr const char* names[]={"Pitch Wheel","Sustain","All Sound Off","Reset Controllers","All Notes Off"};
            name=names[id-Wheel]; p->flags |= V3_PARAM_IS_HIDDEN;
            p->step_count=id==Wheel ? 16383 : 127;
            p->default_normalised_value=id==Wheel ? 0.5 : 0.;
        }
        text16(p->title,name); text16(p->short_title,name); return V3_OK;
    }
    static v3_result V3_API display(void*,v3_param_id id,double norm,v3_str_128 out) {
        if (!known(id) || !out || !std::isfinite(norm)) return V3_INVALID_ARG;
        const double v=plain(id,norm);
        if (id==ProgramId) text16(out,programs[int(v)].name);
        else if (id<kParamCount && params[id].labels)
            text16(out,params[id].labels[int(std::lround(normalized(id,v)*(params[id].steps-1)))]);
        else { char buf[40]; std::snprintf(buf,sizeof(buf),"%.7g",v); text16(out,buf); }
        return V3_OK;
    }
    static v3_result V3_API parse(void*,v3_param_id id,int16_t* src,double* out) {
        if (!src || !out || !known(id)) return V3_INVALID_ARG;
        char text[128]{}; for (int i=0;i<127 && src[i];++i) text[i]=char(src[i]);
        if (id==ProgramId || (id<kParamCount && params[id].labels)) {
            const int n=id==ProgramId ? kProgramCount : params[id].steps;
            for (int i=0;i<n;++i) {
                const char* label=id==ProgramId ? programs[i].name : params[id].labels[i];
                if (!std::strcmp(text,label)) { *out=double(i)/(n-1); return V3_OK; }
            }
        }
        char* end=nullptr; double v=std::strtod(text,&end);
        if (end==text || *end || !std::isfinite(v)) return V3_INVALID_ARG;
        *out=normalized(id,plain(id,normalized(id,v))); return V3_OK;
    }
    static double V3_API toPlain(void*,v3_param_id id,double v) { return known(id) ? plain(id,v) : 0.; }
    static double V3_API toNorm(void*,v3_param_id id,double v) { return known(id) ? normalized(id,v) : 0.; }
    static double V3_API get(void* s,v3_param_id id) {
        auto& p=c(s).state;
        if (id==ProgramId) return normalized(id,p.program);
        return id<kParamCount ? normalized(id,p.values[id]) : id==Wheel ? 0.5 : 0.;
    }
    static v3_result V3_API set(void* s,v3_param_id id,double n) {
        auto& ctl=c(s);
        if (!known(id) || !std::isfinite(n)) return V3_INVALID_ARG;
        if (id==ProgramId) {
            ctl.state.select(int(plain(id,n)));
            if (ctl.handler) v3_cpp_obj(ctl.handler)->restart_component(ctl.handler,V3_RESTART_PARAM_VALUES_CHANGED);
        } else if (id<kParamCount) ctl.state.values[id]=float(plain(id,n));
        return V3_OK;
    }
    static v3_result V3_API setHandler(void* s,v3_component_handler** handler) {
        auto& ctl=c(s);
        if (handler) v3_cpp_obj_ref(handler);
        if (ctl.handler) v3_cpp_obj_unref(ctl.handler);
        ctl.handler=handler; return V3_OK;
    }
    static v3_plugin_view** V3_API noView(void*,const char*) { return nullptr; }
    static v3_result V3_API mapping(void*,int32_t bus,int16_t ch,int16_t cc,v3_param_id* id) {
        if (!id || bus!=0 || ch<0 || ch>=16) return V3_FALSE;
        switch(cc) {
            case 64: *id=Sustain; break; case 120: *id=SoundOff; break;
            case 121: *id=ResetCC; break; case 123: *id=NotesOff; break;
            case 129: *id=Wheel; break; default: return V3_FALSE;
        }
        return V3_OK;
    }
    static int32_t V3_API one(void*) { return 1; }
    static int32_t V3_API root(void*) { return 0; }
    static v3_result V3_API unit(void*,int32_t i,v3_unit_info* out) {
        if (i || !out) return V3_INVALID_ARG;
        *out={}; out->parent_unit_id=-1; out->program_list_id=ProgramId; text16(out->name,"ChipCore"); return V3_OK;
    }
    static v3_result V3_API list(void*,int32_t i,v3_program_list_info* out) {
        if (i || !out) return V3_INVALID_ARG;
        *out={}; out->id=ProgramId; out->programCount=kProgramCount; text16(out->name,"Factory Patches"); return V3_OK;
    }
    static v3_result V3_API program(void*,int32_t list,int32_t i,v3_str_128 out) {
        if (list!=ProgramId || i<0 || i>=kProgramCount || !out) return V3_INVALID_ARG;
        text16(out,programs[i].name); return V3_OK;
    }
    static v3_result V3_API noInfo(void*,int32_t,int32_t,const char*,v3_str_128) { return V3_FALSE; }
    static v3_result V3_API noNames(void*,int32_t,int32_t) { return V3_FALSE; }
    static v3_result V3_API noName(void*,int32_t,int32_t,int16_t,v3_str_128) { return V3_FALSE; }
    static v3_result V3_API select(void*,int32_t id) { return id==0 ? V3_OK : V3_FALSE; }
    static v3_result V3_API bus(void*,int32_t type,int32_t dir,int32_t bus,int32_t ch,int32_t* id) {
        if (!id || type!=V3_EVENT || dir!=V3_INPUT || bus || ch<0 || ch>=16) return V3_FALSE;
        *id=0; return V3_OK;
    }
    static v3_result V3_API noData(void*,int32_t,int32_t,v3_bstream**) { return V3_NOT_IMPLEMENTED; }
    inline static const v3_edit_controller_cpp controlTable{unknown,base,
        {restore,unusedState,unusedState,count,info,display,parse,toPlain,toNorm,get,set,setHandler,noView}};
    inline static const v3_midi_mapping_cpp midiTable{unknown,{mapping}};
    inline static const v3_unit_information_cpp unitTable{unknown,
        {one,unit,one,list,program,noInfo,noNames,noName,root,select,bus,noData}};
    Face controlFace{&controlTable,this}, midiFace{&midiTable,this}, unitFace{&unitTable,this};
public:
    ~Controller() override { if (handler) v3_cpp_obj_unref(handler); }
    Face* interface(const v3_tuid id) override {
        if (v3_tuid_match(id,v3_edit_controller_iid) || v3_tuid_match(id,v3_funknown_iid) ||
            v3_tuid_match(id,v3_plugin_base_iid)) return &controlFace;
        if (v3_tuid_match(id,v3_midi_mapping_iid)) return &midiFace;
        if (v3_tuid_match(id,v3_unit_information_iid)) return &unitFace;
        return nullptr;
    }
};
} // namespace desktop
