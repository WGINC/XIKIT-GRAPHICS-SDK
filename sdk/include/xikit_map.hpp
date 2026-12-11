// xikit_map.hpp -- the game's maps, zone names, the player's heading and the game's own icons, for a mod's minimap,
// compass or clock (docs/WORLD_TIME_MAP.md 3, 5; build 6A995428; XI_GAME translates). Header only; include it after
// xikit_sdk.hpp and xikit_state.hpp. Each call's stack pop is data/purges.json's. Read from the disassembly; not yet
// run in the game. Call on the render thread, as the game does.
#pragma once
#include "xikit_sdk.hpp"   // (no standard headers: the tree's and the standard library's do not mix in a mod)

namespace ximap {

// ---- zone names: the table at 0x10364D80, 12 bytes a zone {full name, (a word not read), short name}, indexed by the
// zone number 1..299, as 0x10107340 reads it (its range check 0x1010734D; row 100 is West Ronfaure, row 230 Southern
// San d'Oria). nullptr outside that range or where the row is empty.
inline const char *zone_name(int zone, bool full = true) {
  if (zone < 1 || zone > 299) return nullptr;
  const char *const *row = reinterpret_cast<const char *const *>(XI_GAME(0x10364D80u + 12u * (unsigned)zone));
  return full ? row[0] : row[2];
}

// ---- the map table: 0x103821F0, 14-byte entries ending in one whose zone is 0 (at 0x10384F46, 829 entries).
#pragma pack(push, 1)
// +0 zone, +2 sub-map, +3 and +4 flags (+4: the file kind in its low nibble, the map id kind in its high one), +5 the
// scale (signed), +6 the map id (signed), +8 the file word, +0xA and +0xC the offsets
struct Entry { uint16_t zone; uint8_t sub, f3, kind; int8_t scale; int8_t map_id; uint8_t b7; int16_t file; int16_t off_x, off_y; };
#pragma pack(pop)
static_assert(sizeof(Entry) == 14, "a map entry is 14 bytes");
inline const Entry *entries() { return reinterpret_cast<const Entry *>(XI_GAME(0x103821F0u)); }
// the entry of a zone and sub-map, as Yk_FindEntryIndex finds one; -1 none
inline int find(int zone, int sub) {
  const Entry *e = entries();
  for (int i = 0; i < 1024 && e[i].zone; i++) if (e[i].zone == zone && e[i].sub == sub) return i;
  return -1;
}
// Whether the player holds this map, as the map window asks: 0x101F7480 gives the id (0x180 + byte +6 by the high
// nibble of +4: 0x180, 0x73F, 0x8FD; 0x180 "no map"; byte +6 negative: 0x17F), 0x10097E80 tests bit id of the array at
// 0x1047FEB8 (words below 0x80: 0x10097E50).
inline bool owned(int i) {
  const uint8_t *b = reinterpret_cast<const uint8_t *>(&entries()[i]);
  int8_t six = (int8_t)b[6];
  if (six < 0) return false;
  int hi = b[4] & 0xF0, id = hi == 0 ? 0x180 + six : hi == 0x10 ? 0x73F + six : hi == 0x20 ? 0x8FD + six : 0x180;
  if (id == 0x180) return false;
  int w = id >> 5; if (w < 0 || w >= 0x80) return false;
  return (*xikit::game<uint32_t>(0x1047FEB8u + 4u * (unsigned)w) & (1u << (id & 31))) != 0;
}
// The map's file number: 0x101F85F0, the word +8 plus 0x14C0, 0xD02F or 0xD417 by the low nibble of +4, else 0x1592.
inline int file(int i) {
  const uint8_t *b = reinterpret_cast<const uint8_t *>(&entries()[i]);
  int16_t w = *reinterpret_cast<const int16_t *>(b + 8);
  switch (b[4] & 0xF) { case 0: return w + 0x14C0; case 1: return w + 0xD02F; case 2: return w + 0xD417; default: return 0x1592; }
}
// World to the map's units: 0x101F7570 (s = |scale| / 2560, px = trunc(x s 512 + 0.5), py = -trunc(z s 512 + 0.5);
// _ftol truncates) less the entry's offsets +0xA, +0xC (0x101F74F0). y grows down, as the screen's. That these units
// are the map image's own (0..512 across) is inferred from the grid ('A' + (v - 16) / 32), not shown.
inline void to_map(int i, float x, float z, float *mx, float *my) {
  const uint8_t *b = reinterpret_cast<const uint8_t *>(&entries()[i]);
  int sc = (int8_t)b[5]; float s = (float)(sc < 0 ? -sc : sc) / 2560.0f;
  int px = (int)(x * s * 512.0f + 0.5f), py = -(int)(z * s * 512.0f + 0.5f);
  *mx = (float)(px - *reinterpret_cast<const int16_t *>(b + 0xA)); *my = (float)(py - *reinterpret_cast<const int16_t *>(b + 0xC));
}
// The map grid the game shows, "F-7": 'A' + (v - 16) / 32 and (v - 16) / 32 + 1 (0x101FAA1C..0x101FAA62).
inline void grid(float mx, float my, char *out, int n) {
  int c = ((int)mx - 16) / 32, r = ((int)my - 16) / 32 + 1, k = 0;
  if (n < 8) { if (n > 0) out[0] = 0; return; }
  if (c < 0 || c > 25 || r < 1 || r > 99) { out[0] = '?'; out[1] = '-'; out[2] = '?'; out[3] = 0; return; }
  out[k++] = (char)('A' + c); out[k++] = '-'; if (r >= 10) out[k++] = (char)('0' + r / 10); out[k++] = (char)('0' + r % 10); out[k] = 0;
}
// The sub-map (floor) under a point: 0x101811D0, thiscall on [0x10631F24] (x, y, z), ret 0xC: a collision query that
// returns 0 on a miss, else 0..31. The game asks it from its clock's grid text. Its cost is not measured: ask it rarely.
inline int sub_map(float x, float y, float z) {
  void *zm = *xikit::game<void *>(0x10631F24u);
  if (!zm) return 0;
  typedef int(__thiscall *F)(void *, float, float, float);
  return reinterpret_cast<F>(XI_GAME(0x101811D0u))(zm, x, y, z);
}

// ---- the map's image: 0x101CC620 (cdecl: file number, &handle) loads the file at once and returns its shape set (or
// 0), as the map window does (0x101F8467). Only a number from the table above: an unknown number ends the game
// (FileMng_ResolveOrExit, RECORD.md 10a). Its image is element 0 of the set (SetupMapImage 0x101FB1B0: **set).
// Released as the window does (0x101FA5F9..0x101FA617): 0x10071EC0 thiscall on [handle], then 0x10071050 on &handle.
struct Image { void *set = nullptr, *handle = nullptr; int file = -1; };
inline bool load(Image &im, int file) {
  typedef void *(__cdecl *L)(int, void **);
  im.handle = nullptr; im.set = reinterpret_cast<L>(XI_GAME(0x101CC620u))(file, &im.handle); im.file = im.set ? file : -1;
  return im.set != nullptr;
}
inline void release(Image &im) {
  if (im.handle) {
    typedef void(__thiscall *R)(void *);
    reinterpret_cast<R>(XI_GAME(0x10071EC0u))(im.handle);
    reinterpret_cast<R>(XI_GAME(0x10071050u))(&im.handle);
  }
  im = Image();
}
// an element of a shape set: (*set)[id]
inline void *element(void *set, int id) { return set ? reinterpret_cast<void **>(*reinterpret_cast<void **>(set))[id] : nullptr; }
// an element's rectangle: shorts +0x20, +0x22 (x0, x1), +0x24, +0x26 (y0, y1)
inline void element_rect(void *e, int *x0, int *y0, int *x1, int *y1) {
  const int16_t *r = reinterpret_cast<const int16_t *>(static_cast<char *>(e) + 0x20);
  *x0 = r[0]; *x1 = r[1]; *y0 = r[2]; *y1 = r[3];
}
// Draw an element scaled: 0x1011FC80, thiscall (x, y, float sx, float sy, colour, centre, blend, cells to skip), ret 0x20.
inline void draw(void *e, int x, int y, float sx, float sy, uint32_t colour = 0x80808080u) {
  if (!e) return;
  typedef void(__thiscall *D)(void *, int, int, float, float, uint32_t, int, int, int);
  reinterpret_cast<D>(XI_GAME(0x1011FC80u))(e, x, y, sx, sy, colour, 0, 0, 0);
}

// ---- the game's common icon sets: YkCommon_GetIndexed (0x101C8C30, n < 18) is [0x10662E50 + 4n]. Set 4 holds the
// weekday icons, set 0xE the weather's (MenuPanels_DrawGameTime 0x102201F0; the tables 0x10385EE8, 0x10385EF8).
inline void *common_set(int n) { return n >= 0 && n < 18 ? *xikit::game<void *>(0x10662E50u + 4u * (unsigned)n) : nullptr; }
inline void *weekday_icon(int w) { static const int k[8] = { 106, 109, 111, 108, 107, 110, 112, 113 }; return w >= 0 && w < 8 ? element(common_set(4), k[w]) : nullptr; }
inline void *weather_icon(int id) { static const int k[8] = { 0, 5, 3, 2, 1, 4, 6, 7 }; return id >= 4 && id < 20 ? element(common_set(0xE), k[(id - 4) / 2]) : nullptr; }
// Draw an icon at 1:1: 0x1011FB60, thiscall (x, y, colour, 0, cells to skip), ret 0x14 (as DrawGameTime calls it).
inline void icon(void *e, int x, int y, uint32_t colour = 0x80808080u) {
  if (!e) return;
  typedef void(__thiscall *D)(void *, int, int, uint32_t, int, int);
  reinterpret_cast<D>(XI_GAME(0x1011FB60u))(e, x, y, colour, 0, 0);
}

// ---- the player's heading: the actor's virtual +0x1C0 returns actor + 0x61C (0x100A4750), whose +4 the map window
// gives its player marker as the angle (0x101F8EC2..0x101F8EE1), drawn through Mat4_PostRotateZ (radians). Which
// world direction is 0 is not known from the code: a mod calibrates it (vanadiel's /vana calibrate).
inline float heading(void *actor) { return actor ? *reinterpret_cast<float *>(static_cast<char *>(actor) + 0x620) : 0.0f; }

}  // namespace ximap
