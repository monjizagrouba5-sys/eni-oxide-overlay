
// ================================================================================
// Original upload at: @imguisource_bot
// Channels: @ImGui_Source_FIXNEY (ImGui Source), @il2cpp_src (shit src 🧨)
// ================================================================================

// Low-level IL2CPP helpers for Chicken Gun 6.0.31 (arm64-v8a).
#pragma once

#include <cstdint>
#include <cstddef>
#include <cstring>
#include <string>
#include "cg_offsets.hpp"

namespace cg {

// POD HFA types matching Unity/IL2CPP arm64 calling convention.
struct Vec2 { float x, y; };
struct Vec3 { float x, y, z; };
struct Quat { float x, y, z, w; };

static inline Vec3 vadd(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Vec3 vsub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Vec3 vmul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline float vdot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float vlen(Vec3 a) { return __builtin_sqrtf(vdot(a, a)); }
static inline float vdist(Vec3 a, Vec3 b) { return vlen(vsub(a, b)); }

extern uintptr_t g_base;

// Locate libil2cpp.so base address (call once at library load).
bool init_il2cpp();

inline void* A(uint32_t rva) { return (void*)(g_base + rva); }

template <typename T>
inline T F(uint32_t rva) { return reinterpret_cast<T>(g_base + rva); }

template <typename T>
inline T rd(void* p) {
    T v{};
    if (p) std::memcpy(&v, p, sizeof(T));
    return v;
}

template <typename T>
inline void wr(void* p, T v) {
    if (p) std::memcpy(p, &v, sizeof(T));
}

inline void* rdp(void* p, uint32_t off) {
    return p ? *(void**)((uintptr_t)p + off) : nullptr;
}

// Runtime metadata helpers (RVA 0x218367C / 0x21837F8).
void init_metadata(void* cell);
void init_class(void* klass);

// Resolves a metadata usage slot (base + slot_rva) and returns the Il2CppClass static_fields.
void* get_static_fields(uint32_t slot_rva);
// Returns the object stored in static_fields[0] (singleton), fully initialized, or nullptr.
void* get_object(uint32_t slot_rva);

// Il2CppString (UTF-16) -> UTF-8, length-capped.
std::string read_string(void* il2cpp_str);
// Class name of an object (for logging / sanity checks).
std::string object_class_name(void* obj);

// System.Collections.Generic.List<T>
int list_size(void* list);
void* list_get(void* list, int index);

// Il2CppArray
int array_len(void* arr);
void* array_get(void* arr, int index);

} // namespace cg
