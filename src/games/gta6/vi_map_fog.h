#pragma once
// GAME-SPECIFIC: GTA VI, Xbox build 1794606036 only. The map's fog of war: reveal all of it, and put it back.
//
// The fog manager is *(image + 0x7BC7EA8), what 0x1417133C0 returns (`mov rax, [rip + ...]; ret`). Its fogs ("layers")
// are in a hash map: buckets at +0x120, bucket count (u32) at +0x128, a node {u32 key, layer at +0x08, next at +0x10}.
// The story registers one fog, 0x36548962 (read in the running game on 2026-12-05, and Menyoo DX12's `fow_map_primary`).
// A layer, from the game's own code:
//   +0xD8 enabled: 0x141B152C0 (layer table, count, key, u8) writes it, for every layer when the key is 0; it is what
//         _SET_MINIMAP_FOW_SHOULD_UPDATE(bool, Hash) does (0x1444EDEB0). While 0, exploring does not update the fog.
//   +0xDD revealed all: 0x142A61840 reads it for the story fog and answers 1.0 when it is set; the game's fog reset
//         (0x142A772F0, behind RESET_MINIMAP_FOW) clears it.
// The manager's +0xF1 and +0x110 are the two bytes Menyoo DX12 calls the fog's render gate (full map and minimap). The
// game's own code: 0x140963964 / 0x14096396A copy +0xF1 into +0x110 on each update, 0x1410DD100 reads +0x110 (the fog is
// drawn when it is clear), 0x145840FD1 clears +0xF1 on its event 0x20; the manager itself is the static object at
// image + 0x7457BC0 (the global is set at 0x14583FEFB).
// The +0xD8 put back is the one from when the reveal started: a fog a mission had paused then stays paused.
//
// Reveal: Menyoo DX12's "Reveal Entire Map" (MIT, Copyright (c) 2026 joeplenty, src/hook.rs write_fow_render_gate and
// apply_set_reveal_full_map): every layer revealed all and not enabled, both manager bytes set. Unlike Menyoo, the bytes
// it replaces are kept and put back when it is switched off, so a fog the game had revealed or paused stays that way.
// Byte writes only, under SEH, on the plugin tick (callers check). Menyoo re-applies it every 60 ticks when the game has
// undone it; the trainer's toggle re-applies it on its interval.
//
// Engine functions (bound in gta6_profile.cpp):
//   VI_MAP_FOG_REVEAL(bool on) -> i32   1 done (on: the layers revealed; off: what was kept put back), or < 0
//   VI_MAP_FOG_STATE() -> i32           bit 0 every layer revealed all and not enabled, bit 1 both manager bytes set,
//                                       bits 8..15 the number of layers; or < 0

#include "core/log.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace shvi::gta6::map_fog {

inline constexpr std::int32_t kUnavailable = -1;    // not bound in this build
inline constexpr std::int32_t kNoManager = -2;      // the manager or its layer table is not there yet
inline constexpr std::int32_t kUnreadable = -4;     // a read or write faulted
inline constexpr std::int32_t kNotGameThread = -7;  // called outside a plugin tick

inline constexpr std::uint32_t kStoryFog = 0x36548962u;
inline constexpr std::uint32_t kManagerGlobalRva = 0x07BC7EA8;
inline constexpr std::uint32_t kTableOffset = 0x120, kCountOffset = 0x128;
inline constexpr std::uint32_t kLayerEnabled = 0xD8, kLayerRevealedAll = 0xDD;
inline constexpr std::uint32_t kGateA = 0xF1, kGateB = 0x110;  // Menyoo DX12's fow_mgr_hide_flag_off / _hide_render_off

// The code this file relies on, checked before anything is bound.
inline constexpr std::uint32_t kGetManagerRva = 0x017133C0;  // mov rax, [rip + 0x064B4AE1] (= image + 0x7BC7EA8); ret
inline constexpr std::uint8_t kGetManagerBytes[] = {0x48, 0x8B, 0x05, 0xE1, 0x4A, 0x4B, 0x06, 0xC3};
inline constexpr std::uint32_t kSetEnabledWriteRva = 0x01B15305;  // mov r11, [r8+8]; mov [r11+0D8h], r9b
inline constexpr std::uint8_t kSetEnabledWriteBytes[] = {0x4D, 0x8B, 0x58, 0x08, 0x45, 0x88, 0x8B, 0xD8, 0x00, 0x00, 0x00};
inline constexpr std::uint32_t kRevealedAllRva = 0x02A61840;  // story fog lookup, then cmp byte [rax+0DDh], 0
inline constexpr std::uint8_t kRevealedAllBytes[] = {
    0xC5, 0xF8, 0x57, 0xC0, 0x85, 0xD2, 0x74, 0x2F, 0x41, 0x89, 0xD0, 0xB8, 0x62, 0x89, 0x54, 0x36, 0x31, 0xD2,
    0x41, 0xF7, 0xF0, 0x48, 0x8B, 0x04, 0xD1, 0x48, 0x85, 0xC0, 0x74, 0x19, 0x81, 0x38, 0x62, 0x89, 0x54, 0x36,
    0x75, 0x1B, 0x48, 0x8B, 0x40, 0x08, 0x80, 0xB8, 0xDD, 0x00, 0x00, 0x00, 0x00};
inline constexpr std::uint32_t kResetClearRva = 0x02A77375;  // mov word [rbx+0DBh], 100h; mov byte [rbx+0DDh], 0
inline constexpr std::uint8_t kResetClearBytes[] = {0x66, 0xC7, 0x83, 0xDB, 0x00, 0x00, 0x00, 0x00, 0x01,
                                                    0xC6, 0x83, 0xDD, 0x00, 0x00, 0x00, 0x00};

inline constexpr int kMaxLayers = 32;

struct Kept {
    std::uintptr_t layer = 0;
    std::uint8_t enabled = 0, revealedAll = 0;
};
struct State {
    std::uintptr_t managerGlobal = 0;  // 0: not installed
    bool on = false;
    std::uint8_t gateA = 0, gateB = 0;  // the manager bytes before the reveal
    Kept kept[kMaxLayers] = {};
    int keptCount = 0;
};
inline State g_state;

inline bool PlausiblePtr(std::uintptr_t p) { return p >= 0x10000 && p < 0x7FFFFFFF0000ull && (p & 7) == 0; }

inline bool SehMatch(std::uintptr_t at, const std::uint8_t* want, std::size_t n) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(at), want, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Every layer of the manager, at most `max` (bucket walk as the game's own lookups do it). -1 on a fault.
inline int SehLayers(std::uintptr_t manager, std::uintptr_t* out, int max) {
    __try {
        const auto table = *reinterpret_cast<const std::uintptr_t*>(manager + kTableOffset);
        const auto count = *reinterpret_cast<const std::uint32_t*>(manager + kCountOffset);
        if (!PlausiblePtr(table) || count == 0 || count > 4096) return 0;
        int n = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            auto node = *reinterpret_cast<const std::uintptr_t*>(table + 8ull * i);
            for (int hops = 0; PlausiblePtr(node) && hops < 64; ++hops) {
                const auto layer = *reinterpret_cast<const std::uintptr_t*>(node + 0x08);
                if (PlausiblePtr(layer) && n < max) out[n++] = layer;
                node = *reinterpret_cast<const std::uintptr_t*>(node + 0x10);
            }
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

inline bool SehReadByte(std::uintptr_t at, std::uint8_t* out) {
    __try {
        *out = *reinterpret_cast<const volatile std::uint8_t*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool SehWriteByte(std::uintptr_t at, std::uint8_t v) {
    __try {
        *reinterpret_cast<volatile std::uint8_t*>(at) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline std::uintptr_t SehManager(std::uintptr_t global) {
    __try {
        const auto m = *reinterpret_cast<const std::uintptr_t*>(global);
        return PlausiblePtr(m) ? m : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

inline const Kept* FindKept(const State& s, std::uintptr_t layer) {
    for (int i = 0; i < s.keptCount; ++i)
        if (s.kept[i].layer == layer) return &s.kept[i];
    return nullptr;
}

inline std::int32_t Reveal(bool on) {
    State& s = g_state;
    if (!s.managerGlobal) return kUnavailable;
    const std::uintptr_t m = SehManager(s.managerGlobal);
    if (!m) return kNoManager;
    std::uintptr_t layers[kMaxLayers];
    const int n = SehLayers(m, layers, kMaxLayers);
    if (n < 0) return kUnreadable;
    if (on) {
        if (n == 0) return kNoManager;
        const bool first = !s.on;
        if (first) {
            s.keptCount = 0;
            if (!SehReadByte(m + kGateA, &s.gateA) || !SehReadByte(m + kGateB, &s.gateB)) return kUnreadable;
            // From here the kept bytes are the game's: a later call (after a partial failure) must not keep ours.
            s.on = true;
        }
        for (int i = 0; i < n; ++i) {
            // A layer met for the first time (also one the game adds later) keeps the bytes it had.
            if (!FindKept(s, layers[i]) && s.keptCount < kMaxLayers) {
                Kept k{layers[i]};
                if (!SehReadByte(layers[i] + kLayerEnabled, &k.enabled) ||
                    !SehReadByte(layers[i] + kLayerRevealedAll, &k.revealedAll))
                    return kUnreadable;
                s.kept[s.keptCount++] = k;
            }
            if (!SehWriteByte(layers[i] + kLayerRevealedAll, 1) || !SehWriteByte(layers[i] + kLayerEnabled, 0))
                return kUnreadable;
        }
        if (!SehWriteByte(m + kGateA, 1) || !SehWriteByte(m + kGateB, 1)) return kUnreadable;
        s.on = true;
        if (first) SHVI_LOG("gta6: map fog: revealed (%d layer(s); render gate bytes were %u, %u)", n, s.gateA, s.gateB);
        return 1;
    }
    if (!s.on) return 1;
    if (n == 0) return kNoManager;  // the layers are not there (a load): keep what was kept and try again later
    // Put back what the reveal replaced, for the layers still there.
    int restored = 0;
    for (int i = 0; i < n; ++i) {
        const Kept* k = FindKept(s, layers[i]);
        if (!k) continue;
        if (!SehWriteByte(layers[i] + kLayerRevealedAll, k->revealedAll) || !SehWriteByte(layers[i] + kLayerEnabled, k->enabled))
            return kUnreadable;
        ++restored;
    }
    if (!SehWriteByte(m + kGateA, s.gateA) || !SehWriteByte(m + kGateB, s.gateB)) return kUnreadable;
    s.on = false;
    s.keptCount = 0;
    SHVI_LOG("gta6: map fog: put back (%d layer(s))", restored);
    return 1;
}

inline std::int32_t StateBits() {
    const State& s = g_state;
    if (!s.managerGlobal) return kUnavailable;
    const std::uintptr_t m = SehManager(s.managerGlobal);
    if (!m) return kNoManager;
    std::uintptr_t layers[kMaxLayers];
    const int n = SehLayers(m, layers, kMaxLayers);
    if (n < 0) return kUnreadable;
    bool all = n > 0;
    for (int i = 0; i < n && all; ++i) {
        std::uint8_t revealed = 0, enabled = 1;
        if (!SehReadByte(layers[i] + kLayerRevealedAll, &revealed) || !SehReadByte(layers[i] + kLayerEnabled, &enabled))
            return kUnreadable;
        all = revealed != 0 && enabled == 0;
    }
    std::uint8_t a = 0, b = 0;
    if (!SehReadByte(m + kGateA, &a) || !SehReadByte(m + kGateB, &b)) return kUnreadable;
    return (all ? 1 : 0) | (a && b ? 2 : 0) | (n & 0xFF) << 8;
}

// Checks the game code this file relies on. True when VI_MAP_FOG_* can be bound.
inline bool Install(std::uintptr_t image, std::size_t size) {
    g_state = State{};
    if (size < kManagerGlobalRva + 8) return false;
    auto at = [image](std::uint32_t rva) { return image + rva; };
    const bool ok = SehMatch(at(kGetManagerRva), kGetManagerBytes, sizeof(kGetManagerBytes)) &&
                    SehMatch(at(kSetEnabledWriteRva), kSetEnabledWriteBytes, sizeof(kSetEnabledWriteBytes)) &&
                    SehMatch(at(kRevealedAllRva), kRevealedAllBytes, sizeof(kRevealedAllBytes)) &&
                    SehMatch(at(kResetClearRva), kResetClearBytes, sizeof(kResetClearBytes));
    if (ok) g_state.managerGlobal = at(kManagerGlobalRva);
    SHVI_LOG("gta6: map fog reveal %s (game code %s build 1794606036)", ok ? "on" : "off", ok ? "matches" : "differs from");
    return ok;
}

}  // namespace shvi::gta6::map_fog
