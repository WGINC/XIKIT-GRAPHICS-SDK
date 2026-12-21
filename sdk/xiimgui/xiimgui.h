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
// (18 Dec) the same with the cursor in fractional pixels (xiimgui_system_cursor's).
void xiimgui_new_frame_f(float width, float height, int have_cursor, float cursor_x, float cursor_y, int window_has_focus);
// (18 Dec) the Windows pointer in the drawn size's pixels (the client area scaled to width x height: the game presents
// over the whole client area). 0 when it is outside the window's client area.
int xiimgui_system_cursor(void *window, float width, float height, float *x, float *y);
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
// (19 Dec, Prishe TODO 4.41) an ImGui text field has the keyboard (ImGuiIO::WantTextInput)
int xiimgui_wants_text(void);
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
// (14 Dec) the last draw: its Direct3D draw calls and ImGui vertices (to see what a panel costs)
void xiimgui_last_draw(long *calls, long *verts);
// (14 Dec) milliseconds from kernel32's QueryPerformanceCounter (for files that cannot include windows.h)
double xiimgui_now_ms(void);
// (14 Dec) a picture as an ImGui texture id (w x h, 4 bytes a pixel in B, G, R, A order), 0 on failure; free it after
void *xiimgui_texture_bgra(int w, int h, const unsigned char *bgra);
void xiimgui_texture_free(void *tex);
// (14 Dec, Prishe build plan 4.18) an icon font merged into ImGui's default font: a TrueType file read from disk (Font
// Awesome Free's fa-solid-900.ttf, SIL OFL 1.1, shipped unmodified beside the mod: its Reserved Font Name forbids a cut
// copy under that name), its private-use glyphs U+E000..U+F8FF at size pixels (0: the default font's 13), each icon
// as wide as it is high. Call it before or after xiimgui_init (after: the font texture is made again). Returns 0, -1
// when the file is not there or does not read, -2 when the texture could not be made again. xiimgui_icons.h names
// some of the icons (the font's own codepoints).
int xiimgui_add_icon_font(const char *ttf_path, float size);

#ifdef __cplusplus
}
#endif
