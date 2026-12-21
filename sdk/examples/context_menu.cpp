// context_menu.cpp -- (15 Dec, Prishe TODO 5.14; XIKit docs/build_research/B9.md 4) your own entries in the target's
// command menu (`menu    playermo`, the menu a click on the target again opens), each running a command line.
// Build: sdk/build_mod.sh context_menu.dll sdk/examples/context_menu.cpp sdk/examples/context_menu_core.cpp
// Entries: context_menu.txt beside xikit.dll, `label|command line|help` a line (context_menu_core.cpp).
//
// What the game does (B9.md 4; read 15 Dec in the analysed build's disassembly, checked in 6AE818B4 and 6B113B4B where
// said):
//   - the menu's handler (vtable 0x10333318: 17 slots, then 0, in all three builds) refills its list every frame in
//     TargetMenu_FillEntriesFromTable1036F390 0x1012B2D0 (handler in ECX: manifest flag 8; ret 8): u16 ids at
//     handler +0x1C.., the count at +0x53, the last frame's list and count at +0x36 and +0x54; with a window
//     (handler +8) it sets the window's +0x58 to the count;
//   - each id has a 12-byte record at 0x1036F240 + 12 x id: +0 shape cell, +2 shape set, +4 help message, +8 a function
//     pointer. Three reads of it are not bounded by id: the help line and the held-mouse action in the update
//     (+0x28 = 0x1012B4B0) and kind 3 in the select (+0x18 = 0x1012BD10, 0x1012BD9A). **Record 0 is all zeros** in
//     all three builds (dumped 15 Dec): no function, help message 0. So every entry of this mod has id 0:
//       - the draw (+0x10 = 0x1012B3C0) asks 0x1012B380 for the shape, which returns 0 for an id outside 1..0x1B, and
//         then draws nothing for that row (0x1012B424 `je`); the mod draws its label there itself;
//       - kind 5 (an entry chosen) goes to 0x1012B880(id), whose `id-1 > 0x1A` test sends 0 to its default (nothing);
//         0x1012B880 has no other caller (call scan, 15 Dec). The mod runs its own line instead, through the game's
//         command line (Command_RunLine 0x10080DC0, mode 0), as the game's own cases for /help and /attackoff do and
//         nothing more (0x1012B8C7, 0x1012B8DC);
//       - the update sets the help line from record 0 (message 0); the mod then writes its own help text there through
//         TargetMenu_ForwardToPanel 0x1013A320 on g_pTkHelp 0x105781F8, as the update does.
//   - the layout is picked by the count (`actionm<count>`), with no upper bound: names exist up to 10 (B9.md 4). The
//     mod adds entries only while the total stays at 10 or fewer.
// The draw, select and update are reached only through the handler's vtable (no direct calls: scan of the analysed
// build, 15 Dec), so the mod gives this one handler object its own copy of the vtable with those three slots wrapped
// (after checking that the object's vtable is the game's, and the three slots hold the expected functions).
// The row's rectangle comes from 0x10118900 (thiscall window: rect, index, 1, 1; {x, y, x+w, y+h} from the item
// node's +0x2A..+0x30), which is not in the kit's manifests: the mod compares its 0x7C bytes with the analysed build's
// (the same in all three builds, 15 Dec) before calling it, and draws no labels if they differ.
// Not known: where the label's text sits best in the row (a choice: 4 pixels in, centred on a 12-pixel line); the
// text's size against the game's shapes; any of it in the game. Tested offline: kit/xikit/test mode uimod (the game's
// own fill on a stand-in handler, the entries appended as id 0, the vtable copy, a chosen entry's line).
#include "xikit_sdk.hpp"
#include "xikit_ui.hpp"
#include <cstring>
extern "C" int snprintf(char *, unsigned int, const char *, ...);   // (stdio.h clashes with the tree's types: kit/xikit/test/mod_state.cpp)
XIKIT_MOD_GLOBALS
XIKIT_MOD_INFO("context_menu", "1", 4, "your own entries in the target's command menu (context_menu.txt), each running a command line")

extern "C" void cm_core_init(const XikitHost *host);
extern "C" void cm_core_frame(void);
extern "C" int cm_core_count(void);
extern "C" const char *cm_core_label(int i);
extern "C" const char *cm_core_line(int i);
extern "C" const char *cm_core_help(int i);

static const XikitHost *g_host;
static int S(const char *k, int d) { return g_host->setting_int(k, d); }

// the handler the mod has wrapped, the game's count in it this frame, the mod's entries after them
static uint8_t *g_obj; static int g_game_n, g_k;
static void *g_vt[17]; static void **g_game_vt; static bool g_rect_ok;
extern "C" { __declspec(dllexport) char cm_last_line[200]; __declspec(dllexport) volatile long cm_runs; }

typedef void (__thiscall *DrawFn)(void *);
typedef void (__thiscall *SelFn)(void *, short, short);
typedef void (__thiscall *UpdFn)(void *, int);
typedef void (__thiscall *RectFn)(void *, short *, int, int, int);

static int mine(void *h, int index) {         // index 1-based; the mod's entry number, or -1
  if ((uint8_t *)h != g_obj || index <= g_game_n || index > g_game_n + g_k) return -1;
  return index - g_game_n - 1;
}
static void __thiscall my_Draw(void *h) {
  reinterpret_cast<DrawFn>(g_game_vt[4])(h);
  uint8_t *win = *reinterpret_cast<uint8_t **>((uint8_t *)h + 8);
  if (!win || !g_rect_ok || (uint8_t *)h != g_obj) return;
  for (int i = 0; i < g_k; i++) {
    short r[4] = { 0, 0, 0, 0 };
    reinterpret_cast<RectFn>(XI_GAME(0x10118900u))(win, r, g_game_n + i + 1, 1, 1);
    if (r[2] <= r[0] || r[3] <= r[1]) continue;
    xiui::text((float)r[0] + 4.0f, (float)r[1] + ((float)(r[3] - r[1]) - 12.0f) / 2.0f, cm_core_label(i), 0x80808080u, 1.0f);
  }
}
static void __thiscall my_Select(void *h, short kind, short index) {
  int m = kind == 5 ? mine(h, index) : -1;
  if (m < 0) { reinterpret_cast<SelFn>(g_game_vt[6])(h, kind, index); return; }
  snprintf(cm_last_line, sizeof cm_last_line, "%s", cm_core_line(m)); cm_runs++;
  if (S("cm_run", 1)) xiui::run_line(cm_last_line);
}
static int g_last_cursor = -1;
static void __thiscall my_Update(void *h, int a) {
  uint8_t was = *((uint8_t *)h + 0x52);
  reinterpret_cast<UpdFn>(g_game_vt[10])(h, a);
  uint8_t *win = *reinterpret_cast<uint8_t **>((uint8_t *)h + 8);
  int cur = win ? *reinterpret_cast<short *>(win + 0x4C) : -1, m = mine(h, cur);
  if (m >= 0 && (cur != g_last_cursor || was == 1)) {
    void *help = *xikit::game<void *>(0x105781F8u);                     // g_pTkHelp
    static char t[96]; snprintf(t, sizeof t, "%s", cm_core_help(m)[0] ? cm_core_help(m) : cm_core_line(m));
    if (help) reinterpret_cast<void (__thiscall *)(void *, uint8_t *, int)>(XI_GAME(0x1013A320u))(help, (uint8_t *)t, 0);
  }
  g_last_cursor = cur;
}

// after the game's fill: the mod's entries appended as id 0, and the handler's vtable made the mod's copy
extern "C" void __cdecl cm_after_fill(uint8_t *h) {
  if (!h) return;
  void **vt = *reinterpret_cast<void ***>(h);
  if (vt != g_vt) {
    if (vt != xikit::game<void *>(0x10333318u) || vt[4] != (void *)XI_GAME(0x1012B3C0u) || vt[6] != (void *)XI_GAME(0x1012BD10u) || vt[10] != (void *)XI_GAME(0x1012B4B0u)) {
      static int said; if (!said++) g_host->log("context_menu: the menu's handler is not the one read (vtable %p): nothing added", (void *)vt);
      return;
    }
    if (!g_game_vt) { g_game_vt = vt; memcpy(g_vt, vt, sizeof g_vt); g_vt[4] = (void *)my_Draw; g_vt[6] = (void *)my_Select; g_vt[10] = (void *)my_Update; }
    *reinterpret_cast<void ***>(h) = g_vt;
  }
  g_obj = h; g_game_n = h[0x53]; g_k = 0;
  if (!S("cm_on", 1)) return;
  int room = 10 - g_game_n, n = cm_core_count(); if (n > room) n = room; if (n <= 0) return;
  for (int i = 0; i < n; i++) *reinterpret_cast<uint16_t *>(h + 0x1C + 2 * (g_game_n + i)) = 0;
  h[0x53] = (uint8_t)(g_game_n + n); g_k = n;
  uint8_t *win = *reinterpret_cast<uint8_t **>(h + 8);
  if (win) *reinterpret_cast<uint16_t *>(win + 0x58) = h[0x53];         // as the fill's own tail does
}
// TargetMenu_FillEntriesFromTable1036F390 has the handler in ECX (manifest flag 8): a stub that keeps the registers for
// the game's code, then calls cm_after_fill with the handler; ret 8 as the game's
extern "C" { void *g_cm_fill_prev; void cm_fill_stub(void); }
__asm__(".globl _cm_fill_stub\n_cm_fill_stub:\n\t"
        "pushl %ecx\n\tpushl 12(%esp)\n\tpushl 12(%esp)\n\t"
        "call *_g_cm_fill_prev\n\t"
        "call _cm_after_fill\n\tpopl %ecx\n\tret $8\n");

// 0x10118900's bytes in the analysed build (the same in 6AE818B4 and 6B113B4B, 15 Dec)
static const uint8_t kRectBytes[0x7C] = {
  0x8b,0x44,0x24,0x08,0x56,0x50,0x8b,0xf1,0xe8,0xc3,0xf8,0xff,0xff,0x85,0xc0,0x74,0x67,0x0f,0xbf,0x48,0x2a,0x0f,0xbf,0x50,0x2c,0x53,0x57,0x66,0x8b,0x78,0x3a,0x66,
  0x3b,0x7e,0x4c,0x75,0x30,0x8a,0x5e,0x63,0x84,0xdb,0x74,0x29,0x8a,0x5c,0x24,0x18,0x84,0xdb,0x74,0x21,0x83,0x78,0x10,0x05,0x74,0x19,0x8a,0x5c,0x24,0x1c,0x49,0x4a,
  0x84,0xdb,0x74,0x11,0x66,0x83,0x7e,0x5e,0x00,0x7e,0x0a,0x83,0xc1,0x02,0x83,0xc2,0x02,0xeb,0x02,0x41,0x42,0x8b,0x74,0x24,0x10,0x66,0x89,0x0e,0x66,0x89,0x56,0x02,
  0x66,0x8b,0x78,0x2e,0x66,0x03,0xf9,0x66,0x89,0x7e,0x04,0x66,0x8b,0x48,0x30,0x66,0x03,0xca,0x5f,0x66,0x89,0x4e,0x06,0x5b,0x5e,0xc2,0x10,0x00 };

extern "C" __declspec(dllexport) void xikit_mod_frame(void *) { cm_core_frame(); }
extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host;
  host->declare_int("cm_on", 1, 0, 1, "1: context_menu.txt's entries in the target's command menu (at most 10 entries in all)");
  host->declare_int("cm_run", 1, 0, 1, "1: a chosen entry runs its command line (0: only noted, for testing)");
  cm_core_init(host);
  g_rect_ok = !memcmp((const void *)XI_GAME(0x10118900u), kRectBytes, sizeof kRectBytes);
  if (!g_rect_ok) host->log("context_menu: 0x10118900 is not the function read on this build: entries are added without their labels");
  bool keep = host->version >= 3 && host->size >= offsetof(XikitHost, hook_keeping_registers) + sizeof(void *);
  if (!keep) { host->log("context_menu: kit API version %u has no hook_keeping_registers: nothing added", host->version); return 0; }
  int r = host->hook_keeping_registers("TargetMenu_FillEntriesFromTable1036F390", (void *)cm_fill_stub, &g_cm_fill_prev);
  if (r) host->log("context_menu: the menu's fill not hooked (%d): nothing added", r);
  return 0;
}
