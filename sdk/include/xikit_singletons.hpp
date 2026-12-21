// xikit_singletons.hpp -- (15 Dec, CLIENT_LIBRARY L2) the game's singleton objects: the globals that hold one object
// each, where the game sets and clears them, and what of each the SDK already reads. Header only; include it after
// xikit_sdk.hpp. Call on the render thread.
//
// Sources, for every entry:
// - "set" and "cleared": every instruction that stores a dword to the global, found by
//   docs/build_research/stores_to.py in build 6A995428 (A3 / 89 /r / C7 05 to the absolute address, each hit decoded);
//   the function holding each store is from data/func_extents.json. A store of 0 is listed as "cleared".
// - "class": data/global_objects.json (the constructor's vtable store, with its evidence there), or the SDK header that
//   reads the object, named.
// - Nothing here says what an object's fields are beyond what the named headers read; a field not read there is not known.
// Addresses are the analysed build's; xikit::game translates them on other builds (XI_GAME, the build's manifest).
// Each getter returns the object's address, or nullptr while the global is 0 (before the setter ran or after a clear).
#pragma once
#include <stdint.h>
#include "xikit_sdk.hpp"

namespace xisingletons {

inline uint8_t *at(uint32_t analysed_global) { return *xikit::game<uint8_t *>(analysed_global); }

// [0x1057876C] the target manager (xikit_state.hpp: g_pTargetMng; Target_Update runs on it each frame). Set at
// 0x1016534C/0x10165353 (in 0x10165070); 0x1016696E (in 0x10166810) stores it again (edi).
inline uint8_t *target_manager() { return at(0x1057876Cu); }

// [0x104DFD98] the game state block (xikit_state.hpp: the menus and the message handlers read it). Stored by 15
// instructions in 0x10004060, 0x100F9940 (twice set, once cleared), 0x100F9A30, 0x100F9DA0, 0x100F9E10 (cleared),
// 0x100F9EB0, 0x100FA050, 0x100FA180 (three), 0x100FA4A0, 0x100FB830, 0x100FC910: it changes hands often, so read it
// each time, never keep it.
inline uint8_t *game_state() { return at(0x104DFD98u); }

// [0x104E1D44] the virtual pad (xikit_state.hpp; docs/INPUT.md 3b). Set at 0x100112AA/0x100112B1 (in 0x10010D20);
// 0x10010951 (in 0x100108B0) stores edi.
inline uint8_t *virtual_pad() { return at(0x104E1D44u); }

// [0x104E1D4C] the cursor (xikit_ui.hpp: g_pCursor, +4 and +8 its position). data/global_objects.json: created in
// 0x10165070 (Allocator_Generic + 0x10124440), no vtable, class not identified. Set at 0x101651CC/0x101651D3 (in
// 0x10165070); 0x1016689C (in 0x10166810) stores edi.
inline uint8_t *cursor() { return at(0x104E1D4Cu); }

// [0x10578474] the `menu    windowps` window (docs/HOTBAR_CURSOR.md: vtable 0x10334EB8). Set at 0x10165B69/0x10165B70
// (in 0x10165070); 0x10166D74 (in 0x10166810) stores edi.
inline uint8_t *menu_windowps() { return at(0x10578474u); }

// [0x10621944] data/global_objects.json: created in 0x10165070 (Allocator_Generic + 0x10163090), no vtable, class not
// identified. Set at 0x1016592D/0x10165934 (in 0x10165070); 0x1016698E (in 0x10166810) stores edi.
inline uint8_t *obj_10621944() { return at(0x10621944u); }

// [0x10456A28] the scene state (xikit_state.hpp: g_pSceneState, the language at +8). One store: 0x10015805 (in
// 0x100157E0) writes the constant 0x10456984, a static object in the game's data, so it is that object once set.
inline uint8_t *scene_state() { return at(0x10456A28u); }

// [0x104568FC] the object xikit_anim.hpp reads the view (+0x94) and projection (+0x154) from (photo_mode's camera).
// Set at 0x100013E7 (in 0x100013C0) and 0x10001587 (in 0x10001520, CApp::RunMainLoop); cleared at 0x10001315 (in
// 0x10001240) and 0x1000163B (in 0x10001520).
inline uint8_t *camera() { return at(0x104568FCu); }

// [0x103D3C64] CApp (data/global_objects.json: 0x100161B0 stores the result of 0x10001240, which stores the CApp
// vtable). Set at 0x100162B1/0x100162C5 (in 0x100161B0); cleared at 0x1001635B (in 0x10016320).
inline uint8_t *app() { return at(0x103D3C64u); }

// [0x104DF770] the lobby object (xikit_state.hpp: the chat's slot is in it at + 0x1382A). Set at 0x100F0169 (in
// 0x100F0130); cleared at 0x100F049B (in 0x100F0450).
inline uint8_t *lobby() { return at(0x104DF770u); }

// [0x103601BC] the game mode (xikit_state.hpp: g_pGameMode, +0x80 the slot). One store: 0x100D995C (in 0x100D9950)
// writes the constant 0x1048FE10, a static object in the game's data.
inline uint8_t *game_mode() { return at(0x103601BCu); }

// [0x1065CB04] the zone, class XiZone (data/global_objects.json: XiZone::GetInstance 0x1018B130 stores the result of
// the constructor 0x1018B170; xikit_state.hpp: the zone number at +0x1B4, NULL between zones). Set at 0x1018B151 and
// cleared at 0x1018B157 (both in 0x1018B130); cleared at 0x1018B38B (in 0x1018B360).
inline uint8_t *zone() { return at(0x1065CB04u); }

// [0x1047B974] CYyVbMng (data/global_objects.json: App_InitScene stores the result of 0x1003B080, which stores the
// CYyVbMng vtable). Set at 0x100107CC (in 0x10010700), 0x10010F07/0x10010F83 (in 0x10010D20); 0x10010BC6 (in
// 0x100108B0) stores edi.
inline uint8_t *vb_manager() { return at(0x1047B974u); }

// [0x1047C004] CMoOcclusionMng (data/global_objects.json: 0x1006B2B0, CMoDX::CreateAndInitSystem, stores the result
// of 0x1006C140, which stores its vtable). Set at 0x1006B394/0x1006B3A4 (in 0x1006B2B0); 0x1006B413 (in 0x1006B3B0)
// stores edi.
inline uint8_t *occlusion_manager() { return at(0x1047C004u); }

// [0x104E1B90] data/global_objects.json: created in App_InitScene (Allocator_Generic + 0x1011BA90), no vtable, class
// not identified. Set at 0x100111D3/0x100111F7 (in 0x10010D20); 0x10010969/0x10010977 (in 0x100108B0) store edi.
inline uint8_t *obj_104E1B90() { return at(0x104E1B90u); }

// [0x10631F24] g_pZoneMap, CTsZoneMap (data/global_objects.json: App_InitScene stores the result of new + 0x10177D00,
// which stores the CTsZoneMap vtable). Set at 0x10011189, 0x100111E0 and 0x100114CD (all in 0x10010D20).
inline uint8_t *zone_map() { return at(0x10631F24u); }

}  // namespace xisingletons

// Not here, and why: the record array and the player's own record (xikit_state.hpp reads them through the functions
// that give them, not through one global); the file manager and CDx (CLIENT_LIBRARY L2 names them; their
// globals are not yet checked with stores_to.py). Add one with its scan's lines, never from a name alone.
