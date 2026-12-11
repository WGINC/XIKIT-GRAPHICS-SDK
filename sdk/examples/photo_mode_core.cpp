// photo_mode_core.cpp -- the maths, picture file and drawing of photo_mode (Windows and the MinGW-w64 Direct3D 8
// headers only; photo_mode.cpp has the hooks and says what they read of the game).
#include <windows.h>
#include <d3d8.h>
#include <stdio.h>
#include <math.h>
static const double kPi = 3.14159265358979323846;
#include <string>
#include "photo_mode_core.h"

static std::string g_dir;
static void (*g_log)(const char *);
static void logf(const char *fmt, ...) { char b[512]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); if (g_log) g_log(b); }

extern "C" void ph_init(const char *dir, void (*log)(const char *)) { g_dir = dir; g_log = log; }

extern "C" void ph_orbit(const float eye[3], const float at[3], float yaw_deg, float pitch_deg, float dist_pct, float raise, float out[3]) {
  double vx = eye[0] - at[0], vy = eye[1] - at[1], vz = eye[2] - at[2], r = sqrt(vx * vx + vy * vy + vz * vz);
  if (r < 1e-6) { for (int i = 0; i < 3; i++) out[i] = eye[i]; out[1] += raise; return; }
  double yaw = atan2(vx, vz) + yaw_deg * kPi / 180.0, pitch = asin(vy / r) + pitch_deg * kPi / 180.0;
  const double lim = 89.0 * kPi / 180.0; if (pitch > lim) pitch = lim; if (pitch < -lim) pitch = -lim;
  double rr = r * dist_pct / 100.0;
  out[0] = (float)(at[0] + rr * cos(pitch) * sin(yaw));
  out[1] = (float)(at[1] + rr * sin(pitch) + raise);
  out[2] = (float)(at[2] + rr * cos(pitch) * cos(yaw));
}

extern "C" void ph_dir_angles(const float from[3], const float to[3], float *yaw_deg, float *pitch_deg) {
  double dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2], r = sqrt(dx * dx + dy * dy + dz * dz);
  if (r < 1e-6) { *yaw_deg = 0; *pitch_deg = 0; return; }
  double q = dy / r; if (q > 1) q = 1; if (q < -1) q = -1;
  *yaw_deg = (float)(atan2(dx, dz) * 180.0 / kPi); *pitch_deg = (float)(asin(q) * 180.0 / kPi);
}
extern "C" void ph_dir(float yaw_deg, float pitch_deg, float out[3]) {
  double y = yaw_deg * kPi / 180.0, p = pitch_deg * kPi / 180.0;
  out[0] = (float)(cos(p) * sin(y)); out[1] = (float)sin(p); out[2] = (float)(cos(p) * cos(y));
}
extern "C" void ph_step(const float pos[3], float yaw_deg, float pitch_deg, float fwd, float side, float up, float out[3]) {
  float f[3]; ph_dir(yaw_deg, pitch_deg, f); double y = yaw_deg * kPi / 180.0;
  out[0] = (float)(pos[0] + fwd * f[0] + side * cos(y));
  out[1] = (float)(pos[1] + fwd * f[1] + up);
  out[2] = (float)(pos[2] + fwd * f[2] - side * sin(y));
}

extern "C" int ph_shot(void *device, void *texture) { return ph_shot_bits(device, texture, 0); }
// (7 Dec, Prishe G5) alpha32: a 32-bit BMP (BITMAPV5HEADER, BI_BITFIELDS with an alpha mask: the "V5" form the
// Windows SDK's wingdi.h declares) keeping the texture's alpha, named photo_..._alpha.bmp; else the 24-bit picture
extern "C" int ph_shot_bits(void *device, void *texture, int alpha32) {
  IDirect3DDevice8 *dev = (IDirect3DDevice8 *)device; IDirect3DTexture8 *tex = (IDirect3DTexture8 *)texture;
  IDirect3DSurface8 *src = nullptr, *img = nullptr; D3DSURFACE_DESC sd = {}; int ok = 0;
  if (FAILED(tex->GetSurfaceLevel(0, &src)) || !src) return 0;
  src->GetDesc(&sd);
  if ((sd.Format == D3DFMT_A8R8G8B8 || sd.Format == D3DFMT_X8R8G8B8) && SUCCEEDED(dev->CreateImageSurface(sd.Width, sd.Height, sd.Format, &img)) &&
      SUCCEEDED(dev->CopyRects(src, nullptr, 0, img, nullptr))) {
    D3DLOCKED_RECT lr = {};
    if (SUCCEEDED(img->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
      CreateDirectoryA((g_dir + "\\screenshots").c_str(), nullptr);
      SYSTEMTIME t; GetLocalTime(&t); char name[64];
      snprintf(name, sizeof name, "\\screenshots\\photo_%04u%02u%02u_%02u%02u%02u_%03u%s.bmp", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, alpha32 ? "_alpha" : "");
      FILE *f = fopen((g_dir + name).c_str(), "wb");
      if (f && alpha32) {
        unsigned row = sd.Width * 4, size = row * sd.Height;
        BITMAPFILEHEADER fh = {}; BITMAPV5HEADER vh = {};
        fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof vh; fh.bfSize = fh.bfOffBits + size;
        vh.bV5Size = sizeof vh; vh.bV5Width = sd.Width; vh.bV5Height = sd.Height; vh.bV5Planes = 1; vh.bV5BitCount = 32;
        vh.bV5Compression = BI_BITFIELDS; vh.bV5SizeImage = size; vh.bV5RedMask = 0x00FF0000; vh.bV5GreenMask = 0x0000FF00;
        vh.bV5BlueMask = 0x000000FF; vh.bV5AlphaMask = 0xFF000000; vh.bV5CSType = 0x73524742;   /* LCS_sRGB ('sRGB', wingdi.h) */ vh.bV5Intent = LCS_GM_IMAGES;
        fwrite(&fh, sizeof fh, 1, f); fwrite(&vh, sizeof vh, 1, f);
        for (int y = (int)sd.Height - 1; y >= 0; y--) fwrite((const unsigned char *)lr.pBits + (size_t)y * lr.Pitch, 1, row, f);   // B, G, R, A as the surface holds them
        fclose(f); ok = 1;
        logf("photo_mode: %s (%ux%u, 32-bit with alpha)", name + 1, sd.Width, sd.Height);
      } else if (f) {
        unsigned row = (sd.Width * 3 + 3) & ~3u, size = row * sd.Height;
        BITMAPFILEHEADER fh = {}; BITMAPINFOHEADER ih = {};
        fh.bfType = 0x4D42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + size;
        ih.biSize = sizeof ih; ih.biWidth = sd.Width; ih.biHeight = sd.Height; ih.biPlanes = 1; ih.biBitCount = 24; ih.biSizeImage = size;
        fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
        unsigned char *line = (unsigned char *)calloc(row, 1);
        for (int y = (int)sd.Height - 1; y >= 0; y--) {          // BMP rows bottom-up; B, G, R from the B, G, R, A of the surface
          const unsigned char *s = (const unsigned char *)lr.pBits + (size_t)y * lr.Pitch;
          for (unsigned x = 0; x < sd.Width; x++) { line[x * 3] = s[x * 4]; line[x * 3 + 1] = s[x * 4 + 1]; line[x * 3 + 2] = s[x * 4 + 2]; }
          fwrite(line, 1, row, f);
        }
        free(line); fclose(f); ok = 1;
        logf("photo_mode: %s (%ux%u)", name + 1, sd.Width, sd.Height);
      }
      img->UnlockRect();
    }
  } else logf("photo_mode: no picture: the world texture is format %u, or the device refused the copy", (unsigned)sd.Format);
  if (img) img->Release();
  src->Release();
  return ok;
}

extern "C" void ph_cover(void *device, void *texture) {
  IDirect3DDevice8 *dev = (IDirect3DDevice8 *)device; IDirect3DTexture8 *tex = (IDirect3DTexture8 *)texture;
  IDirect3DSurface8 *rt = nullptr; D3DSURFACE_DESC rd = {};
  if (FAILED(dev->GetRenderTarget(&rt)) || !rt) return;
  rt->GetDesc(&rd); rt->Release();
  DWORD sb = 0; if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &sb))) return;     // everything put back afterwards
  IDirect3DBaseTexture8 *old = nullptr; dev->GetTexture(0, &old);
  dev->BeginScene();
  dev->SetRenderState(D3DRS_ZENABLE, FALSE); dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE); dev->SetRenderState(D3DRS_LIGHTING, FALSE);
  dev->SetRenderState(D3DRS_FOGENABLE, FALSE); dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
  dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
  dev->SetTexture(0, tex);
  dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
  dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE); dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  dev->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR); dev->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
  dev->SetTextureStageState(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
  dev->SetTextureStageState(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetTextureStageState(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
  dev->SetPixelShader(0); dev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_TEX1);
  struct V { float x, y, z, w, u, v; };
  float w = (float)rd.Width, h = (float)rd.Height;
  V q[4] = { { -0.5f, -0.5f, 0, 1, 0, 0 }, { w - 0.5f, -0.5f, 0, 1, 1, 0 }, { -0.5f, h - 0.5f, 0, 1, 0, 1 }, { w - 0.5f, h - 0.5f, 0, 1, 1, 1 } };
  dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(V));
  dev->EndScene();
  dev->SetTexture(0, old); if (old) old->Release();
  dev->ApplyStateBlock(sb); dev->DeleteStateBlock(sb);
}

// (7 Dec, G5) the transparent picture: a render-target texture of the world's size (kept between shots), one depth
// pass into it (pass: D8ON11_PassDepth through xikit_render.h), then the 32-bit picture. 1 written, 0 no texture or
// file, -1 the pass refused
static IDirect3DTexture8 *g_atex; static UINT g_aw, g_ah;
extern "C" int ph_shot_depth(void *device, void *scene, void *depth, int (__stdcall *pass)(unsigned, void *, void *, void *, const float *, unsigned), unsigned shader) {
  IDirect3DDevice8 *dev = (IDirect3DDevice8 *)device; IDirect3DTexture8 *src = (IDirect3DTexture8 *)scene;
  IDirect3DSurface8 *lv = nullptr; D3DSURFACE_DESC sd = {};
  if (FAILED(src->GetSurfaceLevel(0, &lv)) || !lv) return 0;
  lv->GetDesc(&sd); lv->Release();
  if (!g_atex || g_aw != sd.Width || g_ah != sd.Height) {
    if (g_atex) { g_atex->Release(); g_atex = nullptr; }
    if (FAILED(dev->CreateTexture(sd.Width, sd.Height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_atex)) || !g_atex) { logf("photo_mode: photo_shot_alpha: no %ux%u texture for the picture", sd.Width, sd.Height); return 0; }
    g_aw = sd.Width; g_ah = sd.Height;
  }
  IDirect3DSurface8 *dst = nullptr; int r = 0;
  if (SUCCEEDED(g_atex->GetSurfaceLevel(0, &dst)) && dst) {
    r = pass(shader, src, depth, dst, nullptr, 0) ? (ph_shot_bits(dev, g_atex, 1) ? 1 : 0) : -1;
    dst->Release();
  }
  return r;
}
extern "C" void ph_alpha_release(void) { if (g_atex) { g_atex->Release(); g_atex = nullptr; } }
