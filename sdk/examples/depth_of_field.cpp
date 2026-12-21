// depth_of_field.cpp -- (14 Dec, Prishe build plan 4.10) depth of field on the world picture, before the interface.
// Build:  sdk/build_mod.sh depth_of_field.dll sdk/examples/depth_of_field.cpp      Needs d3d8on11 with depth_reads=1.
//
// Where (docs/build_research/B10b.md 1): the game's own depth blur (Post_DepthBlurComposite 0x1000AAB0) is dead in this
// build (g_depthBlurEnabled_Dead 0x10456AD8 is only ever set to 0). The world is finished in the scene texture handed to
// CDx::CompositeSceneToBackBuffer (0x1000C0B0, a1 + 4), after the post effects and before the menus, text and cursor.
// The depth surface is the one the game binds with that texture's level 0 (recorded by a SetRenderTarget hook, as
// depth_view.cpp does: that pairing is seen, not assumed). The distance comes from the camera [0x104568FC]: near +0x2DC,
// far +0x2E0 (B10b.md 1: 0.1 and 65535 unless a mod changes them; read each frame here). The shader:
// depth_of_field_hlsl.h.
//
// Settings: dof_on (0 off), dof_auto (1: focus on what is at the picture's centre; 0: at dof_focus), dof_focus (the
// distance, the game's units), dof_range (how far from the focus the blur is full), dof_blur (the most blur, pixels).
// Not known (B10b.md 1): whether the effects' shifted projection, the name plates or Post_Afterimage leave the depth as
// the world drew it; effects may therefore blur a little otherwise than the world around them.
#include "xikit_sdk.hpp"
#include "xikit_render.h"
#include "depth_of_field_hlsl.h"
XIKIT_MOD_GLOBALS

static const XikitHost *g_host;
static XikitRender g_r; static unsigned g_shader;
static IDirect3DSurface8 *volatile g_scene_lv, *volatile g_world_z;
static volatile long g_done, g_skipped;

static XI_DEVICE_FN(SetRenderTarget) prev_SetRenderTarget;
static int __stdcall my_SetRenderTarget(IDirect3DDevice8 *dev, IDirect3DSurface8 *rt, IDirect3DSurface8 *z) {
  if (rt && rt == g_scene_lv) g_world_z = z;
  return prev_SetRenderTarget(dev, rt, z);
}
static float camera_field(unsigned off, float dflt) {
  uint8_t *cam = *xikit::game<uint8_t *>(0x104568FCu);
  if (!cam) return dflt;
  float v; memcpy(&v, cam + off, 4); return v > 0 && v < 1e9f ? v : dflt;
}
extern "C" __declspec(dllexport) void dof_constants(float *c) {   // (also for tests) the 8 floats the pass is given
  c[0] = camera_field(0x2DC, 0.1f); c[1] = camera_field(0x2E0, 65535.0f);
  c[2] = g_host->setting_float("dof_focus", 10.0); c[3] = g_host->setting_float("dof_range", 20.0);
  c[4] = (float)g_host->setting_int("dof_blur", 6); c[5] = (float)g_host->setting_int("dof_auto", 1); c[6] = c[7] = 0;
}

static xikit::fn<decltype(&CDx::CompositeSceneToBackBuffer)> prev_Composite;
static int __thiscall my_Composite(CDx *self, int a1, int a2, int a3, int a4) {
  IDirect3DTexture8 *scene = a1 ? *reinterpret_cast<IDirect3DTexture8 **>(a1 + 4) : nullptr;
  IDirect3DSurface8 *lv = nullptr;
  if (scene && scene->GetType() == D3DRTYPE_TEXTURE && scene->GetSurfaceLevel(0, &lv) >= 0 && lv) {
    g_scene_lv = lv;
    IDirect3DSurface8 *z = g_world_z;
    if (g_host->setting_int("dof_on", 0) && orig::CEnv_IsStereoMode(g_pEnv) != 1) {
      float c[8]; dof_constants(c);
      if (z && c[4] >= 1 && g_r.PassDepth(g_shader, scene, z, lv, c, 2)) g_done++; else g_skipped++;
    }
    lv->Release();
  }
  return prev_Composite(self, a1, a2, a3, a4);
}

extern "C" __declspec(dllexport) void xikit_mod_frame(void *) {
  static unsigned n;
  if (++n % 1800 || !g_host->setting_int("dof_on", 0)) return;
  g_host->log("depth_of_field: %ld frames blurred, %ld not (no depth bound with the world yet, or depth_reads=0 in d3d8on11.ini) in the last 1800",
              (long)g_done, (long)g_skipped);
  g_done = g_skipped = 0;
}

extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host;
  host->declare_int("dof_on", 0, 0, 1, "1: depth of field on the world (needs d3d8on11 with depth_reads=1)");
  host->declare_int("dof_auto", 1, 0, 1, "1: focus on what is at the picture's centre; 0: at dof_focus");
  host->declare_float("dof_focus", 10.0, 0.1, 10000.0, "the distance in focus when dof_auto is 0 (the game's units)");
  host->declare_float("dof_range", 20.0, 0.1, 10000.0, "how far from the focus the blur is full");
  host->declare_int("dof_blur", 6, 1, 32, "the most blur, in pixels");
  if (!xikit_render_load(&g_r) || !g_r.PassDepth) { host->log("depth_of_field: the d3d8.dll in use has no depth passes (not d3d8on11): nothing done"); return 0; }
  g_shader = g_r.PassShader(k_dof_hlsl, (unsigned)(sizeof k_dof_hlsl - 1));
  if (!g_shader) { host->log("depth_of_field: the shader did not compile (d3d8on11.log says why): nothing done"); return 0; }
  if (XI_DEVICE_HOOK(host, SetRenderTarget, my_SetRenderTarget, prev_SetRenderTarget) != XIKIT_OK) return 1;
  return XI_HOOK(host, CDx::CompositeSceneToBackBuffer, my_Composite, prev_Composite);
}

XIKIT_MOD_INFO("depth_of_field", "1", 6, "Depth of field on the world picture (d3d8on11 with depth_reads=1)")
