#pragma once
// GAME-SPECIFIC: GTA VI, Xbox build 1794606036 only (image size 0x0B06D000). Sky and atmosphere colour, rebuilt from
// Menyoo DX12 v3.1.6-v3.1.8 (MIT, Copyright (c) 2026 joeplenty, https://github.com/joeplenty/menyoo-dx12: hook.rs
// compute_sky_tc_channels / apply_sky_tc_color_overlay / install_sky_tc_hook, addresses from its v3.1.8 rvas.json).
//
// The game applies the time-cycle keyframe at the call at RVA 0x494CB3 (to 0x52A99C0). The call is pointed at a stub
// that jumps to Wrapper: the game's own function runs first, then, while a colour is set, eight RGB triples of the two
// keyframe buffers (RVA 0xAB48D40 and 0xAB4A400) are overwritten: Rayleigh scatter, Mie haze, three sky tints, two
// night-sky colours and the moon glow. Off puts the original call back; the next frame the game's own colours return.
//
// The call and its target are checked before anything is bound; the writes are under SEH, and a fault switches the
// feature off for the session.
//
// Engine function (bound in gta6_profile.cpp):
//   VI_SKY_COLOR(i32 on, f32 r, f32 g, f32 b) -> i32   r, g, b 0..1.5. 1 on, 0 off, < 0: not available or faulted.

#include "core/log.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace shvi::gta6::sky {

inline constexpr std::uint32_t kImageSize = 0x0B06D000u;
inline constexpr std::uintptr_t kCallSite = 0x00494CB3, kTarget = 0x052A99C0, kBufA = 0x0AB48D40, kBufB = 0x0AB4A400;
inline constexpr std::uint32_t kOffsets[8] = {0x62C, 0x644, 0x6C4, 0x6D0, 0x6DC, 0x708, 0x718, 0x74C};
inline constexpr std::int32_t kUnavailable = -1, kFault = -2, kNotGameThread = -3;

inline std::uintptr_t g_base = 0;
inline bool g_ready = false, g_patched = false;
inline std::atomic<bool> g_on{false}, g_faulted{false};
inline std::atomic<std::uint32_t> g_rgb[3] = {};
inline std::uint8_t* g_stub = nullptr;  // never freed: a render thread could be inside it
inline std::int32_t g_origRel = 0;

inline float Clamp(float v) { return std::isfinite(v) ? (v < 0.f ? 0.f : v > 1.5f ? 1.5f : v) : 0.5f; }
inline float Get(int i) {
    float f;
    const std::uint32_t u = g_rgb[i].load(std::memory_order_relaxed);
    std::memcpy(&f, &u, 4);
    return f;
}

// Menyoo's channel mix (compute_sky_tc_channels).
inline void Channels(float r, float g, float b, float out[8][3]) {
    const float in[3] = {r, g, b};
    for (int c = 0; c < 3; ++c) {
        const float v = in[c];
        out[0][c] = v * 0.96f;          // rayleigh
        out[1][c] = 0.18f + v * 0.62f;  // mie scatter
        out[2][c] = out[3][c] = out[4][c] = 0.30f + v * 1.15f;  // tints
        out[5][c] = v * 0.48f;          // night 1
        out[6][c] = v * 0.64f;          // night 2
        out[7][c] = 0.22f + v * 0.88f;  // moon
    }
}
inline bool SehOverlay(const float ch[8][3]) {
    __try {
        for (std::uintptr_t buf : {g_base + kBufA, g_base + kBufB})
            for (int i = 0; i < 8; ++i) {
                volatile float* dst = reinterpret_cast<volatile float*>(buf + kOffsets[i]);
                dst[0] = ch[i][0];
                dst[1] = ch[i][1];
                dst[2] = ch[i][2];
            }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
using TargetFn = std::uint64_t(__fastcall*)(std::uint64_t, std::uint64_t, std::uint64_t, std::uint64_t);
inline std::uint64_t __fastcall Wrapper(std::uint64_t a1, std::uint64_t a2, std::uint64_t a3, std::uint64_t a4) {
    const std::uint64_t ret = reinterpret_cast<TargetFn>(g_base + kTarget)(a1, a2, a3, a4);
    if (g_on.load(std::memory_order_acquire) && !g_faulted.load(std::memory_order_relaxed)) {
        float ch[8][3];
        Channels(Get(0), Get(1), Get(2), ch);
        if (!SehOverlay(ch)) {
            g_faulted.store(true);
            g_on.store(false);
        }
    }
    return ret;
}

inline std::uint8_t* AllocNear(std::uintptr_t at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const std::uintptr_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000;
    const std::uintptr_t lo = at > 0x7FF00000ull ? at - 0x7FF00000ull : gran, hi = at + 0x7FF00000ull;
    for (std::uintptr_t d = gran; d < 0x7FF00000ull; d += gran)
        for (int sgn = 0; sgn < 2; ++sgn) {
            const std::uintptr_t a = sgn ? ((at + d) & ~(gran - 1)) : ((at - d) & ~(gran - 1));
            if (a < lo || a > hi) continue;
            MEMORY_BASIC_INFORMATION mi;
            if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi)) || mi.State != MEM_FREE) continue;
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
                return static_cast<std::uint8_t*>(p);
        }
    return nullptr;
}
inline bool SehRead(std::uintptr_t a, void* out, std::size_t n) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool WriteRel(std::int32_t rel) {
    void* at = reinterpret_cast<void*>(g_base + kCallSite + 1);
    DWORD old = 0;
    if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = true;
    __try {
        *static_cast<volatile std::int32_t*>(at) = rel;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    DWORD tmp = 0;
    VirtualProtect(at, 4, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, 4);
    return ok;
}

inline bool Install(std::uintptr_t image, std::size_t size) {
    g_base = image;
    g_ready = false;
    std::uint8_t op = 0;
    std::int32_t rel = 0;
    float probe = 0.f;
    const bool ok = size == kImageSize && SehRead(image + kCallSite, &op, 1) && op == 0xE8 && SehRead(image + kCallSite + 1, &rel, 4) &&
                    image + kCallSite + 5 + std::int64_t(rel) == image + kTarget && SehRead(image + kBufA + kOffsets[7], &probe, 4) &&
                    SehRead(image + kBufB + kOffsets[7], &probe, 4);
    if (ok) g_origRel = rel;
    g_ready = ok;
    SHVI_LOG("gta6: sky colour %s", ok ? "on (time-cycle call matches)" : "off (time-cycle call differs, or another mod changed it)");
    return ok;
}
inline bool Arm() {
    if (g_patched) return true;
    if (!g_stub) {
        g_stub = AllocNear(g_base + kCallSite);
        if (!g_stub) return false;
        static const std::uint8_t jmp[] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};  // jmp [rip]; dq Wrapper
        std::memcpy(g_stub, jmp, sizeof jmp);
        const std::uint64_t to = reinterpret_cast<std::uint64_t>(&Wrapper);
        std::memcpy(g_stub + sizeof jmp, &to, 8);
        FlushInstructionCache(GetCurrentProcess(), g_stub, 16);
    }
    const std::int64_t rel = std::int64_t(reinterpret_cast<std::uintptr_t>(g_stub)) - std::int64_t(g_base + kCallSite + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) return false;
    if (!WriteRel(std::int32_t(rel))) return false;
    g_patched = true;
    return true;
}
inline void Disarm() {
    if (g_patched && WriteRel(g_origRel)) g_patched = false;
}
inline std::int32_t Set(bool on, float r, float g, float b) {
    if (!g_ready) return kUnavailable;
    if (g_faulted.load()) {
        Disarm();
        return kFault;
    }
    if (!on) {
        g_on.store(false, std::memory_order_release);
        Disarm();
        return 0;
    }
    const float v[3] = {Clamp(r), Clamp(g), Clamp(b)};
    for (int i = 0; i < 3; ++i) {
        std::uint32_t u;
        std::memcpy(&u, &v[i], 4);
        g_rgb[i].store(u, std::memory_order_relaxed);
    }
    if (!Arm()) {
        SHVI_LOG("gta6: sky colour: the call couldn't be redirected");
        return kFault;
    }
    g_on.store(true, std::memory_order_release);
    return 1;
}

}  // namespace shvi::gta6::sky
