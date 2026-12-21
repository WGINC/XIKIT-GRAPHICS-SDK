// d8_proto.h -- d3d8on11's command stream: what the D3D8 side (in the game) sends the executor (d8_exec.cpp), which
// alone uses Direct3D 11. The executor runs in the game's process (on the game's thread, or on a thread of its own:
// docs/D3D11.md phase 1 and 2, design A) or in a process of its own, built natively for ARM64 (design B, "ARM mode").
// So everything here is fixed-width with no pointers, and lays out the same in an x86 and an ARM64 build (natural
// alignment, Windows ABI on both); the static_asserts at the end pin the sizes.
//
// A record: XHdr, then its payload, padded to 8 bytes. Objects are named by ids the D3D8 side gives them; the back
// buffer is X_BACKBUFFER. A record marked "sync" is answered: the D3D8 side waits for the executor to reach it and
// reads the reply (XReply). Everything else is executed in order, later.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <d3d11.h>

enum : uint16_t {
  X_PAD = 0,         // the rest of the ring until it wraps (the transport's)
  X_INIT,            // sync: XInit -> hr
  X_RESIZE,          // sync: XInit (the window and sizes again; Reset) -> hr
  X_TEX,             // XTex: a texture (or cube texture, render-target texture), a render target, a depth surface
  X_BUF,             // XBuf
  X_DESTROY,         // uint32 id
  X_UPLOAD_TEX,      // XUpTex, then the rows
  X_UPLOAD_BUF,      // XUpBuf, then the bytes
  X_TARGETS,         // XTargets
  X_CLEAR,           // XClear, then its rectangles
  X_COPY,            // XCopy
  X_DRAW,            // XDraw, then UP vertex bytes, then index bytes
  X_PRESENT,         // (no payload)
  X_READBACK,        // sync: XRef -> the subresource's rows (pitch packed)
  X_FINISH,          // sync: nothing; answered when everything before it has run
  X_QUIT,            // the executor process ends
  X_OPTION,          // XOption: an executor switch (the A/B of d3d8on11.ini's exec_ab, d8_device.cpp)
  X_SNAP,            // XSnap: a small lockable render target copied now to a staging texture of its own; its rows go
                     // to the snapshot table (SnapSlot) when a Present finds the GPU done with that copy
  X_SKIN,            // XSkin, then its palette
  X_DRAW_SAME,       // draw_delta: an XDraw's bytes from `stream` to its end; its bytes before that are the last
                     // X_DRAW's (or X_DRAW_SAME's): nothing a packet is built from has changed but buffers and range
  X_MIPS,            // XMips, then level 0's rows (packed): the executor makes levels 1 .. levels-1 (d8_mip.cpp) and
                     // uploads them (mip_exec, 22 Nov)
  X_PASS_SHADER,     // sync: XPassShader, then a pixel shader's HLSL source (entry ps) -> hr (a mod's shader pass:
                     // D8ON11_PassShader, docs/DEVKIT.md D3b)
  X_PASS,            // XPass, then nconst float4 constants: one full-screen draw of that shader into dst, src at t0
  X_VSPROG,          // XVsProg, then a vertex shader program's HLSL statements (d8_vsh.cpp): kept by its number, which
                     // VSKey.prog_lo/prog_hi name (6.2, 14 Dec; numbers are never used twice)
  X_PSPROG           // XVsProg (the same layout), then a pixel shader program's statements (d8_vsh.cpp psh_translate),
                     // by the number PSKey.prog names (6.2, 15 Dec)
};
struct XVsProg { uint32_t prog, bytes; };
struct XMips { uint32_t id, fmt, w, h, levels; };
enum : uint32_t { XDRAW_HEAD = 3156, XDRAW_TAIL = 176 };   // offsetof(XDraw, stream), and the rest (asserted below)
#define X_BACKBUFFER 1u

struct XHdr { uint16_t op, pad; uint32_t bytes; };              // bytes: the payload's, before padding
struct XReply { int32_t hr; uint32_t bytes; };                  // then the data
struct XRef { uint32_t id, level, face; };                      // a surface: a texture's level and face, or a whole surface
// a shader pass (D8ON11_Pass): the mod's pixel shader `float4 ps(float4 pos : SV_Position, float2 uv : TEXCOORD0)`
// over the destination; t0 is the source (a copy of it as it was, so source and destination may be one texture), s0
// samples it LINEAR / CLAMP, b0 holds the constants (float4 c[XPASS_MAXCONST]); depth (0: none) a depth surface read
// at t1 (its depth in .r, 0..1), when the device was made with depth_reads=1 (d3d8on11.ini; OPT_DEPTHREAD)
struct XPassShader { uint32_t id, bytes; };
struct XPass { uint32_t shader; XRef src, dst; uint32_t nconst, depth; };
enum : uint32_t { XPASS_MAXCONST = 64 };

struct XInit {
  uint64_t hwnd;                                                // the game's window (a handle is valid across processes)
  uint32_t width, height, ds_format;                            // the back buffer; the automatic depth surface (0: none)
  uint32_t ds_id;                                               // its id
  uint32_t interval;                                            // IDXGISwapChain::Present's SyncInterval, 0 to 4 (Dev::present_interval)
  uint32_t pad;
};
enum : uint32_t { XT_TEXTURE = 0, XT_RENDERTARGET = 1, XT_DEPTH = 2 };
struct XTex { uint32_t id, kind, width, height, levels, faces, d3dfmt, usage; };
struct XBuf { uint32_t id, length, index, dyn; };   // dyn: a D3D11 dynamic buffer, written by Map (d3d8on11.ini dynamic_buffers)
struct XUpTex { uint32_t id, sub, x, y, w, h, rowbytes, rows; };  // a rectangle of subresource sub (D3D11 numbering)
struct XUpBuf { uint32_t id, offset, length, flags; };   // flags: the game's D3DLOCK_DISCARD / D3DLOCK_NOOVERWRITE (a dyn buffer's Map)
struct XTargets { XRef rt; uint32_t ds; };                          // ds 0: none
struct XClear { uint32_t flags, color; float z; uint32_t stencil; uint32_t width, height, nrects; };  // then nrects XRect
struct XRect { int32_t x1, y1, x2, y2; };   // nrects 0: the whole target (and depth surface); else these, in target pixels
enum : uint32_t { OPT_FILTER = 1, OPT_BATCH = 2, OPT_SITES = 3, OPT_FLIP = 4, OPT_GPUTIME = 5, OPT_LATENCY = 6, OPT_BUFARENA = 7, OPT_MERGE = 8, OPT_D3D12 = 9, OPT_BACKEND = 10, OPT_DISCARD = 11, OPT_SWAPBUF = 12, OPT_DEPTHREAD = 13 };   // OPT_SWAPBUF: swap_buffers, the Direct3D 12 swap chain's buffer count (2-4), before X_INIT   // OPT_DISCARD: discard_hints (Exec12::present, 22 Nov)   // OPT_BACKEND: 12 runs the stream on Direct3D 12 (d8_exec12.h), before X_INIT   // OPT_D3D12: d3d12_probe (Exec::d3d12_probe)   // OPT_MERGE: draw_merge (bit 0: on now; bit 1: set at the start, the executor keeps what it needs)   // OPT_BUFARENA: buffer_arena, value = the arena's KB (0: off)
//   // OPT_LATENCY: IDXGIDevice1::SetMaximumFrameLatency (frame_latency)   // OPT_FLIP: the flip-model swap chain (swap_flip); OPT_GPUTIME: the GPU's time per frame (gpu_time)   // OPT_SITES: the draw time by the game's call site (d3d8on11.ini draw_sites)   // OPT_BATCH: Exec::batch (d8_exec.h)
struct XOption { uint32_t key, value, settle; };   // settle: frames after it that the executor's phase figures leave out
struct XCopy { XRef src, dst; int32_t left, top, right, bottom, x, y; };
// The snapshot table: shared memory after the reply area (thread and remote; direct mode has its own). A lockable
// render target that only CopyRects writes gets a slot; each CopyRects into it is followed by X_SNAP with the
// surface's write count. The executor fills the slot when Map with D3D11_MAP_FLAG_DO_NOT_WAIT succeeds on the staging
// copy ("DXGI_ERROR_WAS_STILL_DRAWING" while the GPU is busy with it: D3D11_MAP_FLAG, Direct3D 11 reference), so it
// never waits. A LockRect whose surface's write count equals the slot's reads the slot instead of X_READBACK: the same
// bytes, since nothing has written the surface since that copy (d8_res.cpp, Surf::LockRect). A sequence lock: ver is
// odd while the executor writes.
struct XSnap { XRef dst; uint32_t slot, wseq; };
enum : uint32_t { SNAP_SLOTS = 4096, SNAP_BYTES = 1024 };    // 16x16 at 32 bits: the occlusion target (HISTORY, 11 Oct)
// (4096 from 22 Nov: the owner's zone change had 706-877 occlusion objects, 3 surfaces each in speedfix's occlusion_late;
// past 1024 a surface had no slot and its do-not-wait lock waited, 3.3-3.6 ms each, 6,000-7,400 a minute)
struct SnapSlot { volatile uint32_t ver, id, wseq, bytes; uint8_t data[SNAP_BYTES]; };

// ---- draws: the fixed-function pipeline as generated shaders (d8_ff.cpp decides, d8_exec.cpp draws) ------------------
// SE_SKIN (gpu skinning, d8_skin.h): the element's stream holds 64-byte source vertices (XSkinVtx); the vertex shader
// makes the position and the normal from them and the bone palette
enum Sem : uint8_t { SE_POS, SE_POST, SE_NORMAL, SE_COLOR, SE_TEX, SE_PSIZE, SE_WEIGHT, SE_SKIN };
struct XSkinVtx { float pa[4], pb[4], na[3], nb[3]; uint16_t bone[2]; uint32_t pad; };   // 64 bytes
enum : uint32_t { SKIN_BONES = 256 };                       // the palette's size (a constant buffer of 16 KB)
// X_SKIN: buffers pos and nrm stand for source buffer src skinned by the palette that follows (nbones x 64 bytes), or
// by the palette of the X_SKIN before when nbones is 0; until either buffer is uploaded to
struct XSkin { uint32_t pos, nrm, src, nbones; };
enum VFmt : uint8_t { V_F1, V_F2, V_F3, V_F4, V_COLOR, V_UBYTE4, V_SHORT2, V_SHORT4 };
struct VElem { uint8_t sem, idx, stream, fmt; uint16_t off; };
struct VSKey {
  // prog_lo (here) and prog_hi (at the end), in what were padding bytes: the vertex shader program's number (X_VSPROG),
  // 0 for the fixed-function pipeline (6.2)
  uint8_t nel, prog_lo; VElem el[16];
  uint8_t rhw, lighting, nlights, ltype[8];
  uint8_t matsrc[4];                      // diffuse, specular, ambient, emissive: 0 material, 1 vertex diffuse, 2 vertex specular
  uint8_t specular, localviewer, normalize;
  uint8_t fogsrc, flat, tween;            // the fog coordinate (FOG_* below); flat shading; D3DVBF_TWEENING
  uint8_t vfog;                           // vertex fog: 0 none, else the factor made per vertex (1 linear, 2 exp, 3 exp2)
  uint8_t ntc; struct { uint8_t src, idx, count, proj; } tc[8];   // per stage: 0 passthru, 1 cs normal, 2 cs position, 3 cs reflection
  uint8_t prog_hi;
};
inline uint32_t vk_prog(const VSKey &k) { return (uint32_t)k.prog_lo | (uint32_t)k.prog_hi << 8; }
// The fog model (Wine 9.0 wined3d: utils.c wined3d_ffp_get_vs_settings / wined3d_ffp_get_fs_settings /
// get_fog_start_end, glsl_shader.c shader_glsl_generate_fog_code): the vertex shader gives one coordinate, the pixel
// shader turns it into the factor with the table mode if set, else the vertex mode, linearly from FOGSTART/FOGEND or by
// FOGDENSITY. With no table mode and no vertex mode (or pre-transformed vertices) the coordinate is the specular alpha,
// read linearly with start 255 and end 0, so the factor is that alpha.
// Vertex fog differs from Wine: the factor itself is made per vertex, clamped to [0, 1] and interpolated (VSKey.vfog),
// as the DirectX 8.1 reference says ("Vertex Fog": "it applies fog calculations at each vertex in a polygon, and then
// interpolates the results"; "The system stores the fog factor in the alpha component of the specular color for a
// vertex") and as Microsoft's own runtime with its reference device draws it (t8 fog_vertex_linear, T8_REF).
enum { FOG_OFF, FOG_SPECA, FOG_RANGE, FOG_EYEZ, FOG_RHWZ, FOG_CLIPZ, FOG_RHWW };
struct PSKey {
  struct { uint8_t cop, ca1, ca2, ca0, aop, aa1, aa2, aa0, res, tex, tcn; } s[8];
  uint8_t nstages, alphatest, fog, specadd;   // fog: 0 none, 1 linear, 2 exp, 3 exp2
  uint8_t flat;
  // a test only (D8ON11_TEST_TIES; zero otherwise): bit i set when stage i's MINFILTER / MAGFILTER is POINT, its
  // MIPFILTER LINEAR
  uint8_t tie_minpt, tie_magpt, tie_miplin;
  uint8_t prog_lo, prog_hi, pad_[2];    // a pixel shader program's number (X_PSPROG), 0 for the fixed-function stages (6.2)
};
// the constants (one buffer per stage; float4 rows)
struct VSConst {
  float wvp[16], wv[16], wvn[16], proj[16];   // world*view*proj, world*view, its inverse transpose (normals), projection
  float tex[8][16];
  float vp[4];                                // viewport x, y, w, h (pre-transformed vertices)
  float fix[4];                               // the D3D8 to D3D11 pixel offset in clip space (x, y); the tween factor (z)
  float ambient[4], mdiff[4], mamb[4], mspec[4], memis[4], mpow[4];
  float ldiff[8][4], lspec[8][4], lamb[8][4], lpos[8][4], ldir[8][4], latt[8][4], lspot[8][4];
  float fog[4];                               // start, end, density, 1/(end-start)
};
struct PSConst { float tfactor[4], fogcolor[4], fog[4], aref[4]; float c[8][4]; };   // c: a pixel shader program's c0..c7 (6.2)

enum : uint32_t { XD_DRAW = 0, XD_INDEXED = 1, XD_UP = 2, XD_UP_INDEXED = 3, XD_INLINE_INDEXED = 4 };
struct XDraw {
  VSKey vk; PSKey pk;
  VSConst vc; PSConst pc;
  D3D11_BLEND_DESC blend; D3D11_DEPTH_STENCIL_DESC depth; D3D11_RASTERIZER_DESC raster; D3D11_VIEWPORT viewport;
  uint32_t stencil_ref;
  uint32_t nstages; struct { uint32_t tex; D3D11_SAMPLER_DESC sampler; uint32_t first_level, nlevels; } stage[8];   // tex: an id, 0 none; the levels it may read
  struct { uint32_t buf, stride; } stream[16];                                       // buf: an id, 0 unbound
  uint32_t ib, ib32;                                                                 // the index buffer (XD_INDEXED)
  uint32_t topology;                                                                 // D3D11_PRIMITIVE_TOPOLOGY
  uint32_t kind;                                                                     // XD_*
  uint32_t count, start, base;          // vertices or indices to draw; the first; the base vertex (indexed)
  uint32_t up_vbytes, up_stride;        // XD_UP*: vertex bytes that follow, their stride (stream 0)
  uint32_t ibytes, i32;                 // XD_UP_INDEXED / XD_INLINE_INDEXED: index bytes that follow the vertices; 32-bit
  uint32_t site;                        // the draw call's return address in FFXiMain.dll, as an offset from its base; ~0: not the game's (a mod's call)
};

static_assert(sizeof(XHdr) == 8 && sizeof(XInit) == 32 && sizeof(XTex) == 32 && sizeof(XUpTex) == 32 && sizeof(XOption) == 12 &&
              sizeof(XSnap) == 20 && sizeof(SnapSlot) == 16 + SNAP_BYTES, "the stream's layout");
static_assert(sizeof(XSkinVtx) == 64 && sizeof(XSkin) == 16, "gpu skinning's layout");
static_assert(sizeof(XPassShader) == 8 && sizeof(XPass) == 36 && sizeof(XVsProg) == 8, "the shader pass's and program's layout");
static_assert(sizeof(VElem) == 6 && sizeof(VSKey) == 154 && sizeof(PSKey) == 100, "the keys' layout");
// the draw packet, as both builds lay it out (checked with i686 MinGW-w64 g++ and zig 0.16.0 clang for aarch64-windows)
static_assert(XDRAW_HEAD == offsetof(XDraw, stream) && XDRAW_HEAD + XDRAW_TAIL == sizeof(XDraw), "the draw packet's head and tail");
// (15 Dec, 6.2: 3332 bytes, from 3200: PSKey's program number and PSConst's c0..c7; measured with a probe built from
// these headers, then pinned here)
static_assert(sizeof(XDraw) == 3332 && offsetof(XDraw, vc) == 256 && offsetof(XDraw, pc) == 2064 && offsetof(XDraw, blend) == 2256 &&
              offsetof(XDraw, stage) == 2644 && offsetof(XDraw, stream) == 3156, "the draw packet's layout");
