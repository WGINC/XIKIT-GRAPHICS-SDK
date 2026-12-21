// xiimgui_d3d8.cpp -- Dear ImGui's renderer on Direct3D 8 and its input from Windows, for mods (xiimgui.h).
// Written for this SDK after Dear ImGui's own DirectX 9 backend (sdk/imgui, imgui_impl_dx9.cpp in v1.91.5), with
// the differences Direct3D 8 makes:
// - no scissor rectangle: each draw command's clip rectangle becomes the viewport, and the projection maps that
//   rectangle to the viewport, so what falls outside is clipped by the rasterizer;
// - SetVertexShader takes the FVF code; state blocks are tokens (CreateStateBlock, ApplyStateBlock, DeleteStateBlock);
// - DrawIndexedPrimitiveUP draws from the mod's own memory, so no vertex or index buffer is kept.
// Built in a file of its own (no game headers: they declare their own Direct3D 8 types).
#include <windows.h>
#include <d3d8.h>
#include <stdint.h>
#include <float.h>
#include <string.h>
#include <stdio.h>
#include "../imgui/imgui.h"
#include "xiimgui.h"

namespace {
struct Vtx { float x, y, z; DWORD col; float u, v; };
const DWORD kFVF = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;
IDirect3DDevice8 *g_dev;
IDirect3DTexture8 *g_font;
HWND g_wnd;
WNDPROC g_prev_proc;
bool g_passthrough;                     // unhooked while another procedure sat above ours: ours only passes on
bool g_ready;
Vtx *g_vb; int g_nvb;

bool make_font() {
  ImGuiIO &io = ImGui::GetIO();
  unsigned char *px; int w, h;
  io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
  if (FAILED(g_dev->CreateTexture(w, h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_font)) || !g_font) return false;
  D3DLOCKED_RECT lr;
  if (FAILED(g_font->LockRect(0, &lr, nullptr, 0))) { g_font->Release(); g_font = nullptr; return false; }
  for (int y = 0; y < h; y++) {                 // ImGui's RGBA bytes to D3DFMT_A8R8G8B8 (B, G, R, A in memory)
    const unsigned char *s = px + (size_t)y * w * 4; unsigned char *d = (unsigned char *)lr.pBits + (size_t)y * lr.Pitch;
    for (int x = 0; x < w; x++) { d[4 * x] = s[4 * x + 2]; d[4 * x + 1] = s[4 * x + 1]; d[4 * x + 2] = s[4 * x]; d[4 * x + 3] = s[4 * x + 3]; }
  }
  g_font->UnlockRect(0);
  io.Fonts->SetTexID((ImTextureID)(intptr_t)g_font);
  return true;
}
void free_objects() {
  if (g_font) { g_font->Release(); g_font = nullptr; }
  if (ImGui::GetCurrentContext()) ImGui::GetIO().Fonts->SetTexID(0);
}
inline DWORD argb(ImU32 c) {                    // ImGui packs R in the low byte (IM_COL32), D3DCOLOR has B there
  return (c & 0xFF00FF00u) | ((c & 0xFFu) << 16) | ((c >> 16) & 0xFFu);
}
void set_states(float L, float T, float R, float B, const ImVec2 &disp, const ImVec2 &clip0, const ImVec2 &clip1) {
  D3DVIEWPORT8 vp;
  vp.X = (DWORD)(clip0.x - disp.x); vp.Y = (DWORD)(clip0.y - disp.y);
  vp.Width = (DWORD)(clip1.x - clip0.x); vp.Height = (DWORD)(clip1.y - clip0.y); vp.MinZ = 0; vp.MaxZ = 1;
  g_dev->SetViewport(&vp);
  // the clip rectangle (in ImGui's coordinates, L..R x T..B) onto the whole viewport; half a pixel as Direct3D 8/9
  // place pixel centres (the DirectX 9 backend's same offset)
  float l = L + 0.5f, r = R + 0.5f, t = T + 0.5f, b = B + 0.5f;
  D3DMATRIX id = {{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}}};
  D3DMATRIX pr = {{{2.0f / (r - l), 0, 0, 0, 0, 2.0f / (t - b), 0, 0, 0, 0, 0.5f, 0, (l + r) / (l - r), (t + b) / (b - t), 0.5f, 1}}};
  g_dev->SetTransform(D3DTS_WORLD, &id); g_dev->SetTransform(D3DTS_VIEW, &id); g_dev->SetTransform(D3DTS_PROJECTION, &pr);
}
void common_states() {
  g_dev->SetVertexShader(kFVF);
  g_dev->SetPixelShader(0);
  g_dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
  g_dev->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
  g_dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
  g_dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
  g_dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
  g_dev->SetRenderState(D3DRS_ZENABLE, FALSE);
  g_dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
  g_dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
  g_dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
  g_dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
  g_dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
  g_dev->SetRenderState(D3DRS_RANGEFOGENABLE, FALSE);
  g_dev->SetRenderState(D3DRS_SPECULARENABLE, FALSE);
  g_dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
  g_dev->SetRenderState(D3DRS_CLIPPING, TRUE);
  g_dev->SetRenderState(D3DRS_LIGHTING, FALSE);
  g_dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
  g_dev->SetRenderState(D3DRS_TEXTUREFACTOR, 0xFFFFFFFF);
  g_dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
  g_dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  g_dev->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
  g_dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
  g_dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
  g_dev->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
  g_dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
  g_dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
  g_dev->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
  g_dev->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
  g_dev->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
  g_dev->SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
  g_dev->SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
  g_dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  g_dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
}
}  // namespace

static void make_context() {
  if (ImGui::GetCurrentContext()) return;
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr;                     // the mod keeps its own settings (xikit_mods.ini)
  io.BackendRendererName = "xiimgui_d3d8"; io.BackendPlatformName = "xiimgui_game";
  io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
}
extern "C" int xiimgui_add_icon_font(const char *path, float size) {
  make_context();
  ImGuiIO &io = ImGui::GetIO();
  FILE *f = path ? fopen(path, "rb") : nullptr; if (!f) return -1; fclose(f);
  if (io.Fonts->Fonts.empty()) io.Fonts->AddFontDefault();
  static const ImWchar ranges[] = { 0xE000, 0xF8FF, 0 };   // (static: ImGui keeps the pointer until the atlas is built)
  ImFontConfig c; c.MergeMode = true; c.PixelSnapH = true;
  float px = size > 0 ? size : 13.0f; c.GlyphMinAdvanceX = px;
  if (!io.Fonts->AddFontFromFileTTF(path, px, &c, ranges)) return -1;
  if (g_ready) {                                // the texture again, with the icons in it
    if (g_font) { g_font->Release(); g_font = nullptr; }
    io.Fonts->ClearTexData(); io.Fonts->Build();
    if (!make_font()) return -2;
  }
  return 0;
}
extern "C" int xiimgui_init(void *device, void *window) {
  if (g_ready && device == g_dev) return 0;
  if (g_ready) free_objects();
  g_dev = (IDirect3DDevice8 *)device; g_wnd = (HWND)window;
  if (!g_dev) return -1;
  make_context();
  if (!make_font()) return -2;
  g_ready = true;
  return 0;
}

extern "C" void xiimgui_new_frame(float width, float height, int have_cursor, int cx, int cy, int focus) {
  xiimgui_new_frame_f(width, height, have_cursor, (float)cx, (float)cy, focus);
}
extern "C" void xiimgui_new_frame_f(float width, float height, int have_cursor, float cx, float cy, int focus) {
  if (!g_ready) return;
  ImGuiIO &io = ImGui::GetIO();
  io.DisplaySize = ImVec2(width > 0 ? width : 640, height > 0 ? height : 480);
  static LARGE_INTEGER f, t0; LARGE_INTEGER now;
  if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0); }
  QueryPerformanceCounter(&now);
  float dt = (float)(now.QuadPart - t0.QuadPart) / (float)f.QuadPart; t0 = now;
  io.DeltaTime = dt > 0 ? (dt < 1 ? dt : 1) : 1.0f / 60;
  if (have_cursor) io.AddMousePosEvent(cx, cy); else io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
  io.AddMouseButtonEvent(0, focus && (GetAsyncKeyState(VK_LBUTTON) & 0x8000));
  io.AddMouseButtonEvent(1, focus && (GetAsyncKeyState(VK_RBUTTON) & 0x8000));
  io.AddMouseButtonEvent(2, focus && (GetAsyncKeyState(VK_MBUTTON) & 0x8000));
  static int last_focus = -1;                    // only a change: a focus-lost event every frame clears ImGui's hover
  if ((focus != 0) != last_focus) { io.AddFocusEvent(focus != 0); last_focus = focus != 0; }
  ImGui::NewFrame();
}

// Known (kit/xikit/test, modes igmod and prishert, under Wine's Direct3D 8 on OpenGL): once this has drawn, the test
// host is killed when it exits (exit 137), after every check passed. Without the draw calls (the state block, states,
// transforms and restores still done) it exits cleanly; without the font texture bound, or with DrawPrimitiveUP
// instead of DrawIndexedPrimitiveUP, it is still killed. The cause is not known, nor whether it happens on the game's
// own device (dgVoodoo, d3d8on11): the in-game tests ask for a quit with a panel shown.
static void draw_data(ImDrawData *dd);
extern "C" void xiimgui_render(void) {
  if (!g_ready) return;
  ImGui::Render();
  draw_data(ImGui::GetDrawData());
}
// (8 Dec, the owner: Phantasia hidden by photo_mode's cover) the last frame's windows drawn again, over whatever was
// drawn since: ImGui keeps the draw data of the last Render until the next NewFrame (imgui.h, GetDrawData)
extern "C" void xiimgui_render_again(void) { if (g_ready) draw_data(ImGui::GetDrawData()); }
// (14 Dec) the time in milliseconds, from kernel32's own QueryPerformanceCounter: this file includes windows.h. A file
// that does not (xiimgui_game.cpp, through xikit_sdk.hpp) gets the game's import slot for that name instead
// (tree/include/gfx_globals.hpp), which a test host that maps the game's DLL without its imports cannot call
extern "C" double xiimgui_now_ms(void) {
  static double per_ms; LARGE_INTEGER t;
  if (!per_ms) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); per_ms = (double)f.QuadPart / 1000.0; }
  QueryPerformanceCounter(&t); return (double)t.QuadPart / per_ms;
}
// (14 Dec, Prishe build plan 4.19) a picture as an ImGui texture: w x h pixels, 4 bytes each in B, G, R, A order (what
// D3DFMT_A8R8G8B8 keeps in memory: d3d8types.h, the format's bits A 31..24, R, G, B 7..0, little-endian), made MANAGED
// with one level; 0 when there is no device or it refuses. Free it with xiimgui_texture_free.
extern "C" void *xiimgui_texture_bgra(int w, int h, const unsigned char *bgra) {
  if (!g_dev || w <= 0 || h <= 0 || !bgra) return nullptr;
  IDirect3DTexture8 *t = nullptr;
  if (FAILED(g_dev->CreateTexture((UINT)w, (UINT)h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &t)) || !t) return nullptr;
  D3DLOCKED_RECT lr;
  if (FAILED(t->LockRect(0, &lr, nullptr, 0))) { t->Release(); return nullptr; }
  for (int y = 0; y < h; y++) memcpy((unsigned char *)lr.pBits + (size_t)y * lr.Pitch, bgra + (size_t)y * w * 4, (size_t)w * 4);
  t->UnlockRect(0);
  return t;
}
extern "C" void xiimgui_texture_free(void *tex) { if (tex) ((IDirect3DTexture8 *)tex)->Release(); }
static long g_calls, g_verts;   // (14 Dec) the last draw's draw calls and vertices (xiimgui_last_draw)
extern "C" void xiimgui_last_draw(long *calls, long *verts) { *calls = g_calls; *verts = g_verts; }
static void draw_data(ImDrawData *dd) {
  g_calls = 0; g_verts = dd ? dd->TotalVtxCount : 0;
  if (!dd || dd->DisplaySize.x <= 0 || dd->DisplaySize.y <= 0 || !dd->TotalVtxCount) return;
  DWORD sb = 0;
  if (FAILED(g_dev->CreateStateBlock(D3DSBT_ALL, &sb))) return;
  // what D3DSBT_ALL may leave out on some runtimes (the DirectX 9 backend keeps them too): transforms, viewport,
  // vertex shader, stage 0's texture
  D3DMATRIX w0, v0, p0; D3DVIEWPORT8 vp0; DWORD vs0 = 0; IDirect3DBaseTexture8 *t0 = nullptr;
  g_dev->GetTransform(D3DTS_WORLD, &w0); g_dev->GetTransform(D3DTS_VIEW, &v0); g_dev->GetTransform(D3DTS_PROJECTION, &p0);
  g_dev->GetViewport(&vp0); g_dev->GetVertexShader(&vs0); g_dev->GetTexture(0, &t0);
  common_states();
  if (g_nvb < dd->TotalVtxCount) { delete[] g_vb; g_nvb = dd->TotalVtxCount + 5000; g_vb = new Vtx[g_nvb]; }
  ImVec2 disp = dd->DisplayPos;
  for (int n = 0; n < dd->CmdListsCount; n++) {
    const ImDrawList *cl = dd->CmdLists[n];
    for (int i = 0; i < cl->VtxBuffer.Size; i++) {
      const ImDrawVert &s = cl->VtxBuffer[i];
      g_vb[i] = { s.pos.x, s.pos.y, 0.0f, argb(s.col), s.uv.x, s.uv.y };
    }
    for (int c = 0; c < cl->CmdBuffer.Size; c++) {
      const ImDrawCmd &cmd = cl->CmdBuffer[c];
      if (cmd.UserCallback) {
        if (cmd.UserCallback == ImDrawCallback_ResetRenderState) common_states(); else cmd.UserCallback(cl, &cmd);
        continue;
      }
      ImVec2 c0(cmd.ClipRect.x < disp.x ? disp.x : cmd.ClipRect.x, cmd.ClipRect.y < disp.y ? disp.y : cmd.ClipRect.y);
      ImVec2 c1(cmd.ClipRect.z > disp.x + dd->DisplaySize.x ? disp.x + dd->DisplaySize.x : cmd.ClipRect.z,
                cmd.ClipRect.w > disp.y + dd->DisplaySize.y ? disp.y + dd->DisplaySize.y : cmd.ClipRect.w);
      if (c1.x - c0.x < 1 || c1.y - c0.y < 1) continue;
      set_states(c0.x, c0.y, c1.x, c1.y, disp, c0, c1);
      g_dev->SetTexture(0, (IDirect3DBaseTexture8 *)(intptr_t)cmd.GetTexID());
      // (14 Dec, the owner: ImGui heavy while up) only the vertices this command's indices use: before, every command
      // passed all the vertices from its offset to the list's end, which a DrawIndexedPrimitiveUP may copy each call
      // (a list of many commands copied its vertices over and over)
      const ImDrawIdx *ix = cl->IdxBuffer.Data + cmd.IdxOffset; UINT lo = 0xFFFFFFFFu, hi = 0;
      for (unsigned k = 0; k < cmd.ElemCount; k++) { UINT v = ix[k]; if (v < lo) lo = v; if (v > hi) hi = v; }
      if (lo > hi) continue;
      g_dev->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, lo, hi - lo + 1, cmd.ElemCount / 3, ix,
                                    sizeof(ImDrawIdx) == 2 ? D3DFMT_INDEX16 : D3DFMT_INDEX32, g_vb + cmd.VtxOffset, sizeof(Vtx));
      g_calls++;
    }
  }
  g_dev->ApplyStateBlock(sb); g_dev->DeleteStateBlock(sb);
  g_dev->SetTransform(D3DTS_WORLD, &w0); g_dev->SetTransform(D3DTS_VIEW, &v0); g_dev->SetTransform(D3DTS_PROJECTION, &p0);
  g_dev->SetViewport(&vp0); g_dev->SetVertexShader(vs0); g_dev->SetTexture(0, t0);
  if (t0) t0->Release();
}

// (18 Dec, the owner: the bone list's entries did not respond) the Windows pointer in the render target's pixels.
// The game's cursor (xiui::cursor) is the game's own point, moved from WM_MOUSE* in interface units, with changes of 2
// or less held (docs/HOTBAR_CURSOR.md 1) and moved by the game to menu items: in the owner's 18 Dec log ImGui saw four
// presses at the same point while the pointer went to the list, so each press reopened it. The game presents with
// Present(NULL, NULL, 0, NULL) (CDx::Present, tree/src/CDx.cpp:288), and a NULL destination rectangle fills the whole
// client area (the D3D8 SDK's IDirect3DDevice8::Present), so a client pixel times (target size / client size) is the
// target pixel. 0 when the pointer is outside the client area or a call fails.
extern "C" int xiimgui_system_cursor(void *window, float width, float height, float *x, float *y) {
  POINT p; RECT r;
  if (!window || !GetCursorPos(&p) || !ScreenToClient((HWND)window, &p) || !GetClientRect((HWND)window, &r)) return 0;
  int cw = r.right - r.left, ch = r.bottom - r.top;
  if (cw <= 0 || ch <= 0 || p.x < 0 || p.y < 0 || p.x >= cw || p.y >= ch) return 0;
  *x = (float)p.x * width / (float)cw; *y = (float)p.y * height / (float)ch;
  return 1;
}
extern "C" void xiimgui_new_frame_f(float width, float height, int have_cursor, float cx, float cy, int focus);
extern "C" int xiimgui_window_focused(void *window) { return window && GetForegroundWindow() == (HWND)window; }
extern "C" int xiimgui_wants_mouse(void) { return g_ready && ImGui::GetIO().WantCaptureMouse; }
extern "C" int xiimgui_wants_keyboard(void) { return g_ready && ImGui::GetIO().WantCaptureKeyboard; }
extern "C" int xiimgui_wants_text(void) { return g_ready && ImGui::GetIO().WantTextInput; }

static ImGuiKey vk_key(WPARAM vk) {
  switch (vk) {
  case VK_TAB: return ImGuiKey_Tab; case VK_LEFT: return ImGuiKey_LeftArrow; case VK_RIGHT: return ImGuiKey_RightArrow;
  case VK_UP: return ImGuiKey_UpArrow; case VK_DOWN: return ImGuiKey_DownArrow; case VK_PRIOR: return ImGuiKey_PageUp;
  case VK_NEXT: return ImGuiKey_PageDown; case VK_HOME: return ImGuiKey_Home; case VK_END: return ImGuiKey_End;
  case VK_INSERT: return ImGuiKey_Insert; case VK_DELETE: return ImGuiKey_Delete; case VK_BACK: return ImGuiKey_Backspace;
  case VK_SPACE: return ImGuiKey_Space; case VK_RETURN: return ImGuiKey_Enter; case VK_ESCAPE: return ImGuiKey_Escape;
  case VK_CONTROL: return ImGuiKey_LeftCtrl; case VK_SHIFT: return ImGuiKey_LeftShift; case VK_MENU: return ImGuiKey_LeftAlt;
  default:
    if (vk >= 'A' && vk <= 'Z') return (ImGuiKey)(ImGuiKey_A + (int)(vk - 'A'));
    if (vk >= '0' && vk <= '9') return (ImGuiKey)(ImGuiKey_0 + (int)(vk - '0'));
    return ImGuiKey_None;
  }
}
extern "C" int xiimgui_window_message(void *window, unsigned msg, uintptr_t wp, intptr_t lp) {
  (void)window; (void)lp;
  if (!g_ready) return 0;
  ImGuiIO &io = ImGui::GetIO();
  switch (msg) {
  case WM_MOUSEWHEEL: io.AddMouseWheelEvent(0, (float)(short)HIWORD(wp) / WHEEL_DELTA); return io.WantCaptureMouse;
  case WM_CHAR: if (wp > 0 && wp < 0x10000) io.AddInputCharacterUTF16((unsigned short)wp); return io.WantCaptureKeyboard;
  case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP: {
    bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN; ImGuiKey k = vk_key(wp);
    if (k != ImGuiKey_None) io.AddKeyEvent(k, down);
    if (wp == VK_CONTROL) io.AddKeyEvent(ImGuiMod_Ctrl, down);
    if (wp == VK_SHIFT) io.AddKeyEvent(ImGuiMod_Shift, down);
    if (wp == VK_MENU) io.AddKeyEvent(ImGuiMod_Alt, down);
    return io.WantCaptureKeyboard;
  }
  }
  return 0;
}
static LRESULT CALLBACK sub_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
  if (!g_passthrough && xiimgui_window_message(w, m, wp, lp)) return 0;
  return CallWindowProcW(g_prev_proc, w, m, wp, lp);
}
extern "C" int xiimgui_hook_window(void *window) {
  if (g_prev_proc) { g_passthrough = false; return 0; }   // (still in the chain from before: active again)
  if (!window) return -1;
  g_prev_proc = (WNDPROC)SetWindowLongPtrW((HWND)window, GWLP_WNDPROC, (LONG_PTR)sub_proc);
  if (!g_prev_proc) return -1;
  g_wnd = (HWND)window;
  return 0;
}
extern "C" void xiimgui_unhook_window(void) {
  if (!g_prev_proc || !g_wnd) return;
  if ((WNDPROC)GetWindowLongPtrW(g_wnd, GWLP_WNDPROC) == sub_proc) { SetWindowLongPtrW(g_wnd, GWLP_WNDPROC, (LONG_PTR)g_prev_proc); g_prev_proc = nullptr; }
  else g_passthrough = true;                    // another tool subclassed after us and calls ours: ours stays, only passing
                                                // on (so this DLL must stay loaded: see xiimgui.h)
}
extern "C" void xiimgui_shutdown(void) {
  xiimgui_unhook_window();
  free_objects();
  if (ImGui::GetCurrentContext()) ImGui::DestroyContext();
  delete[] g_vb; g_vb = nullptr; g_nvb = 0; g_ready = false; g_dev = nullptr;
}
