// d8.h -- d3d8on11: our own Direct3D 8 device on Direct3D 11 (docs/D3D11.md, design A, phase 1).
//
// Layout of the work:
//   - the D3D8 side (entry points): keeps the state the game can read back (Get*), owns the D3D8 objects, and records
//     what the GPU must do as records of the command stream (d8_proto.h, through d8_link.h);
//   - the executor (Exec): plays commands into D3D11. Phase 1 runs it on the game's thread at each sync point (a draw,
//     Clear, Present, a copy, a lock of GPU data); phase 2 moves the same function to another thread or process.
// Anything not implemented logs once and fails (d8_gen.h), so what the game needs is found, not guessed.
#pragma once
#define COBJMACROS
#include "d8_common.h"                     // the log, the formats (shared with the executor)
#include "d8_link.h"                       // the command stream to the executor (d8_proto.h)
#include <string.h>
#include <map>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <string>

#include "d8_gen.h"

struct Dev;
struct Tex; struct Surf;
// a lock flag of this device's own (bit 0x4000 is not a Direct3D 8 lock flag: d3d8types.h defines READONLY 0x10,
// NOSYSLOCK 0x800, NOOVERWRITE 0x1000, DISCARD 0x2000, NO_DIRTY_UPDATE 0x8000); see Surf::LockRect
#define D8ON11_LOCK_DONOTWAIT 0x4000u
// what such a lock fails with when the snapshot is not there yet (Direct3D 9's D3DERR_WASSTILLDRAWING value,
// MAKE_D3DHRESULT(540); Direct3D 8 has no such code)
#define D8ON11_NOTYET ((HRESULT)0x8876021CL)

// ---- a surface: a texture level, a render target, a depth-stencil surface, an image surface or the back buffer --
enum SurfKind { SK_TEXLEVEL, SK_RT, SK_DS, SK_IMAGE, SK_BACKBUFFER };
struct Surf final : public IDirect3DSurface8_Stub {
  LONG ref = 1;
  Dev *dev; SurfKind kind; IUnknown *container = nullptr;   // the texture of a texture level (not referenced)
  UINT w, h, level = 0, face = 0; D3DFORMAT fmt; D3DPOOL pool; DWORD usage; bool lockable = false;
  uint32_t id = 0;                               // the executor's object: its own (RT, DS, back buffer) or the container's
  std::vector<uint8_t> cpu;                      // image surfaces, and what a lock reads back or writes
  bool locked = false; DWORD lockFlags = 0; RECT lockRect = {0, 0, 0, 0};   // the open lock's flags and rectangle
  // a lockable render target's snapshot (d8_proto.h, X_SNAP): its slot (-1: none), how many times it has been written,
  // and whether it was ever a render target (then draws and Clear write it too, and it never takes a snapshot)
  int snap = -1; uint32_t wseq = 0; bool drawn = false;
  Surf(Dev *d, SurfKind k, UINT w_, UINT h_, D3DFORMAT f, D3DPOOL p, DWORD u);
  ~Surf();
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **);
  ULONG STDMETHODCALLTYPE AddRef();
  ULONG STDMETHODCALLTYPE Release();
  HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **);
  HRESULT STDMETHODCALLTYPE GetContainer(REFIID, void **);
  HRESULT STDMETHODCALLTYPE GetDesc(D3DSURFACE_DESC *);
  HRESULT STDMETHODCALLTYPE LockRect(D3DLOCKED_RECT *, const RECT *, DWORD);
  HRESULT STDMETHODCALLTYPE UnlockRect();
  XRef xref() const { XRef r = {id, level, face}; return r; }
};

// ---- a 2D texture (cube textures are Tex with six faces) -------------------------------------------------------------
struct TexCore {
  Dev *dev; UINT w, h, levels, faces; D3DFORMAT fmt; D3DPOOL pool; DWORD usage;
  // mipmaps (19 Nov; d8_mip.cpp): the executor's texture has xlevels levels; levels 1.. are made here from level 0
  // (the game still sees `levels`); gen: they hold level 0 as it is now; regen counts the level-0 texels rebuilt from
  // regen_frame on (a texture that rebuilds more than twice its size in 60 frames stops getting levels: it would cost
  // every frame); mcpu: the made levels (kept to make again only the part a write reaches: mip_update); cut: a cutout
  // (always made whole); dirty: the part of level 0 locked for writing since the last build (dall: all of it)
  long long live_b = -1;                         // (8 Dec) its GPU bytes as counted in d8_live (-1: not counted)
  // decoded (6.3, 14 Dec): a block-format texture whose top level is not whole 4x4 blocks: the executor holds it as
  // A8R8G8B8 and each level is decoded here (mip_decode) when sent (send), since D3D11 wants a BC top level in whole
  // blocks; copies between it and GPU surfaces are refused (logged once)
  bool decoded = false; void send(UINT face, UINT l);
  UINT xlevels = 0; bool gen = false, mipped = false, cut = false, dall = false, dany = false; uint32_t regen_frame = 0; uint64_t regen = 0;
  UINT dx0 = 0, dy0 = 0, dx1 = 0, dy1 = 0; std::vector<std::vector<uint8_t>> mcpu;
  uint32_t mserial = 0;                          // mip_async: the build whose levels may be taken (a newer write makes older builds void)
  void dirty(const RECT *r);
  void build_mips();
  uint32_t id = 0;                               // the executor's texture (0: kept on the CPU only, D3DPOOL_SYSTEMMEM)
  std::vector<std::vector<uint8_t>> cpu;         // per face*levels+level: what the game writes through LockRect
  std::vector<Surf *> surfs;                     // per face*levels+level, made on first GetSurfaceLevel
  std::vector<char> readonly;                    // per face*levels+level: the open lock is D3DLOCK_READONLY
  // per face*levels+level: the GPU copy is newer than the CPU copy (a CopyRects from a GPU surface wrote it), so the
  // next lock reads the level back first (TexCore::lock)
  std::vector<char> stale;
  UINT lw(UINT l) const { UINT v = w >> l; return v ? v : 1; }
  UINT lh(UINT l) const { UINT v = h >> l; return v ? v : 1; }
  HRESULT init(Dev *d, UINT w_, UINT h_, UINT lv, UINT faces_, DWORD u, D3DFORMAT f, D3DPOOL p);
  void destroy();
  HRESULT lock(UINT face, UINT l, D3DLOCKED_RECT *lr, const RECT *r, DWORD flags);
  HRESULT unlock(UINT face, UINT l);
  Surf *surface(IUnknown *owner, UINT face, UINT l);
};
struct Tex final : public IDirect3DTexture8_Stub {
  LONG ref = 1; TexCore c;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **);
  ULONG STDMETHODCALLTYPE AddRef();
  ULONG STDMETHODCALLTYPE Release();
  HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **);
  D3DRESOURCETYPE STDMETHODCALLTYPE GetType() { return D3DRTYPE_TEXTURE; }
  DWORD STDMETHODCALLTYPE GetLevelCount() { return c.levels; }
  DWORD STDMETHODCALLTYPE SetPriority(DWORD) { return 0; }
  DWORD STDMETHODCALLTYPE GetPriority() { return 0; }
  void STDMETHODCALLTYPE PreLoad() {}
  DWORD STDMETHODCALLTYPE SetLOD(DWORD) { return 0; }
  DWORD STDMETHODCALLTYPE GetLOD() { return 0; }
  HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT, D3DSURFACE_DESC *);
  HRESULT STDMETHODCALLTYPE GetSurfaceLevel(UINT, IDirect3DSurface8 **);
  HRESULT STDMETHODCALLTYPE LockRect(UINT, D3DLOCKED_RECT *, const RECT *, DWORD);
  HRESULT STDMETHODCALLTYPE UnlockRect(UINT);
  HRESULT STDMETHODCALLTYPE AddDirtyRect(const RECT *) { return D3D_OK; }
};
struct CubeTex final : public IDirect3DCubeTexture8_Stub {
  LONG ref = 1; TexCore c;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **);
  ULONG STDMETHODCALLTYPE AddRef();
  ULONG STDMETHODCALLTYPE Release();
  HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **);
  D3DRESOURCETYPE STDMETHODCALLTYPE GetType() { return D3DRTYPE_CUBETEXTURE; }
  DWORD STDMETHODCALLTYPE GetLevelCount() { return c.levels; }
  DWORD STDMETHODCALLTYPE SetPriority(DWORD) { return 0; }
  DWORD STDMETHODCALLTYPE GetPriority() { return 0; }
  void STDMETHODCALLTYPE PreLoad() {}
  DWORD STDMETHODCALLTYPE SetLOD(DWORD) { return 0; }
  DWORD STDMETHODCALLTYPE GetLOD() { return 0; }
  HRESULT STDMETHODCALLTYPE GetLevelDesc(UINT, D3DSURFACE_DESC *);
  HRESULT STDMETHODCALLTYPE GetCubeMapSurface(D3DCUBEMAP_FACES, UINT, IDirect3DSurface8 **);
  HRESULT STDMETHODCALLTYPE LockRect(D3DCUBEMAP_FACES, UINT, D3DLOCKED_RECT *, const RECT *, DWORD);
  HRESULT STDMETHODCALLTYPE UnlockRect(D3DCUBEMAP_FACES, UINT);
  HRESULT STDMETHODCALLTYPE AddDirtyRect(D3DCUBEMAP_FACES, const RECT *) { return D3D_OK; }
};

// ---- vertex and index buffers: a CPU copy the game locks, uploaded to the GPU buffer at Unlock ------------------------
// interp (17 Nov): one skinned character mesh across frames (d8_device.cpp, "interp"): its bone palette at the last
// two ticks it was seen at, and the world matrices of the draws after its job (by ordinal) at the same ticks
struct ITrack {
  uint32_t seen = 0, tick = 0, nb = 0; bool hasprev = false, blend = false; std::vector<float> pp, pc;
  D3DMATRIX wp[8], wc[8]; uint32_t wtick[8] = {}; bool whas[8] = {};
};
struct BufCore {
  Dev *dev; UINT len; DWORD usage, fvf; D3DFORMAT fmt; D3DPOOL pool; bool index;
  std::vector<uint8_t> cpu; uint32_t id = 0;     // the executor's buffer (0: system memory only)
  bool live = false;                             // (8 Dec) counted in d8_live
  UINT lo = 0, hi = 0; int locks = 0;            // the range written since the last upload
  DWORD lflags = 0; bool dyn = false;            // the locks' DISCARD / NOOVERWRITE since then; a dynamic executor buffer
  // gpu skinning (d8_skin.h): this vertex buffer stands for a skinned mesh's positions (virt 1, its normals' buffer in
  // partner) or normals (virt 2) until it is written again; on an index buffer, the static sources made for its mesh
  uint8_t virt = 0; uint32_t partner = 0;
  // interp (17 Nov): the track of the skinning job that last wrote this buffer, valid in frame itrack_frame only, and
  // the number of draws that read it since (each draw after a job is an ordinal: its world matrix is tracked apart)
  struct ITrack *itrack = nullptr; uint32_t itrack_frame = 0; uint8_t iword = 0;
  struct SkinSrc { uint32_t id = 0; const void *src = nullptr, *words = nullptr, *bonelist = nullptr, *dups = nullptr;
                   uint32_t c1 = 0, c2 = 0, nd = 0, shift = 0, maxb = 0; std::vector<uint16_t> used; } skin[2];
  HRESULT init(Dev *d, UINT len_, DWORD u, DWORD fvf_, D3DFORMAT f, D3DPOOL p, bool idx);
  void destroy();
  HRESULT lock(UINT off, UINT size, BYTE **p, DWORD flags);
  HRESULT unlock();
};
struct VB final : public IDirect3DVertexBuffer8_Stub {
  LONG ref = 1; BufCore c;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **);
  ULONG STDMETHODCALLTYPE AddRef();
  ULONG STDMETHODCALLTYPE Release();
  HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **);
  D3DRESOURCETYPE STDMETHODCALLTYPE GetType() { return D3DRTYPE_VERTEXBUFFER; }
  DWORD STDMETHODCALLTYPE SetPriority(DWORD) { return 0; }
  DWORD STDMETHODCALLTYPE GetPriority() { return 0; }
  void STDMETHODCALLTYPE PreLoad() {}
  HRESULT STDMETHODCALLTYPE Lock(UINT o, UINT s, BYTE **p, DWORD f) { return c.lock(o, s, p, f); }
  HRESULT STDMETHODCALLTYPE Unlock() { return c.unlock(); }
  HRESULT STDMETHODCALLTYPE GetDesc(D3DVERTEXBUFFER_DESC *);
};
struct IB final : public IDirect3DIndexBuffer8_Stub {
  LONG ref = 1; BufCore c;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **);
  ULONG STDMETHODCALLTYPE AddRef();
  ULONG STDMETHODCALLTYPE Release();
  HRESULT STDMETHODCALLTYPE GetDevice(IDirect3DDevice8 **);
  D3DRESOURCETYPE STDMETHODCALLTYPE GetType() { return D3DRTYPE_INDEXBUFFER; }
  DWORD STDMETHODCALLTYPE SetPriority(DWORD) { return 0; }
  DWORD STDMETHODCALLTYPE GetPriority() { return 0; }
  void STDMETHODCALLTYPE PreLoad() {}
  HRESULT STDMETHODCALLTYPE Lock(UINT o, UINT s, BYTE **p, DWORD f) { return c.lock(o, s, p, f); }
  HRESULT STDMETHODCALLTYPE Unlock() { return c.unlock(); }
  HRESULT STDMETHODCALLTYPE GetDesc(D3DINDEXBUFFER_DESC *);
};

// ---- the state the game can set and read back (D3D8 side) ---------------------------------------------------------------
struct State {
  DWORD rs[256]; DWORD tss[8][32];
  IDirect3DBaseTexture8 *tex[8];
  D3DMATRIX xf[512]; bool xfSet[512];
  D3DVIEWPORT8 vp; D3DMATERIAL8 mat;
  std::vector<D3DLIGHT8> light; std::vector<BOOL> lightOn;
  VB *stream[16]; UINT stride[16]; IB *ib; UINT baseVertex;
  DWORD vs, ps;
  float clip[6][4];
  UINT palette;                                  // the current texture palette (SetCurrentTexturePalette)
  float vsc[256][4];                             // the vertex shader constants c0..c255 (SetVertexShaderConstant; 6.2)
  float psc[8][4];                               // the pixel shader constants c0..c7 (SetPixelShaderConstant; 6.2)
};

// recorded state blocks: which pieces the block holds, with their values
struct Block {
  bool rs[256], tss[8][32], tex[8], xf[512], vp, mat, stream[16], ib, vs, ps, clip[6], palette, vsc[256], psc[8];
  std::vector<int> lights;                      // indices set or enabled
  State s;
  // the indices of rs, tss (stage * 32 + state) and xf that are set, made from the flags at the block's first copy
  // after it is complete (EndStateBlock or CreateStateBlock; the flags do not change after): copy_block walks these
  // instead of all 1,024 flags (23 Nov: copy_block was 2.8% of the game thread's samples)
  std::vector<uint16_t> irs, itss, ixf; bool indexed = false;
};

struct D8;
struct Dev final : public IDirect3DDevice8_Stub {
  bool draw_sites = false;                  // d3d8on11.ini draw_sites
  DWORD bl_sb = 0, bl_db = 0; bool bl_have = false; D3D11_BLEND bl_out[4] = {};   // ff_draw: the last blend pair's translations
  bool dynamic_buffers = false;             // d3d8on11.ini dynamic_buffers
  uint32_t draw_site = ~0u;                 // the game's call site of the draw being made (Draw* methods; XDraw::site)
  LONG ref = 1; D8 *d3d; HWND wnd; DWORD behavior; D3DPRESENT_PARAMETERS pp;
  Link *link = nullptr;                          // the command stream to the executor (direct, thread or remote)
  bool notReset = false;                         // a Reset failed: only Reset, TestCooperativeLevel, Release are valid
  // ids are taken on whichever thread creates an object. The game creates its device without D3DCREATE_MULTITHREADED
  // (Gfx_CreateDevice, 0x100034B0: behaviour 32 or 64), so D3D8 promises it no thread safety; whether it ever calls
  // the device from a second thread is not established (the frame capture notes such calls if they come). An atomic
  // id costs nothing and keeps two creations at once from sharing an id (test/t8.c threads)
  volatile LONG next_id = X_BACKBUFFER;
  uint32_t new_id() { return (uint32_t)InterlockedIncrement(&next_id); }
  Surf *backbuf = nullptr, *autods = nullptr, *curRT = nullptr, *curDS = nullptr;
  State st;
  // draw_delta: sgen counts every call that can change what a draw's packet is built from, other than the stream
  // sources and the index buffer (every device method that writes st, the targets, the vertex shader table or the
  // state blocks adds one). A buffer draw made with sgen as it was at the last full packet sends only the packet's
  // tail (X_DRAW_SAME); the executor puts it after the last full packet's head. fast_mask: the streams that packet read
  uint32_t sgen = 0, fast_gen = 0; bool fast_ok = false, draw_delta = false; uint16_t fast_mask = 0;
  uint64_t delta_n = 0, full_n = 0, delta_tot = 0, full_tot = 0;
  // up_merge (6.4, 14 Dec; d8_ff.cpp): consecutive DrawPrimitiveUP list or strip draws whose packets are equal in all
  // but their vertices are sent as one list draw; held here until a draw that differs or any other record (Link::pre)
  bool up_merge = false, um_have = false; XDraw um_p; std::vector<uint8_t> um_v; uint64_t um_in = 0, um_out = 0;
  void up_flush();
  uint8_t fast_virt = 0;                         // the last full packet was a skinned draw (its head differs)
  // gpu skinning: the live vertex and index buffer objects (a mod's pointers are checked against them), the bone
  // table last sent (D8ON11_Skin sends it again only when a bone the mesh uses differs), and counts for the log
  std::unordered_set<void *> live_bufs; std::vector<uint8_t> skin_table; uint32_t skin_table_n = 0;
  // live_bufs is written by whichever thread makes or releases a buffer (t8 threads: two at once): under this lock
  struct BufLock { CRITICAL_SECTION cs; BufLock() { InitializeCriticalSection(&cs); } ~BufLock() { DeleteCriticalSection(&cs); } } buf_lock;
  void buf_live(void *b, bool on) { EnterCriticalSection(&buf_lock.cs); if (on) live_bufs.insert(b); else live_bufs.erase(b); LeaveCriticalSection(&buf_lock.cs); }
  bool buf_is_live(void *b) { EnterCriticalSection(&buf_lock.cs); bool r = live_bufs.count(b) != 0; LeaveCriticalSection(&buf_lock.cs); return r; }
  uint64_t passes = 0; uint64_t skin_jobs = 0, skin_pals = 0, skin_built = 0, skin_refused = 0, skin_undrawn = 0, skin_jobs0 = 0, skin_pals0 = 0, skin_built0 = 0; bool gpu_skin = false;
  // mipmaps (19 Nov; d8_mip.cpp, d8_ff.cpp): levels made for the game's one-level managed textures, sampled trilinear
  // (anisotropic when `anisotropy` > 1 and the game magnifies LINEAR) in 3D draws; screen-space draws as the game has them
  uint32_t frame_no = 0;                       // Presents so far
  // mip_async (21 Nov, default 1): whole builds run on a worker thread (MipWorker, d8_res.cpp); the game's thread copies
  // level 0, and at Present takes finished builds and sends their levels; until then the texture is drawn with level 0
  struct MipWorker *mipw = nullptr; std::unordered_map<uint32_t, struct TexCore *> mip_live; void mip_take(); uint64_t mip_async_n = 0, mip_void = 0;
  bool mipmaps = false, mip_point_mag = true, mip_exec = false; uint64_t mip_exec_n = 0; int anisotropy = 0; uint64_t mip_built = 0, mip_parts = 0, mip_textures = 0, mip_dropped = 0, mip_built_t = 0, mip_parts_t = 0; double mip_ms = 0, mip_ms_max = 0, mip_ms_t = 0, mip_ms_max_t = 0;
  int skin(const struct D8Skin *j);
  // shader passes (D8ON11_PassShader, D8ON11_Pass; docs/DEVKIT.md D3b)
  uint32_t pass_shader(const char *hlsl, uint32_t bytes);
  int pass(uint32_t shader, IDirect3DTexture8 *src, IDirect3DSurface8 *dst, const float *consts, uint32_t nconst, IDirect3DSurface8 *depth);
  bool depth_reads = false;
  // interp (17 Nov; d8_device.cpp, "interp"): frames between the game's ticks drawn with each skinned character at the
  // blend of its last two ticks' bone palettes and world matrices. Needs gpu_skin and the clock of a mod (speedfix's
  // step: D8ON11_InterpClock). Off by default
  bool interp = false; uint32_t i_frame = 1, i_read = 0, i_tick = 0; bool i_live = false, i_istick = false; float i_alpha = 1, i_span = 1;
  std::unordered_map<std::string, struct ITrack> i_tracks; std::unordered_map<std::string, uint32_t> i_occ; std::vector<float> i_blend;
  uint64_t i_n[12] = {};                       // the counts in the log (d8_device.cpp, interp_log)
  void interp_frame();                         // the frame's clock, once a frame
  const float *interp_palette(const struct D8Skin *j, uint32_t nb, const std::vector<uint16_t> &used, VB *vp);
  bool interp_world(VB *s0, D3DMATRIX *out);  // a skinned draw's world matrix at the blend, if it is to be blended
  void interp_present();
  std::vector<Block *> blocks; Block *rec = nullptr;
  // prog (6.2): the program's number at the executor (X_VSPROG), 0 when it has no code or was not translated (why)
  struct VShader { bool used; DWORD fvf; std::vector<DWORD> decl, code; uint32_t prog = 0; std::string why; };
  uint32_t vsprog_next = 1;
  // pixel shader programs (6.2): handle = index + 1; prog: the program's number at the executor (X_PSPROG), 0 when not
  // translated (why); tex: bit n when it samples stage n
  struct PShader { bool used; uint32_t prog; unsigned tex; std::string why; };
  std::vector<PShader> pshaders; uint32_t psprog_next = 1;
  std::vector<VShader> vshaders;                // handle = (index << 1) | 1, as D3D8 handles have bit 0 set
  D3DGAMMARAMP gamma; bool inScene = false; UINT64 draws = 0, drawsNotExecuted = 0;
  HRESULT ff_draw(int kind, D3DPRIMITIVETYPE type, UINT prims, UINT startVertex, UINT minIndex, UINT numVerts, UINT startIndex,
                  const void *upv, UINT upStride, const void *upi, D3DFORMAT upiFmt);
  HRESULT init(D8 *o, HWND focus, DWORD beh, D3DPRESENT_PARAMETERS *p);
  HRESULT make_swap(bool resize);
  void release_swap();
  void defaults();
  void targets();                                // the current render target and depth surface to the executor
  // the executor's filter (d3d8on11.ini exec_filter) and its A/B (exec_ab: d8_device.cpp, Dev::ab_frame)
  struct AB { int on, after, phase, rounds, settle, filter, batch, flip, merge, go, polls; uint32_t key; double t0, ph0, last, sum, max; int i, frames; } ab = {};
  char ab_go_path[MAX_PATH] = {};          // exec_ab_go=1: the A/B starts when this file appears (abtest.bat writes it)
  void ab_frame();
  // Present's SyncInterval (d8_device.cpp, Dev::present_interval): d3d8on11.ini present_interval=0..4 forces it (-1:
  // not set, from the game's D3DPRESENT_PARAMETERS); `sync` is what X_INIT / X_RESIZE send the executor
  int present_force = -1; uint32_t sync = 0;
  int fs_borderless = 1;                                    // fullscreen= in d3d8on11.ini: 1 borderless (default) or mode, 0 window (d8_device.cpp, fs_cover)
  int fs_mode = 0;                                          // fullscreen=mode: the display mode is changed to the back buffer's size (fs_cover)
  void fs_cover();
  uint32_t present_interval(const D3DPRESENT_PARAMETERS &p, const char *at);
  void destroy_obj(uint32_t id) { if (id && link) link->put(X_DESTROY, &id, 4); }
  // the snapshot slots (X_SNAP): handed out to lockable render targets as CopyRects first writes them, given back when
  // the surface goes; locks answered from a snapshot and by a readback, for the stats line
  // the game's thread's time in this side's draw methods and buffer unlocks, sampled (every 16th draw, every 4th
  // unlock that uploads): QueryPerformanceCounter ticks, the samples, and all calls; logged with the snapshots' line
  uint64_t dt_draw_ticks = 0, dt_unlock_ticks = 0; uint32_t dt_draw_s = 0, dt_draw_n = 0, dt_unlock_s = 0, dt_unlock_n = 0;
  std::vector<int> snap_free; int snap_next = 0; uint32_t snap_hits = 0, snap_misses = 0, snap_frames = 0, snap_notyet = 0;
  int snap_take() {
    if (!link || !link->snaps) return -1;
    if (!snap_free.empty()) { int s = snap_free.back(); snap_free.pop_back(); return s; }
    if (snap_next < (int)SNAP_SLOTS) return snap_next++;
    d8_once("snapfull", "readback snapshots: all %u slots in use: a copied render target without one is read back by waiting (its do-not-wait lock waits too)", (unsigned)SNAP_SLOTS);
    return -1;
  }

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **);
  ULONG STDMETHODCALLTYPE AddRef();
  ULONG STDMETHODCALLTYPE Release();
  HRESULT STDMETHODCALLTYPE TestCooperativeLevel();
  UINT STDMETHODCALLTYPE GetAvailableTextureMem();
  HRESULT STDMETHODCALLTYPE GetDirect3D(IDirect3D8 **);
  HRESULT STDMETHODCALLTYPE GetDeviceCaps(D3DCAPS8 *);
  HRESULT STDMETHODCALLTYPE GetDisplayMode(D3DDISPLAYMODE *);
  HRESULT STDMETHODCALLTYPE GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS *);
  void STDMETHODCALLTYPE SetCursorPosition(UINT, UINT, DWORD) {}
  WINBOOL STDMETHODCALLTYPE ShowCursor(WINBOOL);
  HRESULT STDMETHODCALLTYPE Reset(D3DPRESENT_PARAMETERS *);
  HRESULT STDMETHODCALLTYPE Present(const RECT *, const RECT *, HWND, const RGNDATA *);
  HRESULT STDMETHODCALLTYPE GetBackBuffer(UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface8 **);
  void STDMETHODCALLTYPE SetGammaRamp(DWORD, const D3DGAMMARAMP *);
  void STDMETHODCALLTYPE GetGammaRamp(D3DGAMMARAMP *);
  HRESULT STDMETHODCALLTYPE CreateTexture(UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture8 **);
  HRESULT STDMETHODCALLTYPE CreateCubeTexture(UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture8 **);
  HRESULT STDMETHODCALLTYPE CreateVertexBuffer(UINT, DWORD, DWORD, D3DPOOL, IDirect3DVertexBuffer8 **);
  HRESULT STDMETHODCALLTYPE CreateIndexBuffer(UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DIndexBuffer8 **);
  HRESULT STDMETHODCALLTYPE CreateRenderTarget(UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, WINBOOL, IDirect3DSurface8 **);
  HRESULT STDMETHODCALLTYPE CreateDepthStencilSurface(UINT, UINT, D3DFORMAT, D3DMULTISAMPLE_TYPE, IDirect3DSurface8 **);
  HRESULT STDMETHODCALLTYPE CreateImageSurface(UINT, UINT, D3DFORMAT, IDirect3DSurface8 **);
  HRESULT STDMETHODCALLTYPE CopyRects(IDirect3DSurface8 *, const RECT *, UINT, IDirect3DSurface8 *, const POINT *);
  HRESULT STDMETHODCALLTYPE SetRenderTarget(IDirect3DSurface8 *, IDirect3DSurface8 *);
  HRESULT STDMETHODCALLTYPE GetRenderTarget(IDirect3DSurface8 **);
  HRESULT STDMETHODCALLTYPE GetDepthStencilSurface(IDirect3DSurface8 **);
  HRESULT STDMETHODCALLTYPE BeginScene();
  HRESULT STDMETHODCALLTYPE EndScene();
  HRESULT STDMETHODCALLTYPE Clear(DWORD, const D3DRECT *, DWORD, D3DCOLOR, float, DWORD);
  HRESULT STDMETHODCALLTYPE SetTransform(D3DTRANSFORMSTATETYPE, const D3DMATRIX *);
  HRESULT STDMETHODCALLTYPE GetTransform(D3DTRANSFORMSTATETYPE, D3DMATRIX *);
  HRESULT STDMETHODCALLTYPE MultiplyTransform(D3DTRANSFORMSTATETYPE, const D3DMATRIX *);
  HRESULT STDMETHODCALLTYPE SetViewport(const D3DVIEWPORT8 *);
  HRESULT STDMETHODCALLTYPE GetViewport(D3DVIEWPORT8 *);
  HRESULT STDMETHODCALLTYPE SetMaterial(const D3DMATERIAL8 *);
  HRESULT STDMETHODCALLTYPE GetMaterial(D3DMATERIAL8 *);
  HRESULT STDMETHODCALLTYPE SetLight(DWORD, const D3DLIGHT8 *);
  HRESULT STDMETHODCALLTYPE GetLight(DWORD, D3DLIGHT8 *);
  HRESULT STDMETHODCALLTYPE LightEnable(DWORD, WINBOOL);
  HRESULT STDMETHODCALLTYPE GetLightEnable(DWORD, WINBOOL *);
  HRESULT STDMETHODCALLTYPE SetClipPlane(DWORD, const float *);
  HRESULT STDMETHODCALLTYPE GetClipPlane(DWORD, float *);
  HRESULT STDMETHODCALLTYPE SetPaletteEntries(UINT, const PALETTEENTRY *);
  HRESULT STDMETHODCALLTYPE GetPaletteEntries(UINT, PALETTEENTRY *);
  HRESULT STDMETHODCALLTYPE SetCurrentTexturePalette(UINT);
  HRESULT STDMETHODCALLTYPE GetCurrentTexturePalette(UINT *);
  std::map<UINT, std::vector<PALETTEENTRY>> palettes;   // 256 entries each
  HRESULT STDMETHODCALLTYPE SetRenderState(D3DRENDERSTATETYPE, DWORD);
  HRESULT STDMETHODCALLTYPE GetRenderState(D3DRENDERSTATETYPE, DWORD *);
  HRESULT STDMETHODCALLTYPE BeginStateBlock();
  HRESULT STDMETHODCALLTYPE EndStateBlock(DWORD *);
  HRESULT STDMETHODCALLTYPE ApplyStateBlock(DWORD);
  HRESULT STDMETHODCALLTYPE CaptureStateBlock(DWORD);
  HRESULT STDMETHODCALLTYPE DeleteStateBlock(DWORD);
  HRESULT STDMETHODCALLTYPE CreateStateBlock(D3DSTATEBLOCKTYPE, DWORD *);
  HRESULT STDMETHODCALLTYPE GetTexture(DWORD, IDirect3DBaseTexture8 **);
  HRESULT STDMETHODCALLTYPE SetTexture(DWORD, IDirect3DBaseTexture8 *);
  HRESULT STDMETHODCALLTYPE GetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD *);
  HRESULT STDMETHODCALLTYPE SetTextureStageState(DWORD, D3DTEXTURESTAGESTATETYPE, DWORD);
  HRESULT STDMETHODCALLTYPE DrawPrimitive(D3DPRIMITIVETYPE, UINT, UINT);
  HRESULT STDMETHODCALLTYPE DrawIndexedPrimitive(D3DPRIMITIVETYPE, UINT, UINT, UINT, UINT);
  HRESULT STDMETHODCALLTYPE DrawPrimitiveUP(D3DPRIMITIVETYPE, UINT, const void *, UINT);
  HRESULT STDMETHODCALLTYPE DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE, UINT, UINT, UINT, const void *, D3DFORMAT, const void *, UINT);
  HRESULT STDMETHODCALLTYPE CreateVertexShader(const DWORD *, const DWORD *, DWORD *, DWORD);
  HRESULT STDMETHODCALLTYPE SetVertexShaderConstant(DWORD, const void *, DWORD);
  HRESULT STDMETHODCALLTYPE GetVertexShaderConstant(DWORD, void *, DWORD);
  HRESULT STDMETHODCALLTYPE SetVertexShader(DWORD);
  HRESULT STDMETHODCALLTYPE GetVertexShader(DWORD *);
  HRESULT STDMETHODCALLTYPE DeleteVertexShader(DWORD);
  HRESULT STDMETHODCALLTYPE SetPixelShader(DWORD);
  HRESULT STDMETHODCALLTYPE CreatePixelShader(const DWORD *, DWORD *);
  HRESULT STDMETHODCALLTYPE DeletePixelShader(DWORD);
  HRESULT STDMETHODCALLTYPE SetPixelShaderConstant(DWORD, const void *, DWORD);
  HRESULT STDMETHODCALLTYPE GetPixelShaderConstant(DWORD, void *, DWORD);
  HRESULT STDMETHODCALLTYPE GetPixelShader(DWORD *);
  HRESULT STDMETHODCALLTYPE SetStreamSource(UINT, IDirect3DVertexBuffer8 *, UINT);
  HRESULT STDMETHODCALLTYPE GetStreamSource(UINT, IDirect3DVertexBuffer8 **, UINT *);
  HRESULT STDMETHODCALLTYPE SetIndices(IDirect3DIndexBuffer8 *, UINT);
  HRESULT STDMETHODCALLTYPE GetIndices(IDirect3DIndexBuffer8 **, UINT *);
};

struct D8 final : public IDirect3D8_Stub {
  LONG ref = 1;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **);
  ULONG STDMETHODCALLTYPE AddRef();
  ULONG STDMETHODCALLTYPE Release();
  UINT STDMETHODCALLTYPE GetAdapterCount() { return 1; }
  HRESULT STDMETHODCALLTYPE GetAdapterIdentifier(UINT, DWORD, D3DADAPTER_IDENTIFIER8 *);
  UINT STDMETHODCALLTYPE GetAdapterModeCount(UINT);
  HRESULT STDMETHODCALLTYPE EnumAdapterModes(UINT, UINT, D3DDISPLAYMODE *);
  HRESULT STDMETHODCALLTYPE GetAdapterDisplayMode(UINT, D3DDISPLAYMODE *);
  HRESULT STDMETHODCALLTYPE CheckDeviceType(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, WINBOOL);
  HRESULT STDMETHODCALLTYPE CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD, D3DRESOURCETYPE, D3DFORMAT);
  HRESULT STDMETHODCALLTYPE CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, WINBOOL, D3DMULTISAMPLE_TYPE);
  HRESULT STDMETHODCALLTYPE CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT);
  HRESULT STDMETHODCALLTYPE GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS8 *);
  HMONITOR STDMETHODCALLTYPE GetAdapterMonitor(UINT);
  HRESULT STDMETHODCALLTYPE CreateDevice(UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *, IDirect3DDevice8 **);
};
void d8_caps(D3DCAPS8 *c);
