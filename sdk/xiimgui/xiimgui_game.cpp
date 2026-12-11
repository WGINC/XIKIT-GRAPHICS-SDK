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
#include "xikit_sdk.hpp"
#include "xikit_ui.hpp"
#include "xiimgui.h"
#include "xiimgui_game.h"

static const XikitHost *g_host;
static xiimgui_draw_fn g_draw;
static int g_on = 1, g_msgs, g_had_mouse, g_swallow;
static volatile long g_kept, g_passed;           // left presses kept from the game, passed on to it
static volatile long g_frames;
static int g_force_focus;
static int g_drawn;                               // this frame's windows were drawn and not yet drawn again                         // tests: the window counts as having the keyboard

static xikit::fn<decltype(&Menu_DrawLayers)> prev_Draw;
static void __thiscall my_Draw(void *mng) {
  prev_Draw(mng);
  g_had_mouse = 0;
  if (!g_on || !g_draw || xiui::interface_hidden()) return;
  CDx *cdx = *xikit::game<CDx *>(0x1045666Cu);
  if (!cdx || !cdx->pDevice) return;
  void *wnd = xiui::window();
  if (xiimgui_init(cdx->pDevice, wnd) != 0) return;
  if (g_msgs && wnd) xiimgui_hook_window(wnd);
  float w = 640, h = 480; xiui::render_target_size(&w, &h);
  int x = 0, y = 0, have = xiui::cursor(&x, &y) ? 1 : 0;
  xiimgui_new_frame(w, h, have, x, y, g_force_focus || xiimgui_window_focused(wnd));
  g_draw();
  xiimgui_render();
  g_drawn = 1;
  g_had_mouse = xiimgui_wants_mouse();
  g_frames++;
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

extern "C" int xiimgui_game_install(const XikitHost *host, xiimgui_draw_fn draw, int window_messages) {
  g_host = host; g_draw = draw; g_msgs = window_messages;
  int r = XI_HOOK(host, Menu_DrawLayers, my_Draw, prev_Draw);
  if (!r) r = XI_HOOK(host, Target_PickNearestToPoint, my_Pick, prev_Pick);
  if (!r) r = XI_HOOK(host, Cursor_EnterMode1, my_Down, prev_Down);
  if (!r) r = XI_HOOK(host, Cursor_ToggleFlag1, my_Up, prev_Up);
  if (r) host->log("xiimgui: a hook was refused (%d): see the lines above", r);
  return r;
}
extern "C" void xiimgui_game_show(int on) { g_on = on; if (!on) g_had_mouse = 0; }
extern "C" long xiimgui_game_frames(void) { return g_frames; }
extern "C" int xiimgui_game_had_mouse(void) { return g_had_mouse; }
extern "C" void xiimgui_game_clicks(long *kept, long *passed) { *kept = g_kept; *passed = g_passed; }
extern "C" void xiimgui_game_force_focus(int on) { g_force_focus = on; }
extern "C" int xiimgui_game_draw_again(void) { if (!g_drawn) return 0; g_drawn = 0; xiimgui_render_again(); return 1; }
extern "C" void xiimgui_game_unload(void) { xiimgui_shutdown(); }
