// gear_tint.cpp -- (15 Dec, Prishe TODO 4.21 "tint per part"; XIKit docs/build_research/B10a.md 4) a colour per gear
// slot on the player's model (or every actor's): the face, head, body, hands, legs, feet, main, sub, ranged.
// Build: sdk/build_mod.sh gear_tint.dll sdk/examples/gear_tint.cpp
//
// What the game does (B10a.md 4, read 15 Dec from the gate-passed tree and the analysed DLL's disassembly):
//   - every part (mesh) of an actor's model is drawn by the part's virtual +0x1C, CYyModelDt::PrepareRenderStateV2Entry
//     0x1002A000 (thiscall on the part, ret 0x18: it derefs the handle at part+8 and calls SkinAndDrawV2 0x1002DC10;
//     the part vtable 0x1032A72C holds it at +0x1C, read in the DLL 15 Dec);
//   - SkinAndDrawV2 sets each material's TEXTUREFACTOR from g_modelColor 0x104574AC x the material's colour >> 7
//     (CYyModelDt.cpp:778-780), so a change of g_modelColor around one part's draw colours that part only;
//   - which slot a part is: CXiSkeletonActor::AddPartAndMarkSlot 0x100D0B50 (thiscall on the actor, ret 0x10:
//     resource, slot word, load id, flag; slot = (slot word >> 12) & 0xF, CXiSkeletonActor.cpp:4424) calls
//     AddResourceParts, which calls CYyModelBase::AddPartFromResource 0x10029F70 (thiscall on the model base, ret 4)
//     for each part; that returns the new part. So a part made during AddPartAndMarkSlot belongs to that slot;
//   - nothing frees a single part on a gear change: the whole actor goes (RECORD.md 6a), and with it its model bases:
//     CYyModelBase::Destructor 0x10029DD0 frees a base's part list (+0x20). The mod forgets a base's parts there.
// Not known (B10a.md 4): that the actor's deletion reaches 0x10029DD0 for its bases was not followed instruction by
// instruction (if not, a part's address reused later could take an old slot's colour until its own slot is noted);
// what the other caller of 0x10029F70 (0x100CF210) adds (such parts have no slot and are left alone).
// The colour is multiplied in: each channel x setting / 255 (255 leaves it), alpha kept: the actor's own fading and
// see-through still work. Tested offline (kit/xikit/test, mode ctmod): the hooks in, the slot bookkeeping and the
// colour sum through the mod's test exports. Not run in the game.
#include "xikit_sdk.hpp"
#include "xikit_state.hpp"
XIKIT_MOD_GLOBALS
XIKIT_MOD_INFO("gear_tint", "1", 4, "a colour per gear slot on the player's model (face, head, body, hands, legs, feet, weapons)")

static const XikitHost *g_host;
static bool g_ready;                     // all four hooks in: without the destructor's, nothing is recorded
static int S(const char *k, int d) { return g_host->setting_int(k, d); }

// --- the part -> (base, actor, slot) table, open addressing on the part's address; a spin lock because the
// load-finished callbacks that also call AddPartAndMarkSlot (0x100D0D70, 0x100D0E80) were not followed to their thread
enum { kCap = 4096 };
struct Entry { void *part, *base, *actor; int slot; };
static Entry g_tab[kCap];
static volatile long g_lock;
static void lock() { while (__atomic_exchange_n(&g_lock, 1, __ATOMIC_ACQUIRE)) {} }
static void unlock() { __atomic_store_n(&g_lock, 0, __ATOMIC_RELEASE); }
static unsigned hash(void *p) { uintptr_t v = (uintptr_t)p; return (unsigned)((v >> 3) ^ (v >> 13)) & (kCap - 1); }
static void put(void *part, void *base, void *actor, int slot) {
  lock();
  unsigned h = hash(part);
  for (unsigned i = 0; i < kCap; i++, h = (h + 1) & (kCap - 1))
    if (!g_tab[h].part || g_tab[h].part == part) { g_tab[h] = Entry{ part, base, actor, slot }; break; }
  unlock();
}
static bool get(void *part, Entry *out) {
  lock();
  unsigned h = hash(part); bool ok = false;
  for (unsigned i = 0; i < kCap && g_tab[h].part; i++, h = (h + 1) & (kCap - 1))
    if (g_tab[h].part == part) { *out = g_tab[h]; ok = true; break; }
  unlock();
  return ok;
}
// every part of a base forgotten; the table rebuilt so that the probe chains stay whole
static int drop_base(void *base) {
  lock();
  int n = 0;
  for (unsigned i = 0; i < kCap; i++) if (g_tab[i].part && g_tab[i].base == base) { g_tab[i].part = nullptr; n++; }
  if (n) {
    static Entry keep[kCap]; unsigned k = 0;
    for (unsigned i = 0; i < kCap; i++) if (g_tab[i].part) keep[k++] = g_tab[i];
    for (unsigned i = 0; i < kCap; i++) g_tab[i].part = nullptr;
    for (unsigned j = 0; j < k; j++) { unsigned h = hash(keep[j].part); while (g_tab[h].part) h = (h + 1) & (kCap - 1); g_tab[h] = keep[j]; }
  }
  unlock();
  return n;
}

// the slot being added (AddPartAndMarkSlot running), per thread
static __thread void *t_actor;
static __thread int t_slot = -1;

static xikit::fn<decltype(&CXiSkeletonActor::AddPartAndMarkSlot)> prev_AddSlot;
static undefined4 __thiscall my_AddSlot(void *actor, int *res, int word, int load, undefined4 flag) {
  void *pa = t_actor; int ps = t_slot;
  t_actor = actor; t_slot = (word >> 12) & 0xF;
  undefined4 r = prev_AddSlot(actor, res, word, load, flag);
  t_actor = pa; t_slot = ps;
  return r;
}
static xikit::fn<decltype(&CYyModelBase::AddPartFromResource)> prev_AddPart;
static undefined4 *__thiscall my_AddPart(void *base, undefined4 *res) {
  undefined4 *part = prev_AddPart(base, res);
  if (part && t_slot >= 0 && g_ready) put(part, base, t_actor, t_slot);
  return part;
}
static xikit::fn<decltype(&CYyModelBase::Destructor)> prev_BaseDtor;
static void __thiscall my_BaseDtor(void *base) { drop_base(base); prev_BaseDtor(base); }

// the colour: each of R, G, B times the setting's byte / 255; alpha kept
extern "C" __declspec(dllexport) uint32_t gt_mix(uint32_t game, uint32_t rgb) {
  uint32_t out = game & 0xFF000000u;
  for (int sh = 0; sh < 24; sh += 8) out |= (((game >> sh) & 0xFF) * ((rgb >> sh) & 0xFF) / 255u) << sh;
  return out;
}
static const char *kSlotKeys[10] = { "gt_face", "gt_head", "gt_body", "gt_hands", "gt_legs", "gt_feet", "gt_main", "gt_sub", "gt_ranged", "gt_slot9" };
static int slot_rgb(int slot) { return slot >= 0 && slot < 10 ? S(kSlotKeys[slot], 0xFFFFFF) : 0xFFFFFF; }

static xikit::fn<decltype(&CYyModelDt::PrepareRenderStateV2Entry)> prev_Draw;
static void __thiscall my_Draw(void *part, undefined4 a, undefined4 b, undefined4 c, undefined4 d, undefined4 *e, undefined4 *f) {
  Entry en;
  if (!S("gt_on", 1) || !get(part, &en)) { prev_Draw(part, a, b, c, d, e, f); return; }
  int rgb = slot_rgb(en.slot);
  bool who = S("gt_who", 0) == 1 || en.actor == xistate::record_actor(xistate::self_record());
  if (rgb == 0xFFFFFF || !who) { prev_Draw(part, a, b, c, d, e, f); return; }
  uint32_t *mc = xikit::game<uint32_t>(0x104574ACu);          // g_modelColor (tree/include/gfx_globals.hpp)
  uint32_t keep = *mc;
  *mc = gt_mix(keep, (uint32_t)rgb);
  prev_Draw(part, a, b, c, d, e, f);
  *mc = keep;
}

// test exports (kit/xikit/test host.c ctmod): the table as the hooks fill it
extern "C" __declspec(dllexport) void gt_test_add(void *actor, int word, void *base, void *part) {
  void *pa = t_actor; int ps = t_slot; t_actor = actor; t_slot = (word >> 12) & 0xF;
  if (part && t_slot >= 0) put(part, base, t_actor, t_slot);
  t_actor = pa; t_slot = ps;
}
extern "C" __declspec(dllexport) int gt_test_slot(void *part) { Entry e; return get(part, &e) ? e.slot : -1; }
extern "C" __declspec(dllexport) int gt_test_drop(void *base) { return drop_base(base); }

extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host;
  host->declare_int("gt_on", 1, 0, 1, "1: the slots' colours below are drawn");
  host->declare_int("gt_who", 0, 0, 1, "0: the player's model only; 1: every actor's");
  static const char *help[10] = {
    "the face's colour, 0xRRGGBB multiplied in (0xFFFFFF leaves it)", "the head slot's colour (0xFFFFFF leaves it)",
    "the body slot's colour", "the hands slot's colour", "the legs slot's colour", "the feet slot's colour",
    "the main weapon's colour", "the sub weapon's colour", "the ranged weapon's colour",
    "slot 9 (AddPartAndMarkSlot tests it for two model kinds; what it holds is not read)" };
  for (int i = 0; i < 10; i++) host->declare_int(kSlotKeys[i], 0xFFFFFF, 0, 0xFFFFFF, help[i]);
  int r = XI_HOOK(host, CXiSkeletonActor::AddPartAndMarkSlot, my_AddSlot, prev_AddSlot);
  r |= XI_HOOK(host, CYyModelBase::AddPartFromResource, my_AddPart, prev_AddPart);
  r |= XI_HOOK(host, CYyModelBase::Destructor, my_BaseDtor, prev_BaseDtor);
  r |= XI_HOOK(host, CYyModelDt::PrepareRenderStateV2Entry, my_Draw, prev_Draw);
  g_ready = r == XIKIT_OK;
  if (!g_ready) host->log("gear_tint: not every hook is in on this build: no part is tinted");
  return 0;
}
