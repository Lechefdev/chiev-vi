// The vehicle-creation VM wrapper for Xbox build 1794606036, built from the ped wrapper. No game code is
// modified. (The names keep "experiment" from when it was opt-in; it was confirmed in game on 2026-11-27.)
#pragma once
#include "games/gta6/vi_script.h"
#include <array>
#include <algorithm>
#include <cstddef>
#include <optional>

namespace shvi::gta6::vehicle_experiment {
inline constexpr std::uint32_t kSentinel = 0xFFFFFF01u;
inline constexpr std::uint32_t kProgram = 0x48391B87u;
inline constexpr std::uint32_t kCodeSize = 0x30528u, kPedOffset = 0x18247u;
inline constexpr std::uint32_t kTaskType = 0xAFAu;
inline bool ValidTaskType(std::uint32_t handle, std::uint32_t baseToken, std::uint32_t baseHandle) {
    return handle == kTaskType && baseToken == 0x8000002Fu && baseHandle == 0x8000002Eu;
}
inline constexpr std::array<std::uint8_t, 35> kPedWrapper{{
    0x37,0xAB,0x95,0x7A,0x08,0xB0,0x17,0xE0,0x5E,0xA4,0xEB,0x85,0xC2,0x1C,0xE0,0xAB,
    0x9D,0xAA,0x66,0x33,0x47,0x96,0x6D,0xA7,0xB6,0x1F,0xCD,0x35,0xA8,0x8B,0x22,0x47,
    0xB5,0x8D,0xE6}};
// The donor copies 13 caller cells, appends a closed task type, calls a 14-cell native and returns.
inline std::optional<std::array<std::uint8_t, 35>> Build(const std::uint8_t* donor, std::size_t n) {
    if (!donor || n != kPedWrapper.size() || !std::equal(kPedWrapper.begin(), kPedWrapper.end(), donor))
        return std::nullopt;
    auto bytes = kPedWrapper;
    auto operand = [&](std::size_t at, std::uint32_t value) {
        for (unsigned i = 0; i < 4; ++i)
            bytes[at + 2 + i] = static_cast<std::uint8_t>((value >> (8 * i)) * 0x65u) ^ script::kXboxKeys.a[i];
    };
    operand(19, kTaskType);
    operand(25, 0x4A80260u);
    return bytes;
}

// Give one item (a weapon) through VI_GIVE_ITEM_TO_PED_ASYNC(ped (2 cells), 48-byte block (6), cancellation
// token, task type) = 10 cells. The same donor, three operands changed: the push of caller cells 3.. (case 7,
// operand byte 1) takes 6 cells instead of 10, so cells 0..8 reach the native; the native is the give-item
// handler with argc 10; the task type stays the donor's own closed Task<Ped> (0x517), the type the ped wrapper
// already passes. The caller still passes 13 cells (the frame is unchanged); cells 9..12 are ignored.
inline constexpr std::uint32_t kItemSentinel = 0xFFFFFF02u;
inline constexpr std::uint32_t kItemNative = 0x4A87F20u;
inline constexpr std::uint8_t kItemArgc = 10;
inline constexpr std::uint8_t kItemPushed = 6;     // caller cells 3..8
inline constexpr std::uint32_t kItemTaskType = 0x517u;
inline std::optional<std::array<std::uint8_t, 35>> BuildItem(const std::uint8_t* donor, std::size_t n) {
    if (!donor || n != kPedWrapper.size() || !std::equal(kPedWrapper.begin(), kPedWrapper.end(), donor))
        return std::nullopt;
    auto bytes = kPedWrapper;
    auto put = [&](std::size_t at, unsigned index, std::uint8_t value) {
        bytes[at + 2 + index] = static_cast<std::uint8_t>(value * 0x65u) ^ script::kXboxKeys.a[index];
    };
    put(15, 1, kItemPushed);
    for (unsigned i = 0; i < 4; ++i) put(25, i, static_cast<std::uint8_t>(kItemNative >> (8 * i)));
    put(25, 4, kItemArgc);
    return bytes;
}

// Change the player's model through SET_PLAYER_MODEL(player, model, flag) = 3 cells, no return value. The
// donor pushes caller cells 0..2, then the counted run (case 7), then its constant (case 47), and the native
// takes the top argc cells. With a run of one cell the top three are caller cell 2 (player index), caller
// cell 3 (64-bit model key) and the donor's own constant, kept as it is (a known-valid operand), which the
// flag reads as non-zero. retc 0: the native returns nothing; cells 0..1 stay below and the wrapper returns
// one of them. The game ignored the same native called from the plugin's thread (2026-12-04).
inline constexpr std::uint32_t kModelSentinel = 0xFFFFFF03u;
inline constexpr std::uint32_t kModelNative = 0x44FCDC0u;
inline constexpr std::uint8_t kModelArgc = 3, kModelRetc = 0;
inline constexpr std::uint8_t kModelPushed = 1;  // caller cell 3
inline constexpr std::size_t kModelPlayerCell = 2, kModelKeyCell = 3;
inline std::optional<std::array<std::uint8_t, 35>> BuildModel(const std::uint8_t* donor, std::size_t n) {
    if (!donor || n != kPedWrapper.size() || !std::equal(kPedWrapper.begin(), kPedWrapper.end(), donor))
        return std::nullopt;
    auto bytes = kPedWrapper;
    auto put = [&](std::size_t at, unsigned index, std::uint8_t value) {
        bytes[at + 2 + index] = static_cast<std::uint8_t>(value * 0x65u) ^ script::kXboxKeys.a[index];
    };
    put(15, 1, kModelPushed);
    for (unsigned i = 0; i < 4; ++i) put(25, i, static_cast<std::uint8_t>(kModelNative >> (8 * i)));
    put(25, 4, kModelArgc);
    put(25, 5, kModelRetc);
    return bytes;
}

// Become another person: the engine's own player switch, called directly (no script function). Build 1794606036:
//   the player is one pointer, g_playerPed (rva 0xAB56E38): PLAYER_PED_ID (0x5172940) and GET_PLAYER_PED(0)
//   (0x4B0330) both return it; one static initialiser clears it, and only 0x56FAD00 sets it at run time.
//   0xCA4970(ped, on) sets or clears the ped's player flag (+0x31 bit 0x10) and rebuilds its control for it.
//   0x56FAD00(ped) stores ped in g_playerPed and registers it with the player systems.
//   The game's own switch (0x104BFC1, 0x56FACA0) is: CA4970(old, 0); [new ped already flagged]; 56FAD00(new).
//   For a person who was never a player the flag is set first: CA4970(npc, 1).
// args[0..1] the person's 16-byte reference; ret[0]: 1 switched, 2 already the player, 0 refused.
inline constexpr std::uint32_t kBecomeSentinel = 0xFFFFFF04u;
inline constexpr std::uintptr_t kPlayerPedGlobal = 0xAB56E38u, kSetPlayerFlag = 0xCA4970u, kSetPlayerPed = 0x56FAD00u;
inline constexpr std::array<std::uint8_t, 8> kSetPlayerFlagHead{{0x8A, 0x41, 0x31, 0x41, 0x89, 0xD0, 0x84, 0xD2}};
inline constexpr std::array<std::uint8_t, 11> kSetPlayerPedHead{{0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x48, 0x8D, 0x0D}};
inline constexpr std::uint32_t kPedClassHash = 0x94821659u;  // atStringHash("CPed"), the IsA argument
// The engine's full player switch (caller 0x1EBAB20): with flags bit 1 set and bit 0 clear it clears the old
// player's flag (0xCA4970), sets the new player up (0x10D5B60), sets the global (0x56FAD00) and runs 0x56FAFB0 on
// the new player's entity id. Setting only the global (run 2026-12-06) crashed at image+0x27F256B: a lookup of
// component 0x33 by the person's entity id (+0x9C) came back null.
inline constexpr std::uintptr_t kFullPlayerSwitch = 0x56FACA0u;
inline constexpr std::array<std::uint8_t, 10> kFullPlayerSwitchHead{{0x56, 0x48, 0x83, 0xEC, 0x20, 0xF6, 0xC2, 0x02, 0x74, 0x40}};
// The full switch still crashed (run 2026-12-06 02:47, same image+0x27F256B): it does not give the person component
// 0x33. 0x4DA6540(u32 entityId) is the game's read-only lookup of that component (world 3, slot 0x33 of the dense
// index table, 0 when the entity has none); the code that crashed reads [component + 0x10C8] and then +0xFC0 from it.
// Ordinary people have no such component (only the game's own playable characters get one), so Become refuses them
// (result 3) instead of switching.
inline constexpr std::uintptr_t kPlayerComponentLookup = 0x4DA6540u;
inline constexpr std::array<std::uint8_t, 12> kPlayerComponentLookupHead{{0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00}};
inline constexpr std::size_t kPlayerComponentField = 0x10C8, kEntityIdOffset = 0x9C;

// The wrappers in one blob, so one placement serves all: vehicle at +0, item give at +kItemAt, player model
// at +kModelAt.
inline constexpr std::size_t kItemAt = 0x28;
inline constexpr std::size_t kModelAt = 0x50;
inline std::optional<std::array<std::uint8_t, kModelAt + 35>> BuildBlob(const std::uint8_t* donor, std::size_t n) {
    auto vehicle = Build(donor, n);
    auto item = BuildItem(donor, n);
    auto model = BuildModel(donor, n);
    if (!vehicle || !item || !model) return std::nullopt;
    std::array<std::uint8_t, kModelAt + 35> blob{};
    std::copy(vehicle->begin(), vehicle->end(), blob.begin());
    std::copy(item->begin(), item->end(), blob.begin() + kItemAt);
    std::copy(model->begin(), model->end(), blob.begin() + kModelAt);
    return blob;
}
}  // namespace shvi::gta6::vehicle_experiment
