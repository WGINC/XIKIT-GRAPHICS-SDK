// xikit_state.hpp -- what a mod may read of the game's state, and watchers that report when it changes. Header only;
// include it after xikit_sdk.hpp. Call everything on the render thread.
//
// Every read is from the game's code (build 6A995428, the reconstruction's source under the SDK's tree_src), and
// names the function and line it rests on. Addresses go through XI_GAME / xikit::game, so build translation applies.
// What a mod might want and the code read so far does not show is listed at the end, not guessed.
#pragma once
#include <string.h>
#include "xikit_sdk.hpp"
#include "xikit_ui.hpp"

namespace xistate {

// The target manager: g_pTargetMng ([0x1057876C]). The game calls Target_Update on it each frame from Frame_Render
// (FrameRender.cpp, `if (g_pTargetMng != nullptr) Target_Update(g_pTargetMng)`). NULL before the game has made it.
inline void *target_manager() { return *xikit::game<void *>(0x1057876Cu); }

// The current target's actor, or NULL: Target_GetCachedIfValid (0x101598A0) on the target manager, as the target
// menu reads it (TargetMenu.cpp: it calls Target_GetCachedIfValid(g_pTargetMng) and returns when the result is 0). The
// same function's result is compared with the actor ActorHandle_Resolve gives for g_targetActorHandle (TargetMenu.cpp:
// ActorHandle_Resolve(&g_targetActorHandle) and Target_GetCachedIfValid(self_) are compared for equality), so it is an
// actor pointer.
inline void *target_actor() {
  void *tm = target_manager();
  if (!tm) return nullptr;
  typedef uintptr_t (__thiscall *Fn)(void *);
  return reinterpret_cast<void *>(reinterpret_cast<Fn>(XI_GAME(0x101598A0u))(tm));
}

// An actor's name as the game draws it (27 Nov, Prishe PER_CHARACTER_LOOKS.md A1): the actor's vtable +0xCC, which for
// a CXiSkeletonActor is GetEnglishName (0x10082F20, CXiSkeletonActor.cpp): a short prefix, then the record's name
// (Entity_BuildDisplayName). It writes one buffer of the game's (g_actorNameBuffer), so copy the name out at once.
// (Until 27 Nov this called 0x10082F60, vtable +0xD0: the nameplate's second string, a marker of at most two
// characters, usually empty. That was the bug behind the empty name in the owner's S1.) GetEnglishName goes through
// Acter_TestFlagsAndUpdateParts; to read a name with no call into the game, use record_name below.
inline void actor_name(void *actor, char *out, size_t n) {
  if (!n) return;
  out[0] = 0;
  if (!actor) return;
  typedef const char *(__thiscall *Fn)(void *);
  Fn f = reinterpret_cast<Fn *>(*reinterpret_cast<void **>(actor))[0xCC / 4];
  const char *s = f ? f(actor) : nullptr;
  if (!s) return;
  size_t k = strlen(s); if (k > n - 1) k = n - 1;
  memcpy(out, s, k); out[k] = 0;
}

// ---- the character record (27 Nov; the analysis repository's docs/RECORD.md has every source)
// An actor's +0x70 is its record (CXiActor.cpp: every accessor reads it, NULL-checked); the record's +0xA0 is its actor.
// The game keeps 0x900 record pointers in ActerBuffPtr (0x10480AF0; ActerBuff_FindByField78 0x10086FE0 loops over
// exactly 0x900), each NULL or a record.
const int kRecords = 0x900;
inline void *record(int i) { return (i >= 0 && i < kRecords) ? xikit::game<void *>(0x10480AF0u)[i] : nullptr; }
inline void *actor_record(void *actor) { return actor ? *reinterpret_cast<void **>(static_cast<char *>(actor) + 0x70) : nullptr; }
inline void *record_actor(void *rec) { return rec ? *reinterpret_cast<void **>(static_cast<char *>(rec) + 0xA0) : nullptr; }
// The record the game treats as the player's: Acter_GetActerAt10485F7A (0x101CC4F0) returns ActerBuffPtr[index at
// 0x10485F7A], or none when the index is 0; Acter_SnapHeightToZoneMap gives that record its own ground query, and the
// menus ask for it with no argument (TargetMenu.cpp, MenuPanels.cpp). That this is you is what those uses show; the
// tester's state probe checks its name against the player's.
inline void *self_record() {
  int16_t i = *xikit::game<int16_t>(0x10485F7Au);
  return i ? record(i) : nullptr;
}
// The record's kind byte (+0xEE; LoadSkeletonSync switches on it; kinds 0, 1, 2, 6, 7, 8 have their position copied
// to the actor). What each value means is not read in the game's code. Seen in the owner's run (26 Nov, probe.log,
// 258 named records): 0 characters with a race and nine gear words (players, and some named NPCs, these with race 0 and
// no words); 1 NPCs drawn with a race and gear words; 2 characters of one model (race 0, the model in the face word:
// chocobos, Carbuncle, goblins); 3 doors and street lamps (no words); 5 one record named "NPC". Ashita's lead (0 a
// player, 1 an NPC) agrees for 1, not wholly for 0.
inline int record_kind(void *rec) { return rec ? *(static_cast<uint8_t *>(rec) + 0xEE) : -1; }
inline int record_race(void *rec) { return rec ? *(static_cast<uint8_t *>(rec) + 0xEF) : -1; }       // GetModelByteEF
// The record's status, dword +0x170 (docs/RECORD.md 12: CXiActor::GetModelField170 0x10084390 returns it; the game's
// own test YkCommon_IsActorField170 0x101CBDF0 compares the player's record +0x170 with a value). Acter_UpdateOne copies
// it from +0x16C (or +0x174, record +0x120 bit 7 with 0x104807F5 set), so this is the value the game itself tests.
// What each value means is NOT in the code: the code tests 1, 4, 5/0x55 and 6 (docs/EQUIP.md 2.1); Windower's names
// (0 idle, 1 engaged, 2/3 dead, 4 event, 5 chocobo, 33 resting, 85 mount) are leads only. -1 when there is no record.
inline int record_status(void *rec) { return rec ? static_cast<int>(*reinterpret_cast<const uint32_t *>(static_cast<const char *>(rec) + 0x170)) : -1; }
inline int self_status() { return record_status(self_record()); }
// (9 Dec, for the GearSwap port's mob fields; every source in docs/gearswap_research/T11.md, read in 6A995428's code)
// HP percent, byte +0xEC (written by the 0x00D handler from its message +0x1E, 0x1009A4BF; for the player by 0x037's
// +0x2A); the claim, dword +0x188 (the 0x00D handler when its flag byte has bit 1, 0x1009A0B8: whose id it holds, by
// Windower's lead the claimer's); the client's own flags, dword +0x1D0 (computed each update by the client, T11 R16:
// which bit means what is a lead); the owner's record index, word +0x2A4 (T11 R16; 0 none). Raw values, -1 or 0 when
// there is no record.
inline int record_hpp(void *rec) { return rec ? *(static_cast<const uint8_t *>(rec) + 0xEC) : -1; }
inline uint32_t record_claim(void *rec) { return rec ? *reinterpret_cast<const uint32_t *>(static_cast<const char *>(rec) + 0x188) : 0; }
// (9 Dec, T28.md 3) the bits of +0x1D0, rebuilt each frame by 0x1008E290: 0x1 a player (id top byte 0), 0x2 NPC-type,
// 0x10 monster-type (id top byte set; +0x120 bit 13 clear / set), 0x4 / 0x8 in the party / alliance lists, 0x20/0x40/
// 0x80 kind 3/4/5, 0x200 the player's own record. The game names none of them: "NPC" and "monster" are Ashita's and
// Windower's (leads), as is Windower's spawn_type being the same bits.
inline uint32_t record_flags1d0(void *rec) { return rec ? *reinterpret_cast<const uint32_t *>(static_cast<const char *>(rec) + 0x1D0) : 0; }
inline int record_owner_index(void *rec) { return rec ? *reinterpret_cast<const uint16_t *>(static_cast<const char *>(rec) + 0x2A4) : 0; }
// The model word of a slot 0..8 (+0xFC + 2 * slot: CXiActor::GetModelPartWord; LoadSkeletonSync reads all nine)
inline uint16_t record_word(void *rec, int slot) { return (rec && slot >= 0 && slot < 9) ? *reinterpret_cast<uint16_t *>(static_cast<char *>(rec) + 0xFC + 2 * slot) : 0; }
inline uint32_t record_id(void *rec) { return rec ? *reinterpret_cast<uint32_t *>(static_cast<char *>(rec) + 0x78) : 0; }   // +0x78 (ActerBuff_FindByField78)
// The name, with no call into the game: Entity_BuildDisplayName's choice, +0x214 when the word at +0x210 is set,
// else +0x7C. The +0x7C name is at most 24 bytes (Acter_CopySixDwordsTo7C writes 24, then a 0 at +0x94); the
// game copies at most 0x80 from either (its _strncat). Bytes as the game keeps them (Shift-JIS for Japanese names).
inline void record_name(void *rec, char *out, size_t n) {
  if (!n) return;
  out[0] = 0;
  if (!rec) return;
  const char *r = static_cast<const char *>(rec);
  bool alt = *reinterpret_cast<const int16_t *>(r + 0x210) != 0;
  const char *s = alt ? r + 0x214 : r + 0x7C; size_t cap = alt ? 0x80 : 24, k = 0;
  while (k < cap && k < n - 1 && s[k]) { out[k] = s[k]; k++; }
  out[k] = 0;
}
// The position: x, height, z at +0x04, +0x08, +0x0C (floats). Acter_CopyPosAndAnglesToActorA0 copies these 16 bytes
// to the actor's +0x34 (Vec4_Copy 0x10026E90, destination first); Acter_SnapHeightToZoneMap writes the ground's
// height into +0x08.
struct Vec3 { float x, y, z; };
inline Vec3 record_position(void *rec) { Vec3 v = { 0, 0, 0 }; if (rec) memcpy(&v, static_cast<char *>(rec) + 4, 12); return v; }
// The three angles at +0x14, +0x18, +0x1C (the same function copies them to the actor's +0x44 and wraps each into
// -pi..pi). The heading is the second, +0x18 (record_angles().y): in the owner's run (26 Nov, 589 reports of the
// player's record over an hour of standing, walking and zoning) it took 54 values in -pi..pi while the other two
// stayed 0.000. The position's middle value is the height (Acter_SnapHeightToZoneMap's +0x08, above).
inline Vec3 record_angles(void *rec) { Vec3 v = { 0, 0, 0 }; if (rec) memcpy(&v, static_cast<char *>(rec) + 0x14, 12); return v; }
// (14 Dec, the owner: Phantasia's hold kept animations still but not places) the place as Acter_CopyPosAndAnglesToActorA0
// (0x10092C20, thiscall (record); tree/src/Acter.cpp) gives it to the actor: the four floats at +0x04 (x, height, z and
// the vector's fourth) and the three angles at +0x14. Copied out and back as they are, 7 floats; a hook of that function
// that puts a held place back first makes the game copy the held place (Prishe's studio.cpp).
inline void record_place_get(void *rec, float out[7]) { if (rec) { memcpy(out, static_cast<char *>(rec) + 4, 16); memcpy(out + 4, static_cast<char *>(rec) + 0x14, 12); } }
inline void record_place_set(void *rec, const float in[7]) { if (rec) { memcpy(static_cast<char *>(rec) + 4, in, 16); memcpy(static_cast<char *>(rec) + 0x14, in + 4, 12); } }
// (18 Dec) where the record is going (the analysis repository's docs/RECORD.md 1 and 15): the position +0x24..+0x2C and
// angles +0x34..+0x3C that Acter_UpdateOnePart1008CD90 (0x1008CD90) eases the shown place toward, with +0xF0 (a short)
// the frames left of that ease (0: the shown place is set to the target at once, 0x1008D3E3..0x1008D403 in 6A995428).
// record_hold_place puts one place in both and ends any ease: the update then has nothing to move.
inline void record_target_set(void *rec, const float in[7]) { if (rec) { memcpy(static_cast<char *>(rec) + 0x24, in, 12); memcpy(static_cast<char *>(rec) + 0x34, in + 4, 12); } }
inline void record_hold_place(void *rec, const float in[7]) {
  if (!rec) return;
  record_place_set(rec, in); record_target_set(rec, in);
  *reinterpret_cast<int16_t *>(static_cast<char *>(rec) + 0xF0) = 0;
}

// ---- (1 Dec) rebuilding a character's actor: the game's own signal (the analysis repository's docs/RECORD.md 6a)
// The record's word at +0xF4 holds a bit per slot whose model word changed: the slot setter sub_10084910 sets bit
// `slot` when it stores a new word (0x1008493D: `or word [record + 0xF4], 1 << slot`, read 1 Dec), CXiDancerActor::ApplyStateBlock (0x100AB9A0) bits 0..8 (the ninth is bit 0 of
// +0xF5), the appearance message's writer 0x1009AFE0 the same (RECORD.md 8). Each frame Acter_UpdateAllLists
// (0x10095900) calls Acter_ClearPendingState (0x10095DD0) per record: when Acter_CanClearPendingState (0x10095850)
// allows it and the word is not 0 (it reads it as a short), it releases the actor (Acter_ReleaseAllSlots 0x10092900:
// the actor's virtual +0x18 with 1, +0xA0 set to 0) and zeroes the word; the builder sub_1008F740 then makes a new
// actor, whose LoadSkeletonSync asks for all nine parts (and so asks CXiActor::GetModelPartWord again). The rebuild
// waits while the conditions of RECORD.md 6a step 4 do not hold (kinds 6, 7, 8 at once; others not while, for one,
// +0x11C is not 0), and the game builds at most DAT_1035af38 actors a frame; the bit stays set until it acts.
// What each waiting state is, is not read. Which bit is set does not matter to Acter_ClearPendingState (any bit
// rebuilds the whole actor); the slot's bit is set here as the game's own setters set it.
inline uint16_t rebuild_pending(void *rec) { return rec ? *reinterpret_cast<uint16_t *>(static_cast<char *>(rec) + 0xF4) : 0; }
inline bool request_rebuild(void *rec, int slot) {
  if (!rec || slot < 0 || slot >= 9) return false;
  *reinterpret_cast<volatile uint16_t *>(static_cast<char *>(rec) + 0xF4) |= static_cast<uint16_t>(1u << slot);
  return true;
}

// ---- the zone (27 Nov): the zone change 0x1018B3A0 keeps its argument, the zone number, at [g_pXiZone] + 0x1B4 (its
// store at 0x1018B4C2). g_pXiZone (0x1065CB04) is NULL between zones (released on events 2 and 5: CAMERA.md 3a): -1.
// Until that store, +0x1B4 holds whatever the memory held: XiZone::GetInstance (0x1018B130) allocates the object and
// its constructor (0x1018B170) does not write +0x1B4. The owner's run saw 16777472, 16777728 and 767279312 for about 3 s
// after the object appeared, then the zone. Sometimes the store is in the same frame as the object's making (the
// function calling 0x100B5C30 then 0x1018B3A0 at 0x100B5AF2), so a reader alone cannot tell such a value from a zone;
// the functions run only after the store (0x1001E2B0, 0x1017A3D0) are not in the kit's manifest. zone_known() (below)
// marks it with two hooks on functions that are.
inline void *zone_object() { return *xikit::game<void *>(0x1065CB04u); }
inline int zone() { void *z = zone_object(); return z ? *reinterpret_cast<int *>(static_cast<char *>(z) + 0x1B4) : -1; }

// ---- the zone, known to be stored (27 Nov; RESEARCH.md A9, docs/RECORD.md 3). The zone change (0x1018B3A0) stores
// +0x1B4 and then calls Actor_ResetDrawLists (0x10081A50, in the kit's manifest) from 0x1018B4D3, so that call
// returns to 0x1018B4D8: a hook that sees that return address knows the number of the current zone object is stored.
// XiZone's constructor (0x1018B170) calls XiZone::SetPtr1D8FromTable (0x1018BAE0, in the manifest) from 0x1018B332
// (returning to 0x1018B337): a new zone object, whose +0x1B4 is not stored yet. Both call sites read in the
// disassembly of 6A995428 and 6AE818B4 (where they are 0x1018CAA3 and 0x1018C902; XI_GAME translates). The kit chains
// hooks with jumps only (xikit.c, "hook chains"), so a hook's own return address is the game caller's.
// install_zone_hooks(host) in xikit_mod_init; then zone_known() is the zone number, -1 between zones, or -2 while the
// zone object exists but its number is not stored yet (the 3 s of leftover values the 26 Nov run saw). Without the
// hooks installed, zone_known() is zone().
namespace zone_detail {
inline void *&marked() { static void *p = nullptr; return p; }
inline bool &hooked() { static bool h = false; return h; }
inline xikit::fn<decltype(&::Actor_ResetDrawLists)> &prev_reset() { static xikit::fn<decltype(&::Actor_ResetDrawLists)> p; return p; }
inline xikit::fn<decltype(&::XiZone::SetPtr1D8FromTable)> &prev_set() { static xikit::fn<decltype(&::XiZone::SetPtr1D8FromTable)> p; return p; }
struct Hooks {
  __attribute__((noinline)) static void __cdecl reset() {
    void *ret = __builtin_return_address(0);
    prev_reset()();
    if (ret == reinterpret_cast<void *>(XI_GAME(0x1018B4D8u))) marked() = zone_object();
  }
  __attribute__((noinline)) static void __thiscall set_ptr(void *self, uint32_t which) {
    void *ret = __builtin_return_address(0);
    if (ret == reinterpret_cast<void *>(XI_GAME(0x1018B337u))) marked() = nullptr;
    prev_set()(self, which);
  }
};
}
inline int install_zone_hooks(const XikitHost *host) {
  int a = XI_HOOK(host, Actor_ResetDrawLists, &zone_detail::Hooks::reset, zone_detail::prev_reset());
  int b = XI_HOOK(host, XiZone::SetPtr1D8FromTable, &zone_detail::Hooks::set_ptr, zone_detail::prev_set());
  zone_detail::hooked() = a == XIKIT_OK && b == XIKIT_OK;
  return a != XIKIT_OK ? a : b;
}
inline int zone_known() {
  if (!zone_detail::hooked()) return zone();
  void *z = zone_object();
  if (!z) return -1;
  return zone_detail::marked() == z ? zone() : -2;
}

// ---- watchers: call poll() once a frame (xikit_mod_frame); it returns true on the frame the value changed.
// The first poll() reports the value as a change, so a mod's starting state follows the game's.
template <class T> struct Watch {
  T value{}; bool started = false;
  bool update(const T &now) {
    if (started && now == value) return false;
    value = now; started = true; return true;
  }
};
// The target changed (another actor, or none). value is the target's actor pointer.
struct TargetWatch : Watch<void *> { bool poll() { return update(target_actor()); } };
// The player hid or showed the interface (xiui::interface_hidden). value is true while hidden.
struct InterfaceWatch : Watch<bool> { bool poll() { return update(xiui::interface_hidden()); } };

// The zone changed (the zone number, or -1 between zones).
struct ZoneWatch : Watch<int> { bool poll() { return update(zone()); } };

// Characters appearing, leaving and changing gear (27 Nov): the record array read once a frame. events() after poll()
// lists what changed since the last poll: a slot whose record appeared or left, or whose nine model words changed.
// The first poll() reports every record present as appearing. Cost: 0x900 pointer reads and 9 words per record.
struct RecordWatch {
  enum Kind { appeared, left, gear };
  struct Event { Kind kind; int index; void *rec; uint16_t before[9], after[9]; };
  void *recs[kRecords] = {}; uint16_t words[kRecords][9] = {}; bool started = false;
  Event list[64]; int count = 0, dropped = 0;           // at most 64 events a frame; the rest counted in dropped
  void add(const Event &e) { if (count < 64) list[count++] = e; else dropped++; }
  bool poll() {
    count = dropped = 0;
    for (int i = 0; i < kRecords; i++) {
      void *r = record(i); uint16_t w[9];
      for (int s = 0; s < 9; s++) w[s] = record_word(r, s);
      if (r != recs[i]) {
        if (recs[i]) { Event e = { left, i, recs[i], {}, {} }; memcpy(e.before, words[i], sizeof e.before); add(e); }
        if (r) { Event e = { appeared, i, r, {}, {} }; memcpy(e.after, w, sizeof e.after); add(e); }
      } else if (r && memcmp(w, words[i], sizeof w)) {
        Event e = { gear, i, r, {}, {} }; memcpy(e.before, words[i], sizeof e.before); memcpy(e.after, w, sizeof e.after); add(e);
      }
      recs[i] = r; memcpy(words[i], w, sizeof w);
    }
    started = true;
    return count + dropped > 0;
  }
};

// ---- equipment and recasts (28 Nov; the analysis repository's docs/HOTBAR_CURSOR.md item 2 has every source). The
// game fills these tables from its messages; a mod only reads them. Checked in both builds: the code of 6AE818B4 uses
// the same offsets at the addresses the build map gives (0x104868D4, 0x10668398).

// The game state block [0x104DFD98] (the menus and the message handlers read it; NULL before the game made it).
inline uint8_t *game_state() { return *xikit::game<uint8_t *>(0x104DFD98u); }
// (6 Dec; docs/RECORD.md 12) an event (a cutscene, a scene with an NPC) is running: the game's own flag, the byte
// 0x10487E48 (6AE818B4 0x10488FF8), which IsEvent (0x10087070, `IsEvent__FUc` in the PS2 symbols, data/ps2_dwarf_funcs.json)
// returns first and 0x10087060 returns alone (IsEvent(0xFF)). Set each frame by 0x10096640 when an event id is waiting,
// cleared by 0x100AE3F0 and 0x10093720. The game's menu code closes some of its windows when it changes (0x1015EF60);
// it does not hide the interface (xiui::interface_hidden stays as it was).
inline bool in_event() { return *xikit::game<uint8_t>(0x10487E48u) != 0; }
// (14 Dec, Prishe build plan 6.16) the game's virtual pad (docs/INPUT.md 3b: the object at [0x104E1D44]; +0x220 the
// buttons held, +0x228 pressed this frame, 64-bit masks; which bit a physical button sets is the player's own
// assignment, the table 0x10455C48, INPUT.md 3c). False while the object is not there.
inline bool pad_buttons(uint64_t *held, uint64_t *pressed) {
  const uint8_t *pad = *xikit::game<const uint8_t *>(0x104E1D44u);
  if (!pad) return false;
  if (held) memcpy(held, pad + 0x220, 8);
  if (pressed) memcpy(pressed, pad + 0x228, 8);
  return true;
}

// ---- the wind (6 Dec; docs/WORLD_WIND.md). The zone object (g_pXiZone, above) holds the wind its own jiggle solver
// (0x10023700, the Verlet step of hair and cape parts, called from the skinning code at 0x100234AB) reads: a direction
// at +0x124 (3 floats; its constructor 0x10187050 copies (-1, 0, 0) from 0x10377894) and the gust's strength at +0x134,
// set each frame by 0x10188A50 (0.01 to 0.0325 while a gust blows, falling by 0.01 a call to 0 between gusts; no
// weather read). The solver adds (direction +/- the particle's own vector) x strength x 0.1 to each particle per call
// (0x10023797..0x1002381B; 0.1 at 0x1032A378). Read in 6A995428 and 6AE818B4 (g_pXiZone 0x1065DCBC there: XI_GAME
// translates; the solver's reads at the same instruction addresses). False between zones.
inline bool wind(float dir[3], float *strength) {
  void *z = zone_object();
  if (!z) return false;
  const float *f = reinterpret_cast<const float *>(static_cast<char *>(z) + 0x124);
  dir[0] = f[0]; dir[1] = f[1]; dir[2] = f[2]; *strength = f[4];   // +0x134 = +0x124 + 4 floats
  return true;
}

// ---- Vana'diel time, the calendar and the weather (6 Dec; docs/WORLD_TIME_MAP.md). ntGameTimeGet (0x101039E0) is the
// client's seconds counter (0x100DC130, advanced by timeGetTime) plus the offset at 0x104E0AF8 (written from the server;
// before that write what it reads is not known). The game's own calendar functions take that value; each is plain
// arithmetic, read from their magic-number divisions, so the same arithmetic is done here (no call):
//   month 0x10103A90 (t % 1244160) / 103680 · day 0x10103AB0 (t % 103680) / 3456 · weekday 0x10103AE0 (t % 27648) / 3456
//   hour 0x10103B10 (t % 3456) / 144 · minute 0x10103B30 (t % 144) * 60 / 144 · moon phase 0x10103B60 (t / 3456 / 7) % 12
// A Vana'diel day is 3456 of these seconds (x 25 = 86400). The year, its epoch and which element each weekday is are
// not in this code. world_light's time_of_day changes the light only (Zone_GetClock), never this value.
// (7 Dec, the owner's crash: pol.exe, FFXiMain.dll + 0xDBF30, c0000005, build 6AE818B4) ntGameTimeGet (0x101039E0)
// calls 0x100DC130, which first runs the counter's update 0x100DBF20: it reads its object through [0x10492E10]
// (0x10493FC0 in 6AE818B4) at once (0x100DBF27 mov edi, [..]; 0x100DBF30 mov eax, [edi]) with no check. The game calls
// it only in play; a mod's frame can come before the object exists (the title, login) or after it is gone. So:
// vana_time_ready() is whether that object is there, and vana_seconds() answers 0 when it is not, never calling in.
inline bool vana_time_ready() { return *xikit::game<void *>(0x10492E10u) != nullptr; }
inline uint32_t vana_seconds() { return vana_time_ready() ? static_cast<uint32_t>(reinterpret_cast<int (__cdecl *)()>(XI_GAME(0x101039E0u))()) : 0u; }
struct VanaDate { int month, day, weekday, hour, minute, moon_phase; };
inline VanaDate vana_date(uint32_t t) {
  return VanaDate{ static_cast<int>((t % 1244160u) / 103680u), static_cast<int>((t % 103680u) / 3456u), static_cast<int>((t % 27648u) / 3456u),
                   static_cast<int>((t % 3456u) / 144u), static_cast<int>((t % 144u) * 60u / 144u), static_cast<int>((t / 3456u / 7u) % 12u) };
}
// The current weather number (0..19, the 20-name table at 0x10377C58: CAMERA.md), the word the frame code
// (0x1009F2F0, at 0x1009F33A) copies from the weather message's value each frame; world_light reads the same word.
// (7 Dec, Prishe presence S3; docs/WORLD_SERVER.md) the world (server) the current character is on. The id: the word at
// lobby + 0x1382A of the slot in g_pGameMode + 0x80 (lobby [0x104DF770], g_pGameMode [0x103601BC]), as the chat's
// "%s <%s>" line reads it (0x101FFC90..0x101FFC9D, through 0x100DB780 -> 0x100EFC70). The name: the lobby's world list
// (the count at +0x14140, 0x14-byte {u32 id, char name[16]} entries from +0x14144), searched as 0x100EFCE0 does.
// Differences, stated: the game's own lookup (0x100DB7B0) answers only while [gm + 0x98] == 3 (its meaning not known);
// this reads the list whenever it is there. The slot is taken below 16 (character creation scans 16: 0x1023DF48; not
// a proven bound) and the list below 256 entries (a guard of ours: the game's world list loops ids 1..199). Not known:
// who fills either table (lobby code, the security set), whether a name is always terminated. Not yet run in the game.
inline bool world_id(uint16_t *out) {
  uint8_t *gm = *xikit::game<uint8_t *>(0x103601BCu), *lobby = *xikit::game<uint8_t *>(0x104DF770u);
  if (!gm || !lobby) return false;
  int32_t slot = *reinterpret_cast<int32_t *>(gm + 0x80);
  if (slot < 0 || slot >= 16) return false;
  *out = *reinterpret_cast<uint16_t *>(lobby + 0x1382A + slot * 0x8C);
  return true;
}
inline bool world_name(char *out, size_t n) {   // false while not logged in, or an id the list does not hold
  if (!out || !n) return false;
  out[0] = 0; uint16_t id;
  if (!world_id(&id)) return false;
  uint8_t *lobby = *xikit::game<uint8_t *>(0x104DF770u);
  uint32_t count = *reinterpret_cast<uint32_t *>(lobby + 0x14140); if (count > 256) return false;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t *e = lobby + 0x14144 + i * 0x14;
    if (*reinterpret_cast<const uint32_t *>(e) != id) continue;
    size_t k = 0; for (; k + 1 < n && k < 16 && e[4 + k]; ++k) out[k] = static_cast<char>(e[4 + k]);
    out[k] = 0; return k > 0;
  }
  return false;
}
// (9 Dec) the game's language: the dword at [g_pSceneState] + 8, g_pSceneState the object at [0x10456A28]
// (docs/gearswap_research/T9.md R18; docs/DATA_FILES.md 2): 0 Japanese, 1 English, 2 German, 3 French. -1 before the
// object exists.
inline int language() { const uint8_t *o = *xikit::game<const uint8_t *>(0x10456A28u); return o ? *reinterpret_cast<const int32_t *>(o + 8) : -1; }
// (9 Dec, T28.md 4) the language the game's data files are read in: language(), except that bit 7 of the byte at the
// same object's +0x18 (copied from the launcher's block) turns German and French into English, as the game's 152 users
// of the dword do (e.g. 0x10005BC5, 0x1025B4F0). The numbers 0 ja, 1 en, 2 de, 3 fr are the game's own (0x101D2A10).
inline int data_language() {
  const uint8_t *o = *xikit::game<const uint8_t *>(0x10456A28u); if (!o) return -1;
  int l = *reinterpret_cast<const int32_t *>(o + 8);
  return (l == 2 || l == 3) && (o[0x18] & 0x80) ? 1 : l;
}
// (9 Dec, T28.md 1) message 0x061's fields as its handler 0x100994A0 stores them (security set: read only for what it
// writes): max HP (0x10485638), max MP (0x1048563C), the nation byte (0x10485684: 0, 1, 2; which is which nation is
// Windower's lead). The block is zeroed at login (0x10093720), so max HP 0 = no 0x061 yet: the three answer false then.
inline bool max_hp_mp(uint32_t *hp, uint32_t *mp) {
  uint32_t h = *xikit::game<uint32_t>(0x10485638u); if (!h) return false;
  if (hp) *hp = h; if (mp) *mp = *xikit::game<uint32_t>(0x1048563Cu); return true;
}
inline int nation() { return *xikit::game<uint32_t>(0x10485638u) ? *xikit::game<uint8_t>(0x10485684u) : -1; }
inline int weather() { return *xikit::game<uint16_t>(0x10485FE0u); }

// What is in equipment slot s (0..15): the container and its index, as the equip message 0x050 stores them at game
// state +0x19A54 + 8 x s (+4 the index, +5 the container; the client's own reader sub_10132270 takes an index of 0 as
// nothing there). False when nothing is equipped there or the game state is not there yet. Which slot is which is not
// named in the code (GearSwap's slot list, a lead, has 0 as the main weapon).
inline bool equipped(int s, int *container, int *index) {
  uint8_t *g = game_state();
  if (!g || s < 0 || s >= 16) return false;
  uint8_t *e = g + 0x19A54 + 8 * s;
  if (!e[4]) return false;
  if (container) *container = e[5];
  if (index) *index = e[4];
  return true;
}

// An ability recast: the 1/60 s left for timer id t, from the menus' copy of the player's 31 recast entries (each 8
// bytes at 0x10666EC0, the timer id in byte 3; the counts at 0x10666FB8 + 4 x i, lowered every frame by Menu_DrawAll
// through 0x102250F0). -1 when no entry has that timer id. Seconds: the result / 60.
inline int ability_recast_ticks(int t) {
  const uint8_t *ent = xikit::game<uint8_t>(0x10666EC0u);
  const int32_t *cnt = xikit::game<int32_t>(0x10666FB8u);
  for (int i = 0; i < 31; i++) if (ent[8 * i + 3] == (uint8_t)t && t != 0xFF) return cnt[i];
  return -1;
}

// The same for an ability by its id (below 0xB00): its record in the abilities' table ([0x1066714C], 0x30 bytes each)
// gives its timer id in the word at +8 (MenuPanels_ComputeCount). -1 when the table is not loaded or no entry has it.
inline int ability_recast_ticks_by_id(int id) {
  const uint8_t *tab = *xikit::game<const uint8_t *>(0x1066714Cu);
  if (!tab || id < 0 || id >= 0xB00) return -1;
  return ability_recast_ticks(*reinterpret_cast<const uint16_t *>(tab + 0x30 * id + 8));
}

// The player's two jobs and levels (the analysis repository's HOTBAR_CURSOR.md item 2: player +0x08/+0x09 and
// +0x0A/+0x0B, read by MenuPanels_IsEntryAvailable). which 0: the first pair, 1: the second; level may be NULL.
// Which pair the game shows as the main job is Ashita's lead (the first), not read in the game's code.
inline int job(int which, int *level) {
  const uint8_t *p = xikit::game<uint8_t>(0x10485638u) + (which ? 0x0A : 0x08);
  if (level) *level = p[1];
  return p[0];
}
// A job number's short name as the game's own table gives it (6A995428 0x10332C70, 6AE818B4 0x10333C70: pairs of
// {number, name}, each number twice, the long name then the short; read by the job-name parser sub_10105B80). "" when
// the number is not in it.
inline const char *job_name(int n, bool short_name = true) {
  const uint32_t *t = xikit::game<uint32_t>(0x10332C70u);
  for (int i = 0; i < 64 && t[2 * i] && t[2 * i] < 64; i++)
    if ((int)t[2 * i] == n && i + 1 < 64 && (int)t[2 * i + 2] == n) return reinterpret_cast<const char *>(static_cast<uintptr_t>(t[2 * (i + (short_name ? 1 : 0)) + 1]));   // (a pointer in the game's memory: already relocated)
  return "";
}

// A spell recast: the 1/60 s left for spell id n (0..1023), the game's own countdown at 0x106671E0 + 2 x n
// (MenuPanels_TickCounters lowers it every frame; sub_1022B330 sets it when the cast's effect starts). 0 when ready.
inline int spell_recast_ticks(int n) {
  if (n < 0 || n >= 1024) return -1;
  return xikit::game<int16_t>(0x106671E0u)[n];
}

// (29 Nov) Whether spell n (0..1023) is learned: 1 yes, 0 no, -1 the list has not come (or no game state yet).
// From the game's code (build 6A995428; 6AE818B4 the same offsets, its handler 0x100F0200): the handler of message
// 0xAA (0x100F00C0, registered with 0x100FC3B0 as the 0x050 handler is) copies the message's 128 bytes from +4 to game
// state +0x2CF54 and sets the byte +0x2CFD4 to 1. NetCellFont_GetBlock2CF54IfFlag (0x100F00A0) gives +0x2CF54 only
// while that byte is set, and the magic menu tests spell i as bits[i >> 3] & (1 << (i & 7)), i being the spell's
// record number in the spell table [0x10667A74] (100 bytes a record; 0x1022B6E0; MenuPanels_UpdateIndexList over 0x400
// of them). The record number is the id the recast countdowns use (spell_recast_ticks). That it is the id in
// Windower's and Petit Trois's tables is the same lead as for the recasts.
inline int spell_learned(int n) {
  uint8_t *g = game_state();
  if (!g || n < 0 || n >= 1024 || !g[0x2CFD4]) return -1;
  return (g[0x2CF54 + (n >> 3)] >> (n & 7)) & 1;
}

// ---- (29 Nov) abilities and weapon skills: the game's own lists, records, recasts, charges and checks
// From the game's code (build 6A995428; 6AE818B4 the same, at +0x1610 in this part of the code):
// - The abilities' table [0x1066714C]: 0xB00 records of 0x30 bytes (MenuPanels_ComputeCount takes record numbers below
//   0xB00). A record's word +0 is the id a name lookup returns, byte +2 its type (the menus' lists keep the records of
//   one type), word +8 its timer id (the recast entries'), byte +0xF the level it needs (FUN 0x10224B70 compares it
//   with the main job's level, 0x10485641).
// - Which records are which: MenuPanels_FindEntryByCallback (0x10223240) looks names up in records 0..0x1FF (or
//   0x700..0xAFF with its flag), MenuPanels_FindRecordIdByText (0x10222E20) in 0x200..0x5FF; MenuPanels_HasBitIdPlus200
//   (0x10223360) tests the job ability `id` as the bit id + 0x200. So a job ability (or pet command) id j is record
//   j + 0x200 (the game's rule); a weapon skill is a record below 0x200 (that Petit Trois's weapon skill id w is
//   record w is a lead: record w's word +0 can be compared with w in the game, ability_record_id).
// - The learned list: messages 0xAC (0x100E6120: 0xE0 bytes to game state +0x2CDE8, +0x2CF49 set) and the id list
//   0x100E6080 writes (+0x2CEC8, 0x80 bytes, +0x2CF4A set) make 0x160 bytes of bits, one per record; their accessor
//   0x100E6020 gives them only while both bytes are set; MenuPanels_Refresh (0x10223C90) walks all 0xB00
//   (MenuPanels_UpdateIndexList) and MenuPanels_TestBit (0x10223390) tests record i as bits[i >> 3] & (1 << (i & 7)).
inline int ability_learned(int i) {           // record i: 1, 0, or -1 (the lists have not come)
  uint8_t *g = game_state();
  if (!g || i < 0 || i >= 0xB00 || !g[0x2CF49] || !g[0x2CF4A]) return -1;
  return (g[0x2CDE8 + (i >> 3)] >> (i & 7)) & 1;
}
inline int job_ability_record(int id) { return id + 0x200; }                 // the game's rule (HasBitIdPlus200)
inline const uint8_t *ability_record(int i) {
  const uint8_t *t = *xikit::game<const uint8_t *>(0x1066714Cu);
  return t && i >= 0 && i < 0xB00 ? t + i * 0x30 : nullptr;
}
inline int ability_record_id(int i) { const uint8_t *r = ability_record(i); return r ? *reinterpret_cast<const uint16_t *>(r) : -1; }
inline int ability_type(int i) { const uint8_t *r = ability_record(i); return r ? r[2] : -1; }
inline int ability_timer_id(int i) { const uint8_t *r = ability_record(i); return r ? *reinterpret_cast<const uint16_t *>(r + 8) : -1; }
// The recast the ability menu shows: MenuPanels_GetSlotInfo (0x10222C90, cdecl (record, int *), ret 0: data/purges.json;
// tree/src/MenuPanels.cpp) returns MenuPanels_ComputeCount's seconds ((count + 59) / 60) and puts -1 in *charges;
// for the records of types 9, 0x0F and 0x12 it gives the charges by the jobs and levels at 0x10485640..43 (type 9 with
// job 0x11: 2 charges or 0 below level 40, 120 s; 0x0F with job 0x14: (level - 10) / 20 + 1, 240 s; 0x12 with job 9: 3,
// or 0 below 25, 90 s) and returns the seconds to the next charge, *charges the charges there are (ComputeDelta).
// -1 when the table is not there yet.
inline int ability_recast(int i, int *charges) {
  if (charges) *charges = -1;
  if (!ability_record(i)) return -1;
  uint32_t c = 0xFFFFFFFFu;
  int s = reinterpret_cast<int (__cdecl *)(int, uint32_t *)>(XI_GAME(0x10222C90u))(i, &c);
  if (charges) *charges = (int)c;
  return s;
}
// Whether the ability menu would let it be used: FUN 0x10224B70 (cdecl (record, the list's type), ret 0: data/purges.json;
// two pushes and add esp, 8 at its call 0x10224AD4 in the menu's entry callback 0x10224A80). 0 usable; else the game's
// reason: 1 no table or no player entry, 2 the recast is not ready, 4 the entry's +0x28 (TP, a lead) below the
// record's +0xC, 5 its +0x24 below the cost FUN 0x10101E50 gives, 10 not engaged (YkCommon_IsActorField170(1) false, for
// the lists whose kind is 4), 0xD the main job's level below the record's +0xF, 6..9, 0xB, 0xC statuses and states the
// code tests (not named here). The type passed is the record's own +2, as the menu's lists of one type pass it.
inline int ability_state(int i) {
  const uint8_t *r = ability_record(i); if (!r) return -1;
  return reinterpret_cast<int (__cdecl *)(int, int)>(XI_GAME(0x10224B70u))(i, r[2]);
}
// Whether the magic menu would cast spell n: FUN 0x1022CF30 (cdecl (spell), ret 0; one push and add esp, 4 at its call
// 0x1022C7B0); the menu shows message DAT_103879C8[code] when it is not 0 (0x1022DDB0 in 6AE818B4). 0 castable; 2 the
// job and level check FUN 0x101021A0 failed (or no player), 3 the entry's +0x24 (MP, a lead) below the cost
// FUN 0x10101E50 gives from the record's +10, 4 the recast is not ready (0xC for spells 0x380..0x3FF), 5 a spell 0x200..0x2DF
// not among the 20 the code lists (FUN 0x100FCD10), 6 the timer 0x106679E0 running, 7..11 statuses and states. -1 no table.
inline int spell_state(int n) {
  if (n < 0 || n >= 0x400 || !*xikit::game<void *>(0x10667A74u)) return -1;
  return reinterpret_cast<int (__cdecl *)(int)>(XI_GAME(0x1022CF30u))(n);
}
// ---- (29 Nov) the inventory, as the game's own message handlers keep it (build 6A995428; 6AE818B4 the same offsets at
// the build map's addresses, read in its code). Registered with 0x100FC3B0: 0x01F (0x100EC550) and 0x020 (0x100EC630)
// write item slot (bag b, index i) at game state +0x9868 + (b x 0x51 + i) x 0x2C: word +0 the item id, byte +2 the
// index, dword +4 the count, byte +8 the status, dword +0xC (0x020) the bazaar price, +0x10 0x18 bytes of extra data;
// 0x01E (0x100EC4F0) sets the count and status and clears the slot when the count is 0. 0x01C (0x100EC4A0) copies 18
// bytes from the message to game state +0x19891 (Windower's packet types, a lead, call them the bags' sizes). Which bag
// number is which bag is not in the code read (Windower's leads: 0 inventory, 3 temporary items).
const int kBags = 18, kBagSlots = 0x51;
inline bool item(int bag, int index, int *id, int *count) {
  uint8_t *g = game_state();
  if (!g || bag < 0 || bag >= kBags || index < 0 || index >= kBagSlots) return false;
  const uint8_t *e = g + 0x9868 + (bag * kBagSlots + index) * 0x2C;
  int c = *reinterpret_cast<const int32_t *>(e + 4), i = *reinterpret_cast<const uint16_t *>(e);
  if (id) *id = i;
  if (count) *count = c;
  return i != 0 && c > 0;
}
// (9 Dec) the slot's whole 0x2C-byte record as the handlers above write it (id word +0, index byte +2, count dword +4,
// status byte +8, bazaar dword +0xC, extra data +0x10 for 0x18 bytes), or null. Read-only: the game owns it.
inline const uint8_t *item_record(int bag, int index) {
  uint8_t *g = game_state();
  if (!g || bag < 0 || bag >= kBags || index < 0 || index >= kBagSlots) return nullptr;
  return g + 0x9868 + (bag * kBagSlots + index) * 0x2C;
}
inline int bag_size(int bag) { uint8_t *g = game_state(); return g && bag >= 0 && bag < kBags ? g[0x19891 + bag] : -1; }
// The item id in equipment slot s (equipped() and item()), 0 for none.
inline int equipped_item(int s) { int c, i, id = 0; return equipped(s, &c, &i) && item(c, i, &id, nullptr) ? id : 0; }

// ---- (29 Nov) the player's statuses
// MenuPanels_IsIdInTable10485A30 (0x1021E670, cdecl (id), ret 0: data/purges.json; tree/src/MenuPanels.cpp) looks the
// word id up in the 32 words at 0x10485A30 and returns 1 in its low byte when it is there. The ability and spell checks
// above test statuses with it (0x10224B70: 0x178, 0x2F, 0x19A, 0x19B). Which number is which status is not in the code
// read (Windower's and Petit Trois's numbers are leads: 164 chain affinity, 165 burst affinity, 470 immanence).
// (6 Dec) the same 32 words read directly, as 0x1021E670 reads them (word by word, 0x10485A30..0x10485A70): how many
// hold id (a status that stacks, as runes do, is there once a stack), and the word at i
inline int status_count(int id) { const uint16_t *w = xikit::game<uint16_t>(0x10485A30u); int n = 0; for (int i = 0; i < 32; i++) n += w[i] == (uint16_t)id; return n; }
inline int status_at(int i) { return i >= 0 && i < 32 ? xikit::game<uint16_t>(0x10485A30u)[i] : 0; }
// (9 Dec, T28.md 2) a status's end time, as the status-icon window reads it (0x10227BF0): message 0x063 type 9's copy
// (0x10099270 -> 0x10485904: 32 id words, then 32 end times at 0x10485944, in 1/60 s of the game's clock; flag byte
// 0x10485824 bit 0x10 once it came) is used for slot i only when its id word equals status_at(i). Returns true with the
// raw time T, or false ("not known": no copy yet, or the two disagree). The seconds left are the window's own
// ((int32_t)(T - vana_seconds() * 60) + 59) / 60 (0x10228080).
inline bool status_end_time(int i, uint32_t *t) {
  if (i < 0 || i >= 32 || !(*xikit::game<uint8_t>(0x10485824u) & 0x10)) return false;
  int id = status_at(i); if (id == 0 || id == 0xFFFF) return false;
  if (xikit::game<uint16_t>(0x10485904u)[i] != (uint16_t)id) return false;
  if (t) *t = xikit::game<uint32_t>(0x10485944u)[i];
  return true;
}
inline bool has_status(int id) {
  return (reinterpret_cast<uint32_t (__cdecl *)(uint32_t)>(XI_GAME(0x1021E670u))((uint32_t)id) & 0xFF) != 0;
}

// ---- (1 Dec) the party and the alliance (the analysis repository's docs/RECORD.md section 7, disassembly of 6A995428)
// The client keeps 18 slots of 0x7C bytes at 0x10663AD8: slot = party x 6 + n, party 0 yours (by your id or your party
// number), 1 and 2 the others. sub_10203C80 clears and refills them from the game state's member list; sub_10202B80
// (0x10202B80) copies a member's 0x70 bytes to the slot's +4, sets +0x7A = 1, and keeps the leaders' ids. Read in a
// slot: +0x18 the member's id (the member's +0x14), +0x1C a word, +0x38 a byte of flags (the member's +0x34: bits 0-1 its
// party number, bit 2 party leader, bit 3 alliance leader; sub_10202B80 tests 8 and 4 on it), +0x7A in use. The word
// at +0x1C is an index into ActerBuffPtr: Yk_GetActerIfValid (0x102033C0, stdcall (slot 0..17), ret 4: data/purges.json;
// read 1 Dec) returns ActerBuffPtr[word +0x1C] when +0x7A is set, the word at +0x34 is 0 and the word at +0x32 equals
// the game state's +0x3C350 (6AE818B4: +0x3C400, at 0x102049D0: an offset build translation does not cover, so
// party_record calls the game's function rather than reading it), else 0. What +0x3C350 is, is not read.
// Checked in 6AE818B4 by disassembly (1 Dec): sub_10202B80 and Yk_GetActerIfValid use the same slot offsets and the
// addresses build translation gives (0x10664C90, 0x10665548, 0x10665558, 0x1066555B).
// (2 Dec: the name, jobs, HP, MP, TP and zone are read: party_name and the rest, below.) The table is static data,
// zero until the game fills it.
const int kPartySlots = 18;
inline const uint8_t *party_slot(int i) { return (i >= 0 && i < kPartySlots) ? xikit::game<uint8_t>(0x10663AD8u) + 0x7C * i : nullptr; }
inline bool party_in_use(int i) { const uint8_t *s = party_slot(i); return s && s[0x7A] != 0; }
inline uint32_t party_id(int i) { const uint8_t *s = party_slot(i); return s ? *reinterpret_cast<const uint32_t *>(s + 0x18) : 0; }
inline int party_record_index(int i) { const uint8_t *s = party_slot(i); return s ? *reinterpret_cast<const uint16_t *>(s + 0x1C) : -1; }
inline int party_flags(int i) { const uint8_t *s = party_slot(i); return s ? s[0x38] : 0; }
inline bool party_leader(int i) { return (party_flags(i) & 4) != 0; }
inline bool alliance_leader(int i) { return (party_flags(i) & 8) != 0; }
// The member's record, as the game gives it (Yk_GetActerIfValid), or NULL. NULL also before the game made its state
// block (the function tests [0x104DFD98] first).
inline void *party_record(int i) {
  if (i < 0 || i >= kPartySlots) return nullptr;
  return reinterpret_cast<void *(__stdcall *)(int)>(XI_GAME(0x102033C0u))(i);
}
// The leaders' ids (sub_10202B80: 0x10664390 the alliance's, 0x10664394 + 4 x party each party's), the members per
// party (the byte at 0x106643A3 + party, which sub_10202B80 counts up) and the three party numbers (0x106643A0 + party;
// 0xF: not yet seen, as sub_10201FB0 sets them).
inline uint32_t alliance_leader_id() { return *xikit::game<uint32_t>(0x10664390u); }
inline uint32_t party_leader_id(int party) { return party >= 0 && party < 3 ? xikit::game<uint32_t>(0x10664394u)[party] : 0; }
inline int party_count(int party) { return party >= 0 && party < 3 ? xikit::game<int8_t>(0x106643A3u)[party] : 0; }
inline int party_number(int party) { return party >= 0 && party < 3 ? xikit::game<uint8_t>(0x106643A0u)[party] : 0xF; }

// ---- (2 Dec) the members' names, jobs, HP, MP and TP (the analysis repository's docs/RECORD.md 7a; disassembly of
// 6A995428, the same offsets checked in 6AE818B4). A slot's +4..+0x73 is the member's 0x70 bytes (sub_10202B80 copies
// them: `rep movsd` of 0x1C dwords to slot +4), so slot +k is the member's +(k - 4). The member's bytes are written by
// the incoming party messages' handlers (read only for the offsets; they stay in the security set): 0x0DD's
// (0x100EA390), 0x0DF's (0x100E9CC0), 0x0E2's (0x100EA570), 0x0C8's (0x100E9F00). What each slot field is, from the
// game's own readers of the slot (the party window, vtable 0x1033B078):
//   +0x06 the name, 16 bytes, NUL-terminated (0x0DD's handler copies at most 15 bytes from the message with 0x100DDE40
//         and ends them with 0); 0x10202C90 (stdcall (slot), ret 4) returns slot + 6 when +0x7A is set, and the window
//         draws it (0x10202789: `lea eax, [esi + 6]`, to 0x10202380)
//   +0x24 HP (dword): drawn with "%d" (0x10352FF0) at 0x1020280A, in the colour 0x102023B0 picks from +0x30
//   +0x28 MP (dword): drawn with "%d" at 0x1020279B
//   +0x2C TP (dword): drawn by 0x10202900, which colours it when it is 1000 or more (`cmp eax, 0x3E8`)
//   +0x30 HP percent (byte): 0x102023B0's colour for the HP number (tested against 0x19 and up) and the first bar
//         (0x101CB090 at 0x10202781); +0x31 (byte) the second bar (0x101CB1B0 at 0x102025A7, beside the first): its
//         being the MP percent is the messages' field order (Windower's names, a lead) -- the code shows a second bar
//   +0x6D +0x6E +0x6F +0x70 (bytes) the jobs: 0x102028A0 hands them to 0x101CA6C0 as job, level, job, level (it draws
//         the job's icon from a table when 1..0x16 and the level as two digits after it; +0x6D/+0x6E first, then
//         +0x6F/+0x70): main job and level, sub job and level (the order the window draws them)
//   +0x32 (word) the member's zone number in the numbering of the game state's +0x3C350: the window compares the two,
//         and when they differ draws "(%s)" (0x10382120) with the string 0x101CBC10(+0x32, 0) gives (0x1020268B);
//         0x0C8's and 0x0E2's handlers write it from the message, 0x100E8C53 writes the player's own from +0x3C350
// The slots are the party window's copy: Frame_Render (0x10011A00) calls 0x1015FA00 (at 0x1001293A), which calls each
// window's vtable +0x28 (0x1015FDFC, 0x1015FE05); the party window's is 0x10203C80, which clears and refills the slots
// from the member list. Whether that runs every frame (the loop's tests on the window) is not read: see RECORD.md 7a's
// probe. Not read, so not offered: the member's +0x6D (slot +0x71: the message's byte after the sub job's level), the
// slot's +0x54 name drawn instead of +6 when the word +0x50 is not 0, what a job number names.
// All read 0 (and party_name empty) for a slot not in use.
inline bool party_name(int i, char *out, size_t n) {
  if (!out || !n) return false;
  out[0] = 0;
  if (!party_in_use(i)) return false;
  const char *s = reinterpret_cast<const char *>(party_slot(i) + 6);
  size_t k = 0; for (; k + 1 < n && k < 16 && s[k]; k++) out[k] = s[k];
  out[k] = 0; return true;
}
inline uint32_t party_u32(int i, int off) { return party_in_use(i) ? *reinterpret_cast<const uint32_t *>(party_slot(i) + off) : 0; }
inline int party_u8(int i, int off) { return party_in_use(i) ? party_slot(i)[off] : 0; }
inline int party_hp(int i) { return (int)party_u32(i, 0x24); }
inline int party_mp(int i) { return (int)party_u32(i, 0x28); }
inline int party_tp(int i) { return (int)party_u32(i, 0x2C); }
// (14 Dec, XIKit TODO 6.16) the player's own TP: the slot of party 0 whose id is the player's record id (build_research/B5.md 1:
// the own member's TP, what the game's <tp> prints; the slot's +0x2C, RECORD.md 7a); -1 when the player is in no slot.
// B5.md: whether a solo player's slot is filled before a party message arrives is not known.
inline int own_tp() {
  void *me = self_record(); if (!me) return -1;
  uint32_t id = record_id(me); if (!id) return -1;
  for (int i = 0; i < 6; i++) if (party_in_use(i) && party_id(i) == id) return party_tp(i);
  return -1;
}
inline int party_hp_percent(int i) { return party_u8(i, 0x30); }
inline int party_mp_percent(int i) { return party_u8(i, 0x31); }
inline int party_main_job(int i) { return party_u8(i, 0x6D); }
inline int party_main_level(int i) { return party_u8(i, 0x6E); }
inline int party_sub_job(int i) { return party_u8(i, 0x6F); }
inline int party_sub_level(int i) { return party_u8(i, 0x70); }
inline int party_zone(int i) { return party_in_use(i) ? *reinterpret_cast<const uint16_t *>(party_slot(i) + 0x32) : 0; }

// ---- (29 Nov) message 0x028 (an action) as the game parses it
// The handler (0x1009E400, registered with 0x100FC3A0) makes a CXiSchStatus and has 0x1018CA40 (thiscall, ret 4) read
// the message with the bit reader 0x1018C570 (LSB first: bit i of a field from the i-th bit read; 0x1018CDF0 points it at
// the message + 4 and 0x1018C550 steps a byte, so the first field starts at the message's byte 5) into a 0x5B5C-byte
// record, dwords:
//   [0] where the actor is in ActerBuffPtr (0x1018C760 of [1]: the slot whose record's +0x78 is the id; 0 for none),
//   [1] the actor's id (32 bits), [6] the targets (6 bits; 0x40 at most read),
//   [5] 4 bits, [2] the category (4 bits; the handler's switch: 1..0xF), [3] 32 bits whose low word is the param (the
//   handler compares [3] & 0xFFFF with 0x6163), [4] 32 bits;
//   target t at dword 7 + 0x5B * t: +0 its ActerBuffPtr slot (as [0]), +1 its id (32), +2 its actions (4 bits; 8 at most read);
//   action k of target t at dword 10 + 0x5B * t + 0xB * k: +0 3 bits, +1 a word of 2 bits and a word of 12, +2 two words
//   of 5 bits, +3 the param (17 bits), +4 the message (10 bits), +5 31 bits, then when a flag bit is set the added
//   effect (+6: words of 6 and 4 bits, +7 its param (17), +8 low word its message (10)) and when another is set the
//   spike (+8 high word 6 bits, +9 words of 4 and 14, +0xA low word its message (10)).
// The record is the argument of fn_1018D170 (0x1018D170, thiscall (status, record), ret 4: data/purges.json), which the
// parser calls for every action message before it looks the actor up; the hotbar hooks it (released from the security
// set for this use: sdk/security_set.py). The field names (category, param, message) are Windower's (a lead); the
// widths and places are the game's reader's.
namespace action {
inline uint32_t dw(const void *rec, int i) { return static_cast<const uint32_t *>(rec)[i]; }
inline uint32_t actor_id(const void *rec) { return dw(rec, 1); }
inline int category(const void *rec) { return (int)dw(rec, 2); }
inline uint32_t param(const void *rec) { return dw(rec, 3) & 0xFFFF; }
inline int targets(const void *rec) { uint32_t n = dw(rec, 6); return n > 0x40 ? 0x40 : (int)n; }
inline uint32_t target_id(const void *rec, int t) { return dw(rec, 7 + 0x5B * t + 1); }
inline int actions(const void *rec, int t) { uint32_t n = dw(rec, 7 + 0x5B * t + 2); return n > 8 ? 8 : (int)n; }
inline uint32_t action_param(const void *rec, int t, int k) { return dw(rec, 10 + 0x5B * t + 0xB * k + 3); }
inline int message(const void *rec, int t, int k) { return (int)dw(rec, 10 + 0x5B * t + 0xB * k + 4); }
inline int added_message(const void *rec, int t, int k) { return (int)(dw(rec, 10 + 0x5B * t + 0xB * k + 8) & 0xFFFF); }
}  // namespace action
}  // namespace xistate

// Not shown by the code read so far, so not offered (each would need its own reading of the game's code first):
// - (27 Nov: the player's record, the zone and positions are read now: self_record, zone, record_position)
// - which of record_angles is the heading (the probe's question);
// - chat lines (a hook on ChatLog_AddMessage, in the manifests; not offered yet);
// - (1 Dec: the party and alliance are read: party_*, above; the inventory, recasts and the job since 28 Nov:
//   equipped, item, ability_recast, job; 2 Dec: the members' names, jobs, HP, MP and TP: party_name, party_hp, ...)

// ---- (7 Dec) the player's pet and combat skills (docs/RECORD.md 13; disassembly of 6A995428, the same code checked in
// 6AE818B4 at the addresses the build map gives)
namespace xistate {
// The pet: the record's word at +0x1FA is the index in ActerBuffPtr of that character's pet, 0 for none. The game's own
// reader is the <pet> text token: the token parser compares the word with "<pet>" (0x10357EB8, at 0x1007A2B8) and calls
// 0x101CC510 (cdecl, ret 0: data/purges.json), which passes Acter_GetActerAt10485F7A's record (self_record) to
// 0x101CC520 (cdecl (record), ret 0): `mov ax, [eax + 0x1FA]; test ax, ax; je` (none), then `and eax, 0xFFFF` (unsigned)
// and ActerBuffPtr[that] (0x101CC528..0x101CC539; 6AE818B4 0x101CDAF8, ActerBuffPtr 0x10481CA0). Writers: the handler of
// message 0x037 (0x1009D0F0, registered with 0x100FC3A0; its record is self_record, 0x1009D0F5) stores the message's
// dword +0x34 shifted right by 3, low word (0x1009D647 `shr edx, 3`, 0x1009D64A `mov [esi + 0x1FA], dx`); the handler of
// 0x00D (0x10099AE0) stores the message's word +0x3C into the record named by its word +8 (0x10099CCB), or 0 when the
// byte +0xA has 0x20 set (0x10099C50). The game indexes ActerBuffPtr with the word unchecked; record() here bounds it.
// Which kinds of pet the server puts there (avatar, wyvern, automaton, BST pet, luopan) is not in the client's code.
inline int pet_index(void *rec) { return rec ? *reinterpret_cast<const uint16_t *>(static_cast<const char *>(rec) + 0x1FA) : 0; }
inline void *pet_record() { int i = pet_index(self_record()); return i ? record(i) : nullptr; }
// (14 Dec, XIKit TODO 6.16) the pet's TP as the game's own getter gives it (0x10087610, cdecl, no arguments: the dword of the
// 0x067/0x068 sub-type 4 block, 0 unless that block's pet index is the player's pet; build_research/B5.md 2, the reader the
// game's <pettp> and the party window's pet row use). The number as the game prints it.
inline int pet_tp() { return (int)reinterpret_cast<uint32_t (__cdecl *)()>(XI_GAME(0x10087610u))(); }
// The pet's name: record_name of that record (the same choice of +0x214 / +0x7C as Entity_BuildDisplayName). "" and
// false when there is no pet. Not yet run in the game.
inline bool pet_name(char *out, size_t n) {
  if (!out || !n) return false;
  out[0] = 0;
  void *p = pet_record();
  if (!p) return false;
  record_name(p, out, n);
  return out[0] != 0;
}

// Combat skills. The handler of message 0x062 (0x10099400, registered with 0x100FC3A0 at 0x1009460B) copies 64 words
// from the message's +0x80 to 0x104856A4..0x10485723 (6AE818B4 0x10486854), word i at 0x104856A4 + 2 x i; it sets no
// flag. The game's getter 0x100A35A0 (cdecl (i, int *out), ret 0: data/purges.json; two pushes and add esp, 8 at its
// call 0x100A354B) answers false when bit 0 of 0x10485824 is clear, or when word i has bit 15 set and its low 15 bits
// 0 (`test ah, ah; jns` then `test eax, 0x7FFF; jne`), else *out = word & 0x7FFF. Bit 0 of 0x10485824 is set by the
// handler of message 0x119 (0x10099430, at 0x1009948C), not by 0x062's: so -1 means what the game's getter means, and
// whether 0x062 has come is not shown by any flag. The window drawn by 0x101484B0 (vtable 0x103349B8 +0x10) loops words
// 1..31 (0x104856A6 to 0x104856E4) and draws each with "%d" (0x10352FF0) as word & 0x7FFF, skipping a word that is
// exactly bit 15 with 0, and picks another colour when bit 15 is set (0x10148564..0x10148588); a sibling (0x101486B0,
// vtable 0x10334A00) draws words 0x20..0x2F, and 0x10148BE0 counts the shown words of 1..31, 0x20..0x2F and 0x30..0x3E
// separately to enable three entries: the skill menu's combat, magic and craft lists (what the lists are called is drawn
// from the game's resources, not in the DLL). Which word is which skill: the label beside each row is a resource image
// (0x101485B5, from offset 0x344 + 4 x (i - 1) of a table), so no name is in the DLL's code or strings. That word i is
// Windower's skill id i (1 Hand-to-Hand .. 12 Staff, 25 Archery, 26 Marksmanship) is a LEAD: Ashita's combatskills_t
// (plugins/sdk/ffxi/player.h, words in the same order from index 0) and its SkillType enum say so, not the game's code.
// combat_skill(id): the skill value for word id (1..31, the combat list), or -1 (an id outside 1..31, or the getter's no).
inline int combat_skill_word(int id) { return id >= 0 && id < 64 ? xikit::game<uint16_t>(0x104856A4u)[id] : -1; }
inline int combat_skill(int id) {
  if (id < 1 || id > 31 || !(*xikit::game<uint8_t>(0x10485824u) & 1)) return -1;
  int w = combat_skill_word(id);
  if ((w & 0x8000) && !(w & 0x7FFF)) return -1;
  return w & 0x7FFF;
}
// Bit 15: the window draws the number in another colour. Ashita names it "capped" (a lead; the code shows only the colour).
inline bool combat_skill_bit15(int id) { int w = combat_skill_word(id); return w >= 0 && (w & 0x8000); }
}  // namespace xistate

// ---- (8 Dec) experience, limit points, merits, capacity points and job points (docs/RECORD.md 14; disassembly of
// 6A995428, every address below found again in 6AE818B4 by its instruction; both numbers are given, the first is the
// one these readers use through XI_GAME). The message handlers that write these (0x100994A0 for 0x061, 0x10099270 for
// 0x063) are in the security set and stay there: a mod reads only the tables the game's own windows read.
namespace xistate {
// Experience. The handler of message 0x061 (0x100994A0, same address in both builds) stores the message's word +0x10 at
// 0x10485644 (6AE818B4 0x104867F4: `mov word [0x104867f4], ax` at 0x100994DD) and word +0x12 at 0x10485646 (0x104867F6,
// at 0x100994E7). The game's reader is the EXP window's draw, 0x101476B0 (6AE818B4 0x10148B80): it draws the first
// word (as `[0x10485644] & 0xFFFF`, 0x101478CA / 0x10148D9A) and the second (0x10147938 / 0x10148E08) and takes
// first / second as the gauge (fdivp at 0x10147993). Both are unsigned 16-bit. The second is therefore the total for the
// level and "to next level" is second - first (arithmetic, not a read of the game's code).
// False ("not known yet") while the second word is 0: the block is the image's zeroed data until 0x061 has come; no
// flag shows that it has, so a level whose total really is 0 cannot be told from "not arrived" (none is expected).
inline bool exp_points(int *now, int *needed) {
  int n = xikit::game<uint16_t>(0x10485644u)[0], d = xikit::game<uint16_t>(0x10485644u)[1];
  if (!d) return false;
  if (now) *now = n;
  if (needed) *needed = d;
  return true;
}
// Limit points and merits. The getter 0x100991D0 (the same in 6AE818B4; no arguments, not in the security set) is
// `mov al,[0x10485824]; and al,2; neg al; sbb eax,eax; and eax,0x10485826`: the block m = 0x10485826 (6AE818B4
// 0x104869D6), or NULL until bit 1 of the flag byte 0x10485824 (0x104869D4) is set, which message 0x063 type 2 does
// (handler case at 0x10099290, which also copies its dwords +8 and +0xC to m and m+4). The window code 0x10149F20
// (6AE818B4 0x1014B390, same instructions) reads from that block: the word m+0 as the limit points, drawn with "%d/%d"
// (0x10357FBC) and the constant 10000 (`push 0x2710`); the word m+2 & 0x7F as the merit points held and the byte m+4 as
// their maximum, drawn with "%d/%d P" (0x103719EC); it draws the held count in another colour when held >= maximum.
// False ("not known yet") while the getter says NULL. Unknown: m+2's other bits, m+5..m+7 (docs/RECORD.md 14).
inline bool limit_points(int *lp, int *merits, int *merit_max) {
  if (!(*xikit::game<uint8_t>(0x10485824u) & 2)) return false;
  const uint8_t *m = xikit::game<uint8_t>(0x10485826u);
  if (lp) *lp = *reinterpret_cast<const uint16_t *>(m);
  if (merits) *merits = *reinterpret_cast<const uint16_t *>(m + 2) & 0x7F;
  if (merit_max) *merit_max = m[4];
  return true;
}
// (15 Dec, RECORD.md 14) Bit 14 of the merit word m+2 (the byte 0x10485829, bit 0x40). Its only readers in the game's
// code pick a colour: 0x802060A0 when set, else 0x80808080, at 0x101476CE (the EXP window 0x101476B0, its numbers) and
// 0x101448C5 / 0x10147146 (two message lines, table 0xA id 0x59); none branches around a draw. What it means in play
// is not known (a lead: limit points earned instead of EXP). So this is "the game highlights its EXP numbers", only.
// False also when the block has not come (as limit_points).
inline bool merit_highlight(bool *known = nullptr) {
  bool k = (*xikit::game<uint8_t>(0x10485824u) & 2) != 0;
  if (known) *known = k;
  return k && (*xikit::game<uint8_t>(0x10485829u) & 0x40) != 0;
}
constexpr uint32_t kMeritHighlightColour = 0x802060A0u;      // the game's colour for it (push at 0x101476CE's branch)
// Capacity points and job points, one entry a job. The getter 0x100991F0 (Acter_GetTable10485830IfBit2, the same in
// 6AE818B4) gives t = 0x10485830 (6AE818B4 0x104869E0), NULL until bit 2 of 0x10485824 is set (message 0x063 type 5
// copies 0x25 dwords there). The window code 0x1014A040 (6AE818B4 0x1014B4B0) with the job number j (the menu's selected
// entry, 1..0x1F checked) reads the words: `[t + 6j + 4]` as capacity points, drawn with "%d/%d" and 30000
// (`push 0x7530`); `[t + 6j + 6]` as the job points held, drawn with "%d/%d P" and 500 (`push 0x1F4`), another colour at
// 500 or more; the word [t + 6j + 8] is the job points spent (0x1014ABD0 draws it with "%d"). The job numbers are the
// game's table's (job_name). False ("not known yet") while the getter says NULL, or for j outside 1..22 (the table's
// numbers, job_name; the 0x25 dwords hold up to j = 23).
inline bool job_points(int j, int *cp, int *jp, int *spent) {
  if (j < 1 || j > 22 || !(*xikit::game<uint8_t>(0x10485824u) & 4)) return false;
  const uint16_t *w = xikit::game<uint16_t>(0x10485830u) + 3 * j;       // word (6j bytes) of job j
  if (cp) *cp = w[2];
  if (jp) *jp = w[3];
  if (spent) *spent = w[4];
  return true;
}
}  // namespace xistate
