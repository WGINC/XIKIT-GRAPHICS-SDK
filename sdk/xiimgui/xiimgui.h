// xiimgui.h -- Dear ImGui (sdk/imgui, v1.91.5) inside the game, for mods: a Direct3D 8 renderer and the input it needs.
// Plain C types only, so a mod's file that includes the game's headers (xikit_sdk.hpp) can include this too; the
// ImGui calls themselves (ImGui::Begin, ...) go in a file of the mod's own that includes "imgui.h" and not the game's
// headers (sdk/examples/imgui_panel.cpp and imgui_panel_ui.cpp show the split). Call everything on the render thread.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Once, when the device is known (the device the game draws with, IDirect3DDevice8*; and the game's window, HWND).
// Makes the ImGui context and the font texture. Returns 0 on success. Calling it again with another device (the game
// made a new one) frees the old objects and starts over.
int xiimgui_init(void *device, void *window);
// Each frame, before the mod's ImGui calls: the drawn size in pixels (xiui::render_target_size), the cursor in the
// same pixels (xiui::cursor; have_cursor 0 when the game has none), and whether the game's window has the keyboard.
// The left, right and middle buttons are read here (GetAsyncKeyState) while the window has the keyboard.
void xiimgui_new_frame(float width, float height, int have_cursor, int cursor_x, int cursor_y, int window_has_focus);
// After the mod's ImGui calls: draws them. The device's states, its vertex shader, stage 0's texture, the transforms
// and the viewport are as they were afterwards (a state block of all states, plus the ones it does not hold).
void xiimgui_render(void);
// The last xiimgui_render's windows drawn again (no new frame): for drawing them over something drawn after them.
void xiimgui_render_again(void);
// What ImGui wants this frame (set by xiimgui_new_frame and the mod's calls): the mouse over an ImGui window
// (keep the click from the game), keyboard input for a text field.
// The game's window has the keyboard (GetForegroundWindow), for xiimgui_new_frame's last argument.
int xiimgui_window_focused(void *window);
int xiimgui_wants_mouse(void);
int xiimgui_wants_keyboard(void);
// Typed characters and the mouse wheel come as window messages. xiimgui_window_message passes them on; a mod that
// subclasses the window (xiimgui_hook_window) has this done for it. Returns 1 when ImGui used the message and the
// game should not see it (only while xiimgui_wants_keyboard, for key and character messages).
int xiimgui_window_message(void *window, unsigned msg, uintptr_t wparam, intptr_t lparam);
// Subclass the game's window so that the messages above reach ImGui (SetWindowLongPtrW, chained with CallWindowProcW
// to what was there). xiimgui_unhook_window puts the previous procedure back if it is still the one this set; if
// another tool subclassed the window since, this one stays in that chain and only passes messages on, so the mod's DLL
// must then not be unloaded (a mod using the window hook should not be reloaded with mod_reload).
int xiimgui_hook_window(void *window);
void xiimgui_unhook_window(void);
// Free everything (xikit_mod_unload).
void xiimgui_shutdown(void);

#ifdef __cplusplus
}
#endif
