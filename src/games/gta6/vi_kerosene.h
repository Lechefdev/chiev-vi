#pragma once
// GAME-SPECIFIC: GTA VI, Xbox build 1794606036 only (image size 0x0B06D000). Three engine features rebuilt from
// Kerosene (MIT, Copyright (c) ACDevkit and the Kerosene contributors, https://github.com/ACDevkit/Kerosene):
//
// First person (Kerosene src/firstperson.cpp, research/camera/NOTES.md; the fields and the call were found by
// ChuangHoward902/first-person-native, MIT). The game has a whole first-person view but no setting for it. Its camera
// component (vtable RVA 0x65B7D70) has +0x98 the current view mode (0 third, 2 first person) and +0xA8 the requested
// mode (-1 none). The component is caught once by pointing the call at RVA 0x4224457 (rcx = the component) at a
// 21-byte stub for one camera frame; the original call target goes back at once. A request of -1 never switches back,
// so Off asks for 0, waits until the mode leaves 2 (at most 2 s), then puts -1 back.
//
// Snow level (Kerosene src/weather.cpp, research/weather/NOTES.md): the game works the snow level out every frame in
// 0x1F6D020 as `override >= 0 ? override : the weather's`, the override a float at RVA 0xAB46408 that starts at -0.01
// and that nothing else writes. Snow on cars and on the ground.
//
// MetaPed (Kerosene src/metaped.cpp, arcalone's approach in Kerosene issue #13): clothes off and on the live ped, in
// place, with the game's own routines; no respawn, so the character stays where it stands.
//   0x027AB720 void (CPed*, const {u32* categories; u32 count; u32 pad}*, removedOut* or null, u8 flags 0x1D)
//   0x00FE83B0 MetaPed object from the ped's ECS handle (+0x9C); component list: count +0x160, blocks of 3 entries at
//              +0x168 + (i / 3) * 8, entry (i % 3) * 0x28, entry +0 the definition, definition +0x54 the category
//   dressing: a look inventory (0x01AD8D40), tied to the ped (0x01AD8A60), filled with items (0x02772770; no item:
//              the ped's own record of its look), built asynchronously (0x027993D0); the game's own completion
//              (0x0384FD20) puts it on the ped.
//
// Every routine's first bytes are checked before anything is bound; every call and read is under SEH, and a fault
// switches the feature off for the session. Called only on a plugin tick (the profile checks).
//
// Engine functions (bound in gta6_profile.cpp):
//   VI_FIRST_PERSON(i32 want) -> i32    want 1: hold first person (call every frame); 0: give the view back.
//                                       > 0: 1 waiting for the camera, 2 first person, 3 switching, 4 back in third;
//                                       < 0 error
//   VI_SNOW_LEVEL(float level) -> i32   0..1 the snow level, < 0 the weather's; 1 done, < 0 error
//   VI_METAPED_LIST(lo, hi, u32* out, i32 max) -> i32       the categories the ped wears, or < 0
//   VI_METAPED_REMOVE(lo, hi, const u32* cats, i32 n) -> i32  1 done, < 0
//   VI_METAPED_DRESS(lo, hi, const u32* items, i32 n) -> i32  1 started (n 0: the ped's own look back), 0 refused, < 0

#include "core/log.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace shvi::gta6::kerosene {

inline constexpr std::int32_t kUnavailable = -1;
inline constexpr std::int32_t kFault = -3;
inline constexpr std::int32_t kUnreadable = -4;
inline constexpr std::int32_t kNoPed = -5;
inline constexpr std::int32_t kNotGameThread = -7;

inline constexpr std::uint32_t kImageSize = 0x0B06D000u;

using ResolveFn = void* (*)(const std::uint64_t* ref);

inline std::uintptr_t g_base = 0;
inline ResolveFn g_resolve = nullptr;

inline bool Readable(std::uintptr_t p, std::size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (std::uintptr_t q = p & ~std::uintptr_t(0xFFF); q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    return true;
}
inline bool Same(std::uintptr_t rva, const std::uint8_t* sig, std::size_t n) {
    return Readable(g_base + rva, n) && std::memcmp(reinterpret_cast<const void*>(g_base + rva), sig, n) == 0;
}
inline bool SehPeek(std::uintptr_t p, void* out, std::size_t n) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool SehWriteInt(std::uintptr_t a, int v) {
    __try {
        *reinterpret_cast<volatile int*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---------------------------------------------------------------- first person
namespace fp {
inline constexpr std::uintptr_t kCallSite = 0x04224457, kSwitchRva = 0x00AA00F0, kVtableRva = 0x065B7D70,
                                kUpdateRva = 0x042240E0;
inline constexpr std::uintptr_t kModeOff = 0x98, kRequestOff = 0xA8;
inline constexpr int kFirst = 2, kThird = 0;
inline constexpr std::uint8_t kCallSig[] = {0x48, 0x89, 0xF1, 0xE8, 0x94, 0xBC, 0x87, 0xFC, 0x48, 0x89, 0xF1};
inline constexpr std::uint8_t kSwitchSig[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x8B,
                                              0x89, 0xA4, 0x00, 0x00, 0x00, 0x8B, 0x9E, 0xA8, 0x00, 0x00, 0x00};
inline constexpr std::uint8_t kCompareSig[] = {0x83, 0xBE, 0x98, 0x00, 0x00, 0x00, 0x02};

struct State {
    bool ready = false, faulted = false, patched = false;
    std::uint8_t* stub = nullptr;  // never freed: a game thread could be inside it
    std::int32_t origRel = 0;
    std::uintptr_t comp = 0;
    bool applied = false;   // +0xA8 is ours
    int saved = -1;         // what +0xA8 held before
    bool restoring = false;
    ULONGLONG restoreBy = 0, nextVerify = 0;
};
inline State g;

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
inline bool WriteRel(std::int32_t rel) {
    void* at = reinterpret_cast<void*>(g_base + kCallSite + 1);
    DWORD old = 0;
    if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old)) return false;
    const bool ok = SehWriteInt(reinterpret_cast<std::uintptr_t>(at), rel);
    DWORD tmp = 0;
    VirtualProtect(at, 4, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, 4);
    return ok;
}
inline volatile std::uint64_t* Slot() { return reinterpret_cast<volatile std::uint64_t*>(g.stub + 0x40); }
inline bool Arm() {
    if (g.patched) return true;
    if (!g.stub) {
        g.stub = AllocNear(g_base + kCallSite);
        if (!g.stub) return false;
        // mov [rip+39h], rcx; jmp [rip]; dq switch
        static const std::uint8_t code[] = {0x48, 0x89, 0x0D, 0x39, 0x00, 0x00, 0x00, 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
        std::memcpy(g.stub, code, sizeof code);
        const std::uint64_t target = g_base + kSwitchRva;
        std::memcpy(g.stub + sizeof code, &target, 8);
        std::memset(g.stub + 0x40, 0, 8);
        FlushInstructionCache(GetCurrentProcess(), g.stub, 0x48);
    }
    const std::int64_t rel = std::int64_t(reinterpret_cast<std::uintptr_t>(g.stub)) - std::int64_t(g_base + kCallSite + 5);
    if (rel < INT32_MIN || rel > INT32_MAX) return false;
    *Slot() = 0;
    if (!WriteRel(std::int32_t(rel))) return false;
    g.patched = true;
    return true;
}
inline void Disarm() {
    if (g.patched && WriteRel(g.origRel)) g.patched = false;
}
inline bool IsComponent(std::uintptr_t c) {
    std::uint64_t vt = 0;
    return c > 0x10000 && SehPeek(c, &vt, 8) && vt == g_base + kVtableRva;
}
inline bool ReadInt(std::uintptr_t a, int* v) { return SehPeek(a, v, 4); }
inline std::int32_t Fault(const char* what) {
    g.faulted = true;
    g.applied = false;
    g.comp = 0;
    Disarm();
    SHVI_LOG("gta6: first person: fault (%s), off for this session", what);
    return kFault;
}
inline bool Install() {
    g = State{};
    const bool ok = Same(kCallSite - 3, kCallSig, sizeof kCallSig) && Same(kSwitchRva, kSwitchSig, sizeof kSwitchSig) &&
                    Same(kSwitchRva + 0x41, kCompareSig, sizeof kCompareSig);
    std::uint64_t slot5 = 0;
    g.ready = ok && SehPeek(g_base + kVtableRva + 5 * 8, &slot5, 8) && slot5 == g_base + kUpdateRva &&
              SehPeek(g_base + kCallSite + 1, &g.origRel, 4);
    SHVI_LOG("gta6: first person %s", g.ready ? "on (camera code matches)" : "off (camera code differs, or another mod changed it)");
    return g.ready;
}
// The caught component, catching it again when needed. 0 while waiting.
inline std::uintptr_t Component(ULONGLONG now) {
    if (g.comp && !IsComponent(g.comp)) { g.comp = 0; g.applied = false; g.restoring = false; }
    if (g.patched) {
        const std::uintptr_t c = static_cast<std::uintptr_t>(*Slot());
        if (c && IsComponent(c)) {
            Disarm();
            g.nextVerify = now + 3000;
            if (c != g.comp) {
                g.comp = c;
                g.applied = false;
                g.restoring = false;
                int req = -1;
                ReadInt(c + kRequestOff, &req);
                g.saved = req == kFirst ? -1 : req;
                SHVI_LOG("gta6: first person: camera component %p (request %d)", reinterpret_cast<void*>(c), req);
            }
        }
    } else if (!g.comp || now >= g.nextVerify) {
        if (!Arm()) g.nextVerify = now + 30000;
    }
    return g.comp;
}
inline std::int32_t PutBack(ULONGLONG now) {
    if (!g.applied || !g.comp) { g.applied = false; return 4; }
    g.applied = false;
    int cur = 0;
    if (!ReadInt(g.comp + kRequestOff, &cur)) return Fault("read request");
    if (cur != kFirst) return 4;  // the game changed it itself
    const int to = g.saved >= 0 && g.saved != kFirst ? g.saved : kThird;
    if (!SehWriteInt(g.comp + kRequestOff, to)) return Fault("restore request");
    g.restoring = to != g.saved;
    g.restoreBy = now + 2000;
    return 3;
}
inline std::int32_t FinishRestore(ULONGLONG now) {
    if (!g.restoring) return 4;
    if (!g.comp || !IsComponent(g.comp)) { g.restoring = false; return 4; }
    int m = 0, req = 0;
    if (!ReadInt(g.comp + kModeOff, &m) || !ReadInt(g.comp + kRequestOff, &req)) return Fault("read mode");
    if (m == kFirst && now < g.restoreBy) return 3;
    if (req == kThird && !SehWriteInt(g.comp + kRequestOff, g.saved)) return Fault("write request");
    g.restoring = false;
    return 4;
}
inline std::int32_t Set(std::int32_t want) {
    if (!g.ready) return kUnavailable;
    if (g.faulted) return kFault;
    const ULONGLONG now = GetTickCount64();
    if (!want) {
        std::int32_t r = g.applied ? PutBack(now) : FinishRestore(now);
        if (r == 4) Disarm();
        return r;
    }
    const std::uintptr_t c = Component(now);
    if (!c) return 1;
    g.restoring = false;
    int req = 0;
    if (!ReadInt(c + kRequestOff, &req)) return Fault("read request");
    if (req != kFirst) {
        if (!g.applied) g.saved = req;
        if (!SehWriteInt(c + kRequestOff, kFirst)) return Fault("write request");
    }
    g.applied = true;
    int m = 0;
    ReadInt(c + kModeOff, &m);
    return m == kFirst ? 2 : 3;
}
}  // namespace fp

// ---------------------------------------------------------------- snow level
namespace snow {
inline constexpr std::uintptr_t kReaderRva = 0x01F6D020, kOverrideRva = 0x0AB46408;
inline constexpr std::uint8_t kReaderSig[] = {0x48, 0x83, 0xEC, 0x28, 0xC5, 0xFA, 0x10, 0x05, 0xDC, 0x93, 0xBD, 0x08};
inline bool g_ready = false;
inline bool Install() {
    g_ready = Same(kReaderRva, kReaderSig, sizeof kReaderSig) && Readable(g_base + kOverrideRva, 4);
    SHVI_LOG("gta6: snow level %s", g_ready ? "on" : "off (code differs)");
    return g_ready;
}
inline std::int32_t Set(float level) {
    if (!g_ready) return kUnavailable;
    if (level < 0.0f) level = -0.01f;  // the game's own "the weather decides"
    if (level > 1.0f) level = 1.0f;
    __try {
        *reinterpret_cast<volatile float*>(g_base + kOverrideRva) = level;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_ready = false;
        return kFault;
    }
}
}  // namespace snow

// ---------------------------------------------------------------- MetaPed (clothes on the live ped)
namespace metaped {
inline constexpr std::uintptr_t kMetaRva = 0x00FE83B0, kRemoveRva = 0x027AB720;
inline constexpr std::uintptr_t kNewInvRva = 0x01AD8D40, kAttachRva = 0x01AD8A60, kFillRva = 0x02772770, kBuildRva = 0x027993D0,
                                kBuiltRva = 0x0384FD20, kCopy20Rva = 0x02FA9450, kFailedRva = 0x02799220, kCopy4Rva = 0x013B41F0,
                                kNopRva = 0x00004380, kPedPoolRva = 0x0ABB6918;
inline constexpr std::uint8_t kMetaSig[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00};
inline constexpr std::uint8_t kRemoveSig[] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x85, 0xC9, 0x74, 0x48,
                                              0x83, 0x7A, 0x08, 0x00, 0x48, 0x89, 0xD7, 0x74, 0x3F, 0x8B, 0xA9, 0x9C, 0x00, 0x00, 0x00};
inline constexpr std::uint8_t kNewInvSig[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE};
inline constexpr std::uint8_t kAttachSig[] = {0x41, 0xB0, 0x02, 0xE9, 0xA8, 0x03, 0x00, 0x00};
inline constexpr std::uint8_t kFillSig[] = {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xA8};
inline constexpr std::uint8_t kBuildSig[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0x89, 0xCE};
inline constexpr std::uint8_t kBuiltSig[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x78, 0x44, 0x8B, 0x01, 0x49, 0x81, 0xF8, 0xFF, 0xFF, 0x01,
                                             0x00, 0x0F, 0x84, 0xDA, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x15, 0xDB, 0x6B, 0x36, 0x07};
inline constexpr std::uint8_t kCopy20Sig[] = {0x48, 0x85, 0xC9, 0x74, 0x0E, 0x8B, 0x02, 0x89, 0x01};
inline constexpr std::uint8_t kFailedSig[] = {0x8B, 0x09, 0xE9, 0x99, 0x92, 0xFD, 0xFF};
inline constexpr std::uint8_t kCopy4Sig[] = {0x48, 0x85, 0xC9, 0x74, 0x04, 0x8B, 0x02, 0x89, 0x01, 0xC3};
inline constexpr std::uint8_t kNopSig[] = {0xC3};
inline constexpr std::uint32_t kEcsOff = 0x9C, kCountOff = 0x160, kBlocksOff = 0x168, kEntrySize = 0x28, kCatOff = 0x54;
inline constexpr std::uint32_t kMaxComponents = 512;
inline constexpr std::uint8_t kFlags = 0x1D;

struct Slice { const std::uint32_t* categories; std::uint32_t count; std::uint32_t reserved; };
using MetaFn = std::uint64_t(__fastcall*)(std::uint32_t);
using RemoveFn = void(__fastcall*)(std::uint64_t, const Slice*, void*, std::uint8_t);
struct Delegate { const void* ctx; std::uint64_t invoke, copy, destroy; };
#pragma pack(push, 4)
struct BuiltCtx { std::uint32_t pedHandle, inv; std::uint8_t flag, pad[3]; std::uint32_t ref[2]; };
#pragma pack(pop)
static_assert(sizeof(BuiltCtx) == 0x14, "the game copies 0x14 bytes of this context");
using NewInvFn = std::uint64_t(__fastcall*)(std::uint32_t*, std::uint8_t*, std::uint8_t);
using AttachFn = std::uint8_t(__fastcall*)(std::uint64_t, std::uint32_t);
using FillFn = std::uint64_t(__fastcall*)(std::uint32_t, std::uint64_t, const std::uint32_t*, std::uint64_t, std::uint64_t, std::uint32_t);
using BuildFn = std::uint8_t(__fastcall*)(std::uint32_t, std::uint8_t, const Delegate*, const Delegate*);

inline bool g_ready = false, g_canDress = false, g_faulted = false;

inline bool Install() {
    g_ready = g_resolve && Same(kMetaRva, kMetaSig, sizeof kMetaSig) && Same(kRemoveRva, kRemoveSig, sizeof kRemoveSig);
    g_canDress = g_ready && Same(kNewInvRva, kNewInvSig, sizeof kNewInvSig) && Same(kAttachRva, kAttachSig, sizeof kAttachSig) &&
                 Same(kFillRva, kFillSig, sizeof kFillSig) && Same(kBuildRva, kBuildSig, sizeof kBuildSig) &&
                 Same(kBuiltRva, kBuiltSig, sizeof kBuiltSig) && Same(kCopy20Rva, kCopy20Sig, sizeof kCopy20Sig) &&
                 Same(kFailedRva, kFailedSig, sizeof kFailedSig) && Same(kCopy4Rva, kCopy4Sig, sizeof kCopy4Sig) &&
                 Same(kNopRva, kNopSig, sizeof kNopSig) && Readable(g_base + kPedPoolRva, 8);
    SHVI_LOG("gta6: clothes in place: remove %s, dress %s", g_ready ? "on" : "off", g_canDress ? "on" : "off");
    return g_ready;
}
inline std::uint64_t SehResolve(std::uint64_t lo, std::uint64_t hi) {
    const std::uint64_t ref[2] = {lo, hi};
    __try {
        return reinterpret_cast<std::uint64_t>(g_resolve(ref));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
inline std::uint64_t SehMeta(std::uint32_t ecs) {
    __try {
        return reinterpret_cast<MetaFn>(g_base + kMetaRva)(ecs);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return 0;
    }
}
// The ped's object and its MetaPed object, looked up every time (a ped can be rebuilt).
inline std::int32_t Objects(std::uint64_t lo, std::uint64_t hi, std::uint64_t* ped, std::uint64_t* meta) {
    *ped = *meta = 0;
    if (!g_ready) return kUnavailable;
    if (g_faulted) return kFault;
    *ped = SehResolve(lo, hi);
    std::uint32_t ecs = 0;
    if (*ped && Readable(*ped + kEcsOff, 4)) SehPeek(*ped + kEcsOff, &ecs, 4);
    if (ecs) *meta = SehMeta(ecs);
    if (!*ped || !*meta) return g_faulted ? kFault : kNoPed;
    return 1;
}
inline int SehList(std::uint64_t meta, std::uint32_t* out, std::int32_t max) {
    __try {
        if (!Readable(meta + kCountOff, 8)) return -1;
        const std::uint32_t count = *reinterpret_cast<const std::uint32_t*>(meta + kCountOff);
        if (count > kMaxComponents) return -1;
        int n = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint64_t blockAt = meta + kBlocksOff + std::uint64_t(i / 3) * 8;
            if (!Readable(blockAt, 8)) return -1;
            const std::uint64_t entry = *reinterpret_cast<const std::uint64_t*>(blockAt) + std::uint64_t(i % 3) * kEntrySize;
            if (!Readable(entry, 8)) return -1;
            const std::uint64_t def = *reinterpret_cast<const std::uint64_t*>(entry);
            if (!Readable(def + kCatOff, 4)) return -1;
            if (n < max) out[n++] = *reinterpret_cast<const std::uint32_t*>(def + kCatOff);
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
inline std::int32_t List(std::uint64_t lo, std::uint64_t hi, std::uint32_t* out, std::int32_t max) {
    std::uint64_t ped = 0, meta = 0;
    if (std::int32_t r = Objects(lo, hi, &ped, &meta); r < 0) return r;
    if (!out || max <= 0) return kUnreadable;
    const int n = SehList(meta, out, max);
    return n < 0 ? kUnreadable : n;
}
inline bool SehRemove(std::uint64_t ped, const Slice* s) {
    __try {
        reinterpret_cast<RemoveFn>(g_base + kRemoveRva)(ped, s, nullptr, kFlags);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return false;
    }
}
inline std::int32_t Remove(std::uint64_t lo, std::uint64_t hi, const std::uint32_t* cats, std::int32_t n) {
    if (!cats || n <= 0) return 1;
    std::uint64_t ped = 0, meta = 0;
    if (std::int32_t r = Objects(lo, hi, &ped, &meta); r < 0) return r;
    const Slice s{cats, static_cast<std::uint32_t>(n), 0};
    if (!SehRemove(ped, &s)) {
        SHVI_LOG("gta6: clothes in place: removal faulted, off for this session");
        return kFault;
    }
    return 1;
}
// 1 started, 0 the game said no, -1 a fault. refs: count {item, style} pairs (count 0: the ped's own look).
inline int SehDress(std::uint64_t ped, const std::uint32_t* refs, std::uint32_t count) {
    __try {
        const std::uint64_t pool = *reinterpret_cast<const std::uint64_t*>(g_base + kPedPoolRva);
        if (!pool) return 0;
        const std::uint64_t base = *reinterpret_cast<const std::uint64_t*>(pool);
        const std::uint32_t size = *reinterpret_cast<const std::uint32_t*>(pool + 8);
        const std::uint64_t flags = *reinterpret_cast<const std::uint64_t*>(pool + 0x28);
        if (!base || !size || !flags || ped < base) return 0;
        const std::uint32_t idx = std::uint32_t((ped - base) / size) & 0x1FFFF;
        const std::uint32_t handle = (*reinterpret_cast<const std::uint32_t*>(flags + std::uint64_t(idx) * 4) & 0xFFFE0000u) | idx;
        std::uint32_t inv = 0xFFFFFFFFu;
        std::uint8_t created = 0;
        reinterpret_cast<NewInvFn>(g_base + kNewInvRva)(&inv, &created, 2);
        if ((inv & 0xFFFF) == 0xFFFF) return 0;
        if (!reinterpret_cast<AttachFn>(g_base + kAttachRva)(ped, inv)) return 0;
        if (!count) reinterpret_cast<FillFn>(g_base + kFillRva)(inv, ped, nullptr, 0, 0, 0);
        for (std::uint32_t i = 0; i < count; ++i) reinterpret_cast<FillFn>(g_base + kFillRva)(inv, ped, refs + 2 * i, 0, 0, 0);
        BuiltCtx built{handle, inv, 0, {0, 0, 0}, {0u, 0u}};
        const std::uint32_t failedCtx = inv;
        const Delegate onBuilt{&built, g_base + kBuiltRva, g_base + kCopy20Rva, g_base + kNopRva};
        const Delegate onFailed{&failedCtx, g_base + kFailedRva, g_base + kCopy4Rva, g_base + kNopRva};
        if (!reinterpret_cast<BuildFn>(g_base + kBuildRva)(inv, 1, &onBuilt, &onFailed)) return 0;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}
inline std::int32_t Dress(std::uint64_t lo, std::uint64_t hi, const std::uint32_t* items, std::int32_t n) {
    if (!g_canDress) return kUnavailable;
    if (n < 0 || n > 64 || (n > 0 && !items)) return kUnreadable;
    std::uint64_t ped = 0, meta = 0;
    if (std::int32_t r = Objects(lo, hi, &ped, &meta); r < 0) return r;
    std::uint32_t refs[128] = {};  // {item, style 0: the item's own}
    for (std::int32_t i = 0; i < n; ++i) refs[2 * i] = items[i];
    const int r = SehDress(ped, refs, static_cast<std::uint32_t>(n));
    if (r < 0) SHVI_LOG("gta6: clothes in place: dressing faulted, off for this session");
    return r < 0 ? kFault : r;
}
}  // namespace metaped

// Checks the build and every routine. Returns a bit set: 1 first person, 2 snow, 4 clothes remove, 8 clothes dress.
inline int Install(std::uintptr_t image, std::size_t size, ResolveFn resolve) {
    g_base = 0;
    g_resolve = resolve;
    if (size != kImageSize) {
        SHVI_LOG("gta6: Kerosene engine features off (image size 0x%zX, not 0x%X)", size, kImageSize);
        return 0;
    }
    g_base = image;
    int can = 0;
    if (fp::Install()) can |= 1;
    if (snow::Install()) can |= 2;
    if (metaped::Install()) can |= 4;
    if (metaped::g_canDress) can |= 8;
    return can;
}

}  // namespace shvi::gta6::kerosene
