#pragma once
// GAME-SPECIFIC: GTA VI, Xbox build 1794606036 only. Engine functions ported from Menyoo DX12 (MIT, Copyright (c) 2026
// joeplenty, https://github.com/joeplenty/menyoo-dx12 v3.1.0): its addresses (config/rvas.json, schema 28) and order
// of operations (src/hook.rs). Each game function was read in this build before it was used here, and its bytes are
// checked before anything is bound (except the entity's own SetMatrix, a virtual call whose target is only checked to
// be in the image); where Menyoo's own reading of a function was wrong, it is said below.
//
// Mission controls (Menyoo's DispatchPauseMenuMissionAction). The pause menu's "skip / restart stage", "restart
// mission" and "quit mission" are UI script events. 0x141B96760 (mgr, u32 channel, const payload*) -> u8 dispatches one;
// the game calls it with mgr = *(image + 0x74FC240) (five of its callers load that global just before the call). The
// payload: {u32 event type 0xB841988C "item selected", u32 0, u32 item hash, u32 0, u32 0, u32 0}, on the pause channel
// 0x01C46AD2. Item hashes: skip stage 0xB0D1F534, restart stage 0x1BA4EF77, restart mission 0x686063B4, quit mission
// 0xC9738CD6. The dispatcher reads the title's TLS: plugin tick only.
// Not ported: Menyoo's "mission active" read (0x14289E1E0 reads a stat, not the running mission) and its "clear
// bounty" (0x142AF50A0 takes two arguments; Menyoo calls it with none).
//
// Day cycle speed (Menyoo's SetClockMsPerMinute). 0x1430138D0 (u32 ms) sets how many real milliseconds one game
// minute lasts (0 is ignored); the value lives at image + 0x7F028E4, read directly.
//
// Entity scale (Menyoo's SetPlayerScale, apply_entity_basis_scale). The entity's matrix rows (right +0x40, forward
// +0x50, up +0x60, each 16 bytes) are normalised and multiplied by the scale, the packed position (+0x70) kept, and the
// result given to the entity's own SetMatrix (vtable +0x170: entity, const Mat34V*, u8 1, u8 1, u8 1). Visual only:
// collision is not scaled, and the game puts the matrix back, so callers apply it every tick.
//
// Draw distance (Menyoo's SetLodScale). 0x143E57BB0 (f32) stores the scale at image + 0xA15E204 and sets bit 1 of
// image + 0xA15E238: an override for this frame only, so callers apply it every frame.
//
// Outfits (Menyoo's MetaPed outfit apply, H17). A 12-byte handle {u32 outfit, u32 key, u32 flags}:
// 0x14075E940 (handle*, u32 model id, u32 outfit hash) looks one up for a model, 0x14075F0E0 (handle*, u32 model id,
// null) picks a random one (its code checks the model is a ped's), and 0x142797AE0 (u32 token[4]*, ped, u8 2,
// const handle*, u8 detail, const u8 zero[32]*) streams and applies it (the ped is found in the ped pool). For the
// player Menyoo sets the handle's LOD bits (flags & ~0xFF0000 | 0x0F0000) and detail 2. Peds without MetaPed data
// (0x140FE83B0 (u32 entity id) returns 0: animals) are refused, as Menyoo does.
//
// Body (Menyoo's SetGranularBodyMorph, H20). 0x1427AB8D0 (ped, u64 key, f32) writes one MetaPed expression,
// key = 0x833288FB << 32 | expression hash, and 0x1427AB9E0 (ped) rebinds them, which puts the model's own values back
// (Menyoo's ResetBodyMorphs relies on it). Menyoo writes, rebinds and writes again; it keeps the values it set and
// writes them again afterwards, as the trainer does with mode 0.
//
// Undressing (Menyoo's StripPlayerClothes and its MetaPed item queue, H18). The ped's MetaPed data (0x140FE83B0) lists
// its items: u32 count at +0x160, then chunks of three 0x28-byte entries (*(data + 0x168 + i/3*8) + i%3*0x28), each
// pointing at an asset with its category at +0x54. Every category 0x1411D6060 (u32) does not call base body is removed
// in one call, 0x1427AB720 (ped, {u32* list, u32 count, u32 pad}*, u8* null, u8 0x1D). Then the bare body parts are
// fitted back (clothes hide parts of the body that would otherwise show as holes): upper and lower body (the
// protagonists' own, else the generic ones) and, for a woman, the chest detail, each the first one
// 0x140065FB0 (u8 MetaPed type, u32 item) knows. The type is 0x142799490 (u64 model hash) (1 female, 0 male): Menyoo
// passes it the ped instead of the model hash, a bug not repeated here. The protagonists: 0x144B31A90 / 0x144B31AF0
// (ped) -> u8 (male / female). An item is fitted through a 12-byte handle: 0x143E47940 (type, item, variation) -> u8
// checks the variation, 0x141A67930 (handle*, item, u8 type, variation) builds it, the player's gets every LOD
// (byte 0x0A = 0x0F), 0x1419E4DD0 (const handle*) -> u8 says whether it is streamed, 0x1407A0E80 (u8 out[32]*, handle*,
// u8 0x1D, zero16*, zero32*, zero32*) asks for it, and 0x1419E4E60 (ped, handle*, u8 replace, null, zero32*, zero32*)
// fits it (replace 1 stacks it on what is worn).
//
// Vehicle tuning (Menyoo's ScanVehicleLscMods, B3; and its variation commit, H5). 0x143816DB0 (u32 entity id,
// list*) lists the mod categories a vehicle has, 0x143817190 (u32 entity id, u32 category, list*) the items of one; both
// find the vehicle's item container through 0x144E68150, as vi_vehicle_items.h does, and grow the list {u32 capacity,
// u32 count, u32* data} with the game's heap, which 0x144D9C130 frees. The variation component is 0x144E24670 (entity
// id); 0x14114D590 (component, u8 1) applies it after mod kit, extras or toggle mods change, and reads the pointer at
// component + 0x700 without checking it (Menyoo: it crashed on boats and aircraft), so it is checked here first.
//
// Vehicle engine component (Menyoo's SetVehicleSiren, SetVehicleLightMult, SetVehicleGravityFloat). 0x144DB7A10 (entity
// id) finds it; 0x140B40850 (component, u8) sets bit 0 of its +0x220 flags to the value (the siren), 0x143D52950 (component, f32)
// sets the lights' multiplier, 0x1411D9480 (component, f32) the vehicle's gravity. The last two read the vehicle's class
// byte through the component's owner first. Menyoo clamps light to 0.5..10 and gravity to 0..35; so does this file.
//
// Sea level (Menyoo's SetSeaLevelOffset, W1). The water manager is *(image + 0x92DB3B0); its water quads are at *(+0),
// u16 count at +0x08, 0x2C bytes each, the height a float at +0x18; a 60 x 68 grid of 12-byte cells at +0x138
// {f32 min z, f32 max z, i16 quad count, i16 first quad} (the game's own walk at 0x144E600E6 reads the grid and the quad
// stride so). The byte at +0x130 says the water is loaded; +0xC150 cleared makes the game upload the quads again
// (Menyoo). Raising the sea moves every quad and every cell that has quads by the offset, from heights kept the first
// time (kept again if the game loads other quads); offset 0 puts them back.
//
// Map waypoint and ground (Menyoo's SetNewWaypoint, P4, and get_world_height_at_xy). 0x142761060 (const vec4* p1,
// const vec4* p2, f32 radius, u32 use p2, u32 flags, u32 source) sets the map waypoint (both vectors read with
// vmovaps: 16-byte aligned); Menyoo passes radius 60, 0, flags 1, source 2. 0x144F46F90 (f32 x, f32 y) -> f32 reads the
// height map.
//
// Stats (Menyoo's StatSetInt and SetGymFitnessLevels, H23). A stat id is {u32 base, u32 perm, u32 prefix}; the prefix is
// the character's stat scope (joaat "charjason" / "charlucia", which the trainer's progress code uses too). Through the
// stats interface *(image + 0xA922F98): 0x1412D0610 (id*) -> u8 says the id is valid, 0x140CA3610 (id*) -> i32 reads it,
// 0x14332F990 (id*, i32, u64 1) writes it. These change the save. The game's own STAT_ID_SET_INT path writes only while
// the byte at image + 0x85687C0 is set (0x140CA36E2 calls 0x144EDD470 -> `mov al, [..]`): the port checks it too.
//
// Game speed above 1 (Menyoo's SetTimeScale max mode). SET_TIME_SCALE's function (0x143E957B0) combines the time scales
// with a minimum, or a maximum when the u32 at image + 0xAB778B0 is not 0 (its `cmp dword [..], 0` at 0x143E957CA):
// only then can the game run faster than 1. The game sets and clears that flag itself too (0x142226A90). Menyoo's
// "weather intensity" (0x142371FF0, image + 0xAB46144) is not ported: every game read of that value treats it as a
// fraction of a day (x 86400 at 0x1423710C3, x 24 at 0x142370FD8), the offset of the weather schedule.
//
// Engine functions (bound in gta6_profile.cpp):
//   VI_MISSION_UI_ACTION(i32 action) -> i32       0 skip stage, 1 restart stage, 2 restart mission, 3 quit mission:
//                                                 1 the event was queued (whether a mission acts on it is not told),
//                                                 0 the dispatcher refused it, or < 0
//   VI_CLOCK_MS_PER_MINUTE(u32 ms) -> i64         sets it when ms > 0; the value now (before when 0 is given), or < 0
//   VI_ENTITY_SET_SCALE(ref, f32 scale) -> i32    1 done (scale clamped to 0.35..3), or < 0
//   VI_LOD_SCALE(f32 scale) -> i32                1 done for this frame (clamped to 0.1..3), or < 0
//   VI_PED_APPLY_OUTFIT(ref, u32 outfit, bool player) -> i32
//                                                 outfit 0: a random one for the ped's model. 1 applied, 0 the outfit is
//                                                 not one of this model's, or < 0
//   VI_PED_STRIP_CLOTHES(ref) -> i32               clothing categories removed (0: none worn), or < 0
//   VI_PED_REMOVE_CATEGORIES(ref, const u32* categories, i32 count, i32 reason) -> i32
//                                                 removes those MetaPed categories in one call (Menyoo: reason 1 for
//                                                 tattoos and bags, 0x1D for clothes); 1, or < 0
//   VI_PED_BASE_BODY_ITEM(ref, i32 part) -> i64    the bare body item to fit for part 0 upper, 1 lower, 2 chest detail
//                                                 (0: none for this ped), or < 0
//   VI_PED_EQUIP_METAPED_ITEM(ref, u32 item, u32 variation, bool player, bool stack) -> i32
//                                                 1 fitted, 2 not streamed yet (asked for it: call again on a later
//                                                 tick), 0 the item or variation is not this ped's, or < 0
//   VI_VEHICLE_MOD_LIST(ref, u32 category, u32* out, i32 max) -> i32
//                                                 category 0: the vehicle's mod categories, else that category's items,
//                                                 at most max written to out; how many there are, or < 0
//   VI_VEHICLE_APPLY_VARIATION(ref) -> i32        1 applied, 0 the vehicle has no variation to apply, or < 0
//   VI_WATER_SET_LEVEL(f32 offset) -> i32         1 done (-50..120 m; 0 puts the water back), or < 0
//   VI_SET_WAYPOINT(f32 x, f32 y, f32 z) -> i32    1 set, or < 0
//   VI_TIME_SCALE_MAX_MODE(bool on) -> i32        1 done (on: time scales above 1 apply), or < 0
//   VI_STAT_GET_INT(u32 base, u32 perm, u32 prefix) -> i64   the stat's value (i32), or kStatError (-2^32) + error code
//                                                 (kStatError itself: the id is not valid)
//   VI_STAT_SET_INT(u32 base, u32 perm, u32 prefix, i32 value) -> i32   1 written, 0 the id is not valid, or < 0
//                                                 (kNotThere while the game does not take stat writes)
//   VI_GROUND_HEIGHT(f32 x, f32 y) -> f32          the height map's ground there (NaN when not known)
//   VI_VEHICLE_ENGINE_SET(ref, i32 what, f32 value) -> i32
//                                                 what 0 siren (value != 0 on), 1 light multiplier, 2 gravity, 3 gravity
//                                                 back to the world's (scale x 9.8, any vehicle type): 1, or < 0
//   VI_VEHICLE_HAS_EXTRAS(ref) -> i32              1 the extras natives can be used on it, 0 not, or < 0
//   VI_PED_SET_BODY_MORPH(ref, u32 expression, f32 value, i32 mode) -> i32
//                                                 mode 0 writes only, 1 writes, rebinds and writes again, 2 only rebinds
//                                                 (the model's values back). 1 done, or < 0

#include "core/log.h"

#include <windows.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace shvi::gta6::menyoo {

inline constexpr std::int32_t kUnavailable = -1;    // not bound in this build
inline constexpr std::int32_t kNotThere = -2;       // the game object is not there (yet)
inline constexpr std::int32_t kBadArgument = -3;
inline constexpr std::int32_t kUnreadable = -4;     // a read faulted
inline constexpr std::int32_t kGameFault = -5;      // a game function faulted (caught)
inline constexpr std::int32_t kNotGameThread = -7;  // called outside a plugin tick

// ------------------------------------------------------------ checked code
inline constexpr std::uint32_t kDispatchRva = 0x01B96760;  // UI script event dispatcher (its prologue)
inline constexpr std::uint8_t kDispatchBytes[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53,
                                                  0x48, 0x81, 0xEC, 0x78, 0x01, 0x00, 0x00, 0xC5, 0x78, 0x29, 0x84, 0x24};
inline constexpr std::uint32_t kUiEventManagerRva = 0x074FC240;
inline constexpr std::uint32_t kPauseChannel = 0x01C46AD2u, kItemSelected = 0xB841988Cu;
inline constexpr std::uint32_t kMissionItems[4] = {0xB0D1F534u, 0x1BA4EF77u, 0x686063B4u, 0xC9738CD6u};

inline constexpr std::uint32_t kClockSpeedRva = 0x030138D0;  // test ecx; cmp [image+0x7F028E4], ecx; ... mov [..], esi
inline constexpr std::uint8_t kClockSpeedBytes[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x85, 0xC9, 0x74, 0x26, 0x89,
                                                    0xCE, 0x39, 0x0D, 0x03, 0xF0, 0xEE, 0x04, 0x74, 0x1C, 0x8D,
                                                    0x04, 0x36, 0x39, 0x05, 0x04, 0xF0, 0xEE, 0x04, 0x76, 0x0B};
inline constexpr std::uint32_t kClockSpeedGlobalRva = 0x07F028E4;

inline constexpr std::uint32_t kLodScaleRva = 0x03E57BB0;  // vmovss [image+0xA15E204], xmm0; or byte [..238], 2; ret
inline constexpr std::uint8_t kLodScaleBytes[] = {0xC5, 0xFA, 0x11, 0x05, 0x4C, 0x66, 0x30, 0x06,
                                                  0x80, 0x0D, 0x79, 0x66, 0x30, 0x06, 0x02, 0xC3};
inline constexpr std::uint32_t kOutfitLookupRva = 0x0075E940, kOutfitRandomRva = 0x0075F0E0, kOutfitApplyRva = 0x02797AE0,
                               kMetapedDataRva = 0x00FE83B0, kSetExprRva = 0x027AB8D0, kApplyExprsRva = 0x027AB9E0;
inline constexpr std::uint8_t kOutfitLookupBytes[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0xB8, 0x00, 0x00, 0x00, 0x00, 0x00,
                                                      0x00, 0x03, 0xFF, 0x44, 0x89, 0x01, 0x48, 0x89, 0xCE, 0x48, 0x89, 0x41};
inline constexpr std::uint8_t kOutfitRandomBytes[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x89, 0xD1, 0x4C,
                                                      0x89, 0xC7, 0xE8, 0xDD, 0x38, 0x73, 0x04, 0x48, 0x85, 0xC0, 0x74, 0x24};
inline constexpr std::uint8_t kOutfitApplyBytes[] = {0x56, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0x4D, 0x89, 0xCA,
                                                     0x45, 0x89, 0xC3, 0x4C, 0x8B, 0x8C, 0x24, 0xD8, 0x00, 0x00, 0x00, 0x44};
inline constexpr std::uint8_t kMetapedDataBytes[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00,
                                                     0x75, 0x34, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00, 0x0F, 0xAF, 0x0D, 0x01};
inline constexpr std::uint8_t kSetExprBytes[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20,
                                                 0x48, 0x85, 0xC9, 0x74, 0x35, 0x48, 0x89, 0xCF, 0x8B, 0x89, 0x9C, 0x00};
inline constexpr std::uint8_t kApplyExprsBytes[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53,
                                                    0x48, 0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC9, 0x0F, 0x84};
inline constexpr std::uint64_t kExprNamespace = 0x833288FBull << 32;

struct CodeCheck {
    std::uint32_t rva;
    std::uint8_t bytes[20];
    std::size_t n;
};
inline constexpr CodeCheck kMetapedTypeCheck{0x02799490, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x31, 0xD2, 0x45, 0x31, 0xC0, 0x31, 0xF6, 0xE8, 0x6F, 0x63, 0x92, 0xFD, 0x48, 0x85, 0xC0}, 20};
inline constexpr CodeCheck kIsBaseBodyCheck{0x011D6060, {0x56, 0x0F, 0xB7, 0x15, 0x98, 0x07, 0x98, 0x09, 0x48, 0x85, 0xD2, 0x74, 0x4F, 0x4C, 0x8B, 0x05, 0x84, 0x07, 0x98, 0x09}, 20};
inline constexpr CodeCheck kRemoveCatsCheck{0x027AB720, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x85, 0xC9, 0x74, 0x48, 0x83, 0x7A, 0x08, 0x00, 0x48}, 20};
inline constexpr CodeCheck kProtagMaleCheck{0x04B31A90, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x85, 0xC9, 0x74, 0x43, 0x48, 0x89, 0xCE, 0x8B, 0x89, 0x9C, 0x00, 0x00, 0x00, 0xE8}, 20};
inline constexpr CodeCheck kProtagFemaleCheck{0x04B31AF0, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x85, 0xC9, 0x74, 0x43, 0x48, 0x89, 0xCE, 0x8B, 0x89, 0x9C, 0x00, 0x00, 0x00, 0xE8}, 20};
inline constexpr CodeCheck kLookupItemCheck{0x00065FB0, {0x0F, 0xB6, 0xC1, 0x48, 0x8D, 0x0C, 0x40, 0xC1, 0xE1, 0x04, 0x48, 0x03, 0x0D, 0xFF, 0x06, 0xAF}, 16};
inline constexpr CodeCheck kValidateVarCheck{0x03E47940, {0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC6, 0x89, 0xCB, 0xE8, 0x60, 0xE6, 0x21, 0xFC, 0x48, 0x85, 0xC0, 0x74}, 20};
inline constexpr CodeCheck kBuildHandleCheck{0x01A67930, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC0, 0x44, 0x89, 0xC5, 0x89, 0x11, 0x44, 0x89, 0x49, 0x04}, 20};
inline constexpr CodeCheck kIsLoadedCheck{0x019E4DD0, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x48, 0x8D, 0x7C, 0x24, 0x20, 0x48, 0x89, 0xF9, 0x48, 0x89, 0xF2}, 20};
inline constexpr CodeCheck kRequestCheck{0x007A0E80, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x78, 0x4C, 0x89, 0xC8, 0x4C, 0x8B, 0x8C, 0x24, 0xB8, 0x00, 0x00, 0x00, 0x48, 0x89, 0xCF}, 20};
inline constexpr CodeCheck kApplyItemCheck{0x019E4E60, {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xB4, 0x24, 0xD8, 0x00, 0x00, 0x00, 0x48, 0x8B}, 20};
inline constexpr CodeCheck kModCategoriesCheck{0x03816DB0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x89, 0xD6, 0xE8}, 20};
inline constexpr CodeCheck kModItemsCheck{0x03817190, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x48, 0x4C, 0x89, 0xC6, 0x89}, 20};
inline constexpr CodeCheck kHeapFreeCheck{0x04D9C130, {0xE9, 0x1B, 0x00, 0x00, 0x00}, 5};
inline constexpr CodeCheck kVariationCompCheck{0x04E24670, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x3A, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00}, 20};
inline constexpr CodeCheck kApplyVariationCheck{0x0114D590, {0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xD3, 0x48, 0x89, 0xCE, 0xE8, 0x10, 0x11, 0x14, 0xFF, 0x84, 0xDB, 0x74, 0x13}, 20};
inline constexpr std::uint8_t kTypeVehicle = 2;
inline constexpr CodeCheck kWaterWalkCheck{0x04E600E6, {0x48, 0x8B, 0x05, 0xC3, 0xB2, 0x47, 0x04, 0x48, 0x8D, 0x0C, 0x49, 0x4C, 0x0F, 0xBF, 0xAC, 0x88, 0x40, 0x01, 0x00, 0x00}, 20};
inline constexpr CodeCheck kWaterStrideCheck{0x04E6016C, {0x48, 0x6B, 0xC8, 0x2C, 0x48, 0x01, 0xF1}, 7};
inline constexpr std::uint32_t kWaterManagerRva = 0x092DB3B0;
inline constexpr std::uint32_t kWaterMaxQuads = 0x1C40, kWaterCells = 60 * 68;
struct WaterKept {
    std::uintptr_t quads = 0;
    std::uint32_t count = 0;
    float quadZ[kWaterMaxQuads] = {};
    float cellZ[kWaterCells][2] = {};
    bool kept = false;
    float offset = 0;
};
inline WaterKept g_water;
inline constexpr CodeCheck kStatValidCheck{0x012D0610, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x48, 0x8B, 0x0D, 0x79, 0x29, 0x65, 0x09, 0x48, 0x8B, 0x01, 0xFF, 0x50}, 20};
inline constexpr CodeCheck kStatSetIntCheck{0x0332F990, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCB, 0x48, 0x8B, 0x0D, 0xF7, 0x35, 0x5F, 0x07, 0x4C, 0x89, 0xC6}, 20};
inline constexpr CodeCheck kStatGetIntCheck{0x00CA3610, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x48, 0x8B, 0x0D, 0x79, 0xF9, 0xC7, 0x09, 0x48, 0x8B, 0x01, 0xFF, 0x50}, 20};
inline constexpr CodeCheck kTimeModeCheck{0x03E957CA, {0x83, 0x3D, 0xDF, 0x20, 0xCE, 0x06, 0x00}, 7};
inline constexpr std::uint32_t kTimeModeRva = 0x0AB778B0;
// Polls of a handle still streaming before it is asked for again: below the trainer's 22-poll window (StepStrip), so a
// request the game dropped is made again within one try.
inline constexpr std::uint32_t kRequestRepeat = 16;
inline constexpr CodeCheck kStatGateCheck{0x04EDD480, {0x8A, 0x05, 0x3A, 0xB3, 0x68, 0x03, 0xC3}, 7};  // mov al, [image+0x85687C0]; ret
inline constexpr std::uint32_t kStatGateRva = 0x085687C0;
inline constexpr std::uint32_t kStatsInterfaceRva = 0x0A922F98;
inline constexpr std::int64_t kStatError = -0x100000000ll;  // VI_STAT_GET_INT results below this are errors (kStatError + code)
struct StatId {
    std::uint32_t base, perm, prefix;
};
using StatValidFn = std::uint8_t (*)(const StatId* id);
using StatGetIntFn = std::int32_t (*)(const StatId* id);
using StatSetIntFn = std::uint8_t (*)(const StatId* id, std::int32_t value, std::uint64_t flag);
inline constexpr CodeCheck kSetWaypointCheck{0x02761060, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x50, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x40, 0x8B, 0xAC, 0x24, 0xA8}, 20};
inline constexpr CodeCheck kGroundHeightCheck{0x04F46F90, {0x48, 0x83, 0xEC, 0x58, 0xC5, 0x78, 0x29, 0x44, 0x24, 0x40, 0xC5, 0xF8, 0x29, 0x7C, 0x24, 0x30, 0xC5, 0xF8, 0x29, 0x74}, 20};
using SetWaypointFn = void (*)(const float* p1, const float* p2, float radius, std::uint32_t useP2, std::uint32_t flags, std::uint32_t source);
using GroundHeightFn = float (*)(float x, float y);
inline constexpr CodeCheck kEngineCompCheck{0x04DB7A10, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x33, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00}, 20};
inline constexpr CodeCheck kSirenCheck{0x00B40850, {0x8B, 0x81, 0x20, 0x02, 0x00, 0x00, 0x41, 0x89, 0xC0, 0x41, 0x30, 0xD0, 0x45, 0x0F, 0xB6, 0xC0, 0x41, 0x83, 0xE0, 0x01}, 20};
inline constexpr CodeCheck kLightMultCheck{0x03D52950, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x48, 0x8B, 0x79, 0x08, 0x48, 0x89, 0xCE, 0xC5}, 20};
inline constexpr CodeCheck kGravityCheck{0x011D9480, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x48, 0xC5, 0xF8, 0x29, 0x7C, 0x24, 0x30, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0x48, 0x8B}, 20};
// Gravity put back: the world's, the gravity scale [image+0x6C31090] x 9.8, as the world gravity setter (0x141CA5040)
// writes it into every engine component. The game's own reset for one component (0x143CFE940) does it only for type
// bytes 0 and 2, so the port does it itself, on any type; these bytes pin the scale's address and the 9.8 constant.
inline constexpr CodeCheck kGravityRestoreCheck{0x03CFE940, {0x48, 0x8B, 0x41, 0x08, 0x48, 0x83, 0xE0, 0xF0, 0x0F, 0xB6, 0x80, 0xFA, 0x00, 0x00, 0x00, 0xA8, 0xFD, 0x75, 0x15}, 19};
inline constexpr CodeCheck kGravityScaleCheck{0x03CFE953, {0xC5, 0xFA, 0x10, 0x05, 0x35, 0x27, 0xF3, 0x02, 0xC5, 0xFA, 0x59, 0x0D, 0x0D, 0xED, 0x45, 0x02}, 16};
inline constexpr std::uint32_t kGravityScaleRva = 0x06C31090;
inline constexpr float kGravity = 9.8f;
// Vehicle extras: _0x9329D1192BF3BB2D, _0xC94FBBCAD4B9A1F2 and _0xAA47986C76046EAA write through 0x141755D40(entity id),
// which is 0x144DB6340(entity id) + 0x5F8 with no null check: a vehicle without that component (slot 0x0D) gets a
// write near address 0x600, inside the native's handler. Menyoo refuses unless the component is there and the
// vehicle type byte (+0xFA, the byte the gravity functions read) is 0..6.
inline constexpr CodeCheck kExtrasWrapCheck{0x01755D40, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0xF7, 0x05, 0x66, 0x03, 0x48, 0x05, 0xF8, 0x05, 0x00, 0x00}, 15};
inline constexpr CodeCheck kExtrasCompCheck{0x04DB6340, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x3A, 0x81, 0xE1, 0xFF, 0xFF, 0x01, 0x00}, 20};
inline constexpr CodeCheck kExtrasSlotCheck{0x04DB6362, {0x83, 0xC1, 0x0D, 0x0F, 0xB7, 0x04, 0x48, 0x48, 0x3D, 0xFF, 0xFF, 0x00, 0x00, 0x74, 0x17}, 15};
inline constexpr std::uint32_t kVehicleType = 0xFA;
inline constexpr std::uint8_t kLastRoadType = 6;
// Menyoo DX12's hashes (rvas.json globals): the protagonists' model hashes and the bare body items.
inline constexpr std::uint64_t kProtagModel[2] = {0x6B13B6B43F959856ull, 0xFBF1DAE41545B75Dull};
inline constexpr std::uint32_t kDefaultVariation = 0x44E21C90u;
inline constexpr std::uint32_t kBodyUpperProtag[2] = {0xB9BAB173u, 0x6675A3A8u}, kBodyUpperRoot[2] = {0x2DFAD671u, 0xFA713808u};
inline constexpr std::uint32_t kBodyLowerProtag[2] = {0x25789079u, 0x07D27AF3u}, kBodyLowerBare[2] = {0x6D069BF3u, 0xDC180DCEu};
inline constexpr std::uint32_t kBodyLowerRoot[2] = {0xE13A2B84u, 0xD53A1198u};  // [0] male, [1] female
inline constexpr std::uint32_t kChestDetailProtagF = 0xC4A50FF5u, kChestDetailBaseF = 0x0156DBABu;
inline constexpr std::uint32_t kModelHash64 = 0x60;
inline constexpr std::uint32_t kModelInfo = 0x20, kModelId = 0x5C, kEntityId = 0x9C;

inline constexpr std::uint32_t kEntityType = 0x30, kEntityRight = 0x40, kEntityPos = 0x70, kSetMatrixSlot = 0x170;
inline constexpr std::uint8_t kTypePed = 3;

using ResolveFn = void* (*)(const std::uint64_t* ref);
using DispatchFn = std::uint8_t (*)(std::uintptr_t mgr, std::uint32_t channel, const void* payload);
using ClockSpeedFn = void (*)(std::uint32_t ms);
struct alignas(16) Mat34V {
    float right[4], forward[4], up[4];
    std::uint32_t pos[4];
};
using SetMatrixFn = void (*)(std::uintptr_t entity, const Mat34V* m, std::uint8_t, std::uint8_t, std::uint8_t);
using LodScaleFn = void (*)(float scale);
struct OutfitHandle {
    std::uint32_t outfit, key, flags;
};
using OutfitLookupFn = void (*)(OutfitHandle* out, std::uint32_t modelId, std::uint32_t outfit);
using OutfitRandomFn = void (*)(OutfitHandle* out, std::uint32_t modelId, const void* none);
using OutfitApplyFn = void (*)(std::uint32_t* token, std::uintptr_t ped, std::uint8_t mode, const OutfitHandle* h,
                               std::uint8_t detail, const void* zero32);
using MetapedDataFn = std::uintptr_t (*)(std::uint32_t entityId);
using SetExprFn = void (*)(std::uintptr_t ped, std::uint64_t key, float value);
using ApplyExprsFn = void (*)(std::uintptr_t ped);
using MetapedTypeFn = std::uint8_t (*)(std::uint64_t modelHash);
using IsBaseBodyFn = std::uint8_t (*)(std::uint32_t category);
struct CategoryList {
    const std::uint32_t* list;
    std::uint32_t count, pad;
};
using RemoveCatsFn = void (*)(std::uintptr_t ped, const CategoryList* cats, std::uint8_t* removed, std::uint8_t reason);
using IsProtagFn = std::uint8_t (*)(std::uintptr_t ped);
using LookupItemFn = std::uintptr_t (*)(std::uint8_t type, std::uint32_t item);
using ValidateVarFn = std::uint8_t (*)(std::uint8_t type, std::uint32_t item, std::uint32_t variation);
using BuildHandleFn = void (*)(std::uint8_t* handle12, std::uint32_t item, std::uint8_t type, std::uint32_t variation);
using IsLoadedFn = std::uint8_t (*)(const std::uint8_t* handle12);
using RequestFn = void (*)(std::uint8_t* out32, const std::uint8_t* handle12, std::uint8_t flags, const void* zero16,
                           const void* zero32a, const void* zero32b);
using ApplyItemFn = std::uint8_t (*)(std::uintptr_t ped, const std::uint8_t* handle12, std::uint8_t replace, const void* none,
                                     const void* zero32a, const void* zero32b);
struct GameList {
    std::uint32_t capacity, count;
    std::uint32_t* data;
};
using ModCategoriesFn = void (*)(std::uint32_t entityId, GameList* out);
using ModItemsFn = void (*)(std::uint32_t entityId, std::uint32_t category, GameList* out);
using HeapFreeFn = void (*)(void* p);
using VariationCompFn = std::uintptr_t (*)(std::uint32_t entityId);
using ApplyVariationFn = void (*)(std::uintptr_t component, std::uint8_t full);
using EngineCompFn = std::uintptr_t (*)(std::uint32_t entityId);
using EngineByteFn = void (*)(std::uintptr_t component, std::uint8_t value);
using EngineFloatFn = void (*)(std::uintptr_t component, float value);

struct State {
    std::uintptr_t image = 0;
    std::size_t size = 0;
    ResolveFn resolve = nullptr;
    DispatchFn dispatch = nullptr;
    ClockSpeedFn clockSpeed = nullptr;
    LodScaleFn lodScale = nullptr;
    OutfitLookupFn outfitLookup = nullptr;
    OutfitRandomFn outfitRandom = nullptr;
    OutfitApplyFn outfitApply = nullptr;
    MetapedDataFn metapedData = nullptr;
    SetExprFn setExpr = nullptr;
    ApplyExprsFn applyExprs = nullptr;
    MetapedTypeFn metapedType = nullptr;
    IsBaseBodyFn isBaseBody = nullptr;
    RemoveCatsFn removeCats = nullptr;
    IsProtagFn protagMale = nullptr, protagFemale = nullptr;
    LookupItemFn lookupItem = nullptr;
    ValidateVarFn validateVar = nullptr;
    BuildHandleFn buildHandle = nullptr;
    IsLoadedFn isLoaded = nullptr;
    RequestFn request = nullptr;
    ApplyItemFn applyItem = nullptr;
    std::uint8_t requested[12] = {};  // the handle last asked for (asked, then polled; asked again every kRequestRepeat polls)
    std::uint32_t requestPolls = 0;
    ModCategoriesFn modCategories = nullptr;
    ModItemsFn modItems = nullptr;
    HeapFreeFn heapFree = nullptr;
    VariationCompFn variationComp = nullptr;
    ApplyVariationFn applyVariation = nullptr;
    EngineCompFn engineComp = nullptr;
    EngineByteFn siren = nullptr;
    EngineFloatFn lightMult = nullptr, gravity = nullptr;
    std::uintptr_t gravityScale = 0;  // address of the world gravity scale (f32), 0 when not found
    EngineCompFn extrasComp = nullptr;
    bool water = false;
    SetWaypointFn setWaypoint = nullptr;
    GroundHeightFn groundHeight = nullptr;
    bool timeMode = false;
    StatValidFn statValid = nullptr;
    StatGetIntFn statGetInt = nullptr;
    StatSetIntFn statSetInt = nullptr;
    std::uintptr_t statGate = 0;  // address of the byte the game's stat writes wait for
    int faulted = 0;  // kCan* bits of the parts turned off after a caught fault
};
inline State g_state;

inline constexpr int kCanMission = 1, kCanClock = 2, kCanScale = 4, kCanLod = 8, kCanOutfit = 16, kCanBody = 32, kCanStrip = 64,
                     kCanTuning = 128, kCanEngine = 256, kCanWater = 512, kCanWaypoint = 1024, kCanStats = 2048,
                     kCanTime = 4096;

inline bool PlausiblePtr(std::uintptr_t p) { return p >= 0x10000 && p < 0x7FFFFFFF0000ull && (p & 7) == 0; }
inline void Faulted(int part, const char* what) {
    g_state.faulted |= part;
    SHVI_LOG("gta6: %s faulted in the game's code (caught): turned off for this session", what);
}
inline bool InImage(std::uintptr_t p) { return p > g_state.image && p < g_state.image + g_state.size; }

inline bool SehMatch(std::uintptr_t at, const std::uint8_t* want, std::size_t n) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(at), want, n) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool SehRead64(std::uintptr_t at, std::uint64_t* out) {
    __try {
        *out = *reinterpret_cast<const volatile std::uint64_t*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool SehRead32(std::uintptr_t at, std::uint32_t* out) {
    __try {
        *out = *reinterpret_cast<const volatile std::uint32_t*>(at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ------------------------------------------------------------ missions
inline std::int32_t SehDispatch(DispatchFn fn, std::uintptr_t mgr, std::uint32_t item) {
    __try {
        alignas(16) std::uint32_t payload[6] = {kItemSelected, 0, item, 0, 0, 0};
        return fn(mgr, kPauseChannel, payload) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}
inline std::int32_t MissionUiActionImpl(std::int32_t action) {
    const State& s = g_state;
    if (!s.dispatch) return kUnavailable;
    if (action < 0 || action > 3) return kBadArgument;
    std::uint64_t mgr = 0;
    if (!SehRead64(s.image + kUiEventManagerRva, &mgr)) return kUnreadable;
    if (!PlausiblePtr(mgr)) return kNotThere;
    static const char* const names[] = {"skip stage", "restart stage", "restart mission", "quit mission"};
    const std::int32_t r = SehDispatch(s.dispatch, mgr, kMissionItems[action]);
    SHVI_LOG("gta6: mission control: %s -> %d", names[action], r);
    return r;
}

// ------------------------------------------------------------ day cycle speed
inline bool SehClockSpeed(ClockSpeedFn fn, std::uint32_t ms) {
    __try {
        fn(ms);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline std::int64_t ClockMsPerMinuteImpl(std::uint32_t ms) {
    const State& s = g_state;
    if (!s.clockSpeed) return kUnavailable;
    std::uint32_t before = 0;
    if (!SehRead32(s.image + kClockSpeedGlobalRva, &before)) return kUnreadable;
    if (ms == 0) return before;
    if (ms > 3600000u) return kBadArgument;
    if (!SehClockSpeed(s.clockSpeed, ms)) return kGameFault;
    std::uint32_t now = 0;
    if (!SehRead32(s.image + kClockSpeedGlobalRva, &now)) return kUnreadable;
    SHVI_LOG("gta6: day cycle: %u ms per game minute (was %u)", now, before);
    return now;
}

// ------------------------------------------------------------ entity scale
// The entity behind a script reference when it is a ped, else 0.
inline std::uintptr_t SehPed(ResolveFn resolve, const std::uint64_t* ref) {
    __try {
        const auto e = reinterpret_cast<std::uintptr_t>(resolve(ref));
        if (!PlausiblePtr(e) || *reinterpret_cast<const std::uint8_t*>(e + kEntityType) != kTypePed) return 0;
        return e;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// Builds the scaled matrix from the entity's own; false when a row is not a sane basis vector.
inline bool SehScaledMatrix(std::uintptr_t e, float scale, Mat34V* m) {
    __try {
        const auto* rows = reinterpret_cast<const float*>(e + kEntityRight);  // right, forward, up: 4 floats each
        float* out[3] = {m->right, m->forward, m->up};
        for (int r = 0; r < 3; ++r) {
            const float x = rows[r * 4], y = rows[r * 4 + 1], z = rows[r * 4 + 2];
            const float len = std::sqrt(x * x + y * y + z * z);
            if (!std::isfinite(len) || len < 0.05f || len > 10.0f) return false;
            out[r][0] = x / len * scale;
            out[r][1] = y / len * scale;
            out[r][2] = z / len * scale;
            out[r][3] = rows[r * 4 + 3];  // the game's own SetMatrix callers keep the entity's w (0x143C25E40)
        }
        std::memcpy(m->pos, reinterpret_cast<const void*>(e + kEntityPos), sizeof(m->pos));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool SehSetMatrix(SetMatrixFn fn, std::uintptr_t e, const Mat34V* m) {
    __try {
        fn(e, m, 1, 1, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline std::int32_t EntitySetScaleImpl(std::uint64_t lo, std::uint64_t hi, float scale) {
    const State& s = g_state;
    if (!s.resolve) return kUnavailable;
    if (!std::isfinite(scale)) return kBadArgument;
    scale = scale < 0.35f ? 0.35f : scale > 3.0f ? 3.0f : scale;
    const std::uint64_t ref[2] = {lo, hi};
    const std::uintptr_t e = SehPed(s.resolve, ref);
    if (!e) return kNotThere;
    std::uint64_t vtable = 0, fn = 0;
    if (!SehRead64(e, &vtable) || !InImage(vtable) || !SehRead64(vtable + kSetMatrixSlot, &fn) || !InImage(fn))
        return kUnreadable;
    Mat34V m{};
    if (!SehScaledMatrix(e, scale, &m)) return kUnreadable;
    return SehSetMatrix(reinterpret_cast<SetMatrixFn>(fn), e, &m) ? 1 : kGameFault;
}

// ------------------------------------------------------------ draw distance
inline std::int32_t LodScaleImpl(float scale) {
    const State& s = g_state;
    if (!s.lodScale) return kUnavailable;
    if (!std::isfinite(scale)) return kBadArgument;
    scale = scale < 0.1f ? 0.1f : scale > 3.0f ? 3.0f : scale;
    __try {
        s.lodScale(scale);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}

// ------------------------------------------------------------ outfits and body
// The ped's model id and entity id, and whether it has MetaPed data. False on a fault or a ped without it.
inline bool SehMetaped(MetapedDataFn data, std::uintptr_t ped, std::uint32_t* modelId, std::uint32_t* entityId) {
    __try {
        const auto mi = *reinterpret_cast<const std::uintptr_t*>(ped + kModelInfo);
        if (!PlausiblePtr(mi)) return false;
        *modelId = *reinterpret_cast<const std::uint32_t*>(mi + kModelId);
        *entityId = *reinterpret_cast<const std::uint32_t*>(ped + kEntityId);
        return PlausiblePtr(data(*entityId));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline std::int32_t SehOutfit(const State& s, std::uintptr_t ped, std::uint32_t modelId, std::uint32_t outfit, bool player,
                              OutfitHandle* used) {
    __try {
        OutfitHandle h{};
        if (outfit) s.outfitLookup(&h, modelId, outfit);
        else s.outfitRandom(&h, modelId, nullptr);
        if (!h.outfit) return 0;
        if (player) h.flags = (h.flags & ~0xFF0000u) | 0x0F0000u;
        alignas(16) std::uint32_t token[4] = {};
        alignas(32) const std::uint8_t zero[32] = {};
        s.outfitApply(token, ped, 2, &h, player ? 2 : 0, zero);
        *used = h;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}
inline std::int32_t PedApplyOutfitImpl(std::uint64_t lo, std::uint64_t hi, std::uint32_t outfit, bool player) {
    const State& s = g_state;
    if (!s.outfitApply || !s.resolve) return kUnavailable;
    const std::uint64_t ref[2] = {lo, hi};
    const std::uintptr_t ped = SehPed(s.resolve, ref);
    if (!ped) return kNotThere;
    std::uint32_t modelId = 0, entityId = 0;
    if (!SehMetaped(s.metapedData, ped, &modelId, &entityId)) return kNotThere;  // no MetaPed data: an animal
    OutfitHandle used{};
    const std::int32_t r = SehOutfit(s, ped, modelId, outfit, player, &used);
    SHVI_LOG("gta6: outfit %s0x%08X for model %u: %d (handle 0x%08X 0x%08X 0x%08X)", outfit ? "" : "random, asked ", outfit,
             modelId, r, used.outfit, used.key, used.flags);
    return r;
}
inline std::int32_t PedSetBodyMorphImpl(std::uint64_t lo, std::uint64_t hi, std::uint32_t expression, float value, std::int32_t mode) {
    const State& s = g_state;
    if (!s.setExpr || !s.applyExprs || !s.resolve) return kUnavailable;
    if (!std::isfinite(value) || value < -3.0f || value > 5.0f || mode < 0 || mode > 2 || (mode != 2 && !expression))
        return kBadArgument;
    const std::uint64_t ref[2] = {lo, hi};
    const std::uintptr_t ped = SehPed(s.resolve, ref);
    if (!ped) return kNotThere;
    std::uint32_t modelId = 0, entityId = 0;
    if (!SehMetaped(s.metapedData, ped, &modelId, &entityId)) return kNotThere;
    __try {
        const std::uint64_t key = kExprNamespace | expression;
        if (mode != 2) s.setExpr(ped, key, value);
        if (mode != 0) s.applyExprs(ped);
        if (mode == 1) s.setExpr(ped, key, value);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}

// ------------------------------------------------------------ undressing
struct PedKind {
    std::uint8_t type = 0;  // MetaPed type: 1 female, 0 male
    bool female = false, protag = false;
};
inline bool SehPedKind(const State& s, std::uintptr_t ped, PedKind* k) {
    __try {
        const auto mi = *reinterpret_cast<const std::uintptr_t*>(ped + kModelInfo);
        if (!PlausiblePtr(mi)) return false;
        const std::uint64_t hash = *reinterpret_cast<const std::uint64_t*>(mi + kModelHash64);
        const bool male = s.protagMale(ped) != 0, female = s.protagFemale(ped) != 0;
        k->type = s.metapedType(hash);  // the model hash, not the ped (Menyoo's bug)
        k->protag = male || female || hash == kProtagModel[0] || hash == kProtagModel[1];
        k->female = female || (!male && k->type == 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// Every worn category that is not base body, at most 64.
inline int SehWornCategories(const State& s, std::uint32_t entityId, std::uint32_t* out, int max) {
    __try {
        const std::uintptr_t data = s.metapedData(entityId);
        if (!PlausiblePtr(data)) return -1;
        std::uint32_t count = *reinterpret_cast<const std::uint32_t*>(data + 0x160);
        if (count > 256) count = 256;
        int n = 0;
        for (std::uint32_t i = 0; i < count; ++i) {
            const auto chunk = *reinterpret_cast<const std::uintptr_t*>(data + 0x168 + (i / 3) * 8);
            if (!PlausiblePtr(chunk)) continue;
            const auto asset = *reinterpret_cast<const std::uintptr_t*>(chunk + (i % 3) * 0x28);
            if (!PlausiblePtr(asset)) continue;
            const std::uint32_t cat = *reinterpret_cast<const std::uint32_t*>(asset + 0x54);
            if (!cat || s.isBaseBody(cat)) continue;
            bool seen = false;
            for (int k = 0; k < n && !seen; ++k) seen = out[k] == cat;
            if (!seen && n < max) out[n++] = cat;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}
inline bool SehRemoveCategories(const State& s, std::uintptr_t ped, const std::uint32_t* cats, int n) {
    __try {
        const CategoryList list{cats, static_cast<std::uint32_t>(n), 0};
        s.removeCats(ped, &list, nullptr, 0x1D);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// The ped behind a reference when it has MetaPed data, with its ids.
inline std::uintptr_t MetapedPed(const State& s, std::uint64_t lo, std::uint64_t hi, std::uint32_t* modelId, std::uint32_t* entityId) {
    const std::uint64_t ref[2] = {lo, hi};
    const std::uintptr_t ped = SehPed(s.resolve, ref);
    if (!ped || !SehMetaped(s.metapedData, ped, modelId, entityId)) return 0;
    return ped;
}
inline std::int32_t PedStripClothesImpl(std::uint64_t lo, std::uint64_t hi) {
    const State& s = g_state;
    if (!s.removeCats || !s.resolve) return kUnavailable;
    std::uint32_t modelId = 0, entityId = 0;
    const std::uintptr_t ped = MetapedPed(s, lo, hi, &modelId, &entityId);
    if (!ped) return kNotThere;
    std::uint32_t cats[64];
    const int n = SehWornCategories(s, entityId, cats, 64);
    if (n < 0) return kUnreadable;
    if (n > 0 && !SehRemoveCategories(s, ped, cats, n)) return kGameFault;
    SHVI_LOG("gta6: undress: %d clothing categor%s removed (model %u)", n, n == 1 ? "y" : "ies", modelId);
    return n;
}
inline std::int32_t PedRemoveCategoriesImpl(std::uint64_t lo, std::uint64_t hi, const std::uint32_t* cats, std::int32_t count,
                                            std::int32_t reason) {
    const State& s = g_state;
    if (!s.removeCats || !s.resolve) return kUnavailable;
    if (!cats || count <= 0 || count > 512 || reason < 0 || reason > 0xFF) return kBadArgument;
    std::uint32_t modelId = 0, entityId = 0;
    const std::uintptr_t ped = MetapedPed(s, lo, hi, &modelId, &entityId);
    if (!ped) return kNotThere;
    __try {
        const CategoryList list{cats, static_cast<std::uint32_t>(count), 0};
        s.removeCats(ped, &list, nullptr, static_cast<std::uint8_t>(reason));
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}
inline bool SehKnowsItem(const State& s, std::uint8_t type, std::uint32_t item) {
    __try {
        return PlausiblePtr(s.lookupItem(type, item));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline std::int64_t PedBaseBodyItemImpl(std::uint64_t lo, std::uint64_t hi, std::int32_t part) {
    const State& s = g_state;
    if (!s.removeCats || !s.resolve) return kUnavailable;
    if (part < 0 || part > 2) return kBadArgument;
    std::uint32_t modelId = 0, entityId = 0;
    const std::uintptr_t ped = MetapedPed(s, lo, hi, &modelId, &entityId);
    if (!ped) return kNotThere;
    PedKind k;
    if (!SehPedKind(s, ped, &k)) return kUnreadable;
    const int g = k.female ? 1 : 0;
    std::uint32_t cands[3] = {};
    if (part == 0) {
        cands[0] = k.protag ? kBodyUpperProtag[g] : kBodyUpperRoot[g];
        cands[1] = k.protag ? kBodyUpperRoot[g] : 0;
    } else if (part == 1) {
        cands[0] = k.protag ? kBodyLowerProtag[g] : kBodyLowerRoot[g];
        cands[1] = kBodyLowerBare[g];
        cands[2] = k.protag ? kBodyLowerRoot[g] : 0;
    } else if (k.female) {
        cands[0] = k.protag ? kChestDetailProtagF : kChestDetailBaseF;
        cands[1] = k.protag ? kChestDetailBaseF : 0;
    }
    for (std::uint32_t c : cands)
        if (c && SehKnowsItem(s, k.type, c)) return c;
    return 0;
}
// Builds the handle for an item on this ped; 0 when the item or every variation tried is not its type's.
inline std::int32_t SehBuildItemHandle(const State& s, std::uint8_t type, std::uint32_t item, std::uint32_t variation, bool player,
                                       std::uint8_t* handle) {
    __try {
        if (!PlausiblePtr(s.lookupItem(type, item))) return 0;
        std::uint32_t var = variation;
        if (var && !s.validateVar(type, item, var)) {
            if (var != kDefaultVariation && s.validateVar(type, item, kDefaultVariation)) var = kDefaultVariation;
            else if (s.validateVar(type, item, 0)) var = 0;
            else return 0;
        }
        std::memset(handle, 0, 12);
        s.buildHandle(handle, item, type, var);
        std::uint32_t first = 0;
        std::memcpy(&first, handle, 4);
        if (!first) return 0;
        if (player) handle[0x0A] = 0x0F;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}
inline std::int32_t SehFitItem(State& s, std::uintptr_t ped, const std::uint8_t* handle, bool stack) {
    __try {
        if (!s.isLoaded(handle)) {
            // Asked once, then polled. Asked again after kRequestRepeat polls of the same handle, in case the game
            // dropped the request (a caller that gave up and asks later is not left polling forever).
            if (std::memcmp(s.requested, handle, 12) != 0 || ++s.requestPolls >= kRequestRepeat) {
                alignas(32) std::uint8_t out[32] = {};
                alignas(16) const std::uint8_t zero16[16] = {};
                alignas(32) const std::uint8_t zero32[32] = {};
                s.request(out, handle, 0x1D, zero16, zero32, zero32);
                std::memcpy(s.requested, handle, 12);
                s.requestPolls = 0;
            }
            return 2;
        }
        std::memset(s.requested, 0, sizeof(s.requested));
        s.requestPolls = 0;
        alignas(32) const std::uint8_t zero32[32] = {};
        const std::uint8_t replace = stack ? 1 : ((handle[8] & 0xF) == 1 ? 2 : 1);
        return s.applyItem(ped, handle, replace, nullptr, zero32, zero32) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}
inline std::int32_t PedEquipMetapedItemImpl(std::uint64_t lo, std::uint64_t hi, std::uint32_t item, std::uint32_t variation, bool player,
                                        bool stack) {
    State& s = g_state;
    if (!s.applyItem || !s.resolve) return kUnavailable;
    if (!item) return kBadArgument;
    std::uint32_t modelId = 0, entityId = 0;
    const std::uintptr_t ped = MetapedPed(s, lo, hi, &modelId, &entityId);
    if (!ped) return kNotThere;
    PedKind k;
    if (!SehPedKind(s, ped, &k)) return kUnreadable;
    std::uint8_t handle[12];
    const std::int32_t built = SehBuildItemHandle(s, k.type, item, variation, player, handle);
    if (built != 1) return built;
    const std::int32_t r = SehFitItem(s, ped, handle, stack);
    if (r != 2) SHVI_LOG("gta6: MetaPed item 0x%08X (variation 0x%08X) on model %u: %d", item, variation, modelId, r);
    return r;
}

// ------------------------------------------------------------ vehicle tuning
// The vehicle behind a reference and its entity id, or 0.
inline std::uintptr_t SehVehicle(ResolveFn resolve, const std::uint64_t* ref, std::uint32_t* entityId) {
    __try {
        const auto v = reinterpret_cast<std::uintptr_t>(resolve(ref));
        if (!PlausiblePtr(v) || *reinterpret_cast<const std::uint8_t*>(v + kEntityType) != kTypeVehicle) return 0;
        *entityId = *reinterpret_cast<const std::uint32_t*>(v + kEntityId);
        return v;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
inline std::int32_t SehModList(const State& s, std::uint32_t entityId, std::uint32_t category, std::uint32_t* out, std::int32_t max) {
    GameList list{};
    std::int32_t n = 0;
    __try {
        if (category) s.modItems(entityId, category, &list);
        else s.modCategories(entityId, &list);
        n = static_cast<std::int32_t>(list.count > 4096 ? 4096 : list.count);
        for (std::int32_t i = 0; i < n && i < max && list.data; ++i) out[i] = list.data[i];
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = kGameFault;
    }
    __try {
        if (list.data) s.heapFree(list.data);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
    return n;
}
inline std::int32_t VehicleModListImpl(std::uint64_t lo, std::uint64_t hi, std::uint32_t category, std::uint32_t* out, std::int32_t max) {
    const State& s = g_state;
    if (!s.modItems || !s.resolve) return kUnavailable;
    if (max < 0 || (max > 0 && !out)) return kBadArgument;
    const std::uint64_t ref[2] = {lo, hi};
    std::uint32_t entityId = 0;
    if (!SehVehicle(s.resolve, ref, &entityId)) return kNotThere;
    return SehModList(s, entityId, category, out, max);
}
inline std::int32_t VehicleApplyVariationImpl(std::uint64_t lo, std::uint64_t hi) {
    const State& s = g_state;
    if (!s.applyVariation || !s.resolve) return kUnavailable;
    const std::uint64_t ref[2] = {lo, hi};
    std::uint32_t entityId = 0;
    if (!SehVehicle(s.resolve, ref, &entityId)) return kNotThere;
    __try {
        const std::uintptr_t var = s.variationComp(entityId);
        if (!PlausiblePtr(var) || !PlausiblePtr(*reinterpret_cast<const std::uintptr_t*>(var + 0x700))) return 0;
        s.applyVariation(var, 1);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}

// Whether the extras natives can be used on this vehicle: 1 yes, 0 no (no extras component, or not a road vehicle).
inline std::int32_t VehicleHasExtrasImpl(std::uint64_t lo, std::uint64_t hi) {
    const State& s = g_state;
    if (!s.extrasComp || !s.resolve) return kUnavailable;
    const std::uint64_t ref[2] = {lo, hi};
    std::uint32_t entityId = 0;
    const std::uintptr_t v = SehVehicle(s.resolve, ref, &entityId);
    if (!v) return kNotThere;
    __try {
        if (*reinterpret_cast<const std::uint8_t*>(v + kVehicleType) > kLastRoadType) return 0;
        return PlausiblePtr(s.extrasComp(entityId)) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}

// what: 0 siren, 1 lights brightness, 2 gravity (m/s2), 3 gravity back to the world's (value unused).
inline std::int32_t VehicleEngineSetImpl(std::uint64_t lo, std::uint64_t hi, std::int32_t what, float value) {
    const State& s = g_state;
    if (!s.engineComp || !s.resolve) return kUnavailable;
    if (what < 0 || what > 3 || !std::isfinite(value)) return kBadArgument;
    if (what == 3 && !s.gravityScale) return kUnavailable;
    const std::uint64_t ref[2] = {lo, hi};
    std::uint32_t entityId = 0;
    if (!SehVehicle(s.resolve, ref, &entityId)) return kNotThere;
    __try {
        const std::uintptr_t comp = s.engineComp(entityId);
        if (!PlausiblePtr(comp)) return kNotThere;
        if (what == 0) {
            s.siren(comp, value != 0.0f ? 1 : 0);
        } else if (what == 1) {
            s.lightMult(comp, value < 0.5f ? 0.5f : value > 10.0f ? 10.0f : value);
        } else if (what == 3) {
            float scale = *reinterpret_cast<const volatile float*>(s.gravityScale);
            if (!std::isfinite(scale) || scale < 0.0f || scale > 10.0f) scale = 1.0f;
            s.gravity(comp, scale * kGravity);
        } else {
            s.gravity(comp, value < 0.0f ? 0.0f : value > 35.0f ? 35.0f : value);
        }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}

// ------------------------------------------------------------ sea level
inline std::int32_t SehWater(std::uintptr_t wm, float offset) {
    WaterKept& k = g_water;
    __try {
        if (*reinterpret_cast<const volatile std::uint8_t*>(wm + 0x130) == 0) return kNotThere;
        const auto quads = *reinterpret_cast<const std::uintptr_t*>(wm);
        const std::uint32_t count = *reinterpret_cast<const std::uint16_t*>(wm + 0x08);
        if (!PlausiblePtr(quads & ~std::uintptr_t{7}) || count == 0 || count > kWaterMaxQuads) return kNotThere;
        auto* cells = reinterpret_cast<std::uint8_t*>(wm + 0x138);
        if (!k.kept || k.quads != quads || k.count != count) {
            if (offset == 0.0f) return 1;  // nothing of ours in these quads
            for (std::uint32_t i = 0; i < count; ++i) k.quadZ[i] = *reinterpret_cast<const float*>(quads + i * 0x2C + 0x18);
            for (std::uint32_t c = 0; c < kWaterCells; ++c) {
                k.cellZ[c][0] = *reinterpret_cast<const float*>(cells + c * 12);
                k.cellZ[c][1] = *reinterpret_cast<const float*>(cells + c * 12 + 4);
            }
            k.quads = quads;
            k.count = count;
            k.kept = true;
        }
        for (std::uint32_t i = 0; i < count; ++i)
            if (std::isfinite(k.quadZ[i])) *reinterpret_cast<float*>(quads + i * 0x2C + 0x18) = k.quadZ[i] + offset;
        for (std::uint32_t c = 0; c < kWaterCells; ++c) {
            if (*reinterpret_cast<const std::int16_t*>(cells + c * 12 + 8) <= 0) continue;
            *reinterpret_cast<float*>(cells + c * 12) = k.cellZ[c][0] + offset;
            *reinterpret_cast<float*>(cells + c * 12 + 4) = k.cellZ[c][1] + offset;
        }
        *reinterpret_cast<volatile std::uint8_t*>(wm + 0xC150) = 0;
        k.offset = offset;
        if (offset == 0.0f) k.kept = false;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kUnreadable;
    }
}
inline std::int32_t WaterSetLevelImpl(float offset) {
    const State& s = g_state;
    if (!s.water) return kUnavailable;
    if (!std::isfinite(offset) || offset < -50.0f || offset > 120.0f) return kBadArgument;
    std::uint64_t wm = 0;
    if (!SehRead64(s.image + kWaterManagerRva, &wm) || !PlausiblePtr(wm)) return kNotThere;
    const std::int32_t r = SehWater(wm, offset);
    SHVI_LOG("gta6: sea level offset %.1f m: %d (%u quads)", static_cast<double>(offset), r, g_water.count);
    return r;
}

// ------------------------------------------------------------ waypoint and ground
inline std::int32_t SetWaypointImpl(float x, float y, float z) {
    const State& s = g_state;
    if (!s.setWaypoint) return kUnavailable;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || std::fabs(x) > 60000.0f || std::fabs(y) > 60000.0f) return kBadArgument;
    __try {
        alignas(16) const float p1[4] = {x, y, z, 0.0f};
        alignas(16) const float p2[4] = {};
        s.setWaypoint(p1, p2, 60.0f, 0, 1, 2);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
}
inline float GroundHeight(float x, float y) {
    const State& s = g_state;
    if (!s.groundHeight || !std::isfinite(x) || !std::isfinite(y) || std::fabs(x) > 60000.0f || std::fabs(y) > 60000.0f)
        return std::nanf("");
    __try {
        const float h = s.groundHeight(x, y);
        return std::isfinite(h) && h > -100.0f && h < 2000.0f ? h : std::nanf("");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return std::nanf("");
    }
}

// ------------------------------------------------------------ game speed mode
inline std::int32_t TimeScaleMaxModeImpl(bool on) {
    const State& s = g_state;
    if (!s.timeMode) return kUnavailable;
    __try {
        *reinterpret_cast<volatile std::uint32_t*>(s.image + kTimeModeRva) = on ? 1u : 0u;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kUnreadable;
    }
}
inline std::int32_t TimeScaleMaxMode(bool on) {
    if (g_state.faulted & kCanTime) return kUnavailable;
    return TimeScaleMaxModeImpl(on);
}

// ------------------------------------------------------------ stats
inline bool StatsReady(const State& s) {
    std::uint64_t iface = 0;
    return SehRead64(s.image + kStatsInterfaceRva, &iface) && PlausiblePtr(iface);
}
inline std::int64_t StatGetIntImpl(std::uint32_t base, std::uint32_t perm, std::uint32_t prefix) {
    const State& s = g_state;
    if (!s.statGetInt) return kStatError + kUnavailable;
    if (!StatsReady(s)) return kStatError + kNotThere;
    __try {
        const StatId id{base, perm, prefix};
        if (!s.statValid(&id)) return kStatError;
        return s.statGetInt(&id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kStatError + kGameFault;
    }
}
inline std::int32_t StatSetIntImpl(std::uint32_t base, std::uint32_t perm, std::uint32_t prefix, std::int32_t value) {
    const State& s = g_state;
    if (!s.statSetInt || !s.statGate) return kUnavailable;
    if (!StatsReady(s)) return kNotThere;
    std::uint32_t gate = 0;
    if (!SehRead32(s.statGate & ~std::uintptr_t{3}, &gate)) return kUnreadable;
    if (((gate >> (8 * (s.statGate & 3))) & 0xFF) == 0) return kNotThere;  // the game does not take stat writes now
    __try {
        const StatId id{base, perm, prefix};
        if (!s.statValid(&id)) return 0;
        s.statSetInt(&id, value, 1);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return kGameFault;
    }
    SHVI_LOG("gta6: stat 0x%08X/0x%08X/0x%08X set to %d", base, perm, prefix, value);
    return 1;
}
inline std::int64_t StatGetInt(std::uint32_t base, std::uint32_t perm, std::uint32_t prefix) {
    if (g_state.faulted & kCanStats) return kStatError + kUnavailable;
    const std::int64_t r = StatGetIntImpl(base, perm, prefix);
    if (r == kStatError + kGameFault) Faulted(kCanStats, "StatGetInt");
    return r;
}
inline std::int32_t StatSetInt(std::uint32_t base, std::uint32_t perm, std::uint32_t prefix, std::int32_t value) {
    if (g_state.faulted & kCanStats) return kUnavailable;
    const std::int32_t r = StatSetIntImpl(base, perm, prefix, value);
    if (r == kGameFault) Faulted(kCanStats, "StatSetInt");
    return r;
}

// ------------------------------------------------------------ public entry points
// A part whose game function faulted (caught) is not called again this session: a fault may have left a lock of the
// game's held (the UI event dispatcher, for one, holds its manager's lock while it runs game code).
inline std::int32_t MissionUiAction(std::int32_t action) {
    if (g_state.faulted & kCanMission) return kUnavailable;
    const std::int32_t r = MissionUiActionImpl(action);
    if (r == kGameFault) Faulted(kCanMission, "MissionUiAction");
    return r;
}
inline std::int64_t ClockMsPerMinute(std::uint32_t ms) {
    if (g_state.faulted & kCanClock) return kUnavailable;
    const std::int64_t r = ClockMsPerMinuteImpl(ms);
    if (r == kGameFault) Faulted(kCanClock, "ClockMsPerMinute");
    return r;
}
inline std::int32_t EntitySetScale(std::uint64_t lo, std::uint64_t hi, float scale) {
    if (g_state.faulted & kCanScale) return kUnavailable;
    const std::int32_t r = EntitySetScaleImpl(lo, hi, scale);
    if (r == kGameFault) Faulted(kCanScale, "EntitySetScale");
    return r;
}
inline std::int32_t LodScale(float scale) {
    if (g_state.faulted & kCanLod) return kUnavailable;
    const std::int32_t r = LodScaleImpl(scale);
    if (r == kGameFault) Faulted(kCanLod, "LodScale");
    return r;
}
inline std::int32_t PedApplyOutfit(std::uint64_t lo, std::uint64_t hi, std::uint32_t outfit, bool player) {
    if (g_state.faulted & kCanOutfit) return kUnavailable;
    const std::int32_t r = PedApplyOutfitImpl(lo, hi, outfit, player);
    if (r == kGameFault) Faulted(kCanOutfit, "PedApplyOutfit");
    return r;
}
inline std::int32_t PedSetBodyMorph(std::uint64_t lo, std::uint64_t hi, std::uint32_t expression, float value, std::int32_t mode) {
    if (g_state.faulted & kCanBody) return kUnavailable;
    const std::int32_t r = PedSetBodyMorphImpl(lo, hi, expression, value, mode);
    if (r == kGameFault) Faulted(kCanBody, "PedSetBodyMorph");
    return r;
}
inline std::int32_t PedStripClothes(std::uint64_t lo, std::uint64_t hi) {
    if (g_state.faulted & kCanStrip) return kUnavailable;
    const std::int32_t r = PedStripClothesImpl(lo, hi);
    if (r == kGameFault) Faulted(kCanStrip, "PedStripClothes");
    return r;
}
inline std::int64_t PedBaseBodyItem(std::uint64_t lo, std::uint64_t hi, std::int32_t part) {
    if (g_state.faulted & kCanStrip) return kUnavailable;
    const std::int64_t r = PedBaseBodyItemImpl(lo, hi, part);
    if (r == kGameFault) Faulted(kCanStrip, "PedBaseBodyItem");
    return r;
}
inline std::int32_t PedEquipMetapedItem(std::uint64_t lo, std::uint64_t hi, std::uint32_t item, std::uint32_t variation, bool player,
                                        bool stack) {
    if (g_state.faulted & kCanStrip) return kUnavailable;
    const std::int32_t r = PedEquipMetapedItemImpl(lo, hi, item, variation, player, stack);
    if (r == kGameFault) Faulted(kCanStrip, "PedEquipMetapedItem");
    return r;
}
inline std::int32_t PedRemoveCategories(std::uint64_t lo, std::uint64_t hi, const std::uint32_t* cats, std::int32_t count,
                                        std::int32_t reason) {
    if (g_state.faulted & kCanStrip) return kUnavailable;
    const std::int32_t r = PedRemoveCategoriesImpl(lo, hi, cats, count, reason);
    if (r == kGameFault) Faulted(kCanStrip, "PedRemoveCategories");
    return r;
}
inline std::int32_t VehicleModList(std::uint64_t lo, std::uint64_t hi, std::uint32_t category, std::uint32_t* out, std::int32_t max) {
    if (g_state.faulted & kCanTuning) return kUnavailable;
    const std::int32_t r = VehicleModListImpl(lo, hi, category, out, max);
    if (r == kGameFault) Faulted(kCanTuning, "VehicleModList");
    return r;
}
inline std::int32_t VehicleApplyVariation(std::uint64_t lo, std::uint64_t hi) {
    if (g_state.faulted & kCanTuning) return kUnavailable;
    const std::int32_t r = VehicleApplyVariationImpl(lo, hi);
    if (r == kGameFault) Faulted(kCanTuning, "VehicleApplyVariation");
    return r;
}
inline std::int32_t VehicleEngineSet(std::uint64_t lo, std::uint64_t hi, std::int32_t what, float value) {
    if (g_state.faulted & kCanEngine) return kUnavailable;
    const std::int32_t r = VehicleEngineSetImpl(lo, hi, what, value);
    if (r == kGameFault) Faulted(kCanEngine, "VehicleEngineSet");
    return r;
}
inline std::int32_t VehicleHasExtras(std::uint64_t lo, std::uint64_t hi) {
    if (g_state.faulted & kCanTuning) return kUnavailable;
    const std::int32_t r = VehicleHasExtrasImpl(lo, hi);
    if (r == kGameFault) Faulted(kCanTuning, "VehicleHasExtras");
    return r;
}
inline std::int32_t WaterSetLevel(float offset) {
    if (g_state.faulted & kCanWater) return kUnavailable;
    const std::int32_t r = WaterSetLevelImpl(offset);
    if (r == kGameFault) Faulted(kCanWater, "WaterSetLevel");
    return r;
}
inline std::int32_t SetWaypoint(float x, float y, float z) {
    if (g_state.faulted & kCanWaypoint) return kUnavailable;
    const std::int32_t r = SetWaypointImpl(x, y, z);
    if (r == kGameFault) Faulted(kCanWaypoint, "SetWaypoint");
    return r;
}

// Checks the game code each part relies on. Returns kCan* bits.
inline int Install(std::uintptr_t image, std::size_t size, ResolveFn resolve) {
    State& s = g_state;
    s = State{};
    s.image = image;
    s.size = size;
    if (size < kClockSpeedGlobalRva + 8) return 0;
    int can = 0;
    if (SehMatch(image + kDispatchRva, kDispatchBytes, sizeof(kDispatchBytes))) {
        s.dispatch = reinterpret_cast<DispatchFn>(image + kDispatchRva);
        can |= kCanMission;
    }
    if (SehMatch(image + kClockSpeedRva, kClockSpeedBytes, sizeof(kClockSpeedBytes))) {
        s.clockSpeed = reinterpret_cast<ClockSpeedFn>(image + kClockSpeedRva);
        can |= kCanClock;
    }
    if (resolve) {
        s.resolve = resolve;
        can |= kCanScale;
    }
    if (SehMatch(image + kLodScaleRva, kLodScaleBytes, sizeof(kLodScaleBytes))) {
        s.lodScale = reinterpret_cast<LodScaleFn>(image + kLodScaleRva);
        can |= kCanLod;
    }
    const bool metaped = resolve && SehMatch(image + kMetapedDataRva, kMetapedDataBytes, sizeof(kMetapedDataBytes));
    if (metaped) s.metapedData = reinterpret_cast<MetapedDataFn>(image + kMetapedDataRva);
    if (metaped && SehMatch(image + kOutfitLookupRva, kOutfitLookupBytes, sizeof(kOutfitLookupBytes)) &&
        SehMatch(image + kOutfitRandomRva, kOutfitRandomBytes, sizeof(kOutfitRandomBytes)) &&
        SehMatch(image + kOutfitApplyRva, kOutfitApplyBytes, sizeof(kOutfitApplyBytes))) {
        s.outfitLookup = reinterpret_cast<OutfitLookupFn>(image + kOutfitLookupRva);
        s.outfitRandom = reinterpret_cast<OutfitRandomFn>(image + kOutfitRandomRva);
        s.outfitApply = reinterpret_cast<OutfitApplyFn>(image + kOutfitApplyRva);
        can |= kCanOutfit;
    }
    if (metaped && SehMatch(image + kSetExprRva, kSetExprBytes, sizeof(kSetExprBytes)) &&
        SehMatch(image + kApplyExprsRva, kApplyExprsBytes, sizeof(kApplyExprsBytes))) {
        s.setExpr = reinterpret_cast<SetExprFn>(image + kSetExprRva);
        s.applyExprs = reinterpret_cast<ApplyExprsFn>(image + kApplyExprsRva);
        can |= kCanBody;
    }
    auto checked = [image](const CodeCheck& c) { return SehMatch(image + c.rva, c.bytes, c.n); };
    if (metaped && checked(kMetapedTypeCheck) && checked(kIsBaseBodyCheck) && checked(kRemoveCatsCheck) && checked(kProtagMaleCheck) &&
        checked(kProtagFemaleCheck) && checked(kLookupItemCheck) && checked(kValidateVarCheck) && checked(kBuildHandleCheck) &&
        checked(kIsLoadedCheck) && checked(kRequestCheck) && checked(kApplyItemCheck)) {
        s.metapedType = reinterpret_cast<MetapedTypeFn>(image + kMetapedTypeCheck.rva);
        s.isBaseBody = reinterpret_cast<IsBaseBodyFn>(image + kIsBaseBodyCheck.rva);
        s.removeCats = reinterpret_cast<RemoveCatsFn>(image + kRemoveCatsCheck.rva);
        s.protagMale = reinterpret_cast<IsProtagFn>(image + kProtagMaleCheck.rva);
        s.protagFemale = reinterpret_cast<IsProtagFn>(image + kProtagFemaleCheck.rva);
        s.lookupItem = reinterpret_cast<LookupItemFn>(image + kLookupItemCheck.rva);
        s.validateVar = reinterpret_cast<ValidateVarFn>(image + kValidateVarCheck.rva);
        s.buildHandle = reinterpret_cast<BuildHandleFn>(image + kBuildHandleCheck.rva);
        s.isLoaded = reinterpret_cast<IsLoadedFn>(image + kIsLoadedCheck.rva);
        s.request = reinterpret_cast<RequestFn>(image + kRequestCheck.rva);
        s.applyItem = reinterpret_cast<ApplyItemFn>(image + kApplyItemCheck.rva);
        can |= kCanStrip;
    }
    if (resolve && checked(kModCategoriesCheck) && checked(kModItemsCheck) && checked(kHeapFreeCheck) && checked(kVariationCompCheck) &&
        checked(kApplyVariationCheck)) {
        s.modCategories = reinterpret_cast<ModCategoriesFn>(image + kModCategoriesCheck.rva);
        s.modItems = reinterpret_cast<ModItemsFn>(image + kModItemsCheck.rva);
        s.heapFree = reinterpret_cast<HeapFreeFn>(image + kHeapFreeCheck.rva);
        s.variationComp = reinterpret_cast<VariationCompFn>(image + kVariationCompCheck.rva);
        s.applyVariation = reinterpret_cast<ApplyVariationFn>(image + kApplyVariationCheck.rva);
        if (checked(kExtrasWrapCheck) && checked(kExtrasCompCheck) && checked(kExtrasSlotCheck))
            s.extrasComp = reinterpret_cast<EngineCompFn>(image + kExtrasCompCheck.rva);
        can |= kCanTuning;
    }
    if (checked(kTimeModeCheck)) {
        s.timeMode = true;
        can |= kCanTime;
    }
    if (checked(kStatValidCheck) && checked(kStatSetIntCheck) && checked(kStatGetIntCheck) && checked(kStatGateCheck)) {
        s.statValid = reinterpret_cast<StatValidFn>(image + kStatValidCheck.rva);
        s.statGetInt = reinterpret_cast<StatGetIntFn>(image + kStatGetIntCheck.rva);
        s.statSetInt = reinterpret_cast<StatSetIntFn>(image + kStatSetIntCheck.rva);
        s.statGate = image + kStatGateRva;
        can |= kCanStats;
    }
    if (checked(kSetWaypointCheck) && checked(kGroundHeightCheck)) {
        s.setWaypoint = reinterpret_cast<SetWaypointFn>(image + kSetWaypointCheck.rva);
        s.groundHeight = reinterpret_cast<GroundHeightFn>(image + kGroundHeightCheck.rva);
        can |= kCanWaypoint;
    }
    if (checked(kWaterWalkCheck) && checked(kWaterStrideCheck)) {
        s.water = true;
        can |= kCanWater;
    }
    if (resolve && checked(kEngineCompCheck) && checked(kSirenCheck) && checked(kLightMultCheck) && checked(kGravityCheck)) {
        s.engineComp = reinterpret_cast<EngineCompFn>(image + kEngineCompCheck.rva);
        s.siren = reinterpret_cast<EngineByteFn>(image + kSirenCheck.rva);
        s.lightMult = reinterpret_cast<EngineFloatFn>(image + kLightMultCheck.rva);
        s.gravity = reinterpret_cast<EngineFloatFn>(image + kGravityCheck.rva);
        if (checked(kGravityRestoreCheck) && checked(kGravityScaleCheck)) s.gravityScale = image + kGravityScaleRva;
        can |= kCanEngine;
    }
    const auto on = [can](int bit) { return can & bit ? "on" : "off"; };
    SHVI_LOG("gta6: Menyoo DX12 ports: mission controls %s, day cycle speed %s, entity scale %s, draw distance %s, outfits %s, "
             "body %s, undressing %s, tuning %s (extras check %s), engine component %s (gravity back %s), sea level %s, "
             "waypoint %s, stats %s, game speed %s",
             on(kCanMission), on(kCanClock), on(kCanScale), on(kCanLod), on(kCanOutfit), on(kCanBody), on(kCanStrip),
             on(kCanTuning), s.extrasComp ? "on" : "off", on(kCanEngine), s.gravityScale ? "on" : "off", on(kCanWater),
             on(kCanWaypoint), on(kCanStats), on(kCanTime));
    return can;
}

}  // namespace shvi::gta6::menyoo
