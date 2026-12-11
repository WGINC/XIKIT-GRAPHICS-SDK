// d8_common.h -- d3d8on11: the log and the formats, shared by the D3D8 side and the executor (d8_common.cpp).
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d8.h>
#define D3DCOLORVALUE_DEFINED            // d3d8types.h has defined it; dxgitype.h would again
#include <dxgiformat.h>
#include <stdint.h>

// ---- log (d8_log_name next to the module; each message once unless counted) ------------------------------------
extern const char *d8_log_name;
void d8_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
// (14 Nov) the periodic statistics lines (every 600 frames, and the like) are written only with log_stats=1 in
// d3d8on11.ini (default 1; the installer sets 0, its debug mode 1). Each such block holds a D8StatsScope: d8_log drops
// what that thread writes inside one while log_stats is 0. Read by each process when it opens its log.
extern thread_local int d8_stats_depth;
struct D8StatsScope { D8StatsScope() { d8_stats_depth++; } ~D8StatsScope() { d8_stats_depth--; } };
bool d8_log_stats_on();
void d8_crash_install();
// the records already written after the one the executor runs now (ring modes; none in direct mode): f is called for
// each in order until it returns nonzero; returns whether it did (d8_link.cpp, 22 Nov: discard_hints)
typedef int (*D8PeekFn)(uint16_t op, const uint8_t *p, uint32_t n, void *ctx);
bool d8_peek(D8PeekFn f, void *ctx);                         // exceptions of the fatal kinds to the log (d8_common.cpp)
// once per name and calling module, naming the caller (module+offset): in a process with other Direct3D users (Windower's
// Hook.dll draws through the same device) the log says whose call it was. ra: the return address in the method itself;
// called from a helper of ours instead, it names d3d8.dll
void d8_notimpl_at(const char *what, void *ra);
#define d8_notimpl(what) d8_notimpl_at((what), __builtin_return_address(0))
const char *d8_caller(void *ra, char *buf, size_t n, char *mod = nullptr, size_t nmod = 0);
// (18 Nov) readbacks by the game's call site: the public lock and copy methods note their return address, each
// X_READBACK is counted under it with the time it waited; the top sites logged with the frame stats (d8_device.cpp)
extern thread_local void *d8_rb_site;
void d8_rb_count(double ms);
void d8_rb_log(unsigned frames);
// (1 Dec, ISSUES 1.2) a texture or surface asked for past 16384 a side (D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION, d3d11.h;
// also the MaxTextureWidth/Height this device reports): logged with who asked (the caller's module and offset, and the
// stack values that point into code above it), at most 16 lines a start. It changes nothing: the request is answered
// as before. The owner's log showed "CreateTexture2D 8388608x1 format 21: 0x80070057" with no caller.
void d8_big_note(const char *what, unsigned w, unsigned h, unsigned fmt, unsigned levels, unsigned usage, unsigned pool, void *ra);
static inline bool d8_too_big(unsigned w, unsigned h) { return w > 16384 || h > 16384; }
// (1 Dec) refuse_too_large=1 (d3d8on11.ini; default 1; D8ON11_REFUSE_TOO_LARGE overrides): such a request is refused
// with D3DERR_INVALIDCALL instead of answered D3D_OK with a texture the executor cannot make. Sources: this device's
// caps say 16384 at most (MaxTextureWidth/Height); Direct3D 11/12 cannot make more; Wine's d3d8 refuses the owner's
// 8388608x1 (D3DERR_NOTAVAILABLE, test t8 bigtex); Microsoft's runtime on hardware capped at these sizes refuses it too.
// Which code Microsoft's runtime returns for it is not documented: INVALIDCALL is the one of the documented
// CreateTexture failures (IDirect3DDevice9::CreateTexture, Microsoft Learn) that names a bad argument (a choice, said
// so). 0: answered as before 1 Dec
extern bool d8_refuse_big;
static inline double qpc_now_ms() { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return t.QuadPart * 1000.0 / (double)f.QuadPart; }   // "Module.dll+0x1234"
void d8_once(const char *key, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

// ---- formats ------------------------------------------------------------------------------------------------------
struct FmtInfo {
  DXGI_FORMAT dxgi;   // DXGI_FORMAT_UNKNOWN: not supported here
  int bpp;            // bits per pixel (0 for block formats)
  int block;          // bytes per 4x4 block (BC formats), else 0
  bool depth;
};
FmtInfo d8_fmt(D3DFORMAT f);
// (8 Dec, the owner's freezes: frames slowing over a session, then the device removed, on an adapter with 0 MB of its
// own memory) what this device holds, by kind, for the 600-frame statistics: live count, the GPU bytes they take
// (textures with their made levels, render targets, depth surfaces, buffers; image surfaces and system-memory
// textures and buffers count, with 0 GPU bytes), and how many were made and released since the last line
enum D8LiveKind { D8L_TEX, D8L_TARGET, D8L_IMAGE, D8L_VB, D8L_IB, D8L_N };
void d8_live_add(int kind, long long gpu_bytes);    // one made
void d8_live_sub(int kind, long long gpu_bytes);    // one released
void d8_live_log(void);                             // the line (inside a D8StatsScope)
long long d8_tex_bytes(D3DFORMAT f, unsigned w, unsigned h, unsigned levels, unsigned faces);
UINT d8_pitch(D3DFORMAT f, UINT w);                 // bytes per row (per row of blocks for BC)
UINT d8_rows(D3DFORMAT f, UINT h);                  // rows (rows of blocks for BC)
// depth_reads (docs/DEVKIT.md D3c): a depth format's typeless resource format and the format a shader reads it with
// (DXGI: D24_UNORM_S8_UINT is R24G8_TYPELESS, read as R24_UNORM_X8_TYPELESS; D16_UNORM R16_TYPELESS, read as R16_UNORM;
// D32_FLOAT R32_TYPELESS, read as R32_FLOAT); DXGI_FORMAT_UNKNOWN for any other
static inline DXGI_FORMAT d8_depth_typeless(DXGI_FORMAT f) {
  return f == DXGI_FORMAT_D24_UNORM_S8_UINT ? DXGI_FORMAT_R24G8_TYPELESS : f == DXGI_FORMAT_D16_UNORM ? DXGI_FORMAT_R16_TYPELESS :
         f == DXGI_FORMAT_D32_FLOAT ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_UNKNOWN; }
static inline DXGI_FORMAT d8_depth_srv(DXGI_FORMAT f) {
  return f == DXGI_FORMAT_D24_UNORM_S8_UINT ? DXGI_FORMAT_R24_UNORM_X8_TYPELESS : f == DXGI_FORMAT_D16_UNORM ? DXGI_FORMAT_R16_UNORM :
         f == DXGI_FORMAT_D32_FLOAT ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_UNKNOWN; }
