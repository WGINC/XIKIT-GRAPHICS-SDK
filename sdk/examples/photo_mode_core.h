// photo_mode_core.h -- the part of photo_mode that needs no tree headers (photo_mode.cpp explains the mod)
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void ph_init(const char *dir, void (*log)(const char *line));
// the free camera's eye: the game's eye orbited about its look-at point by yaw and pitch (degrees, about the game's
// Y axis and the horizontal one), its distance scaled by dist_pct, then raised by `raise` along the game's Y
void ph_orbit(const float eye[3], const float at[3], float yaw_deg, float pitch_deg, float dist_pct, float raise, float out_eye[3]);
// (2 Dec, free flight) a direction (from `from` to `to`) as yaw and pitch in degrees, in ph_orbit's terms: yaw
// atan2(dx, dz) about the game's Y axis, pitch asin(dy / length); a zero-length direction gives 0, 0
void ph_dir_angles(const float from[3], const float to[3], float *yaw_deg, float *pitch_deg);
// the unit vector of a yaw and pitch (degrees): (cos p sin y, sin p, cos p cos y), the inverse of ph_dir_angles
void ph_dir(float yaw_deg, float pitch_deg, float out[3]);
// a position moved `fwd` along the view direction (yaw, pitch), `side` along the horizontal (cos y, 0, -sin y) and
// `up` along the game's Y axis (which of side's signs is the screen's right, and whether +Y is up, is not checked)
void ph_step(const float pos[3], float yaw_deg, float pitch_deg, float fwd, float side, float up, float out[3]);
// a picture of the texture (the world as composited, before the interface) as a 24-bit BMP in <dir>\screenshots
int ph_shot(void *device, void *texture);
// the same; alpha32: a 32-bit BMP keeping the texture's alpha (BITMAPV5HEADER with an alpha mask), named photo_..._alpha.bmp
int ph_shot_bits(void *device, void *texture, int alpha32);
// (7 Dec, G5) the world through one depth pass (pass: D8ON11_PassDepth's form) into a texture of its size, then the
// 32-bit picture: 1 written, 0 no texture or file, -1 the pass refused
int ph_shot_depth(void *device, void *scene, void *depth, int (__stdcall *pass)(unsigned, void *, void *, void *, const float *, unsigned), unsigned shader);
void ph_alpha_release(void);
// the texture drawn over the whole render target (after the game's frame: the interface covered)
void ph_cover(void *device, void *texture);
#ifdef __cplusplus
}
#endif
