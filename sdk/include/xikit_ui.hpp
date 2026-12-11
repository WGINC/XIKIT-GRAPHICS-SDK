// xikit_ui.hpp -- the game services the mods kept finding for themselves, in one place: the game's window, its screen
// units, whether the interface is hidden, whether the chat line takes typed keys, the cursor, running a command line,
// and drawing and measuring text in the game's own font. Header only; include it after xikit_sdk.hpp.
//
// Every fact is from the game's code, build 6A995428, with the function it was read from. The addresses go through
// XI_GAME / xikit::game, so build translation applies (6AC37846 and 6AE818B4: the functions below are matched by the
// kit's build maps; hotbar and click_target, which first read them, are tested on 6A995428 and 6AE818B4).
// Call these on the render thread (xikit_mod_frame, or a hook of the game's drawing), as the game does.
#pragma once
#include <string.h>
#include "xikit_sdk.hpp"

namespace xiui {

// The game's main window: the application object [0x103D3C64] +0x18 (the window procedure 0x100016C0's owner;
// hotbar.cpp). NULL before the game has made it.
inline void *window() {
  uint8_t *app = *xikit::game<uint8_t *>(0x103D3C64u);
  return app ? *reinterpret_cast<void **>(app + 0x18) : nullptr;
}

// The interface's units. The game lays out its menus in 640x480 units and scales them by the screen rectangle's
// right/bottom over 640 and 480 (the menu manager's +0x80/+0x82 at [0x106218B8]; TargetMenu_GetScaledPos80).
// unit_x() * 640 is the drawn width in pixels. 1 when the rectangle is not set yet.
inline float unit_x() { short *r = xikit::game<short>(0x106218B8u); return r[0] > 0 ? r[0] / 640.0f : 1.0f; }
inline float unit_y() { short *r = xikit::game<short>(0x106218B8u); return r[1] > 0 ? r[1] / 480.0f : 1.0f; }

// The size of the render target being drawn, in pixels: CDx::GetRenderTargetTop (0x10009E00, this = g_pCDx
// [0x1045666C]) returns the record whose +8 and +12 are its width and height (click_target.cpp, which maps the game's
// nameplate glyphs back to the screen with it). False before the device wrapper exists.
inline bool render_target_size(float *w, float *h) {
  typedef const uint8_t *(__thiscall *RtTopFn)(void *);
  void *cdx = *xikit::game<void *>(0x1045666Cu);
  if (!cdx) return false;
  const uint8_t *rt = reinterpret_cast<RtTopFn>(XI_GAME(0x10009E00u))(cdx);
  if (!rt) return false;
  *w = (float)*reinterpret_cast<const uint32_t *>(rt + 8); *h = (float)*reinterpret_cast<const uint32_t *>(rt + 12);
  return *w > 0 && *h > 0;
}

// The interface hidden by the player: Menu_DrawLayers draws a window only while Menu_IsStateB4Eq1 is false (the menu
// manager [0x10621838]'s byte +0xB4 is not 1) or the window has flag 0x40.
inline bool interface_hidden() { return *(xikit::game<uint8_t>(0x10621838u) + 0xB4) == 1; }

// The chat line's text. [0x10578490] is the chat line's buffer: Input_HandleChar (tree/src/InputDevices.cpp) writes
// each typed character into its text at +0x14 (at the cursor, +0x114) and on Enter runs that text through
// Command_RunLine (InputDevices.cpp:304). NULL before the buffer exists.
// Not known: whether the chat line is open. (An earlier SDK offered chat_takes_keys(), [0x10578490] and [0x1062193C]
// both non-zero; read again on 24 Nov, both are objects that exist the whole time once logged in: the buffer above and
// a menu window. The owner's game showed it true throughout. It was removed.)
inline const char *chat_line_text() {
  uint8_t *b = *xikit::game<uint8_t *>(0x10578490u);
  return b ? reinterpret_cast<const char *>(b + 0x14) : nullptr;
}
// A fingerprint of the chat line's text and cursor: a key press that typed a character into the chat line changes it.
// A mod that acts on a key takes the stamp when the key goes down, waits a few frames, and acts only if the stamp is
// unchanged (sdk/examples/hotbar.cpp). 0 before the buffer exists.
inline uint32_t chat_line_stamp() {
  uint8_t *b = *xikit::game<uint8_t *>(0x10578490u);
  if (!b) return 0;
  uint32_t h = 2166136261u;                                        // FNV-1a over the 256 bytes of text and the cursor
  for (int i = 0x14; i <= 0x114; i++) { h ^= b[i]; h *= 16777619u; }
  return h ? h : 1;
}

// The game's cursor, g_pCursor ([0x104E1D4C]) +4 and +8, in pixels of the drawn interface (the same units as
// unit_x() * 640). False before the cursor object exists.
inline bool cursor(int *x, int *y) {
  uint8_t *c = *xikit::game<uint8_t *>(0x104E1D4Cu);
  if (!c) return false;
  *x = *reinterpret_cast<int *>(c + 4); *y = *reinterpret_cast<int *>(c + 8);
  return true;
}

// Run one line through the game's command line, as typing it and pressing Enter does: Command_RunLine (0x10080DC0,
// cdecl: line, mode), which the chat line's Enter calls with mode 0 (Input_HandleChar). The game's code may write
// into the line, so it is copied first; at most 199 characters. Returns what Command_RunLine returns.
// (7 Dec, the owner's second crash at FFXiMain.dll + 0xDBF30) Command_RunLine reaches the game's clock four calls in
// (0x10080DC0 -> 0x10076AB0 -> 0x10158DB0 -> 0x1007BF30 -> ntGameTimeGet 0x101039E0), and the clock's update reads its
// object through [0x10492E10] with no check (xikit_state.hpp vana_time_ready). Before that object exists (the title,
// login) a line run here would end the game: it is not run, and -1 is returned.
inline int run_line(const char *text) {
  typedef int (__cdecl *RunLineFn)(char *, int);
  if (!*xikit::game<void *>(0x10492E10u)) return -1;
  char line[200]; size_t n = strlen(text); if (n > sizeof line - 1) n = sizeof line - 1;
  memcpy(line, text, n); line[n] = 0;
  return reinterpret_cast<RunLineFn>(XI_GAME(0x10080DC0u))(line, 0);
}

// Text in the game's font: FontGlyphs::FontGlyphs_DrawString (0x1011C080, this = [0x104E1B90]) with flags 0x44, as
// the game's wrapper 0x10129F00 calls it (125 calls). Colours as Menu_DrawWindowItems: 0x80808080 normal,
// 0x80805020 focused (0x80 is full intensity: the game's text stage is MODULATE2X). x, y in pixels; scale 1 is the
// game's size. It sets ALPHAOP and the blend states but not COLOROP: a mod that changed the texture stages puts the
// game's states back first (hotbar.cpp, HISTORY 81). Draws nothing before the font object exists.
inline void text(float x, float y, const char *s, unsigned color = 0x80808080u, float scale = 1.0f) {
  typedef int (__thiscall *DrawStrFn)(void *, int, int, int, int, int, int, int, int);
  void *fg = *xikit::game<void *>(0x104E1B90u);
  if (!fg || !s || !s[0]) return;
  union { float f; int i; } u; u.f = scale;
  reinterpret_cast<DrawStrFn>(XI_GAME(0x1011C080u))(fg, (int)(x + 0.5f), (int)(y + 0.5f), (int)(uintptr_t)s, 0, (int)color, 0x44, u.i, u.i);
}
// The width of s in pixels at the game's size: Font_MeasureText (0x1011CF70, cdecl: text, 0). Before the font object
// exists, 8 pixels a character (an estimate, said as one).
inline float text_width(const char *s) {
  typedef int (__cdecl *MeasureFn)(const char *, unsigned);
  if (!*xikit::game<void *>(0x104E1B90u)) return 8.0f * (float)strlen(s);
  int w = reinterpret_cast<MeasureFn>(XI_GAME(0x1011CF70u))(s, 0);
  return w > 0 ? (float)w : 0.0f;
}

// ---- The sub-target cursor (7 Dec; docs/HOTBAR_CURSOR.md "Sub-target cursor") ----
// A command line with <st>, <stpc> or <stnpc> is held back by preprocessArg (0x10076AB0): it copies the line to
// 0x103551E8, sets the mode byte 0x1047D494 (3, 4, 5) and calls Target_SetIfUsable(g_pTargetMng, 0x10077950, kinds)
// at 0x10076F7F (0x10159440, thiscall, ret 8 in data/purges.json), which stores the callback 0x10077950 at the target
// manager's +0xC4 (0x101594BC mov [esi+0xC4], edx). The word is cleared by Target_ApplyAction (0x10158E0A, when
// the target is chosen), Target_ReleaseSelection (0x101594F0) and Target_ClearAll (0x10158FF0). Command_RunLine
// tests the same word (TextCommand.cpp: `+0x59 != 0 || +0xC4 != 0`) to refuse modes 1 and 2 while a target is
// being chosen.
// Not covered: <stpt> and <stal>, which open the party window's selection (YkWindows_SetModeFwd with 0x10077A20)
// and leave +0xC4 alone. Target_SetIfUsable has 10 other callers (0x1012BA33 ... 0x1022C817; what each is for: not
// read) with their own callbacks: subtarget_active() is true for those too; subtarget_from_line() only for the
// command line's.
// g_pTargetMng is [0x1057876C] (the `mov ecx, [0x1057876C]` before the call at 0x10076F7F).
inline bool subtarget_active() {
  uint8_t *t = *xikit::game<uint8_t *>(0x1057876Cu);
  return t && *reinterpret_cast<uint32_t *>(t + 0xC4) != 0;
}
inline bool subtarget_from_line() {
  uint8_t *t = *xikit::game<uint8_t *>(0x1057876Cu);
  return t && *reinterpret_cast<uintptr_t *>(t + 0xC4) == (uintptr_t)XI_GAME(0x10077950u);
}

// Choose the target under the sub-target arrow, as Enter does. Enter is input action 0x91 (keys Enter, NumEnter, pad
// bit 0: docs/INPUT_ACTIONS.md), which the table 0x10371EE0 maps to 1 (TargetMenu_FindActiveCommand 0x101587B0).
// Target_Update reaches Target_RunActiveCommand (0x101585F0, call at 0x10157AD8); with 1 and Target_HasActor true
// (0x10158470, thiscall, ret 0) it runs `push 0; call 0x10158DB0` (0x10158795) and then 0x10123EA0 (sets the
// "held only" byte 0x104E1C3C). 0x10158DB0 is Target_ApplyAction: thiscall (mov esi, ecx), one argument, `ret 4`
// (0x10158FE2; data/purges.json 4). With +0xC4 set and +0x21 zero it calls the callback (0x10077950: the held line
// formatted with the chosen target's name, or its id when 0x1047D495 is 0, run through Command_RunLine with the
// mode byte), clears +0xC4/+0xC8/+0xCC/+0xD0 and
// restores the main target (Target_CommitSubTarget 0x10159040).
// What this does not do that Enter's path does: the tests Target_RunActiveCommand makes first (+0x74 bit 2;
// the chat line in mode 4/5; [0x106631D4]+0x1C == 1; the mouse cursor modes 4/5, which go to 0x10158B40 instead).
// What +0x21 is: not read (with it set, Target_ApplyAction returns without running the line). Returns false (nothing
// called) when no sub-target is open, there is no target under the arrow, or before the game clock exists (run_line).
// Built and read only; not yet run in the game.
inline bool subtarget_confirm() {
  typedef unsigned (__thiscall *HasActorFn)(void *);
  typedef unsigned (__thiscall *ApplyFn)(void *, int);
  typedef void (__cdecl *HeldOnlyFn)(int);
  uint8_t *t = *xikit::game<uint8_t *>(0x1057876Cu);
  if (!t || !*reinterpret_cast<uint32_t *>(t + 0xC4) || !*xikit::game<void *>(0x10492E10u)) return false;
  if (!(uint8_t)reinterpret_cast<HasActorFn>(XI_GAME(0x10158470u))(t)) return false;
  reinterpret_cast<ApplyFn>(XI_GAME(0x10158DB0u))(t, 0);
  reinterpret_cast<HeldOnlyFn>(XI_GAME(0x10123EA0u))(0xE);  // as 0x1015879C: push 0xE, cdecl
  return true;
}


// ---- the cast bar (8 Dec; the GearSwap port's "casting in progress", docs/EQUIP.md 2.2)
// The window "menu    casttime" (name at 0x1035D2A8) is the object [0x1057817C]. Its open, 0x1012C1D0 (thiscall,
// ret 8; read 8 Dec from 6A995428's code): +0x20 = kind (dword), +0x14 = +0x18 = length (the int argument, 0 when
// negative, as a float). Per EQUIP.md 2.2: +0x18 counts down in ticks of 1/60 s, +0x1C = (+0x14 - +0x18) / +0x14, and
// the window closes at +0x18 <= 0; kind 0 is opened for a spell, 1 for an item use, 4 by the event code.
// Whether the window is open is asked of the menu manager by name, as the game does (0x100B0D66):
// Menu_FindByName 0x1015EC50 (stdcall, the name compared over 16 bytes; tree/src/TargetMenu.cpp), since whether +8
// returns to 0 at close was not read. Which spell and its target are not kept in this object.
// Call from the game's render thread (a mod's frame callback). Built and read only; not yet run in the game. In
// 6AE818B4 the kit's data ranges move 0x1057817C by +0x11B8 and 0x1035D2A8 by +0x1000 (builds/6AE818B4.json); the
// code there was not re-read.
struct CastBar { int kind; float total, left; };
inline bool cast_bar(CastBar *out) {
  typedef unsigned (__stdcall *FindFn)(char *);
  const uint8_t *o = *xikit::game<const uint8_t *>(0x1057817Cu);
  if (!o) return false;
  char name[] = "menu    casttime";
  if (!(uint8_t)reinterpret_cast<FindFn>(XI_GAME(0x1015EC50u))(name)) return false;
  if (out) {
    out->kind = *reinterpret_cast<const int32_t *>(o + 0x20);
    out->total = *reinterpret_cast<const float *>(o + 0x14);
    out->left = *reinterpret_cast<const float *>(o + 0x18);
  }
  return true;
}
// A spell's cast bar is up (kind 0, EQUIP.md 2.2)
inline bool casting_spell() { CastBar c; return cast_bar(&c) && c.kind == 0; }
// ---- (10 Dec, Prishe build plan 5.7) the game's open windows, walked as the game walks them (docs/build_research/B9.md
// sections 1 and 2, build 6A995428; 6AE818B4's manager 0x106229F0 is where the kit's data ranges put 0x10621838). The menu
// manager's list: [mgr+0] the first node, node +0 next, +0x10 the window, node byte +0x14 set = skipped (the game's
// iterators 0x10126520/0x10126550). Per window: +0x10 the state (0xE not open, 0 open: the only two values the menu unit
// writes), [+4]+0x46 the 16-character name (not NUL-terminated), +0x60 the layer byte, +0x34 the flags (meanings not
// known), +0x4C the selected item (1-based), +0x58 the item count, +0x6E closing, +0x70 dead, +0x8C..+0x92 the drawn
// position and size (512x448 units). [mgr+0x54] is the focused window (written only by SetFocus 0x1015E850). Read on
// the game's render thread (a mod's frame callback), as the game's own update changes the list there.
struct MenuInfo { const void *window; char name[17]; int state, layer, selected, items; uint32_t flags; bool closing, dead, focused; short x, y, w, h; };
inline int menus(MenuInfo *out, int max) {
  const uint8_t *mgr = xikit::game<uint8_t>(0x10621838u); int n = 0;
  const uint8_t *focus = *reinterpret_cast<const uint8_t *const *>(mgr + 0x54);
  for (const uint8_t *node = *reinterpret_cast<const uint8_t *const *>(mgr); node && n < max; node = *reinterpret_cast<const uint8_t *const *>(node)) {
    if (node[0x14]) continue;
    const uint8_t *w = *reinterpret_cast<const uint8_t *const *>(node + 0x10); if (!w) continue;
    MenuInfo &m = out[n++]; m.window = w; m.name[0] = 0;
    const uint8_t *def = *reinterpret_cast<const uint8_t *const *>(w + 4);
    if (def) { for (int i = 0; i < 16; i++) m.name[i] = static_cast<char>(def[0x46 + i]); m.name[16] = 0; }
    m.state = *reinterpret_cast<const int32_t *>(w + 0x10); m.layer = w[0x60]; m.flags = *reinterpret_cast<const uint32_t *>(w + 0x34);
    m.selected = *reinterpret_cast<const int16_t *>(w + 0x4C); m.items = *reinterpret_cast<const int16_t *>(w + 0x58);
    m.closing = w[0x6E] != 0; m.dead = w[0x70] != 0; m.focused = w == focus;
    m.x = *reinterpret_cast<const int16_t *>(w + 0x8C); m.y = *reinterpret_cast<const int16_t *>(w + 0x8E);
    m.w = *reinterpret_cast<const int16_t *>(w + 0x90); m.h = *reinterpret_cast<const int16_t *>(w + 0x92);
  }
  return n;
}
}  // namespace xiui
