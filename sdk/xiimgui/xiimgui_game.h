// xiimgui_game.h -- Dear ImGui in the game the easy way (xiimgui_game.cpp): the kit's hooks for drawing over the
// interface and for keeping clicks on an ImGui window from the game, around a draw function of the mod's own.
// Plain C types; include it from the mod's file that has xikit_mod_init.
#pragma once
#include "../include/xikit_mod.h"
#ifdef __cplusplus
extern "C" {
#endif

// The mod's ImGui calls for one frame (ImGui::Begin ... ImGui::End), in a file that includes "imgui.h".
typedef void (*xiimgui_draw_fn)(void);

// Call once from xikit_mod_init. Hooks Menu_DrawLayers (draws after the game's interface windows), Cursor_EnterMode1
// and Cursor_ToggleFlag1 (the left button, kept from the game while the cursor is over an ImGui window) and
// Target_PickNearestToPoint (no world pick under an ImGui window). With kit API 5 these chain with other mods' hooks of
// the same functions (hotbar's, for one). window_messages 1 also subclasses the game's window for typed characters,
// keys and the wheel (xiimgui.h, xiimgui_hook_window). Returns XIKIT_OK or the first hook's error.
int xiimgui_game_install(const XikitHost *host, xiimgui_draw_fn draw, int window_messages);
// 0: draw nothing and take no clicks (the mod's own on/off); 1: as installed. While the player hides the interface,
// nothing is drawn either (xiui::interface_hidden).
void xiimgui_game_show(int on);
// Frames drawn so far, and whether the last frame's ImGui windows had the cursor (for a mod's tests).
long xiimgui_game_frames(void);
int xiimgui_game_had_mouse(void);
// Left presses kept from the game (over an ImGui window) and passed on to it, so far.
void xiimgui_game_clicks(long *kept, long *passed);
// (18 Dec, 4.43) right presses and wheel steps kept from the game over the windows, since loading
void xiimgui_game_kept_other(long *right, long *wheel);
// Tests only: treat the game's window as having the keyboard (a test host has no game window).
void xiimgui_game_force_focus(int on);
// (18 Dec) where ImGui's mouse comes from: 1 (the default) the Windows pointer over the game's window, scaled to the
// drawn size (xiimgui_system_cursor); 0 the game's own cursor (xiui::cursor), as before. Without a game window (a test
// host) the game's cursor is used either way.
void xiimgui_game_cursor_source(int system_pointer);
// This frame's windows drawn again, once, over whatever was drawn after Menu_DrawLayers (photo_mode's cover of the
// interface: photo_mode_cover in photo_mode.cpp). Call from xikit_mod_frame. Returns 1 if they were drawn, 0 if this
// frame drew none (hidden, interface hidden, or already drawn again).
int xiimgui_game_draw_again(void);
// (19 Dec, 4.41) tests only: treat a text field as having the keyboard; and the frames so far in which keys were kept
// from the game for a text field.
void xiimgui_game_force_text(int on);
long xiimgui_game_typing_frames(void);
// xikit_mod_unload: the ImGui objects freed and the window procedure put back.
void xiimgui_game_unload(void);
// (14 Dec) what the windows cost: the average ms per frame of building them (the draw function and ImGui's layout) and
// of drawing them (Direct3D) since the last call, and the last draw's Direct3D draw calls and vertices. Returns the
// number of frames averaged (0: none drawn since; the outputs are then not written).
int xiimgui_game_cost(double *build_ms, double *render_ms, long *calls, long *verts);

#ifdef __cplusplus
}
#endif
