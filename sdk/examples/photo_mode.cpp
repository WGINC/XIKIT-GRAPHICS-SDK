// photo_mode.cpp -- an example mod: a photo mode. A free camera that orbits the game's own, the interface hidden,
// and a picture of the world without the interface. Build:
//   sdk/build_mod.sh photo_mode.dll sdk/examples/photo_mode.cpp sdk/examples/photo_mode_core.cpp
//
// The camera. Camera_ApplyViewProjection (0x10015510, Frame_Render) asks the camera controller whether it moved
// (Camera_DiffersFromSaved, 0x10021AE0: its eye at +0x44 and look-at point at +0x50 against the copies at +0x60 and
// +0x6C), and if so Camera_SnapshotState (0x10021B70, tree/src/ActorCamera.cpp) builds the view at controller +4 with
// Camera_BuildLookAtView (eye +0x44, look-at +0x50, roll +0x5C), saves the copies, and the view goes to CDx::SetTransform
// (VIEW); MoDX_Update and Camera_SetupMatrices then cache it for the billboards and the effects. This mod hooks
// Camera_SnapshotState: while photo mode is on it puts its own eye in +0x44 for the game's build and the game's eye
// back afterwards. The saved copy then holds the mod's eye, so the controller "differs" every frame and the view is
// rebuilt every frame while photo mode is on, and once more when it is turned off.
// (28 Nov, the owner's run: "the photo mode camera features all don't work"; every setting reached the kit, the hook
// was in) Camera_ApplyViewProjection calls Camera_SnapshotState only when Camera_DiffersFromSaved says the camera
// moved, or when the controller's byte +0xF4 is set (0x1001553C reads it, 0x1001554B clears it before the build). A
// camera that has not moved is never rebuilt, so photo mode turned on while the camera stood still (the panel open)
// never reached this hook, and nothing changed. Camera_PlaceRelativeToActor (0x10021680) sets +0xF4 to 1 after it
// places the camera (0x100218E8, after its own Camera_SnapshotState), so that the next frame's view is built: the game's own request. The mod now sets
// it in its frame while photo mode is on and once when it is turned off, on the controller Camera_GetField50
// (0x10015250: [g_pCamera] + 0x50, g_pCamera at 0x104568FC) returns. That this was the cause in the owner's run is not known (the log has no
// line from the hook): the mod now logs once each time the camera is taken.
// The mod's eye: the game's eye orbited about the game's look-at point (photo_yaw, photo_pitch in degrees), its
// distance scaled (photo_dist percent), and raised along the game's Y axis (photo_raise, hundredths of a unit; which
// sign is up was not checked). What the game culls with: the zone's culling frustum and the actors' depth test are
// built from the view last set on the device (CDx::GetTransformCached(2): 0x1017BEFC in XiZone_Draw, 0x100C7C3C in
// CXiSkeletonActor_OnMove), and Camera_ApplyViewProjection sets it at the end of Frame_Render (0x10012E1E), before
// the next frame's XiZone::DrawScene (0x10011C97). So the zone and the actors are culled with this mod's eye, not the
// game's (sdk/examples/camera_view.cpp, draw_percent, has the distances). Not read: whether any other drawing
// (effects, the sky) culls with a camera copy of its own. The camera's collision with walls is the game's eye's only.
//
// The picture and the interface. CDx::CompositeSceneToBackBuffer (0x1000C0B0) is handed the world as it will be shown,
// before the interface (sdk/examples/scene_tint.cpp says how that is known: the texture at its first argument + 4).
// photo_shot=1 (or /photo shot) writes that texture to <kit folder>\screenshots\photo_<time>.bmp
// and sets photo_shot back to 0. photo_hide_ui=1 (back to 0 at each start) draws the same texture over the whole frame after the game has
// drawn it (xikit_mod_frame, before Present), so the interface is covered; the game's interface code runs as usual.
//
// Commands (typed in the chat line; xikit_cmd.hpp): /photo (on <-> off), /photo on, /photo off, /photo shot,
// /photo ui (the interface covered <-> not), /photo turn <degrees>, /photo tilt <degrees>, /photo dist <percent>,
// /photo raise <hundredths>, /photo reset; (2 Dec) /photo free (free flight on <-> off), /photo move <forward> [side]
// [up] (hundredths), /photo look <degrees>, /photo lookup <degrees>, /photo roll <degrees>, /photo names, /photo arrow. Each writes the settings above (so they last and xikit_mods.ini shows
// them); the kit reads them back within 30 frames. "/photo" is not one of the game's commands: the game's own are
// "/word" strings in FFXiMain.dll, and it is not among them. (14 Dec) Keys: only while flying (fly_keys).
//
// Tested offline (kit/xikit/test, mode phomod): the game's own Camera_SnapshotState on a controller: the view it
// builds has the mod's eye, the game's eye is put back; a picture of a texture read back from the file; the cover
// drawn over a render target and read back. Not yet run in the game.
//
// (2 Dec, Prishe PHOTO_MODE.md G2: free flight) photo_free=1 detaches the camera: in the first build of the view after
// it is set (photo on), the mod's eye of that moment (the orbit's) and its direction to the game's look-at point are
// written to photo_fx/fy/fz (hundredths of a unit), photo_fyaw/photo_fpitch (degrees, ph_dir_angles) and photo_free
// becomes 2. While photo_free is 2 the eye is photo_fx/fy/fz and the look-at point is the eye plus the direction
// (photo_fyaw, photo_fpitch) times the game's own eye-to-look-at distance (Camera_BuildLookAtView, 0x10021C10, takes
// the direction from the two points and normalises it, so the distance only keeps the two points apart as the game
// does). A saved position is flown from as it is by writing photo_free=2 with it. photo_step_fwd/side/up (hundredths;
// written by /photo move or Prishe's Studio tab) move it along the view, the horizontal and the game's Y axis and
// are set back to 0 (ph_step; which side is the screen's right and whether +Y is up was not checked: a run says).
// Collision: Camera_SnapshotState (0x10021B70) and Camera_BuildLookAtView only build the view from the controller's
// eye, look-at and roll (tree/src/ActorCamera.cpp, gate PASS); neither reads the zone, so the mod's eye, put in for
// that build only, is never pushed out of walls: the game's own camera (and its collision) goes on following the
// player at +0x44, which the mod puts back. What keeps using the game's eye: whatever reads the controller's +0x44
// outside this build, e.g. ZoneMap_UpdateOrbit (0x10187720) places the zone's two light positions 900 and 1000
// units from Camera_GetField50()+0x44 (tree/src/ZoneMap.cpp); the sound's listener was not read.
// photo_roll (degrees, both modes) is added to the controller's roll +0x5C for the build (Camera_BuildLookAtView
// rotates the up vector +0xA8 about Z by it, Mat4_PostRotateZ 0x10027C20: sin and cos of the value, radians) and
// put back.
//
// (2 Dec, G3: each part of the interface) photo_hide_names=1: the nameplates. Each skeleton actor's
// CXiSkeletonActor::OnDrawName (0x100D0510, in seven actor vtables) draws the name through
// CXiSkeletonActor::DrawNameIfVisible (0x100D0880: __thiscall, 5 arguments, ret 0x14 (data/purges.json); it calls
// Actor_DrawWorldText only while the actor's +0xB2 is 0; its only caller is OnDrawName at 0x100D068C, which then calls
// the actor's virtual +0xD0, so its eax is not used) and the second string (a marker of at most two characters,
// xikit_state.hpp) through CXiSkeletonActor_DrawName2IfVisible (0x100D08B0, ret 0xC; only caller 0x100D06BF). The mod
// skips both: the first with a plain hook; the second has manifest flag 8 (OnDrawName returns its eax, which on the
// game's own skip path, 0x100D08B8 -> 0x100D08D1, is eax as it came in), so it is an assembly stub through
// hook_keeping_registers that does what that path does: `ret 0xC` with every general register untouched.
// photo_hide_arrow=1: the target arrow. The target window's handler (vtable 0x10334F18) draws it in its slot +0x10
// (0x101501A0, disassembly 0x1015051C..0x10150555: the arrow's shape through 0x1011FC80 at the shorts +0xBC, +0xBE,
// only when +0xBC is not 0) and TargetMenu_UpdateTargetMarker (0x10150090, slot +0x28, ret 4) writes +0xBC/+0xBE from
// the target's screen position, or 0 when there is no target (its own "no arrow" value). The stub runs the game's
// UpdateTargetMarker (it has manifest flag 8: it hands eax on to Camera_GetFrameScale, 0x101500EB, so the stub
// keeps every register as the game's code leaves it, hook_keeping_registers) and then, when the handler's +0x65 is 0
// (the only branch in which the draw reaches the arrow, 0x101501AC), writes 0 to +0xBC. So the arrow is not drawn and
// the rest of the target window is. Not hidden: the sub-target's second arrow (drawn at +0xC0/+0xC2 while +0xB8 is
// set; +0xB8 also chooses a colour and changes the target actor's +0x88 at 0x101504C5..0x10150516, so it is left
// alone). Whether the owner's "target ring" is this arrow is for the owner to say: no ring is drawn by this code.
// Within the handler's vtable functions only UpdateTargetMarker writes +0xBC (0x101500D9, and through its pointer
// argument to Target_GetPosShortsMainOrSub); the dword writes at +0xBC in 0x10151380..0x10151920 are other functions
// whose object was not checked.
#include "xikit_sdk.hpp"
#include "xikit_cmd.hpp"
#include "xikit_ui.hpp"
#include "photo_mode_core.h"
#include "xikit_render.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
extern "C" __declspec(dllimport) unsigned long __stdcall GetTickCount(void);   // kernel32 (the SDK headers stand in for windows.h)
XIKIT_MOD_GLOBALS

static const XikitHost *g_host;
static IDirect3DTexture8 *g_world;                           // the last world texture (a reference held)
static void log_line(const char *s) { g_host->log("%s", s); }
static bool photo_on() { return g_host->setting_int("photo", 0) != 0; }
static bool g_cover_given;                                  // photo_mode_cover drew the cover since this mod's last frame
// (8 Dec) set back to 0 at the start: set_int writes the file and the value read here follows at the kit's next read
// (within 30 frames: kit/xikit/xikit.c, host_set_int), so until it reads 0 the cover counts as off
// (or 2 s have passed: a cover turned on by another program, Prishe's panel, in that time is then seen)
static bool g_hide_reset; static unsigned long g_hide_reset_at;
static bool hide_on() {
  bool v = g_host->setting_int("photo_hide_ui", 0) != 0;
  if (g_hide_reset) { if (!v || GetTickCount() - g_hide_reset_at > 2000) g_hide_reset = false; else return false; }
  return v;
}

static int ival(const char *k, int d) { return g_host->setting_int(k, d); }
static int iround(double v) { return (int)(v < 0 ? v - 0.5 : v + 0.5); }
static bool g_taken, g_was_on;                              // the camera taken since photo mode was turned on; photo mode last frame
// (14 Dec, the owner: WASD did not move the free camera) keys fly it while photo_free is 2: the place and direction kept
// here while keys are held (writing the settings each frame would write xikit_mods.ini each frame), and written to
// photo_fx/fy/fz, photo_fyaw/fpitch 0.3 s after the last key
static bool g_kf; static float g_kp[3], g_kyaw, g_kpitch;
static xikit::fn<decltype(&Camera_SnapshotState)> prev_Snap;
static int __thiscall my_Snap(void *ctl) {
  if (!ctl || !photo_on()) return prev_Snap(ctl);
  float *eye = reinterpret_cast<float *>(reinterpret_cast<char *>(ctl) + 0x44), *at = reinterpret_cast<float *>(reinterpret_cast<char *>(ctl) + 0x50);
  float *roll = reinterpret_cast<float *>(reinterpret_cast<char *>(ctl) + 0x5C);
  float game[3] = { eye[0], eye[1], eye[2] }, gat[3] = { at[0], at[1], at[2] }, groll = *roll, mine[3], look[3] = { at[0], at[1], at[2] };
  ph_orbit(game, at, (float)ival("photo_yaw", 0), (float)ival("photo_pitch", 0), (float)ival("photo_dist", 100), ival("photo_raise", 0) / 100.0f, mine);
  int fm = ival("photo_free", 0);
  if (fm == 1) {                                             // free flight starts where the camera is
    float y, p; ph_dir_angles(mine, at, &y, &p);
    g_host->set_int("photo_fx", iround(mine[0] * 100.0)); g_host->set_int("photo_fy", iround(mine[1] * 100.0)); g_host->set_int("photo_fz", iround(mine[2] * 100.0));
    g_host->set_int("photo_fyaw", iround(y)); g_host->set_int("photo_fpitch", iround(p) > 89 ? 89 : iround(p) < -89 ? -89 : iround(p));
    g_host->set_int("photo_free", 2); fm = 2;
    g_host->log("photo_mode: free flight from (%.2f %.2f %.2f), yaw %.1f, pitch %.1f", mine[0], mine[1], mine[2], y, p);
  }
  if (fm == 2) {
    float d[3]; ph_dir((float)ival("photo_fyaw", 0), (float)ival("photo_fpitch", 0), d);
    double dx = gat[0] - game[0], dy = gat[1] - game[1], dz = gat[2] - game[2], r = __builtin_sqrt(dx * dx + dy * dy + dz * dz);
    if (r < 1e-3) r = 1.0;
    mine[0] = ival("photo_fx", 0) / 100.0f; mine[1] = ival("photo_fy", 0) / 100.0f; mine[2] = ival("photo_fz", 0) / 100.0f;
    if (g_kf) { ph_dir(g_kyaw, g_kpitch, d); for (int i = 0; i < 3; i++) mine[i] = g_kp[i]; }   // (14 Dec) flying by keys
    for (int i = 0; i < 3; i++) look[i] = (float)(mine[i] + d[i] * r);
  }
  for (int i = 0; i < 3; i++) { eye[i] = mine[i]; at[i] = look[i]; }
  *roll = groll + (float)(ival("photo_roll", 0) * 3.14159265358979323846 / 180.0);
  if (!g_taken) { g_taken = true; g_host->log("photo_mode: the camera taken: the game's eye (%.1f %.1f %.1f), the mod's (%.1f %.1f %.1f)%s", game[0], game[1], game[2], mine[0], mine[1], mine[2], fm == 2 ? " (free flight)" : ""); }
  int r = prev_Snap(ctl);                                    // the game's build of the view, from the mod's eye
  for (int i = 0; i < 3; i++) { eye[i] = game[i]; at[i] = gat[i]; }   // (the copies at +0x60.. keep the mod's: rebuilt next frame)
  *roll = groll;
  return r;
}

// (2 Dec, G3) the nameplate: skipped while photo_hide_names is 1
static volatile int g_hide_names_now;
static xikit::fn<decltype(&CXiSkeletonActor::DrawNameIfVisible)> prev_Name;
static void __thiscall my_Name(void *self, undefined4 *pos, char *text, float a, uint32_t b, uint32_t c) {
  if (g_hide_names_now) return;
  prev_Name(self, pos, text, a, b, c);
}
// the second string and the target arrow: assembly stubs (see the top) through hook_keeping_registers
extern "C" {
volatile int g_ph_hide_names, g_ph_hide_arrow;
void *g_ph_name2_prev, *g_ph_arrow_prev, *g_ph_arrow_self;
void ph_name2_stub(void); void ph_arrow_stub(void);
}
__asm__(".globl _ph_name2_stub\n_ph_name2_stub:\n\t"
        "cmpl $0, _g_ph_hide_names\n\tjne 1f\n\tjmp *_g_ph_name2_prev\n"
        "1:\tret $12\n");
__asm__(".globl _ph_arrow_stub\n_ph_arrow_stub:\n\t"
        "movl %ecx, _g_ph_arrow_self\n\t"            // the handler (thiscall)
        "pushl 4(%esp)\n\tcall *_g_ph_arrow_prev\n\t"  // the game's UpdateTargetMarker, every register as given; it pops its argument
        "pushfl\n\tcmpl $0, _g_ph_hide_arrow\n\tje 1f\n\t"
        "pushl %eax\n\tmovl _g_ph_arrow_self, %eax\n\t"
        "cmpb $0, 0x65(%eax)\n\tjne 2f\n\tmovw $0, 0xbc(%eax)\n"
        "2:\tpopl %eax\n"
        "1:\tpopfl\n\tret $4\n");

// (7 Dec, Prishe G5; docs/SHOTS_LARGE_ALPHA.md T1) photo_shot_alpha=1: the shot as a 32-bit picture whose alpha is the
// world's depth mask. Frame_Render clears the world depth to 1.0 (tree/src/FrameRender.cpp:158) and the sky dome draws
// with depth writes off (its state tables 0x10351DB8, 0x10351E4C: ZWRITEENABLE 0), so a pixel whose depth is still 1.0
// at the composite had no depth-writing draw: the sky or the clear colour (or a draw that writes no depth: particles,
// some effects, cut out with the sky; the doc's risk). The world's depth surface is the one the game binds with the
// scene texture's level 0 (recorded at SetRenderTarget, as sdk/examples/depth_view.cpp does: the pairing is seen, not
// assumed); one D8ON11_PassDepth (xikit_render.h) writes rgb = the world, a = depth < 1 into a render-target texture
// of this mod's at the world's size, read back as the shot reads the world. d3d8on11 with depth_reads=1 only: on any
// other d3d8.dll, or without depth reads (PassDepth refused), the plain 24-bit shot is written and the log says why.
// The sky is not hidden for that frame (no tested way here): edge pixels keep their sky colour (the doc's T2).
static XikitRender g_r; static unsigned g_alpha_shader;
static IDirect3DSurface8 *volatile g_scene_lv, *volatile g_world_z;   // compared by address only (not referenced)
static const char *k_alpha_hlsl =
  "Texture2D src : register(t0); Texture2D<float> dep : register(t1); SamplerState smp : register(s0);\n"
  "float4 ps(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {\n"
  "  uint w, h; dep.GetDimensions(w, h); float z = dep.Load(int3(uv * float2(w, h), 0));\n"
  "  return float4(src.Sample(smp, uv).rgb, z < 1.0 ? 1.0 : 0.0);\n"
  "}\n";
static XI_DEVICE_FN(SetRenderTarget) prev_SetRenderTarget;
static int __stdcall my_SetRenderTarget(IDirect3DDevice8 *dev, IDirect3DSurface8 *rt, IDirect3DSurface8 *z) {
  if (rt && rt == g_scene_lv) g_world_z = z;
  return prev_SetRenderTarget(dev, rt, z);
}
static int __stdcall pass_depth(unsigned sh, void *src, void *z, void *dst, const float *c, unsigned n) {
  return g_r.PassDepth(sh, (IDirect3DTexture8 *)src, (IDirect3DSurface8 *)z, (IDirect3DSurface8 *)dst, c, n);
}
static bool ph_shot_alpha(IDirect3DDevice8 *dev, IDirect3DTexture8 *scene) {
  if (!g_r.PassDepth || !g_alpha_shader) { g_host->log("photo_mode: photo_shot_alpha: the d3d8.dll in use has no depth passes (not d3d8on11): the picture is written without alpha"); return false; }
  IDirect3DSurface8 *z = g_world_z;
  if (!z) { g_host->log("photo_mode: photo_shot_alpha: the world's depth surface has not been seen bound yet: the picture is written without alpha"); return false; }
  int r = ph_shot_depth(dev, scene, z, pass_depth, g_alpha_shader);
  if (r < 0) g_host->log("photo_mode: photo_shot_alpha: the depth pass was refused (depth_reads=1 in d3d8on11.ini?): the picture is written without alpha");
  return r > 0;
}
// (15 Dec, Prishe TODO 4.11 A2) a picture photo_shot_scale times the window's size: for one frame the game's scene
// texture CDx+0x194 and its depth surface CDx+0x1A4 are swapped for k times larger ones (docs/build_research/
// SHOTS_A2_READERS.md: the world push, the composite and the post passes size themselves from the texture or the top
// viewport). Armed in xikit_mod_frame, which runs in the kit's Present hook (kit/xikit/xikit.c, mods_frame before
// Present), so after this frame's composite and before the next frame's world push (Frame_Render 0x10011B47); taken
// and put back in the composite hook, before the game's own screenshot reads +0x194 (0x10012A7F, after the composite).
// Known costs of that one frame (the same document): the menu-resolution copy (0x1001281A, only when the menu size is
// not the window's) shows the frame before; translucent actors are depth-tested against the wrong region of the larger
// depth (whether D3D11 takes the pair is not settled); occlusion counts can be wrong for up to 4 frames; the distortion
// effect is not known. Projected-texture models keep the frame before's capture (ProjTex_CaptureToTarget skipped,
// below). Not armed in scene state 0x60 with the copyright flag (the text would be drawn k times larger, mid-picture).
// (15 Dec) photo_shot is set back to 0 with set_int, which writes the file; the value setting_int returns changes only at the
// kit's next read of the file, every 30 frames (kit/xikit/xikit.c: host_set_int, settings_watch, host_setting_int). Until
// then photo_shot still reads 1: without this latch each composite in that time wrote another picture, and the larger
// frame was armed again. Set when a picture is written; ends in xikit_mod_frame once photo_shot reads 0, or after 31 frames
// (the kit has read the file by then, before the mods' frame: xikit.c's Present hook calls settings_watch first), so a
// new 1 written before the kit saw the 0 is still taken.
static int g_shot_latched;                                   // frames left
static bool shot_asked() { return !g_shot_latched && g_host->setting_int("photo_shot", 0) != 0; }
static int g_big_state;                                      // 0 none, 1 armed (ours in CDx), 2 and 3 taken (ours released at 3)
static bool g_big_failed;                                    // the larger picture could not be made: the next shot is the window's
static IDirect3DTexture8 *g_big_tex, *g_game_tex; static IDirect3DSurface8 *g_big_z, *g_game_z;
static uint8_t *cdx() { return *reinterpret_cast<uint8_t *volatile *>((uintptr_t)XI_GAME(0x1045666Cu)); }   // g_pCDx
static bool copyright_state() {                              // CopyrightText_Draw 0x101D0B00's own tests (part of them: a superset)
  int *st = *reinterpret_cast<int *volatile *>((uintptr_t)XI_GAME(0x10456A28u));   // g_pSceneState
  return st && *st == 0x60 && *reinterpret_cast<volatile uint16_t *>((uintptr_t)XI_GAME(0x10663178u)) != 0;   // (0x101D0B41: cmp word ptr [0x10663178],0)
}
static void big_put_back() {
  uint8_t *c = cdx();
  if (c && *reinterpret_cast<IDirect3DTexture8 **>(c + 0x194) == g_big_tex) { *reinterpret_cast<IDirect3DTexture8 **>(c + 0x194) = g_game_tex; *reinterpret_cast<IDirect3DSurface8 **>(c + 0x1A4) = g_game_z; }
}
static void big_release() {
  if (g_big_tex) g_big_tex->Release();
  if (g_big_z) g_big_z->Release();
  g_big_tex = nullptr; g_big_z = nullptr; g_game_tex = nullptr; g_game_z = nullptr; g_big_state = 0;
}
// D3D8's D3DSURFACE_DESC (d3d8types.h; the tree's headers take the description as void *): Width and Height at +0x18 and
// +0x1C, as the game reads them (CDx::PushRenderTargetTexture, CDx.cpp:536-546)
struct SurfDesc { D3DFORMAT Format; unsigned Type, Usage, Pool, Size; D3DMULTISAMPLE_TYPE MultiSampleType; unsigned Width, Height; };
static_assert(sizeof(SurfDesc) == 0x20, "D3DSURFACE_DESC is 32 bytes");
enum { kUsageRenderTarget = 1, kPoolDefault = 0 };           // D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT (d3d8types.h)
static void big_fail(const char *why) { g_host->log("photo_mode: photo_shot_scale: %s: the picture is taken at the window's size", why); g_big_failed = true; }
static void big_arm(IDirect3DDevice8 *dev, int k) {
  uint8_t *c = cdx(); if (!c || !dev) return big_fail("no CDx or device yet");
  IDirect3DTexture8 *gt = *reinterpret_cast<IDirect3DTexture8 **>(c + 0x194); IDirect3DSurface8 *gz = *reinterpret_cast<IDirect3DSurface8 **>(c + 0x1A4);
  if (!gt || !gz) return big_fail("the game's scene texture or depth is not made");
  SurfDesc td = {}, zd = {}; D3DCAPS8 caps = {};
  if (gt->GetLevelDesc(0, &td) < 0 || gz->GetDesc(&zd) < 0 || dev->GetDeviceCaps(&caps) < 0) return big_fail("GetDesc or GetDeviceCaps failed");
  unsigned w = td.Width * (unsigned)k, h = td.Height * (unsigned)k;
  if (w > caps.MaxTextureWidth || h > caps.MaxTextureHeight) { g_host->log("photo_mode: photo_shot_scale %d: %ux%u is over the device's %lux%lu", k, w, h, (unsigned long)caps.MaxTextureWidth, (unsigned long)caps.MaxTextureHeight); return big_fail("too large"); }
  if (dev->CreateTexture(w, h, 1, kUsageRenderTarget, td.Format, (D3DPOOL)kPoolDefault, &g_big_tex) < 0 || !g_big_tex) { g_big_tex = nullptr; return big_fail("CreateTexture failed"); }
  if (dev->CreateDepthStencilSurface(w, h, zd.Format, zd.MultiSampleType, &g_big_z) < 0 || !g_big_z) { g_big_z = nullptr; big_release(); return big_fail("CreateDepthStencilSurface failed"); }
  g_game_tex = gt; g_game_z = gz;
  *reinterpret_cast<IDirect3DTexture8 **>(c + 0x194) = g_big_tex; *reinterpret_cast<IDirect3DSurface8 **>(c + 0x1A4) = g_big_z;
  g_big_state = 1;
  g_host->log("photo_mode: photo_shot_scale %d: the next frame is drawn at %ux%u", k, w, h);
}
static xikit::fn<decltype(&ProjTex_CaptureToTarget)> prev_ProjCap;
static int __thiscall my_ProjCap(void *self, int a1, int a2, int a3, int a4) {
  // (its one caller, CXiSkeletonActor::DrawModel at 0x1002BB07, does not read the result: EAX is written before any read on
  // both paths after it, 0x1002BB26 and 0x1002BB58, disassembly of 6A995428; and the game skips the call itself when
  // CDx+0x194 is NULL, 0x1002BAE9)
  if (g_big_state == 1) return 0;
  return prev_ProjCap(self, a1, a2, a3, a4);
}
static xikit::fn<decltype(&CDx::CompositeSceneToBackBuffer)> prev_Comp;
static int __thiscall my_Comp(CDx *self, int a1, int a2, int a3, int a4) {
  IDirect3DTexture8 *scene = a1 ? *reinterpret_cast<IDirect3DTexture8 **>(a1 + 4) : nullptr;
  IDirect3DDevice8 *dev = *reinterpret_cast<IDirect3DDevice8 **>(reinterpret_cast<char *>(self) + 0xC);
  bool big = g_big_state == 1 && scene && scene == g_big_tex;
  if (scene && dev && scene->GetType() == D3DRTYPE_TEXTURE) {
    if (!big) {
      if (g_world != scene) { scene->AddRef(); if (g_world) g_world->Release(); g_world = scene; }
      { IDirect3DSurface8 *lv = nullptr; if (scene->GetSurfaceLevel(0, &lv) >= 0 && lv) { g_scene_lv = lv; lv->Release(); } }   // (the texture keeps it alive)
    }
    int k = g_host->setting_int("photo_shot_scale", 1);
    // with photo_shot_scale > 1 the shot waits for the larger frame (xikit_mod_frame arms it), unless it failed, one is
    // being released, or the copyright text could be drawn
    if (shot_asked() && (big || k <= 1 || g_big_failed || g_big_state || copyright_state())) {
      if (!big && k > 1 && !g_big_failed && copyright_state()) g_host->log("photo_mode: photo_shot_scale: scene state 0x60 with the copyright text: the picture is taken at the window's size");
      bool done = false;
      if (g_host->setting_int("photo_shot_alpha", 0)) {
        if (big) {
          if (!g_r.PassDepth || !g_alpha_shader) g_host->log("photo_mode: photo_shot_alpha: no depth passes: the picture is written without alpha");
          else done = ph_shot_depth(dev, scene, g_big_z, pass_depth, g_alpha_shader) > 0;
        } else done = ph_shot_alpha(dev, scene);
      }
      if (!done) ph_shot(dev, scene);
      g_host->set_int("photo_shot", 0); g_big_failed = false; g_shot_latched = 31;
    }
  }
  int r = prev_Comp(self, a1, a2, a3, a4);
  if (g_big_state == 1) { big_put_back(); g_big_state = 2; }  // (before the game's screenshot, 0x10012A7F)
  return r;
}

// (14 Dec) the keys while flying (photo_free 2, photo_keys 1, the game's window in front, the chat line closed): W/S along
// the view, A/D sideways, E/Space up and Q/C down, the arrows turn and tilt, Shift four times as fast. They are taken from
// the game while so (xiui::take_keys: the character does not walk). Which side is the screen's right and whether +Y
// is up are not checked (photo_mode_core.h): photo_key_side and photo_key_up flip them (-1) if a run shows them wrong.
extern "C" __declspec(dllimport) short __stdcall GetAsyncKeyState(int vk);   // (user32; the SDK's headers do not mix with windows.h)
// (14 Dec) kernel32's and user32's own, not the game's import slots that the SDK's headers give these names
// (tree/include/gfx_globals.hpp): a host that maps the game's DLL without its imports cannot call those
#undef QueryPerformanceCounter
#undef QueryPerformanceFrequency
#undef GetForegroundWindow
extern "C" __declspec(dllimport) int __stdcall QueryPerformanceCounter(long long *t);
extern "C" __declspec(dllimport) int __stdcall QueryPerformanceFrequency(long long *f);
extern "C" __declspec(dllimport) void *__stdcall GetForegroundWindow(void);
enum { kVkShift = 0x10, kVkSpace = 0x20, kVkLeft = 0x25, kVkUp = 0x26, kVkRight = 0x27, kVkDown = 0x28 };   // (WinUser.h's values)
static void fly_keys(bool on) {
  static long long f, last; static DWORD last_key; long long now = 0; QueryPerformanceCounter(&now);
  if (!f) QueryPerformanceFrequency(&f);
  float dt = last && f ? (float)(now - last) / (float)f : 0; last = now; if (dt > 0.1f) dt = 0.1f;
  bool fly = on && ival("photo_free", 0) == 2 && ival("photo_keys", 1) != 0;
  bool front = GetForegroundWindow() == xiui::window();
  if (!fly || !front || xiui::chat_line_open()) { xiui::take_keys(nullptr); if (!fly) g_kf = false; return; }
  static const uint8_t kDik[] = { 0x11, 0x1E, 0x1F, 0x20, 0x10, 0x12, 0x2E, 0x39, 0xC8, 0xD0, 0xCB, 0xCD };   // W A S D Q E C Space Up Down Left Right
  uint8_t m[256]; memset(m, 0, sizeof m); for (uint8_t k : kDik) m[k] = 1; xiui::take_keys(m);
  auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
  float fw = (down('W') ? 1.0f : 0) - (down('S') ? 1.0f : 0), sd = (down('D') ? 1.0f : 0) - (down('A') ? 1.0f : 0);
  float up = (down('E') || down(kVkSpace) ? 1.0f : 0) - (down('Q') || down('C') ? 1.0f : 0);
  float yw = (down(kVkRight) ? 1.0f : 0) - (down(kVkLeft) ? 1.0f : 0), pt = (down(kVkUp) ? 1.0f : 0) - (down(kVkDown) ? 1.0f : 0);
  DWORD t = GetTickCount();
  if (fw || sd || up || yw || pt) {
    if (!g_kf) { g_kp[0] = ival("photo_fx", 0) / 100.0f; g_kp[1] = ival("photo_fy", 0) / 100.0f; g_kp[2] = ival("photo_fz", 0) / 100.0f;
                 g_kyaw = (float)ival("photo_fyaw", 0); g_kpitch = (float)ival("photo_fpitch", 0); g_kf = true; }
    float sp = ival("photo_key_speed", 500) / 100.0f * (down(kVkShift) ? 4.0f : 1.0f) * dt;
    float out[3]; ph_step(g_kp, g_kyaw, g_kpitch, fw * sp, sd * sp * (float)ival("photo_key_side", 1), up * sp * (float)ival("photo_key_up", 1), out);
    for (int i = 0; i < 3; i++) g_kp[i] = out[i];
    float turn = ival("photo_key_turn", 90) * dt;
    g_kyaw += yw * turn; while (g_kyaw > 180) g_kyaw -= 360; while (g_kyaw < -180) g_kyaw += 360;
    g_kpitch += pt * turn; if (g_kpitch > 89) g_kpitch = 89; if (g_kpitch < -89) g_kpitch = -89;
    last_key = t;
  } else if (g_kf && t - last_key > 300) {
    g_host->set_int("photo_fx", iround(g_kp[0] * 100.0)); g_host->set_int("photo_fy", iround(g_kp[1] * 100.0)); g_host->set_int("photo_fz", iround(g_kp[2] * 100.0));
    g_host->set_int("photo_fyaw", iround(g_kyaw)); g_host->set_int("photo_fpitch", iround(g_kpitch));
    g_kf = false;
  }
}
extern "C" __declspec(dllexport) void xikit_mod_frame(void *device) {
  // the game's request to build the view at the next Camera_ApplyViewProjection (controller +0xF4; see the top)
  bool on = photo_on();
  if (on || g_was_on) {
    uint8_t *cam = *reinterpret_cast<uint8_t *volatile *>((uintptr_t)XI_GAME(0x104568FCu));   // g_pCamera (analysed build; 0x10457AAC in 6AE818B4)
    uint8_t *ctl = cam ? *reinterpret_cast<uint8_t **>(cam + 0x50) : nullptr;
    if (ctl) ctl[0xF4] = 1;
  }
  if (!on) g_taken = false;
  g_was_on = on;
  g_hide_names_now = g_ph_hide_names = ival("photo_hide_names", 0) != 0;
  g_ph_hide_arrow = ival("photo_hide_arrow", 0) != 0;
  int sf = ival("photo_step_fwd", 0), ss = ival("photo_step_side", 0), su = ival("photo_step_up", 0);
  if (sf || ss || su) {                                       // one move of the free camera, then the steps back to 0
    if (ival("photo_free", 0) == 2) {
      float pos[3] = { ival("photo_fx", 0) / 100.0f, ival("photo_fy", 0) / 100.0f, ival("photo_fz", 0) / 100.0f }, out[3];
      ph_step(pos, (float)ival("photo_fyaw", 0), (float)ival("photo_fpitch", 0), sf / 100.0f, ss / 100.0f, su / 100.0f, out);
      g_host->set_int("photo_fx", iround(out[0] * 100.0)); g_host->set_int("photo_fy", iround(out[1] * 100.0)); g_host->set_int("photo_fz", iround(out[2] * 100.0));
    } else g_host->log("photo_mode: a move of the free camera while it is not flying (photo_free is not 2): not applied");
    g_host->set_int("photo_step_fwd", 0); g_host->set_int("photo_step_side", 0); g_host->set_int("photo_step_up", 0);
  }
  fly_keys(on);
  // the larger picture: released one frame after it was taken (2 -> 3 here, then released); an armed frame whose
  // composite did not take it (still 1 here: no composite ran) is put back and given up
  if (g_big_state == 3) big_release();
  else if (g_big_state == 2) g_big_state = 3;
  else if (g_big_state == 1) { big_put_back(); big_release(); big_fail("the larger frame was not composited"); }
  if (g_shot_latched) g_shot_latched = g_host->setting_int("photo_shot", 0) ? g_shot_latched - 1 : 0;
  if (!g_big_state && !g_big_failed && device && shot_asked() && ival("photo_shot_scale", 1) > 1 && !copyright_state())
    big_arm(reinterpret_cast<IDirect3DDevice8 *>(device), ival("photo_shot_scale", 1));
  if (hide_on() && g_world && device && !g_cover_given) ph_cover(device, g_world);
  g_cover_given = false;
}
// (8 Dec, the owner: "opening Phantasia hides all ui, including itself") the cover drawn for another mod, which then
// draws its own windows over it in the same frame (Prishe: xiimgui_game_draw_again). The mods' frames run in mods=
// order (kit/xikit/xikit.c, the frame loop), so either may come first: called before this mod's frame, this mod skips
// its own cover that frame; called after, the frame is covered twice (the same picture). Returns 1 if it covered.
extern "C" __declspec(dllexport) int photo_mode_cover(void *device) {
  if (!g_host || !hide_on() || !g_world || !device) return 0;
  ph_cover(device, g_world); g_cover_given = true; return 1;
}

// /photo ...: each word writes a setting (within its declared range)
static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void add_to(const char *key, int def, int lo, int hi, const char *n, bool wrap) {
  char *end; long d = strtol(n, &end, 10);
  if (end == n) { g_host->log("photo_mode: /photo %s needs a whole number", key); return; }
  int v = g_host->setting_int(key, def) + (int)d;
  if (wrap) { while (v > 180) v -= 360; while (v < -180) v += 360; }
  g_host->set_int(key, clampi(v, lo, hi));
}
static void command(const char *args) {
  char w[16]; int k = 0; while (args[k] && args[k] != ' ' && k < 15) { w[k] = xicmd::lower(args[k]); k++; } w[k] = 0;
  const char *n = args + k; while (*n == ' ') n++;
  if (!w[0]) g_host->set_int("photo", !photo_on());
  else if (!strcmp(w, "on")) g_host->set_int("photo", 1);
  else if (!strcmp(w, "off")) g_host->set_int("photo", 0);
  else if (!strcmp(w, "shot")) g_host->set_int("photo_shot", 1);
  else if (!strcmp(w, "ui")) { bool now = hide_on(); g_hide_reset = false; g_host->set_int("photo_hide_ui", !now); }
  else if (!strcmp(w, "turn")) add_to("photo_yaw", 0, -180, 180, n, true);
  else if (!strcmp(w, "tilt")) add_to("photo_pitch", 0, -89, 89, n, false);
  else if (!strcmp(w, "dist")) add_to("photo_dist", 100, 10, 1000, n, false);
  else if (!strcmp(w, "raise")) add_to("photo_raise", 0, -2000, 2000, n, false);
  else if (!strcmp(w, "reset")) { g_host->set_int("photo_yaw", 0); g_host->set_int("photo_pitch", 0); g_host->set_int("photo_dist", 100); g_host->set_int("photo_raise", 0); g_host->set_int("photo_roll", 0); g_host->set_int("photo_free", 0); }
  else if (!strcmp(w, "free")) { if (ival("photo_free", 0)) g_host->set_int("photo_free", 0); else { g_host->set_int("photo_free", 1); g_host->set_int("photo", 1); } }
  else if (!strcmp(w, "move")) {                              // /photo move <forward> [side] [up], hundredths of a unit
    long v[3] = { 0, 0, 0 }; const char *q = n; char *end;
    for (int i = 0; i < 3 && *q; i++) { v[i] = strtol(q, &end, 10); if (end == q) break; q = end; while (*q == ' ') q++; }
    g_host->set_int("photo_step_fwd", clampi((int)v[0], -100000, 100000)); g_host->set_int("photo_step_side", clampi((int)v[1], -100000, 100000));
    g_host->set_int("photo_step_up", clampi((int)v[2], -100000, 100000));
  }
  else if (!strcmp(w, "look")) add_to("photo_fyaw", 0, -180, 180, n, true);
  else if (!strcmp(w, "lookup")) add_to("photo_fpitch", 0, -89, 89, n, false);
  else if (!strcmp(w, "roll")) add_to("photo_roll", 0, -180, 180, n, true);
  else if (!strcmp(w, "names")) g_host->set_int("photo_hide_names", !ival("photo_hide_names", 0));
  else if (!strcmp(w, "arrow")) g_host->set_int("photo_hide_arrow", !ival("photo_hide_arrow", 0));
  else g_host->log("photo_mode: /photo %s: the words are on, off, shot, ui, turn N, tilt N, dist N, raise N, reset, free, move F [S [U]], look N, lookup N, roll N, names, arrow", args);
}
// (tests: kit/xikit/test host.c phomod) the 32-bit picture of a texture, as photo_shot_alpha writes it after its pass
extern "C" __declspec(dllexport) int ph_test_shot32(void *device, void *texture) { return ph_shot_bits(device, texture, 1); }
extern "C" __declspec(dllexport) void xikit_mod_unload(void) { xiui::untake_keys(); if (g_world) g_world->Release(), g_world = nullptr; ph_alpha_release(); }
extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host; ph_init(host->dir ? host->dir : ".", log_line);
  xiui::keys_init(host);                                         // (19 Dec, 4.42) kit API 8: the kit owns the keys taken
  host->declare_int("photo", 0, 0, 1, "1: the free camera (orbits the game's camera by photo_yaw, photo_pitch, photo_dist, photo_raise)");
  host->declare_int("photo_yaw", 0, -180, 180, "degrees about the game's look-at point, around the game's Y axis");
  host->declare_int("photo_pitch", 0, -89, 89, "degrees up or down about the look-at point");
  host->declare_int("photo_dist", 100, 10, 1000, "percent of the game's camera distance");
  host->declare_int("photo_raise", 0, -2000, 2000, "hundredths of a unit along the game's Y axis");
  host->declare_int("photo_hide_ui", 0, 0, 1, "1: cover the interface with the world picture (back to 0 at each start)");
  // (8 Dec, the owner: the interface hidden "permanently") a cover left on (a crash while it was on) is not kept
  // over a restart: the setting is back to 0 when the mod loads
  if (host->setting_int("photo_hide_ui", 0)) { host->set_int("photo_hide_ui", 0); g_hide_reset = true; g_hide_reset_at = GetTickCount(); host->log("photo_mode: photo_hide_ui was 1 at start: set back to 0 (the interface is shown)"); }
  host->declare_int("photo_shot", 0, 0, 1, "1: write a picture of the world (no interface) to screenshots\\, then back to 0");
  host->declare_int("photo_shot_scale", 1, 1, 4, "the picture's size, times the window's: 2-4 draw one frame larger for it (costs: docs/build_research/SHOTS_A2_READERS.md)");
  host->declare_int("photo_shot_alpha", 0, 0, 1, "1: the picture as 32-bit with the sky and the clear colour transparent (the depth mask; d3d8on11 with depth_reads=1 only)");
  host->declare_int("photo_free", 0, 0, 2, "free flight: 1 starts it where the camera is (then 2); 2 flies from photo_fx/fy/fz, photo_fyaw/fpitch");
  host->declare_int("photo_fx", 0, -10000000, 10000000, "free flight: the eye's x, hundredths of a unit");
  host->declare_int("photo_fy", 0, -10000000, 10000000, "free flight: the eye's y (the game's Y axis), hundredths of a unit");
  host->declare_int("photo_fz", 0, -10000000, 10000000, "free flight: the eye's z, hundredths of a unit");
  host->declare_int("photo_fyaw", 0, -180, 180, "free flight: the view's direction about the game's Y axis, degrees");
  host->declare_int("photo_fpitch", 0, -89, 89, "free flight: the view's direction up or down, degrees");
  host->declare_int("photo_roll", 0, -180, 180, "degrees added to the game's camera roll");
  host->declare_int("photo_step_fwd", 0, -100000, 100000, "one move of the free camera along the view (hundredths), then back to 0");
  host->declare_int("photo_keys", 1, 0, 1, "free flight by keys: W/S A/D E/Q (Space/C) and the arrows, Shift faster; taken from the game while flying");
  host->declare_int("photo_key_speed", 500, 10, 100000, "free flight by keys: hundredths of a unit a second (Shift: four times)");
  host->declare_int("photo_key_turn", 90, 5, 720, "free flight by keys: the arrows' turn, degrees a second");
  host->declare_int("photo_key_side", 1, -1, 1, "free flight by keys: -1 if A and D move the wrong way");
  host->declare_int("photo_key_up", 1, -1, 1, "free flight by keys: -1 if E and Q move the wrong way");
  host->declare_int("photo_step_side", 0, -100000, 100000, "one move of the free camera along the horizontal side axis (hundredths), then back to 0");
  host->declare_int("photo_step_up", 0, -100000, 100000, "one move of the free camera along the game's Y axis (hundredths), then back to 0");
  host->declare_int("photo_hide_names", 0, 0, 1, "1: no nameplates");
  host->declare_int("photo_hide_arrow", 0, 0, 1, "1: no target arrow (the main target's)");
  xicmd::add("photo", command);
  if (xicmd::install(host) != XIKIT_OK) host->log("photo_mode: Command_RunLine not hooked: no /photo (the settings in xikit_mods.ini still work)");
  int r = XI_HOOK(host, Camera_SnapshotState, my_Snap, prev_Snap);
  r |= XI_HOOK(host, CDx::CompositeSceneToBackBuffer, my_Comp, prev_Comp);
  if (XI_HOOK(host, ProjTex_CaptureToTarget, my_ProjCap, prev_ProjCap) != XIKIT_OK) host->log("photo_mode: ProjTex_CaptureToTarget not hooked: with photo_shot_scale > 1, projected-texture models show a wrong region for that frame");
  // (7 Dec, G5) the transparent picture: only where the d3d8.dll has depth passes (d3d8on11); the world's depth surface
  // recorded from the game's own SetRenderTarget with the scene texture's level 0
  if (xikit_render_load(&g_r) && g_r.PassDepth) {
    g_alpha_shader = g_r.PassShader(k_alpha_hlsl, (unsigned)strlen(k_alpha_hlsl));
    if (!g_alpha_shader) host->log("photo_mode: the transparent picture's shader did not compile (d3d8on11.log says why): photo_shot_alpha writes no alpha");
    else if (XI_DEVICE_HOOK(host, SetRenderTarget, my_SetRenderTarget, prev_SetRenderTarget) != XIKIT_OK) { g_alpha_shader = 0; host->log("photo_mode: SetRenderTarget not hooked: photo_shot_alpha writes no alpha"); }
  }
  if (XI_HOOK(host, CXiSkeletonActor::DrawNameIfVisible, my_Name, prev_Name) != XIKIT_OK) host->log("photo_mode: DrawNameIfVisible not hooked: photo_hide_names does nothing");
  if (host->version < 3 || host->size < offsetof(XikitHost, hook_keeping_registers) + sizeof(void *)) host->log("photo_mode: kit API version %u has no hook_keeping_registers: the nameplate's second string and the target arrow are not hidden", host->version);
  else {
    if (host->hook_keeping_registers("CXiSkeletonActor_DrawName2IfVisible", (void *)ph_name2_stub, &g_ph_name2_prev) != XIKIT_OK) host->log("photo_mode: CXiSkeletonActor_DrawName2IfVisible not hooked: the nameplate's second string stays");
    if (host->hook_keeping_registers("TargetMenu_UpdateTargetMarker", (void *)ph_arrow_stub, &g_ph_arrow_prev) != XIKIT_OK) host->log("photo_mode: TargetMenu_UpdateTargetMarker not hooked: photo_hide_arrow does nothing");
  }
  return r;
}
