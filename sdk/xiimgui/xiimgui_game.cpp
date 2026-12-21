// xiimgui_game.cpp -- xiimgui_game.h: Dear ImGui over the game's interface, with the clicks on it kept from the game.
// Built with the game's headers; the ImGui and Direct3D 8 side is xiimgui_d3d8.cpp. The game facts are hotbar.cpp's
// (sdk/examples/hotbar.cpp and its first comment):
// - Menu_DrawLayers draws the interface windows; drawing after it puts the mod's windows over them, in the device
//   state the game's menus leave.
// - The window procedure turns WM_LBUTTONDOWN into Cursor_EnterMode1 and WM_LBUTTONUP into Cursor_ToggleFlag1, and
//   DirectInput's left button goes to the same two (Input_DispatchButtons): not calling them keeps a click from the
//   game. A press kept is kept with its release.
// - Target_PickNearestToPoint picks the world under the cursor; hotbar answers 0 with the object's +0x55 cleared over
//   its bars, so the game targets nothing behind them.
// - (18 Dec, Prishe TODO 4.43; docs/INPUT.md 3e) the right button and the wheel the same way: both the window procedure
//   and DirectInput's path give the right button to Cursor_EnterMode2 / Cursor_ToggleFlag2 (0x10124A00, 0x10124AB0)
//   and the wheel to 0x1025E210 (the camera's wheel accumulator; the kit calls it FontGlyphCache_AddToCounter), all
//   pop 0. Over a window with the mouse these are not called. These three hooks are optional: refused, the log says so
//   and the rest works as before.
#include "xikit_sdk.hpp"
#include "xikit_ui.hpp"
#include "xiimgui.h"
#include "xiimgui_game.h"

static const XikitHost *g_host;
static xiimgui_draw_fn g_draw;
static int g_on = 1, g_msgs, g_had_mouse, g_swallow;
static volatile long g_kept, g_passed;           // left presses kept from the game, passed on to it
static int g_swallow_right; static volatile long g_kept_right, g_kept_wheel;   // (18 Dec, 4.43)
static volatile long g_frames;
static int g_force_focus;
static int g_force_text;                          // tests: a text field counts as having the keyboard (4.41)
static int g_cursor_source = 1;                   // (18 Dec) 1: the Windows pointer, 0: the game's cursor
static int g_drawn;                               // this frame's windows were drawn and not yet drawn again                         // tests: the window counts as having the keyboard

// (14 Dec, the owner: "IMGUI degrades performance heavily while it is up") what the windows cost each frame: building
// them (the mod's draw function, ImGui's layout) and drawing them (Direct3D), averaged over the frames since the last
// read, with the last draw's calls and vertices. The kit's per-mod cost does not see this: it runs inside the game's
// Menu_DrawLayers, not in the mod's frame callback.
// (The time is xiimgui_now_ms: this file's QueryPerformanceCounter would be the game's import slot, xiimgui.h.)
static double g_build_ms, g_render_ms; static long g_cost_frames;
static void cost_add(double a, double b, double c) { g_build_ms += b - a; g_render_ms += c - b; g_cost_frames++; }
extern "C" int xiimgui_game_cost(double *build_ms, double *render_ms, long *calls, long *verts) {
  int n = (int)g_cost_frames; if (!n) return 0;
  *build_ms = g_build_ms / n; *render_ms = g_render_ms / n; xiimgui_last_draw(calls, verts);
  g_build_ms = g_render_ms = 0; g_cost_frames = 0;
  return n;
}
// (19 Dec, Prishe TODO 4.41) while an ImGui text field has the keyboard (WantTextInput, as of this frame's windows) every
// key is kept from the game (xiui::take_keys, user 3; with kit API 8 the kit owns the wrap), so typing a name does not
// also walk the character, open menus or run macros: the game reads its keys from DirectInput, not from the window
// messages xiimgui swallows (docs/INPUT.md 8). Given back when the field lets go, the windows are hidden, or the mod
// unloads.
static int g_typing; static volatile long g_typing_frames;
static void typing_keys(int typing) {
  if (typing) g_typing_frames++;
  if (typing == g_typing) return;
  g_typing = typing;
  static uint8_t all[256]; if (!all[1]) memset(all, 1, sizeof all);
  xiui::take_keys(typing ? all : nullptr, 3);
}
static int draw_windows(void *mng);
static xikit::fn<decltype(&Menu_DrawLayers)> prev_Draw;
static void __thiscall my_Draw(void *mng) {
  prev_Draw(mng);
  g_had_mouse = 0;
  int typing = 0;
  if (draw_windows(mng)) typing = xiimgui_wants_text() || g_force_text;
  typing_keys(typing);
}
static int draw_windows(void *mng) {               // 1: this frame's windows drawn
  (void)mng;
  if (!g_on || !g_draw || xiui::interface_hidden()) return 0;
  CDx *cdx = *xikit::game<CDx *>(0x1045666Cu);
  if (!cdx || !cdx->pDevice) return 0;
  void *wnd = xiui::window();
  if (xiimgui_init(cdx->pDevice, wnd) != 0) return 0;
  if (g_msgs && wnd) xiimgui_hook_window(wnd);
  float w = 640, h = 480; xiui::render_target_size(&w, &h);
  // (18 Dec) the mouse ImGui sees: the Windows pointer over the game's window (xiimgui_system_cursor), the game's own
  // cursor only where there is no window (the kit's test host) or cursor_source 0 asks for it.
  float fx = 0, fy = 0; int have = 0;
  if (g_cursor_source && wnd) have = xiimgui_system_cursor(wnd, w, h, &fx, &fy);
  else { int x = 0, y = 0; have = xiui::cursor(&x, &y) ? 1 : 0; fx = (float)x; fy = (float)y; }
  double q0 = xiimgui_now_ms(), q1, q2;
  xiimgui_new_frame_f(w, h, have, fx, fy, g_force_focus || xiimgui_window_focused(wnd));
  g_draw();
  q1 = xiimgui_now_ms();
  xiimgui_render();
  q2 = xiimgui_now_ms();
  cost_add(q0, q1, q2);
  g_drawn = 1;
  g_had_mouse = xiimgui_wants_mouse();
  g_frames++;
  return 1;
}
static xikit::fn<decltype(&Target_PickNearestToPoint)> prev_Pick;
static bits32 __thiscall my_Pick(void *self) {
  if (g_had_mouse) { *(reinterpret_cast<uint8_t *>(self) + 0x55) = 0; return 0; }
  return prev_Pick(self);
}
static xikit::fn<decltype(&Cursor_EnterMode1)> prev_Down;
static void __thiscall my_Down(void *self) {
  if (g_had_mouse) { g_swallow = 1; g_kept++; return; }
  g_passed++;
  prev_Down(self);
}
static xikit::fn<decltype(&Cursor_ToggleFlag1)> prev_Up;
static void __thiscall my_Up(void *self) {
  if (g_swallow) { g_swallow = 0; return; }
  prev_Up(self);
}
static xikit::fn<decltype(&Cursor_EnterMode2)> prev_RDown;
static void __thiscall my_RDown(void *self) {
  if (g_had_mouse) { g_swallow_right = 1; g_kept_right++; return; }
  prev_RDown(self);
}
static xikit::fn<decltype(&Cursor_ToggleFlag2)> prev_RUp;
static void __thiscall my_RUp(void *self) {
  if (g_swallow_right) { g_swallow_right = 0; return; }
  prev_RUp(self);
}
static xikit::fn<decltype(&FontGlyphCache_AddToCounter)> prev_Wheel;
static void __cdecl my_Wheel(int steps) {
  if (g_had_mouse) { g_kept_wheel++; return; }
  prev_Wheel(steps);
}

extern "C" int xiimgui_game_install(const XikitHost *host, xiimgui_draw_fn draw, int window_messages) {
  g_host = host; g_draw = draw; g_msgs = window_messages;
  xiui::keys_init(host);                         // (19 Dec, 4.42) kit API 8: the kit owns the keys taken
  int r = XI_HOOK(host, Menu_DrawLayers, my_Draw, prev_Draw);
  if (!r) r = XI_HOOK(host, Target_PickNearestToPoint, my_Pick, prev_Pick);
  if (!r) r = XI_HOOK(host, Cursor_EnterMode1, my_Down, prev_Down);
  if (!r) r = XI_HOOK(host, Cursor_ToggleFlag1, my_Up, prev_Up);
  if (r) host->log("xiimgui: a hook was refused (%d): see the lines above", r);
  if (!r) {   // (18 Dec, 4.43) the right button and the wheel: optional
    int a = XI_HOOK(host, Cursor_EnterMode2, my_RDown, prev_RDown);
    int b = a ? a : XI_HOOK(host, Cursor_ToggleFlag2, my_RUp, prev_RUp);
    int c = XI_HOOK(host, FontGlyphCache_AddToCounter, my_Wheel, prev_Wheel);
    if (a || b) host->log("xiimgui: the right button's hooks were refused (%d %d): it still reaches the game over the windows", a, b);
    if (c) host->log("xiimgui: the wheel's hook (0x1025E210) was refused (%d): it still reaches the camera over the windows", c);
  }
  return r;
}
extern "C" void xiimgui_game_show(int on) { g_on = on; if (!on) g_had_mouse = 0; }
extern "C" long xiimgui_game_frames(void) { return g_frames; }
extern "C" int xiimgui_game_had_mouse(void) { return g_had_mouse; }
extern "C" void xiimgui_game_clicks(long *kept, long *passed) { *kept = g_kept; *passed = g_passed; }
extern "C" void xiimgui_game_kept_other(long *right, long *wheel) { *right = g_kept_right; *wheel = g_kept_wheel; }   // (18 Dec, 4.43)
extern "C" void xiimgui_game_force_focus(int on) { g_force_focus = on; }
extern "C" void xiimgui_game_cursor_source(int system_pointer) { g_cursor_source = system_pointer != 0; }
extern "C" int xiimgui_game_draw_again(void) { if (!g_drawn) return 0; g_drawn = 0; xiimgui_render_again(); return 1; }
extern "C" void xiimgui_game_force_text(int on) { g_force_text = on; }
extern "C" long xiimgui_game_typing_frames(void) { return g_typing_frames; }
extern "C" void xiimgui_game_unload(void) { typing_keys(0); xiimgui_shutdown(); }
