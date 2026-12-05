// SPDX-License-Identifier: MIT
#pragma once
#include "travesty/audio_processor.h"
#include "travesty/component.h"
#include "travesty/edit_controller.h"
#include "travesty/factory.h"
#include "travesty/unit.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>

namespace desktop {
// Separate component and controller, with IDs fixed across revisions and architectures.
constexpr v3_tuid componentId = V3_ID(0x5E65021Bu,0x68B24C1Du,0xA79723BCu,0x9DE146E7u);
constexpr v3_tuid controllerId = V3_ID(0x5E65021Bu,0x68B24C1Du,0xA79723BCu,0x9DE146E8u);
inline void text16(int16_t* out, const char* text) {
    size_t i = 0;
    for (; i < 127 && text[i]; ++i) out[i] = static_cast<unsigned char>(text[i]);
    out[i] = 0;
}

// Each COM-style interface has a first-word pointer to its ABI table. All the
// interfaces on one object share a refcount and canonical IUnknown identity.
struct Object;
struct Face { const void* table; Object* owner; };
struct Object {
    std::atomic<uint32_t> refs{1};
    virtual Face* interface(const v3_tuid iid) = 0;
    virtual ~Object() = default;
};
template<class T> T& owner(void* self) { return *static_cast<T*>(static_cast<Face*>(self)->owner); }
inline v3_result V3_API query(void* self, const v3_tuid iid, void** out) {
    if (!out) return V3_INVALID_ARG;
    auto& o = owner<Object>(self);
    *out = o.interface(iid);
    if (!*out) return V3_NO_INTERFACE;
    ++o.refs;
    return V3_OK;
}
inline uint32_t V3_API retain(void* self) { return ++owner<Object>(self).refs; }
inline uint32_t V3_API release(void* self) {
    auto& o = owner<Object>(self);
    auto n = --o.refs;
    if (!n) delete &o;
    return n;
}
constexpr v3_funknown unknown{query,retain,release};
inline v3_result V3_API init(void*,v3_funknown**) { return V3_OK; }
inline v3_result V3_API term(void*) { return V3_OK; }
constexpr v3_plugin_base base{init,term};
} // namespace desktop
