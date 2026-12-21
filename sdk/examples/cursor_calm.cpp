// cursor_calm.cpp -- (14 Dec, XIKit TODO 6.18; docs/HOTBAR_CURSOR.md 1, "The proposed fix") the game stops moving the
// Windows pointer.
//
// What the game does (HOTBAR_CURSOR.md 1, from tree/src/NetCellFont.cpp and TargetMenu.cpp): one cursor serves the mouse,
// the keyboard and the pad; Cursor_SetPosition (0x10124700) sets its place and, with the hardware mouse on, also calls
// SetCursorPos (through its import: tree `orig::SetCursorPos_10009770`, the slot g_SetCursorPos_10329374 in
// tree/include/gfx_globals.hpp), so every menu that puts the cursor on an item pulls the Windows pointer there.
//
// cc_mode=2: the game's SetCursorPos import answers "done" without moving the pointer (what players get from Windower's
// game_allowsetcursorpos 0 and Ashita's "Unhook Mouse"). The game's own cursor still follows the menus; only the Windows
// pointer stays where the mouse put it. The slot is found by name in FFXiMain.dll's import table (user32.dll,
// "SetCursorPos"), so it holds on any build. cc_mode=0 puts the game's slot back.
// cc_mode=1 (15 Dec): the same answer, but only while the mouse is the input in use; after a key or pad press the
// game moves the pointer again, so the pointer follows the menus for keyboard and pad players. "In use" is the last
// input seen:
//   - the mouse: a move with a non-zero delta reaching Cursor_HandleMouseMove (0x101245D0, thiscall, ret 0xC:
//     self, int *delta {dx, dy}, two more words; its body passes them on to CTkMouse_OnMouseMove 0x10124640);
//   - a key or the pad: read at the entry of Input_DispatchButtons (0x100088F0, thiscall, ret 0), which Frame_Render
//     calls right after the poll 0x10005A40 (FrameRender.cpp:562-564), before the game clears this frame's presses:
//     any key-table byte 0x104E1C40[0..255] with bit 0x02 "pressed this frame", or the virtual pad [0x104E1D44]
//     +0x228/+0x22C (pressed this frame; the pad's buttons and the keyboard's movement and camera keys). Sources:
//     docs/INPUT.md 3 and 3b, docs/HOTBAR_CURSOR.md 1 (15 Dec note).
// Mouse buttons are not in either table (INPUT.md 3 step 7): a click without a move leaves the last input as it was.
//
// Tested offline (kit/xikit/test, mode ctmod): the slot swapped and answering without the pointer moving, put back at
// cc_mode=0; at cc_mode=1, a key press passes the call on and a mouse move swallows it. Not run in the game.
#include <windows.h>
#include "xikit_mod.h"
XIKIT_MOD_GLOBALS
XIKIT_MOD_INFO("cursor_calm", "2", 4, "the game no longer moves the Windows pointer to menu items (cc_mode=2; 1: only while the mouse is in use)")

static const XikitHost *g_h;
static void **g_slot;                       // the game's import slot of SetCursorPos
static void *g_orig;                        // what it held
extern "C" { __declspec(dllexport) volatile LONG cc_swallowed; __declspec(dllexport) void **cc_slot; __declspec(dllexport) void *cc_original; }

extern "C" { __declspec(dllexport) volatile LONG cc_mouse_last; __declspec(dllexport) volatile LONG cc_passed; }
static int g_mode, g_ready;
typedef BOOL (WINAPI *SetCursorPosFn)(int, int);
static BOOL WINAPI calm_SetCursorPos(int x, int y) {
  if (g_mode == 1 && !cc_mouse_last) { InterlockedIncrement(&cc_passed); return ((SetCursorPosFn)g_orig)(x, y); }
  InterlockedIncrement(&cc_swallowed); return TRUE;
}
// An address of the analysed build where the game is loaded on this build: what XI_GAME (tree/include/xi_decomp.hpp,
// xi_code) gives, written out here because xikit_game.hpp does not build beside windows.h (the 14 Dec rule, CLAUDE.md)
static uintptr_t game_addr(uint32_t ea) {
  int32_t n = xi_shift[0], d = 0, lo = 0, hi = n - 1;
  while (n > 0 && lo <= hi) {
    int32_t m = (lo + hi) >> 1; uint32_t a = (uint32_t)xi_shift[1 + 3 * m], b = (uint32_t)xi_shift[2 + 3 * m];
    if (ea < a) hi = m - 1; else if (ea >= b) lo = m + 1; else { d = xi_shift[3 + 3 * m]; break; }
  }
  return (uintptr_t)ea + xi_rel + d;
}
// mode 1's two readers (sources above)
typedef void (__thiscall *DispatchFn)(void *);
typedef void (__thiscall *MoveFn)(void *, int *, unsigned, unsigned);
static DispatchFn g_prev_dispatch; static MoveFn g_prev_move;
static void __thiscall my_Dispatch(void *self) {
  const unsigned char *keys = (const unsigned char *)game_addr(0x104E1C40u);
  int pressed = 0;
  for (int k = 0; k < 256 && !pressed; k++) pressed = keys[k] & 0x02;
  if (!pressed) {
    const unsigned char *pad = *(const unsigned char *const *)game_addr(0x104E1D44u);
    if (pad) pressed = *(const unsigned *)(pad + 0x228) || *(const unsigned *)(pad + 0x22C);
  }
  if (pressed) cc_mouse_last = 0;
  g_prev_dispatch(self);
}
static void __thiscall my_Move(void *self, int *delta, unsigned a, unsigned b) {
  if (delta && (delta[0] || delta[1])) cc_mouse_last = 1;
  g_prev_move(self, delta, a, b);
}
extern "C" __declspec(dllexport) void *cc_replacement(void) { return (void *)calm_SetCursorPos; }

static void **import_slot(HMODULE m, const char *dll, const char *fn) {
  IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)m; IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((char *)m + dos->e_lfanew);
  IMAGE_DATA_DIRECTORY dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  if (!dd.VirtualAddress) return nullptr;
  for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)((char *)m + dd.VirtualAddress); d->Name; d++) {
    if (lstrcmpiA((char *)m + d->Name, dll)) continue;
    IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)((char *)m + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
    IMAGE_THUNK_DATA *iat = (IMAGE_THUNK_DATA *)((char *)m + d->FirstThunk);
    for (int i = 0; names[i].u1.AddressOfData; i++)
      if (!(names[i].u1.Ordinal & IMAGE_ORDINAL_FLAG) && !lstrcmpA(((IMAGE_IMPORT_BY_NAME *)((char *)m + names[i].u1.AddressOfData))->Name, fn))
        return (void **)&iat[i].u1.Function;
  }
  return nullptr;
}
static void put(void *v) { DWORD o; if (VirtualProtect(g_slot, sizeof *g_slot, PAGE_READWRITE, &o)) { *g_slot = v; VirtualProtect(g_slot, sizeof *g_slot, o, &o); } }
static void apply(void) {
  if (!g_slot) return;
  int mode = g_h->setting_int("cc_mode", 0);
  if (mode == 1 && !g_ready) { static int logged; if (!logged) { logged = 1; g_h->log("cc_mode=1: the input hooks are not in (see the log above): acts as 0"); } mode = 0; }
  int was = g_mode; g_mode = mode;
  void *want = mode ? (void *)calm_SetCursorPos : g_orig;
  if (*g_slot != want || was != mode)
    { put(want); g_h->log(mode == 2 ? "the game's SetCursorPos answers without moving the pointer (cc_mode=2)" : mode == 1 ? "the game's SetCursorPos answers without moving the pointer while the mouse is in use (cc_mode=1)" : "the game's SetCursorPos is its own again"); }
}
extern "C" __declspec(dllexport) void xikit_mod_settings(void) { apply(); }
extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_h = host;
  host->declare_int("cc_mode", 0, 0, 2, "2: the game never moves the Windows pointer to menu items (its own cursor still follows them); 1: only while the mouse is the last input used (a key or pad press lets the game move it again); 0 off");
  g_slot = import_slot((HMODULE)host->game_base, "user32.dll", "SetCursorPos");
  if (!g_slot) { host->log("no SetCursorPos import in FFXiMain.dll: nothing done"); return 0; }
  g_orig = *g_slot; cc_slot = g_slot; cc_original = g_orig;
  cc_mouse_last = 1;   // until a key or pad press is seen, as mode 2
  // a hook that is in keeps its previous; mode 1 needs both
  int r1 = host->hook("Input_DispatchButtons", (void *)my_Dispatch, (void **)&g_prev_dispatch);
  int r2 = host->hook("Cursor_HandleMouseMove", (void *)my_Move, (void **)&g_prev_move);
  g_ready = !r1 && !r2;
  if (!g_ready) {
    host->log("cursor_calm: Input_DispatchButtons or Cursor_HandleMouseMove not hooked on this build: cc_mode=1 acts as 0");
  }
  apply();
  return 0;
}
extern "C" __declspec(dllexport) void xikit_mod_unload(void) { if (g_slot && *g_slot != g_orig) put(g_orig); }
