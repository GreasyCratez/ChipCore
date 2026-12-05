// SPDX-License-Identifier: MIT
// Desktop VST3 module: independent ABI definitions supplied by DPF/Travesty.
#include "controller.hpp"
#include "processor.hpp"
#include <new>

#ifndef CHIPCORE_VERSION
#define CHIPCORE_VERSION "1.0.0"
#endif
namespace desktop {
class Factory final : public Object {
    static v3_result V3_API info(void*,v3_factory_info* f) {
        if (!f) return V3_INVALID_ARG;
        *f={}; std::strcpy(f->vendor,"GreasyCratez"); f->flags=0x10; return V3_OK;
    }
    static int32_t V3_API count(void*) { return 2; }
    static v3_result V3_API info2(void*,int32_t i,v3_class_info_2* f) {
        if (!f || i<0 || i>=2) return V3_INVALID_ARG;
        *f={}; std::memcpy(f->class_id,i?controllerId:componentId,16);
        f->cardinality=0x7fffffff; std::strcpy(f->category,i?"Component Controller Class":"Audio Module Class");
        std::strcpy(f->name,i?"ChipCore Controller":"ChipCore"); std::strcpy(f->vendor,"GreasyCratez");
        if (!i) std::strcpy(f->sub_categories,"Instrument|Synth");
        std::strcpy(f->version,CHIPCORE_VERSION); std::strcpy(f->sdk_version,"VST 3.7"); return V3_OK;
    }
    static v3_result V3_API klass(void* s,int32_t i,v3_class_info* f) {
        v3_class_info_2 k{}; if (!f || info2(s,i,&k)!=V3_OK) return V3_INVALID_ARG;
        *f={}; std::memcpy(f->class_id,k.class_id,16); f->cardinality=k.cardinality;
        std::strcpy(f->category,k.category); std::strcpy(f->name,k.name); return V3_OK;
    }
    static v3_result V3_API create(void*,const v3_tuid id,const v3_tuid iid,void** out) {
        if (!out) return V3_INVALID_ARG;
        *out=nullptr; Object* o=nullptr;
        try {
            if (v3_tuid_match(id,componentId)) o=new Processor;
            else if (v3_tuid_match(id,controllerId)) o=new Controller;
            else return V3_NO_INTERFACE;
        } catch (...) { return V3_NOMEM; }
        *out=o->interface(iid);
        if (!*out) { delete o; return V3_NO_INTERFACE; }
        return V3_OK;
    }
    static v3_result V3_API info3(void* s,int32_t i,v3_class_info_3* f) {
        v3_class_info_2 k{}; if (!f || info2(s,i,&k)!=V3_OK) return V3_INVALID_ARG;
        *f={}; std::memcpy(f->class_id,k.class_id,16); f->cardinality=k.cardinality;
        std::strcpy(f->category,k.category); std::strcpy(f->sub_categories,k.sub_categories);
        // Class metadata strings are 64 UTF-16 code units; all literals above are shorter.
        text16(f->name,k.name); text16(f->vendor,k.vendor); text16(f->version,k.version);
        text16(f->sdk_version,k.sdk_version); return V3_OK;
    }
    static v3_result V3_API host(void*,v3_funknown**) { return V3_OK; }
    inline static const v3_plugin_factory_cpp table{unknown,{info,count,klass,create},{info2},{info3,host}};
    Face face{&table,this};
public:
    Face* interface(const v3_tuid id) override {
        if (v3_tuid_match(id,v3_plugin_factory_iid) || v3_tuid_match(id,v3_plugin_factory_2_iid) ||
            v3_tuid_match(id,v3_plugin_factory_3_iid) || v3_tuid_match(id,v3_funknown_iid)) return &face;
        return nullptr;
    }
};
}

#if defined(_WIN32)
# define EXPORT extern "C" __declspec(dllexport)
EXPORT bool InitDll() { return true; }
EXPORT bool ExitDll() { return true; }
#else
# define EXPORT extern "C" __attribute__((visibility("default")))
# ifdef __APPLE__
EXPORT bool bundleEntry(void*) { return true; }
EXPORT bool bundleExit() { return true; }
# else
EXPORT bool ModuleEntry(void*) { return true; }
EXPORT bool ModuleExit() { return true; }
# endif
#endif
EXPORT void* V3_API GetPluginFactory() {
    auto* f=new(std::nothrow) desktop::Factory;
    return f ? f->interface(v3_plugin_factory_iid) : nullptr;
}
