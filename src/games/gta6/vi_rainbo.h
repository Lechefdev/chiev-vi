#pragma once
// GAME-SPECIFIC: GTA VI, Xbox build 1794606036 only (image size 0x0B06D000). Rainbomizer: random traffic and random
// people, rebuilt from Menyoo DX12 v3.1.8 (MIT, Copyright (c) 2026 joeplenty, https://github.com/joeplenty/menyoo-dx12:
// hook.rs rainbo_veh_create_detour / rainbo_ped_street_detour / rainbo_ped_inline_detour / patch_rainbo_callsite /
// scan_rainbo_model_candidates_once_locked, addresses from its v3.1.8 rvas.json).
//
// The game creates ambient cars through one function (RVA 0x7920B0) called from four places, and street people through
// another (RVA 0x9AC2E0, street, scenario and two ambient callers) plus one inline queue (RVA 0x3B1F0A0). Those calls are
// pointed at small stubs: before the game's function runs, the model id in its parameters is swapped for a model that is
// already loaded (checked with the game's own is-loaded function at RVA 0x5F30E0), so nothing new is streamed.
// Only ambient traffic is changed (mission and script cars keep their model); drivers and passengers are left alone, so
// a car is never driven by an animal. Off puts the original calls back.
//
// Every call is checked to still point at its expected function before anything is changed; reads and writes of the
// game's data are under SEH, and a fault switches the feature off for the session.
//
// Engine function (bound in gta6_profile.cpp):
//   VI_RAINBOMIZER(i32 traffic, i32 people) -> i32   bit 0 traffic on, bit 1 people on; < 0: not available or faulted.
//   Called again while on (every second or so) to refresh the list of loaded models.

#include "games/gta6/vi_sky.h"

#include <atomic>
#include <cstdint>
#include <vector>

namespace shvi::gta6::rainbo {

inline constexpr std::uint32_t kImageSize = 0x0B06D000u;
inline constexpr std::uintptr_t kVehTarget = 0x007920B0, kPedTarget = 0x009AC2E0, kInlineTarget = 0x03B1F0A0, kIsLoaded = 0x005F30E0;
inline constexpr std::uintptr_t kVehSites[] = {0x030FF904, 0x0310BB03, 0x0311A762, 0x0311BCDC};
inline constexpr std::uintptr_t kPedSites[] = {0x03B3AC7E, 0x02F35C16, 0x02F2C8E5, 0x056E377F};  // street, scenario, ambient 5, 6
inline constexpr std::uintptr_t kInlineSite = 0x03B53381;
inline constexpr std::uintptr_t kMiBitset = 0x076D5CC0, kMiArray = 0x076D5C98, kMiStride = 0x076D5CA0, kMiBuckets = 0x076D5CD0,
                                kMiBucketCount = 0x076D5CD4;
inline constexpr std::uint32_t kVehModelOff = 0x630, kVehPopOff = 0x634, kMiType = 0x99, kMiVehType = 0x1DC, kMiAnimalAudio = 0x194;
inline constexpr std::uint64_t kProtag0 = 0x6B13B6B43F959856ull, kProtag1 = 0xFBF1DAE41545B75Dull;
inline constexpr std::int32_t kUnavailable = -1, kFault = -2, kNotGameThread = -3;
inline constexpr int kPoolCap = 64;

struct Site {
    std::uintptr_t at = 0;
    std::int32_t origRel = 0;
    bool ok = false, patched = false;
};

inline std::uintptr_t g_base = 0;
inline bool g_ready = false, g_scanned = false;
inline Site g_veh[4], g_ped[4], g_inline;
inline std::uint8_t* g_stubs = nullptr;  // never freed: a game thread could be inside a stub
inline std::atomic<bool> g_trafficOn{false}, g_pedsOn{false}, g_faulted{false};
inline std::atomic<std::uint32_t> g_vehPool[kPoolCap] = {}, g_pedPool[kPoolCap] = {};
inline std::atomic<int> g_vehLen{0}, g_pedLen{0};
inline std::atomic<std::uint64_t> g_rng{0x9E3779B97F4A7C15ull};
inline std::atomic<std::uint32_t> g_vehSwaps{0}, g_pedSwaps{0};
inline std::vector<std::uint32_t> g_vehCands, g_pedCands, g_vehStage, g_pedStage;
inline std::size_t g_vehCursor = 0, g_pedCursor = 0;

inline std::uint64_t NextRand() {
    std::uint64_t prev = g_rng.load(std::memory_order_relaxed), x;
    do {
        x = prev;
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
    } while (!g_rng.compare_exchange_weak(prev, x, std::memory_order_relaxed));
    return x;
}
inline bool SehIsLoaded(std::uint32_t id, bool* loaded) {
    __try {
        *loaded = reinterpret_cast<std::uint8_t(__fastcall*)(std::uint32_t)>(g_base + kIsLoaded)(id) != 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// A loaded model from the pool, or 0 (Menyoo's pick_loaded_model_from_pool).
inline std::uint32_t Pick(std::atomic<std::uint32_t>* pool, std::atomic<int>& lenA) {
    const int len = lenA.load(std::memory_order_acquire);
    if (len <= 0 || len > kPoolCap || g_faulted.load(std::memory_order_relaxed)) return 0;
    const int start = static_cast<int>(NextRand() % static_cast<std::uint64_t>(len));
    for (int p = 0; p < len && p < 6; ++p) {
        const std::uint32_t id = pool[(start + p) % len].load(std::memory_order_relaxed);
        bool loaded = false;
        if (id && (id & 0x3FFFFF) != 0x3FFFFF && SehIsLoaded(id, &loaded) && loaded) return id;
    }
    return 0;
}
inline void SehSwapVeh(std::uint8_t* params) {
    __try {
        const std::uint32_t pop = *reinterpret_cast<const std::uint32_t*>(params + kVehPopOff);
        if (pop == 7 || pop == 9) return;  // mission and script cars
        if (const std::uint32_t id = Pick(g_vehPool, g_vehLen)) {
            *reinterpret_cast<std::uint32_t*>(params + kVehModelOff) = id;
            g_vehSwaps.fetch_add(1, std::memory_order_relaxed);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted.store(true);
    }
}
inline void SehSwapInline(std::uint8_t* params) {
    __try {
        const std::uint16_t pop = *reinterpret_cast<const std::uint16_t*>(params);
        if (pop != 1 && pop != 5) return;  // ambient people only
        if (const std::uint32_t id = Pick(g_pedPool, g_pedLen)) {
            *reinterpret_cast<std::uint32_t*>(params + 0x0C) = id;
            g_pedSwaps.fetch_add(1, std::memory_order_relaxed);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted.store(true);
    }
}
inline bool Usable(const void* p) {
    const auto a = reinterpret_cast<std::uintptr_t>(p);
    return a > 0x10000 && a < 0x00007FFFFFFFFFFFull;
}

inline std::int32_t __fastcall VehDetour(const std::uint8_t* a, const std::uint8_t* b, std::uint8_t* params, std::uint8_t* out) {
    if (g_trafficOn.load(std::memory_order_relaxed) && Usable(params)) SehSwapVeh(params);
    return reinterpret_cast<std::int32_t(__fastcall*)(const std::uint8_t*, const std::uint8_t*, std::uint8_t*, std::uint8_t*)>(
        g_base + kVehTarget)(a, b, params, out);
}
inline void __fastcall PedDetour(std::uint8_t* out, const std::uint32_t* modelId, const float* mtx) {
    std::uint32_t swapped = 0;
    if (g_pedsOn.load(std::memory_order_relaxed) && Usable(modelId) && (swapped = Pick(g_pedPool, g_pedLen)) != 0) {
        modelId = &swapped;
        g_pedSwaps.fetch_add(1, std::memory_order_relaxed);
    }
    reinterpret_cast<void(__fastcall*)(std::uint8_t*, const std::uint32_t*, const float*)>(g_base + kPedTarget)(out, modelId, mtx);
}
inline std::uint64_t __fastcall InlineDetour(std::uint8_t* queue, std::uint8_t* params, std::uint8_t* meta) {
    if (g_pedsOn.load(std::memory_order_relaxed) && Usable(params)) SehSwapInline(params);
    return reinterpret_cast<std::uint64_t(__fastcall*)(std::uint8_t*, std::uint8_t*, std::uint8_t*)>(g_base + kInlineTarget)(queue, params, meta);
}

inline bool CheckSite(Site& s, std::uintptr_t rva, std::uintptr_t target) {
    s = Site{};
    s.at = g_base + rva;
    std::uint8_t op = 0;
    std::int32_t rel = 0;
    s.ok = sky::SehRead(s.at, &op, 1) && op == 0xE8 && sky::SehRead(s.at + 1, &rel, 4) &&
           s.at + 5 + std::int64_t(rel) == g_base + target;
    s.origRel = rel;
    return s.ok;
}
inline bool WriteRel(Site& s, std::int32_t rel) {
    void* at = reinterpret_cast<void*>(s.at + 1);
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
inline void Patch(Site& s, const std::uint8_t* stub) {
    if (!s.ok || s.patched || !stub) return;
    const std::int64_t rel = std::int64_t(reinterpret_cast<std::uintptr_t>(stub)) - std::int64_t(s.at + 5);
    if (rel >= INT32_MIN && rel <= INT32_MAX && WriteRel(s, std::int32_t(rel))) s.patched = true;
}
inline void Unpatch(Site& s) {
    if (s.patched && WriteRel(s, s.origRel)) s.patched = false;
}
inline bool MakeStubs() {
    if (g_stubs) return true;
    g_stubs = sky::AllocNear(g_base + kVehSites[0]);
    if (!g_stubs) return false;
    const void* to[3] = {reinterpret_cast<const void*>(&VehDetour), reinterpret_cast<const void*>(&PedDetour),
                         reinterpret_cast<const void*>(&InlineDetour)};
    static const std::uint8_t jmp[] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};  // jmp [rip]; dq detour
    for (int i = 0; i < 3; ++i) {
        std::memcpy(g_stubs + i * 0x10, jmp, sizeof jmp);
        const std::uint64_t a = reinterpret_cast<std::uint64_t>(to[i]);
        std::memcpy(g_stubs + i * 0x10 + sizeof jmp, &a, 8);
    }
    FlushInstructionCache(GetCurrentProcess(), g_stubs, 0x30);
    return true;
}

// Every vehicle and person model the game knows (Menyoo's scan_rainbo_model_candidates_once_locked), read once.
struct Found {
    std::uint32_t id;
    std::uint8_t kind;  // 1 road vehicle, 2 person, 0 skip
};
inline bool SehScan(std::vector<Found>& out) {
    __try {
        const std::uint32_t buckets = *reinterpret_cast<const std::uint32_t*>(g_base + kMiBucketCount);
        const std::uintptr_t bitset = *reinterpret_cast<const std::uintptr_t*>(g_base + kMiBitset);
        const std::uintptr_t array = *reinterpret_cast<const std::uintptr_t*>(g_base + kMiArray);
        std::uint32_t stride = *reinterpret_cast<const std::uint32_t*>(g_base + kMiStride);
        if (stride < 8 || stride > 64) stride = 8;
        if (!buckets || buckets > 65536 || bitset < 0x10000 || array < 0x10000) return false;
        for (std::uint32_t b = 0; b < buckets; ++b) {
            const std::uintptr_t ba = g_base + kMiBuckets + std::uintptr_t(b) * 0x58;
            const std::uint32_t cnt = *reinterpret_cast<const std::uint32_t*>(ba + 0x0C);
            const std::uintptr_t hashes = *reinterpret_cast<const std::uintptr_t*>(ba + 0x10);
            const std::uintptr_t ids = *reinterpret_cast<const std::uintptr_t*>(ba + 0x20);
            if (!cnt || cnt > 65536 || hashes < 0x10000 || ids < 0x10000) continue;
            for (std::uint32_t i = 0; i < cnt && out.size() < 32768; ++i) {
                const std::uint64_t h = reinterpret_cast<const std::uint64_t*>(hashes)[i];
                if (!h || h == kProtag0 || h == kProtag1) continue;
                const std::uint32_t raw = reinterpret_cast<const std::uint32_t*>(ids)[i];
                const std::uint32_t idx = raw & 0x3FFFFF;
                if (idx == 0x3FFFFF || !(reinterpret_cast<const std::uint8_t*>(bitset)[idx >> 3] & (1u << (idx & 7)))) continue;
                const std::uintptr_t mi = *reinterpret_cast<const std::uintptr_t*>(array + std::uintptr_t(idx) * stride);
                if (mi < 0x10000) continue;
                const std::uint8_t type = *reinterpret_cast<const std::uint8_t*>(mi + kMiType) & 7;
                if (type == 5) {
                    const std::uint8_t vt = *reinterpret_cast<const std::uint8_t*>(mi + kMiVehType);
                    out.push_back({raw, std::uint8_t(vt == 0 || vt == 2 || vt == 7 ? 1 : 0)});  // cars, bikes, quads
                } else if (type == 6) {
                    // Animals have an animal voice set; only people go in (a dog never walks the street as a person).
                    out.push_back({raw, std::uint8_t(*reinterpret_cast<const std::uint32_t*>(mi + kMiAnimalAudio) == 0 ? 2 : 0)});
                }
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline void ScanOnce() {
    if (g_scanned) return;
    g_scanned = true;
    std::vector<Found> found;
    found.reserve(8192);
    const bool ok = SehScan(found);
    std::size_t skipped = 0;
    for (const Found& f : found) {
        if (f.kind == 1) g_vehCands.push_back(f.id);
        else if (f.kind == 2) g_pedCands.push_back(f.id);
        else ++skipped;
    }
    SHVI_LOG("gta6: rainbomizer: %s, %zu road vehicles, %zu people, %zu others left out", ok ? "model list read" : "model list read failed",
             g_vehCands.size(), g_pedCands.size(), skipped);
}
// Which of those are loaded right now, a slice per call (Menyoo's refresh_rainbo_loaded_pools_locked).
inline void RefreshPool(const std::vector<std::uint32_t>& cands, std::size_t& cursor, std::vector<std::uint32_t>& stage,
                        std::atomic<std::uint32_t>* pool, std::atomic<int>& len) {
    if (cands.empty()) return;
    constexpr std::size_t kSlice = 512;
    const std::size_t start = cursor < cands.size() ? cursor : 0, end = start + kSlice < cands.size() ? start + kSlice : cands.size();
    for (std::size_t i = start; i < end && stage.size() < kPoolCap; ++i) {
        bool loaded = false;
        if (!SehIsLoaded(cands[i], &loaded)) {
            g_faulted.store(true);
            return;
        }
        if (loaded) stage.push_back(cands[i]);
    }
    const bool finished = end >= cands.size() || stage.size() >= kPoolCap;
    if (finished || (len.load() == 0 && !stage.empty())) {
        const int n = static_cast<int>(stage.size() < kPoolCap ? stage.size() : kPoolCap);
        for (int i = 0; i < n; ++i) pool[i].store(stage[i], std::memory_order_relaxed);
        len.store(n, std::memory_order_release);
    }
    if (finished) {
        cursor = 0;
        stage.clear();
    } else {
        cursor = end;
    }
}

inline bool Install(std::uintptr_t image, std::size_t size) {
    g_base = image;
    g_ready = false;
    if (size != kImageSize) return false;
    int veh = 0, ped = 0;
    for (int i = 0; i < 4; ++i) veh += CheckSite(g_veh[i], kVehSites[i], kVehTarget);
    for (int i = 0; i < 4; ++i) ped += CheckSite(g_ped[i], kPedSites[i], kPedTarget);
    ped += CheckSite(g_inline, kInlineSite, kInlineTarget);
    std::uint8_t probe = 0;
    g_ready = (veh || ped) && sky::SehRead(image + kIsLoaded, &probe, 1);
    SHVI_LOG("gta6: rainbomizer %s (%d of 4 traffic calls, %d of 5 people calls match)", g_ready ? "on" : "off", veh, ped);
    return g_ready;
}
inline std::int32_t Set(bool traffic, bool peds) {
    if (!g_ready) return kUnavailable;
    if (g_faulted.load()) traffic = peds = false;
    if (traffic || peds) {
        ScanOnce();
        if (!MakeStubs()) return kFault;
    }
    // Pools first, so the first swapped call already has loaded models to pick from.
    if (traffic) RefreshPool(g_vehCands, g_vehCursor, g_vehStage, g_vehPool, g_vehLen);
    if (peds) RefreshPool(g_pedCands, g_pedCursor, g_pedStage, g_pedPool, g_pedLen);
    if (g_faulted.load()) traffic = peds = false;

    const bool wasT = g_trafficOn.exchange(traffic), wasP = g_pedsOn.exchange(peds);
    for (Site& s : g_veh) traffic ? Patch(s, g_stubs) : Unpatch(s);
    for (Site& s : g_ped) peds ? Patch(s, g_stubs + 0x10) : Unpatch(s);
    peds ? Patch(g_inline, g_stubs + 0x20) : Unpatch(g_inline);
    if (wasT != traffic || wasP != peds)
        SHVI_LOG("gta6: rainbomizer traffic %s (%d loaded models, %u swapped), people %s (%d loaded models, %u swapped)",
                 traffic ? "on" : "off", g_vehLen.load(), g_vehSwaps.load(), peds ? "on" : "off", g_pedLen.load(), g_pedSwaps.load());
    if (g_faulted.load()) return kFault;
    return (traffic ? 1 : 0) | (peds ? 2 : 0);
}

}  // namespace shvi::gta6::rainbo
