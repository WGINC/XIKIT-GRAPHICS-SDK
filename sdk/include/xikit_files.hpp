// xikit_files.hpp -- (2 Dec) the game's file numbers: the file manager's number-to-path tables, numbers of a mod's own,
// the cache of loaded files (find one, drop one no one uses), and which requests for a file are a character's.
// Header only; include it after xikit_sdk.hpp. Render thread only, except where a function says otherwise.
//
// Read 2 Dec by disassembly (capstone) of build 6A995428, each function also read in the owner's build 6AE818B4 at the
// address build translation gives (XI_GAME); the analysis repository's docs/RECORD.md section 10 has the reading.
// Below 0x100E4520 the two builds' code is at the same addresses (kit/xikit/builds/6AE818B4.json, range offset 0).
//
// Not offered, because the code read does not show it: which file is a motion and which a mesh (a file's content is the
// DAT's, not the code's); whether a model made for one race's skeleton loads on another's (Prishe
// PER_CHARACTER_LOOKS.md N5: a probe); what uses the counter of present files (0x101C2700) that numbers of one's own
// join (section "numbers of a mod's own").
#pragma once
#include <string.h>
#include "xikit_sdk.hpp"

namespace xifiles {

// ---- the file manager's tables
// g_pFileMng ([0x10662DCC]; 6AE818B4 [0x10663F84]: the operand at 0x100731F5 in both) is the public file manager; its
// methods load [this + 4] and jump into the implementation (FileMng_ResolveOrExit 0x101C4AF0, and the thunks
// 0x101C4BC0, 0x101C4A10, 0x101C4AD0, 0x101C46D0 that ResourceLoadTask_Step 0x10072A70 calls). The implementation's
// _getFileName (0x101C3A90, thiscall (impl, int number, char *out), ret 8: the number is read at [esp + 0x134] and out at
// [esp + 0x138] after its 0x130 bytes of frame (0x101C3AB0, 0x101C3CD3); 6AE818B4 0x101C5060, the same
// instructions) switches on [impl + 4] (the constructor 0x101BE790 stores 0, 1 or 2 there from its argument):
//   1: number < [impl + 0xC8] (a signed compare, jl), else -1; byte b = [impl + 0xBC][number], word w =
//      [impl + 0xC4][number]; b 0: -1 (no file); b 1: "/ROM/%d/%d.DAT" (w >> 7, w & 0x7F); else "/ROM%d/%d/%d.DAT"
//      (b, w >> 7, w & 0x7F) -- the strings at 0x1037CD00 and 0x1037CCEC;
//   2: "\CDROM\%d\%d.DAT" (w / 30, w % 30); 0: a table at +0x80 (not read further).
// It copies the path to out and returns 1. (Prishe PER_CHARACTER_LOOKS.md called the ROM case "mode 2"; the value at
// +4 for it is 1: `sub eax, 0 / je` mode 0, `dec / je` mode 1 -> the ROM branch at 0x101C3B02.)
// The loader 0x101C3400 fills them: +0xCC the size of FTABLE.DAT rounded up to even, +0xC4 that many bytes from
// 0x101907A0 (Allocator_Generic 0x10311BBB, zeroed), +0xC8 = +0xCC / 2 the count; +0xC0 the size of VTABLE.DAT and
// +0xBC that many bytes (when there is no VTABLE.DAT, +0xC0 = the count and every byte 1). The destructor 0x101BE870
// frees +0xBC and +0xC4 with operator_delete (0x101907D0 jumps to 0x10311BB0).
inline void *manager() { return *xikit::game<void *>(0x10662DCCu); }
inline uint8_t *impl() { void *m = manager(); return m ? *reinterpret_cast<uint8_t **>(static_cast<char *>(m) + 4) : nullptr; }
inline int mode() { uint8_t *i = impl(); return i ? *reinterpret_cast<int *>(i + 4) : -1; }
inline int count() { uint8_t *i = impl(); return i ? *reinterpret_cast<int *>(i + 0xC8) : 0; }
// the ROM case's tables are in place (the only case numbers of one's own are made for)
inline bool ready() { uint8_t *i = impl(); return i && mode() == 1 && count() > 0 && *reinterpret_cast<uint8_t **>(i + 0xBC) && *reinterpret_cast<uint16_t **>(i + 0xC4); }
inline int rom_byte(int n) { uint8_t *i = impl(); return (i && n >= 0 && n < count()) ? (*reinterpret_cast<uint8_t **>(i + 0xBC))[n] : -1; }
inline int table_word(int n) { uint8_t *i = impl(); return (i && n >= 0 && n < count()) ? (*reinterpret_cast<uint16_t **>(i + 0xC4))[n] : -1; }
// the game's own path for a number (its _getFileName): out gets "/ROM2/12/34.DAT" or the like; false when the game
// returns -1 (past the count, or no file). out holds at least 260 bytes (the function's own buffer is 0x124 - 0x30).
inline bool path_of(int n, char *out) {
  out[0] = 0; uint8_t *i = impl(); if (!i) return false;
  typedef int (__thiscall *Fn)(void *, int, char *);
  return reinterpret_cast<Fn>(XI_GAME(0x101C3A90u))(i, n, out) == 1;
}
// A ROM folder byte no number of the table uses (2..255, from `from` down), or -1. A byte b >= 2 names "/ROM<b>/".
inline int unused_rom_byte(int from = 240) {
  if (!ready()) return -1;
  bool used[256] = {}; const uint8_t *b = *reinterpret_cast<uint8_t **>(impl() + 0xBC); int n = count();
  for (int k = 0; k < n; k++) used[b[k]] = true;
  for (int r = from; r >= 2; r--) if (!used[r]) return r;
  return -1;
}

// ---- numbers of a mod's own (Prishe PER_CHARACTER_LOOKS.md E1, E2)
// add(k, rom, first_index) appends k numbers past the count: number count + j gets byte `rom` and word first_index + j,
// so _getFileName gives it "/ROM<rom>/<(first_index + j) >> 7>/<(first_index + j) & 0x7F>.DAT". Returns the first new
// number, or -1 (tables not ready, rom outside 2..255, the game's allocator gave nothing).
// How: two new arrays from the game's own allocator (Allocator_Generic, cdecl (size): 0x101907A0 calls it so), the old
// contents copied, the new entries written; then the pointers +0xBC and +0xC4 are stored, then the sizes +0xC0 and
// +0xCC, and the count +0xC8 last. Why that is safe:
// - _getFileName reads the count first, then the pointers (0x101C3B09, 0x101C3B22): a reader on another thread (the
//   file worker) that sees the new count sees the new pointers (x86 keeps stores in order and loads in order), and one
//   that sees the old count only reads indices both arrays hold the same.
// - The old arrays are never freed (a reader may still hold them): about 3 bytes per number per call, kept.
// - The destructor frees the new arrays with operator_delete, the allocator's own pair, as it frees the loader's.
// - Who else reads the three fields (RECORD.md 6c, 27 Nov): the loaders, the clear and free functions, and the counter
//   0x101C2700 of numbers with a file from N on: the new numbers right after the last game number join that run for
//   it; what uses that count is not read (not known).
// - If the game loads its tables again (the loader allocates new arrays and sets the count), the numbers are gone:
//   check still_ours() before each use and add again.
inline int add(int k, int rom, int first_index) {
  if (!ready() || k <= 0 || rom < 2 || rom > 255 || first_index < 0 || first_index + k > 0xFFFF) return -1;
  uint8_t *i = impl();
  int n = count(), nb = *reinterpret_cast<int *>(i + 0xC0), m = n + k, bsize = nb > m ? nb : m;
  typedef void *(__cdecl *Alloc)(uint32_t);
  Alloc alloc = reinterpret_cast<Alloc>(XI_GAME(0x10311BBBu));
  uint8_t *b = static_cast<uint8_t *>(alloc((uint32_t)bsize)); if (!b) return -1;
  uint16_t *w = static_cast<uint16_t *>(alloc((uint32_t)(2 * m)));
  if (!w) return -1;                                   // (b is kept: the game's free would need the game's operator_delete)
  if (nb < 0) nb = 0;
  memcpy(b, *reinterpret_cast<uint8_t **>(i + 0xBC), nb);    // (VTABLE.DAT's bytes; past the count they are overwritten below)
  if (nb < m) memset(b + nb, 0, m - nb);
  memcpy(w, *reinterpret_cast<uint16_t **>(i + 0xC4), 2 * n);
  for (int j = 0; j < k; j++) { b[n + j] = (uint8_t)rom; w[n + j] = (uint16_t)(first_index + j); }
  volatile uint8_t *vi = i;
  __atomic_store_n(reinterpret_cast<uint8_t **>(const_cast<uint8_t *>(vi) + 0xBC), b, __ATOMIC_SEQ_CST);
  __atomic_store_n(reinterpret_cast<uint16_t **>(const_cast<uint8_t *>(vi) + 0xC4), w, __ATOMIC_SEQ_CST);
  if (nb < m) __atomic_store_n(reinterpret_cast<int *>(const_cast<uint8_t *>(vi) + 0xC0), m, __ATOMIC_SEQ_CST);
  __atomic_store_n(reinterpret_cast<int *>(const_cast<uint8_t *>(vi) + 0xCC), 2 * m, __ATOMIC_SEQ_CST);
  __atomic_store_n(reinterpret_cast<int *>(const_cast<uint8_t *>(vi) + 0xC8), m, __ATOMIC_SEQ_CST);
  return n;
}
// number `first` .. first + k - 1 still have the byte and words add() gave them
inline bool still_ours(int first, int k, int rom, int first_index) {
  if (first < 0 || first + k > count()) return false;
  for (int j = 0; j < k; j++) if (rom_byte(first + j) != rom || table_word(first + j) != first_index + j) return false;
  return true;
}
}  // namespace xifiles

namespace xires {
// ---- the cache of loaded files (RECORD.md 6d, and 2 Dec)
// The list's head is at 0x1047CF84 (6AE818B4 0x1047E134). 0x10074220 (stdcall (void **out, int number), ret 8: read
// 2 Dec, data/purges.json 8) walks it as CMoResource::FindOrCreateTask (0x100730E0) does: an entry is top-level when
// CMoResource_GetParent (0x10072270) gives itself; for the top-level entry whose +0x34 is the number it stores the
// entry's +0x14 (a handle: [handle] is the entry) in *out, else 0. It loads nothing and changes nothing.
inline void *find(int number) {
  void *h = nullptr;
  reinterpret_cast<void (__stdcall *)(void **, int)>(XI_GAME(0x10074220u))(&h, number);
  return h;
}
inline void *entry(void *handle) { return handle ? *static_cast<void **>(handle) : nullptr; }
// The entry's word +0x18: the low 15 bits a use count (CMoResource_AddRefChain 0x10071E90 adds, ReleaseChain
// 0x10071EC0 takes one away along the chain of parents, and clears bit 15 when a top-level entry's count reaches 0:
// `and word [esi + 0x18], 0x7FFF` at 0x10071F40); bit 15 (bit 0x80 of +0x19) is set by FindOrCreateTask on every hit
// (0x1007316D). So bit 15 means "asked for again since its count was last 0".
inline int use_word(void *handle) { void *e = entry(handle); return e ? *reinterpret_cast<uint16_t *>(static_cast<char *>(e) + 0x18) : -1; }

// Drop a cached file so that the next request reads it again (Prishe V6), exactly when the game's own evictor would:
// MeshResourceMng_Evict (0x100740C0) takes the first entry whose top-level entry's whole word +0x18 is 0 (`cmp word
// [ecx + 0x18], 0` at 0x100740E2) and passes its handle to MoRes_FreeIfUnreferenced (0x10073B20, stdcall (handle),
// ret 4; in the kit's manifest), which destroys the entry's children and the entry (CMoResource_Destroy 0x100721F0).
// release() does the same for one number: found, word 0, then that call. Anything else is refused and said why:
enum Release { not_cached = 0, released = 1, in_use = 2, asked_again = 3, still_there = 4 };
inline int release(int number) {
  void *h = find(number); if (!h) return not_cached;
  int w = use_word(h);
  if (w & 0x7FFF) return in_use;                       // users hold it: freeing would leave them freed memory
  if (w & 0x8000) return asked_again;                  // the evictor leaves these too (its test is the whole word)
  reinterpret_cast<void (__stdcall *)(void *)>(XI_GAME(0x10073B20u))(h);
  return find(number) ? still_there : released;
}
inline const char *release_text(int r) {
  return r == not_cached ? "not in the cache (the next request reads it)" : r == released ? "dropped from the cache (the next request reads it again)"
       : r == in_use ? "in use (a character or effect holds it): read again once its users are gone" : r == asked_again
       ? "asked for again since its users were last gone: the game's own evictor leaves such a file, so this does too" : "still listed after the game's free";
}
}  // namespace xires

namespace xiparts {
// ---- which file requests are a character's (Prishe PER_CHARACTER_LOOKS.md E3, ROADMAP M7)
// CXiSkeletonActor::LoadSkeletonSync (0x100D2F60): when the actor's virtual +0x354 is false it switches on the
// record's kind (+0xEE); kinds 0 and 1, and 6 with a race, run one loop over slots 0..8: CXiActor::GetModelPartWord
// (0x10084480) called at 0x100D3C1C (returns to 0x100D3C21), the slot's file number from the per-race table, and
// CMoResource::FindOrCreateTask called at 0x100D3E18 (returns to 0x100D3E1D) with it. Between the two calls only
// nullsub_12 (the error report) is called; the word stays in a register and goes to AddPartAndMarkSlot (0x100D0B50)
// or to the wait task's +0x18, and the number to the wait task's +0x1C, which its callback 0x100D0E80 does not read
// (it reads +0x00, +0x04, +0x10, +0x14, +0x18). So a different number given to FindOrCreateTask at that site loads a
// different file for that slot of that actor, while everything else the game keeps is the slot's word.
// The owner's run of 26 Nov logged every part request of the player from caller +0xD3E1D: this site.
// Kind 8 has its own loop (0x100D399F / 0x100D3B16), and the +0x354 branch another (0x100D3092 / 0x100D3209): not
// offered (no player was seen there).
inline bool slot_word_site(void *ret) { return ret == reinterpret_cast<void *>(XI_GAME(0x100D3C21u)); }
inline bool slot_file_site(void *ret) { return ret == reinterpret_cast<void *>(XI_GAME(0x100D3E1Du)); }

// CXiSkeletonActor::RunPendingPartStep (0x100D1070, thiscall (actor), ret 0; in the kit's manifest): for kinds 0, 1
// and 6, once all nine slots are attached (+0x8B0 & 0x1FF), runs the step +0x8A4 names and clears it: 1
// CXiActor::RequestModelParts (0x100D14C0), 2 0x100D16C0 or 0x100D1970 (by +0x8B5, which LoadSkeletonSync sets from
// the main-hand word, slot 7, against ten ranges), 3 0x100D1C80, 4 0x100D2460, 5 0x100D1F70. Each asks
// FindOrCreateTask for files numbered from the race's skeleton number (c_resourceIdByModelByte[race], the same table
// LoadSkeletonSync takes the skeleton from) plus bytes of the actor (+0x87B, +0x87D, +0x881, +0x88A) or from tables
// per race (0x1035D754.. 0x1035D7D8), and keeps each on the actor's list at +0x7E4 (CXiSkeletonActor::AddListEntry
// 0x100D4410, with the number). These are the actor's further files beyond its nine parts: the files a character's
// motions can come from. Which of them hold motions is the files' content, not the code's (the probe, RECORD.md 10).
// The sites (return addresses) of those calls, read 2 Dec:
inline bool step_file_site(void *ret) {
  static const uint32_t s[] = { 0x100D1521u, 0x100D15E7u, 0x100D1721u, 0x100D17E7u, 0x100D18AEu, 0x100D19CAu, 0x100D1A98u,
                                0x100D1B72u, 0x100D1D11u, 0x100D1DC7u, 0x100D1E7Fu, 0x100D1FC9u, 0x100D2081u, 0x100D2485u,
                                0x100D254Bu, 0x100D28ADu, 0x100D297Eu };
  for (uint32_t a : s) if (ret == reinterpret_cast<void *>(XI_GAME(a))) return true;
  return false;
}
// any FindOrCreateTask site inside LoadSkeletonSync (its 13 calls of it, 0x100D2FED .. 0x100D4015, by return address; the 14th file request there, 0x100D38A2, goes to the synchronous 0x100731B0)
inline bool skeleton_load_site(void *ret) {
  static const uint32_t s[] = { 0x100D2FF2u, 0x100D320Eu, 0x100D331Eu, 0x100D33F7u, 0x100D34D5u, 0x100D35C6u, 0x100D36E6u,
                                0x100D37CAu, 0x100D3921u, 0x100D3B1Bu, 0x100D3E1Du, 0x100D3F3Eu, 0x100D401Au };
  for (uint32_t a : s) if (ret == reinterpret_cast<void *>(XI_GAME(a))) return true;
  return false;
}
}  // namespace xiparts
