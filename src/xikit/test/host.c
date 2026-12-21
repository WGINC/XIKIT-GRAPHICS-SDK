/* host.c -- a stand-in for pol.exe to test xikit under Wine (test_xikit.py runs it).

   It maps the real FFXiMain.dll without running its DllMain (DONT_RESOLVE_DLL_REFERENCES; the loader still
   applies its relocations), optionally after occupying 0x10000000 so the DLL is loaded elsewhere, gives the game a
   fake CDx whose device has a fake vtable, loads xikit.dll and then plays the render thread: it calls the
   device's Present (which the kit hooks) and calls game functions through their original entries. Each check
   prints "ok: ..." or "FAIL: ...". */
#define COBJMACROS
#include <windows.h>
#include <d3d8.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <math.h>

#define G_PCDX 0x1045666Cu
/* an analysed address -> the mapped game's, as the kit translates it: on another build its manifest's !shift ranges
   (kit/xikit/manifest_for_build.py; code and, since build 6AE818B4, data). !no_swap: that build swaps nothing in, unless
   the manifest also says !swap_set (15 Nov): then the functions of flag 32 keep the game's code and the rest swap;
   g_keep32 is the first of them, with its entry's 5 bytes in that build (EXPECTED's bytes 4-8). */
static uint32_t g_hrel; static int32_t g_hshift[1 + 3 * 64]; static int g_no_swap, g_swap_set;
static uint32_t g_keep32; static uint8_t g_keep32_bytes[5];
static uint32_t g_stamp;   /* the game DLL's TimeDateStamp (load_shifts) */
/* (14 Dec, TODO A4) offsets in the game state block from +0x3C350 up are +0xB0 in 6AE818B4 and 6B113B4B: the 0x0DD
   handler reads the player's id at +0x3C390 in 6A995428 and 6AC37846, at +0x3C440 in 6AE818B4 (its code at 0x100EA4AE /
   0x100EA5EE, disassembled 14 Dec); 6B113B4B as 6AE818B4 (the researcher, HISTORY.md "Game build 6B113B4B": game-state
   offsets from +0x3C350 are +0xB0, from scripts/probe/samecode.py). The block's lower offsets (+0x57D8) did not move. */
static uint32_t gs_hi(uint32_t off) { return (g_stamp == 0x6AE818B4u || g_stamp == 0x6B113B4Bu) && off >= 0x3C350u ? off + 0xB0u : off; }
static uintptr_t ga(uint32_t a) {
  int32_t d = 0;
  for (int i = 0; i < g_hshift[0]; i++) if (a >= (uint32_t)g_hshift[1 + 3 * i] && a < (uint32_t)g_hshift[2 + 3 * i]) { d = g_hshift[3 + 3 * i]; break; }
  return (uintptr_t)a + g_hrel + d;
}
static void load_shifts(HMODULE g) {
  IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((char *)g + ((IMAGE_DOS_HEADER *)g)->e_lfanew);
  g_stamp = (uint32_t)nt->FileHeader.TimeDateStamp;
  char p[64], line[512]; snprintf(p, sizeof p, "xikit_manifest_%08lX.txt", (unsigned long)nt->FileHeader.TimeDateStamp);
  FILE *f = fopen(p, "r"); if (!f) return;
  while (fgets(line, sizeof line, f)) { unsigned lo, hi; int d;
    if (!strncmp(line, "!no_swap", 8)) g_no_swap = 1;
    if (!strncmp(line, "!swap_set", 9)) g_swap_set = 1;
    { unsigned rva; int fl; char ex[64], hex[64];
      if (!g_keep32 && line[0] != '#' && line[0] != '!' && sscanf(line, "%x %d %63s %63s", &rva, &fl, ex, hex) == 4 && (fl & 32) && strlen(hex) == 40) {
        g_keep32 = 0x10000000u + rva;
        for (int k = 0; k < 5; k++) { unsigned b; sscanf(hex + 8 + 2 * k, "%2x", &b); g_keep32_bytes[k] = (uint8_t)b; } } }
    if (sscanf(line, "!shift %x %x %d", &lo, &hi, &d) == 3 && g_hshift[0] < 64) { int i = g_hshift[0]++; g_hshift[1 + 3 * i] = (int32_t)lo; g_hshift[2 + 3 * i] = (int32_t)hi; g_hshift[3 + 3 * i] = d; } }
  fclose(f);
  if (g_swap_set) g_no_swap = 0;
  printf("note: build %08lX: %d shift ranges%s from %s\n", (unsigned long)nt->FileHeader.TimeDateStamp, g_hshift[0], g_no_swap ? ", no_swap" : g_swap_set ? ", swap_set" : "", p);
}
#define SETCOLOR 0x100A4830u          /* CXiSkeletonActor::SetColor: this+0x660 = arg */
#define GETCOLOR 0x100A4840u          /* CXiSkeletonActor::GetColor: returns this+0x660 */
#define GAMMA    0x1025D750u          /* FontGlyphCache_GetDevice: returns [g_pCDx+0xC] (mov eax, [g_pCDx]: a relocated operand at +1) */
#define PUSHRT1  0x1000A800u          /* CDx::PushRenderTargetRet1: calls the original CDx_PushRenderTarget, returns 1 */
#define FRAME_RENDER 0x10011A00u      /* Frame_Render: manifest flag 4 (its compared gate trials ran 53 of 1424 instructions) */

typedef void (__attribute__((thiscall)) *SetColorFn)(void *, uint32_t);
typedef uint32_t (__attribute__((thiscall)) *GetColorFn)(void *);
typedef void *(*GammaFn)(void);
typedef char (__attribute__((thiscall)) *PushRt1Fn)(void *, int, int, int);

static int presents, fails;
/* three PeekMessage calls a frame inside the device's Present: kernel_calls=2 must count them on the render thread
   (Wine's win32u NtUserPeekMessage is an x86 system-call stub) */
static HRESULT __stdcall fake_present(void *d, const RECT *a, const RECT *b, HWND w, const void *r) { (void)d; (void)a; (void)b; (void)w; (void)r; presents++;
  MSG m; for (int k = 0; k < 3; k++) PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE); return 0; }
static void __stdcall other_slot(void) { printf("FAIL: a device method other than Present was called\n"); ExitProcess(3); }
static void *g_vtbl[97];
static struct { void **vt; } g_dev = { g_vtbl };
/* trace pictures (profile mode): a 64x32 X8R8G8B8 back buffer the host paints each frame, read back by the kit
   through GetBackBuffer, CreateImageSurface, CopyRects and the surface's GetDesc/LockRect/UnlockRect */
#define PW 64
#define PH 32
typedef struct { void **vt; uint32_t *pix; } FakeSurf;
static uint32_t g_bbpix[PW * PH], g_imgpix[PW * PH]; static void *g_svt[11];
static FakeSurf g_bb = { g_svt, g_bbpix }, g_img = { g_svt, g_imgpix };
static ULONG __stdcall s_release(void *t) { (void)t; return 0; }
static HRESULT __stdcall s_desc(void *t, uint32_t *d) { (void)t; memset(d, 0, 32); d[0] = 22; d[6] = PW; d[7] = PH; return 0; }
static HRESULT __stdcall s_lock(void *t, int32_t *lr, const RECT *r, DWORD fl) { (void)r; (void)fl; lr[0] = PW * 4; lr[1] = (int32_t)(uintptr_t)((FakeSurf *)t)->pix; return 0; }
static HRESULT __stdcall s_unlock(void *t) { (void)t; return 0; }
static HRESULT __stdcall d_getbb(void *d, UINT i, UINT ty, void **pp) { (void)d; (void)i; (void)ty; *pp = &g_bb; return 0; }
static HRESULT __stdcall d_createimg(void *d, UINT w, UINT h, UINT f, void **pp) { (void)d; (void)w; (void)h; (void)f; *pp = &g_img; return 0; }
static HRESULT __stdcall d_copyrects(void *d, void *src, const RECT *r, UINT n, void *dst, const POINT *pt) { (void)d; (void)r; (void)n; (void)pt; memcpy(((FakeSurf *)dst)->pix, ((FakeSurf *)src)->pix, sizeof g_bbpix); return 0; }
static uint8_t *g_paint_site;
static int tcl_calls, bs_calls;     /* facts mode: the device methods CDx::TestCooperativeLevel and CDx::BeginScene call (slots 3, 34) */
static void __stdcall d_texmethod(void) {}
static void (__stdcall *const g_texvt[19])(void) = { d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod,
  d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod, d_texmethod };
static uint32_t g_faketex[4] = { 0 };   /* profile mode: resources created through the hooked device (d3dprof's wrappers log them); [0]: its vtable, set in main */
static HRESULT __stdcall d_createtex(void *d, UINT w, UINT h, UINT lv, DWORD us, DWORD fmt, DWORD pool, void **pp) { (void)d; (void)w; (void)h; (void)lv; (void)us; (void)fmt; (void)pool; *pp = g_faketex; return 0; }
static HRESULT __stdcall d_createvs(void *d, const DWORD *decl, const DWORD *fn, DWORD *h, DWORD usage) { (void)d; (void)decl; (void)fn; (void)usage; *h = 0x1234; return 0; }
static HRESULT __stdcall d_tcl(void *d) { (void)d; tcl_calls++; return 0; }
static HRESULT __stdcall d_beginscene(void *d) { (void)d; bs_calls++; return 0; }   /* GetColor's entry: the band it "draws" is bright while it is swapped */
static uint8_t g_cdx[0x1000];

/* (staterun) a stand-in actor's vtable +0xCC: the name the game draws (GetEnglishName's slot) */
static const char *__attribute__((thiscall)) actor_drawn_name(void *self) { (void)self; return "Alice"; }
/* (staterun, xianim) a stand-in actor's vtable slot 0, GetRuntimeClass, as CYyObject_IsKindOf (0x1002C8F0) calls it:
   the player's stand-in is a CXiSkeletonActor (the game's own class descriptor 0x10330EBC); the other one is a class
   whose chain ends at once (+8 NULL), like a door's actor (27 Nov: the owner's crash at prishe.dll+0x10F20) */
static uint8_t g_other_class[16];
static void *__attribute__((thiscall)) runtime_class_skeleton(void *self) { (void)self; return (void *)ga(0x10330EBCu); }
static void *__attribute__((thiscall)) runtime_class_other(void *self) { (void)self; return g_other_class; }
static const char *__attribute__((thiscall)) actor_drawn_name_bob(void *self) { (void)self; return "Bob"; }
/* (staterun, 2 Dec, L22) a stand-in actor's virtuals +0x400 and +0x1DC as SetMotionFromSources calls them:
   __thiscall (actor, &out), the handle written to out, out returned (CXiSkeletonActor's 0x100A47F0, 0x10082200) */
static void **g_motion_handle;
static void **__attribute__((thiscall)) vt_handle_none(void *self, void **out) { (void)self; *out = NULL; return out; }
static void **__attribute__((thiscall)) vt_handle_motion(void *self, void **out) { (void)self; *out = g_motion_handle; return out; }
/* (prishert) a stand-in actor's vtable slot that returns 0 (GetModelPartWord's +0x3B4 test: the record path) */
static int __attribute__((thiscall)) vt_zero(void *self) { (void)self; return 0; }
/* (prishert, 1 Dec) the stand-in actor's virtual +0x18, which Acter_ReleaseAllSlots (0x10092900) calls with 1 to release
   the actor (__thiscall (actor, int), as the tree's source casts it): it notes the argument */
static int g_released = -1;
static int __attribute__((thiscall)) vt_release(void *self, int how) { (void)self; g_released = how; return 0; }
/* (prishert, 1 Dec) Prishe's host channel (its core/host_channel.h, version 3 since 2 Dec; offsets from its static_asserts): the
   commands ring (head at 0xE040, entries of 128 bytes at 0xE050: kind, text), the events ring (head at 0x6030, entries
   of 128 at 0x6040: seq, kind, index, text), the party at 0x10050 (count, alliance leader, leaders[3], numbers[3],
   counts[3]; members of 96 bytes from 0x10070: slot, flags, id, index, present, name[32], then (version 3) hp, mp, tp at
   +52, hpp, mpp, main job, main level, sub job, sub level at +64, zone (u16) at +70); 0x10730 bytes in all; (9 Dec, version 4) CharEx[256] at 0x10730, the player at 0x12730, the inventory at 0x127F0; (version 5) the learned lists at 0x1DE50; (version 6) PlayerEx at 0x1E050; (10 Dec, version 7) State7 at 0x1E0F0: 0x1EB10 bytes */
static void prishe_cmd(uint8_t *blk, uint32_t kind, const char *text) {
  uint32_t h = *(volatile uint32_t *)(blk + 0xE040); uint8_t *c = blk + 0xE050 + (h % 64) * 128;
  memset(c, 0, 128); memcpy(c, &kind, 4); strncpy((char *)c + 4, text, 123); MemoryBarrier(); *(volatile uint32_t *)(blk + 0xE040) = h + 1;
}
static void check(int cond, const char *what) { printf("%s: %s\n", cond ? "ok" : "FAIL", what); if (!cond) fails++; }
static void paint(void) {        /* the top band animates smoothly (a triangle wave); the bottom band is GetColor's */
  int t = presents % 400; uint32_t a = (uint32_t)(t < 200 ? t : 400 - t), b = g_paint_site && g_paint_site[0] == 0xE9 ? 200 : 50;
  for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) g_bbpix[y * PW + x] = y < PH / 2 ? a * 0x010101u : (b << 16);
}
/* (staterun, 27 Nov) call a game entry so that it returns to a chosen game address, as if that site had called it:
   the site's first 5 bytes become a jmp back here for the call, then are put back. ECX and up to one stack argument. */
uintptr_t cf_saved_esp;
extern void cf_stub(uintptr_t entry, uintptr_t ret_site, void *ecx_, int nargs, uint32_t arg);
extern char cf_back[];
__asm__(".globl _cf_stub\n_cf_stub:\n"
        "  pushl %ebp\n  movl %esp, %ebp\n  pushl %ebx\n  pushl %esi\n  pushl %edi\n"
        "  movl %esp, _cf_saved_esp\n"
        "  movl 16(%ebp), %ecx\n"
        "  cmpl $0, 20(%ebp)\n  je 1f\n  pushl 24(%ebp)\n"
        "1:\n  pushl 12(%ebp)\n  jmp *8(%ebp)\n"
        ".globl _cf_back\n_cf_back:\n"
        "  movl _cf_saved_esp, %esp\n  popl %edi\n  popl %esi\n  popl %ebx\n  popl %ebp\n  ret\n");
static void call_returning_to(uintptr_t entry, uintptr_t site, void *ecx_, int nargs, uint32_t arg) {
  uint8_t save[5]; DWORD old; VirtualProtect((void *)site, 5, PAGE_EXECUTE_READWRITE, &old); memcpy(save, (void *)site, 5);
  uint8_t *p = (uint8_t *)site; p[0] = 0xE9; *(int32_t *)(p + 1) = (int32_t)((uintptr_t)cf_back - (site + 5));
  FlushInstructionCache(GetCurrentProcess(), (void *)site, 5);
  cf_stub(entry, site, ecx_, nargs, arg);
  memcpy((void *)site, save, 5); VirtualProtect((void *)site, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void *)site, 5);
}
/* (2 Dec, staterun, xifx S8) run the game's own call of CMoResource::FindOrCreateTask in UseMagic_SchStatus: jump to
   0x100A94BC (`lea ecx,[esp+0x1C]; push ebx; push ecx; mov ecx,[0x1047D128]; call 0x100730E0`) with ebx = the number
   and the slot UseMagic_SchStatus keeps its this in ([esp+0x10] of its body, 0x100A923E) holding `caster`; the return
   site 0x100A94CD jumps back here for the call, and the handle the call wrote (*out) is kept in fxs_out */
uintptr_t fxs_saved_esp, fxs_out;
extern uintptr_t fxs_stub(uintptr_t entry, void *caster, uint32_t number);
extern char fxs_back[];
__asm__(".globl _fxs_stub\n_fxs_stub:\n"
        "  pushl %ebp\n  movl %esp, %ebp\n  pushl %ebx\n  pushl %esi\n  pushl %edi\n"
        "  movl %esp, _fxs_saved_esp\n  subl $0x40, %esp\n"
        "  movl 12(%ebp), %eax\n  movl %eax, 0x10(%esp)\n  movl 16(%ebp), %ebx\n  xorl %esi, %esi\n  xorl %edi, %edi\n"
        "  jmp *8(%ebp)\n"
        ".globl _fxs_back\n_fxs_back:\n"
        "  movl (%eax), %eax\n  movl %eax, _fxs_out\n"
        "  movl _fxs_saved_esp, %esp\n  popl %edi\n  popl %esi\n  popl %ebx\n  popl %ebp\n  ret\n");
static uintptr_t use_magic_file_call(void *caster, uint32_t number) {
  uintptr_t site = ga(0x100A94CDu); uint8_t save[5]; DWORD old;
  VirtualProtect((void *)site, 5, PAGE_EXECUTE_READWRITE, &old); memcpy(save, (void *)site, 5);
  uint8_t *p = (uint8_t *)site; p[0] = 0xE9; *(int32_t *)(p + 1) = (int32_t)((uintptr_t)fxs_back - (site + 5));
  FlushInstructionCache(GetCurrentProcess(), (void *)site, 5);
  fxs_out = 0; fxs_stub(ga(0x100A94BCu), caster, number);
  memcpy((void *)site, save, 5); VirtualProtect((void *)site, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void *)site, 5);
  return fxs_out;
}
/* (2 Dec, staterun, xifx) a stand-in sequence's vtable slot 6 (+0x18, the scalar deleting destructor CMoTask_Release
   calls with 1): it takes the task out of the stand-in task manager with the game's own CMoTaskMng::UnlinkTask */
static void *g_fx_mgr; static int g_fx_released;
static void __attribute__((thiscall)) fx_task_release(void *task, int how) {
  (void)how; g_fx_released++;
  ((void (__attribute__((thiscall)) *)(void *, void *))(void *)ga(0x100751B0u))(g_fx_mgr, task);
}
/* (2 Dec) the same with two stack arguments (a stdcall callee such as CMoResource::FindOrCreateTask) */
extern void cf_stub2(uintptr_t entry, uintptr_t ret_site, void *ecx_, uint32_t a1, uint32_t a2);
__asm__(".globl _cf_stub2\n_cf_stub2:\n"
        "  pushl %ebp\n  movl %esp, %ebp\n  pushl %ebx\n  pushl %esi\n  pushl %edi\n"
        "  movl %esp, _cf_saved_esp\n"
        "  movl 16(%ebp), %ecx\n  pushl 24(%ebp)\n  pushl 20(%ebp)\n  pushl 12(%ebp)\n  jmp *8(%ebp)\n");
static void call_returning_to2(uintptr_t entry, uintptr_t site, void *ecx_, uint32_t a1, uint32_t a2) {
  uint8_t save[5]; DWORD old; VirtualProtect((void *)site, 5, PAGE_EXECUTE_READWRITE, &old); memcpy(save, (void *)site, 5);
  uint8_t *p = (uint8_t *)site; p[0] = 0xE9; *(int32_t *)(p + 1) = (int32_t)((uintptr_t)cf_back - (site + 5));
  FlushInstructionCache(GetCurrentProcess(), (void *)site, 5);
  cf_stub2(entry, site, ecx_, a1, a2);
  memcpy((void *)site, save, 5); VirtualProtect((void *)site, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void *)site, 5);
}
/* (29 Nov) the game's area allocator (Mem_AllocFromArea) is not set up in this host: while a test runs game code that
   allocates, its allocate and free entries (cdecl, tree/src/MathVector.cpp, MemAllocDefault.cpp) jump to the host's */
static void *__cdecl t_alloc2(int n, int a) { (void)a; return calloc(1, n > 0 ? n : 1); }
static void *__cdecl t_alloc1(int n) { return calloc(1, n > 0 ? n : 1); }
static void __cdecl t_free(void *p) { free(p); }
static const uint32_t k_mem_fn[4] = { 0x10028640u, 0x1002C890u, 0x10028700u, 0x1002C8B0u };   /* Mem_AllocObject, Mem_AllocDefault, Mem_FreeObject, thunk_sub_10028AA0 */
static uint8_t g_mem_save[4][5];
static void host_allocator(int on) {
  void *to[4] = { (void *)t_alloc2, (void *)t_alloc1, (void *)t_free, (void *)t_free };
  for (int i = 0; i < 4; i++) {
    uint8_t *p = (uint8_t *)ga(k_mem_fn[i]); DWORD old; VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    if (on) { memcpy(g_mem_save[i], p, 5); p[0] = 0xE9; *(int32_t *)(p + 1) = (int32_t)((uintptr_t)to[i] - ((uintptr_t)p + 5)); }
    else memcpy(p, g_mem_save[i], 5);
    VirtualProtect(p, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), p, 5);
  }
}
static void present(int n) { for (int i = 0; i < n; i++) { paint(); ((HRESULT (__stdcall *)(void *, const RECT *, const RECT *, HWND, const void *))g_dev.vt[15])(&g_dev, 0, 0, 0, 0); } }
static void touch_ini(const char *ini, const char *body) {
  Sleep(20); FILE *f = fopen(ini, "w"); fputs(body, f); fclose(f);
  /* (10 Dec) XIKIT_EXTRA_MOD (test_xikit.py's EXTRA_MOD): one more mod in the kit's mods= of every mode */
  const char *em = getenv("XIKIT_EXTRA_MOD");
  if (em && *em && strstr(ini, "xikit.ini") && strstr(body, "[xikit]")) {
    char cur[512], nv[640], path[MAX_PATH]; GetFullPathNameA(ini, sizeof path, path, NULL);
    GetPrivateProfileStringA("xikit", "mods", "", cur, sizeof cur, path);
    snprintf(nv, sizeof nv, "%s%s%s", cur, *cur ? "," : "", em); WritePrivateProfileStringA("xikit", "mods", nv, path);
  }
}

static jmp_buf jb; static volatile int armed; static uintptr_t landing_sp;
static void landing(void) { longjmp(jb, 1); }
static LONG CALLBACK host_veh(EXCEPTION_POINTERS *e) {
  if (armed && e->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
    armed = 0; e->ContextRecord->Eip = (DWORD)(uintptr_t)landing; e->ContextRecord->Esp = (DWORD)landing_sp;
    return EXCEPTION_CONTINUE_EXECUTION;
  }
  return EXCEPTION_CONTINUE_SEARCH;
}

/* ------------------------------------------------------------------------------------------------ measure mode
   The game's import table filled as the loader would (this load mode leaves it unfilled), then the kit's call timing
   wraps its slots (imports=2) and three call sites in game functions this host can run (callsites=1, from the test's
   own xikit_measure.txt): a dot product's x87 result through the wrapped call (0x10027600 -> 0x10027530), a thiscall
   copy (0x1001E3B0 -> 0x10026EB0, ECX in, ret 4) and a thiscall with no stack arguments (0x100142A0 -> 0x10010D00) */
static void fill_iat(HMODULE g) {
  IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((char *)g + ((IMAGE_DOS_HEADER *)g)->e_lfanew);
  IMAGE_DATA_DIRECTORY dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
  int n = 0, miss = 0;
  for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)((char *)g + dd.VirtualAddress); d->Name; d++) {
    HMODULE m = LoadLibraryA((char *)g + d->Name);
    uint32_t *names = (uint32_t *)((char *)g + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk)), *iat = (uint32_t *)((char *)g + d->FirstThunk);
    DWORD old; VirtualProtect(iat, 4096, PAGE_READWRITE, &old);
    for (int i = 0; names[i]; i++) {
      FARPROC f = !m ? NULL : (names[i] & 0x80000000u) ? GetProcAddress(m, (LPCSTR)(uintptr_t)(names[i] & 0xFFFF)) : GetProcAddress(m, (char *)g + names[i] + 2);
      if (f) { iat[i] = (uint32_t)(uintptr_t)f; n++; } else miss++;
    }
  }
  printf("note: filled %d import slots (%d not found)\n", n, miss);
}
static uint32_t g_rel_m;
static void *iat_fn(uint32_t ea) { return *(void **)ga(ea); }   /* (ga: the load delta and the build's shift for that address, data ranges included; until 16 Nov the delta only) */
static uint32_t g_slot_sleep, g_slot_gfa, g_slot_tgt, g_slot_dispatch, g_slot_heapalloc, g_slot_heapfree;
static volatile int g_wndproc_sleeps, g_jump_out;
static jmp_buf g_mjb;
static volatile int g_wndproc_in;
static LRESULT CALLBACK m_wndproc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_USER + 1) { g_wndproc_in++; ((void (WINAPI *)(DWORD))iat_fn(g_slot_sleep))(1); g_wndproc_sleeps++; if (g_jump_out) longjmp(g_mjb, 1); return 77; }
  return DefWindowProcA(w, msg, wp, lp);
}
static volatile int g_other_stop; static volatile LONG g_other_allocs;
static DWORD WINAPI m_other(LPVOID u) {      /* another thread: heap calls through the game's slots, and CPU to sample */
  (void)u; HANDLE hp = GetProcessHeap();
  while (!g_other_stop) {
    for (int i = 0; i < 200; i++) {
      void *p = ((LPVOID (WINAPI *)(HANDLE, DWORD, SIZE_T))iat_fn(g_slot_heapalloc))(hp, 0, 32);
      ((BOOL (WINAPI *)(HANDLE, DWORD, LPVOID))iat_fn(g_slot_heapfree))(hp, 0, p); InterlockedIncrement(&g_other_allocs);
    }
    volatile double x = 1; for (int i = 0; i < 20000; i++) x = x * 1.0000001 + 0.5;
  }
  return 0;
}
static int measure_run(HMODULE g, uint32_t rel) {
  g_rel_m = rel;
  g_slot_sleep = (uint32_t)strtoul(getenv("SLOT_SLEEP"), NULL, 16); g_slot_gfa = (uint32_t)strtoul(getenv("SLOT_GFA"), NULL, 16);
  g_slot_tgt = (uint32_t)strtoul(getenv("SLOT_TGT"), NULL, 16); g_slot_dispatch = (uint32_t)strtoul(getenv("SLOT_DISPATCH"), NULL, 16);
  g_slot_heapalloc = (uint32_t)strtoul(getenv("SLOT_HEAPALLOC"), NULL, 16); g_slot_heapfree = (uint32_t)strtoul(getenv("SLOT_HEAPFREE"), NULL, 16);
  void *sleep0 = iat_fn(g_slot_sleep);
  uint8_t *lsite = (uint8_t *)(uintptr_t)ga(0x10027606u); int32_t lrel0; memcpy(&lrel0, lsite + 1, 4);   /* the dot product's call */
  static float ment[0x40];                       /* frames_player=1: a fake entity in slot 3 of the table, moving 0.25 a frame in x */
  *(int16_t *)(uintptr_t)ga(0x10485F7Au) = 3; *(uint32_t *)(uintptr_t)(ga(0x10480AF0u) + 12) = (uint32_t)(uintptr_t)ment;
  touch_ini("xikit.ini", "[xikit]\nlog_folder=0\nswap=0\ncount_calls=0\nreport_every=60\nhotkey=0\nframes=1\nframes_player=1\nimports=2\ncallsites=1\nsample=3\nsample_other_ms=2\nsysstats=1\nenv=1\n");
  if (!LoadLibraryA("xikit.dll")) { printf("FAIL: xikit.dll not loaded (%lu)\n", GetLastError()); return 2; }
  for (int t = 0; t < 400 && g_dev.vt == g_vtbl; t++) Sleep(50);
  check(g_dev.vt != g_vtbl, "measure: the kit hooked the device");
  for (int t = 0; t < 500 && iat_fn(g_slot_sleep) == sleep0; t++) { present(1); Sleep(20); }   /* the kit's measure_start runs after its hook; the next frame puts the wrapped calls in place */
  check(iat_fn(g_slot_sleep) != sleep0, "imports=2: the game's Sleep slot now goes through the kit's stub");
  WNDCLASSA wc; memset(&wc, 0, sizeof wc); wc.lpfnWndProc = m_wndproc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "xm"; RegisterClassA(&wc);
  HWND w = CreateWindowA("xm", "xm", 0, 0, 0, 10, 10, NULL, NULL, wc.hInstance, NULL);
  { MSG cm; while (PeekMessageA(&cm, NULL, 0, 0, PM_REMOVE)) DispatchMessageA(&cm); }   /* the window's own creation messages first
     (twice, before this, the first dispatch of the test's message returned 0 under Wine; the line below says why if it recurs) */
  HANDLE oth = CreateThread(NULL, 0, m_other, NULL, 0, NULL);
  typedef float (*LenFn)(const float *); typedef void (__attribute__((thiscall)) *CopyFn)(void *, const void *); typedef char (__attribute__((thiscall)) *IncFn)(void *);
  LenFn len = (LenFn)(uintptr_t)ga(0x10027600u); CopyFn cp = (CopyFn)(uintptr_t)ga(0x1001E3B0u); IncFn inc = (IncFn)(uintptr_t)ga(0x100142A0u);
  int okf = 1, okc = 1, oki = 1, okle = 1, okd = 1;
  for (int f = 0; f < 300; f++) {
    ((void (WINAPI *)(DWORD))iat_fn(g_slot_sleep))(2);
    DWORD t = ((DWORD (WINAPI *)(void))iat_fn(g_slot_tgt))(); (void)t;
    SetLastError(0);
    DWORD a = ((DWORD (WINAPI *)(LPCSTR))iat_fn(g_slot_gfa))("C:\\no\\such\\file.xyz");
    if (a != INVALID_FILE_ATTRIBUTES || (GetLastError() != ERROR_FILE_NOT_FOUND && GetLastError() != ERROR_PATH_NOT_FOUND)) okle = 0;
    float v[3] = {3.0f, 4.0f, 0.0f}; float r = len(v); if (r < 4.999f || r > 5.001f) okf = 0;
    uint8_t obj[0x40]; memset(obj, 0, sizeof obj); uint32_t src[3] = {0x11111111u, 0x22222222u, (uint32_t)f}; cp(obj, src);
    if (memcmp(obj + 0x24, src, 12)) okc = 0;
    uint16_t o2[4] = {5, 0, 0, 9}; char rr = inc(o2); if (rr != 1 || o2[2] != 1 || o2[3] != 0) oki = 0;
    MSG pm; PostMessageA(w, WM_USER + 1, 0, 0); int got = PeekMessageA(&pm, w, WM_USER + 1, WM_USER + 1, PM_REMOVE);
    int before = g_wndproc_sleeps;
    LRESULT lr = got ? ((LRESULT (WINAPI *)(const MSG *))iat_fn(g_slot_dispatch))(&pm) : -1;
    if (lr != 77 || g_wndproc_sleeps != before + 1) { if (okd) printf("  (DispatchMessageA returned %ld, frame %d, message %d %04X hwnd %p/%p, window procedure entered %d, error %lu)\n", (long)lr, f, got, pm.message, (void *)pm.hwnd, (void *)w, g_wndproc_in, GetLastError()); okd = 0; }
    if (f == 100) { FILE *mk = fopen("xikit_mark.txt", "w"); if (mk) { fputs("plaza\n", mk); fclose(mk); } }   /* mark.bat's file */
    if (f == 200) for (int i = 0; i < 700; i++) len(v);   /* 700 calls in one frame: over callsite_max (500), put back */
    if (f == 150) {                                 /* a wrapped call left by longjmp: its entry must be dropped later */
      g_jump_out = 1;
      PostMessageA(w, WM_USER + 1, 0, 0);
      if (PeekMessageA(&pm, w, WM_USER + 1, WM_USER + 1, PM_REMOVE) && !setjmp(g_mjb)) ((LRESULT (WINAPI *)(const MSG *))iat_fn(g_slot_dispatch))(&pm);
      g_jump_out = 0;
    }
    ment[1] += 0.25f;                              /* +0x04 */
    present(1);
  }
  { int32_t now; memcpy(&now, lsite + 1, 4); FILE *lg = fopen("xikit.log", "r"); char l[600]; int said = 0;
    if (lg) { while (fgets(l, sizeof l, lg)) if (strstr(l, "call site 10027606") && strstr(l, "put back")) said = 1; fclose(lg); }
    check(said && now == lrel0, "callsites: the site called 700 times in one frame was put back (its call instruction is the game's again) and logged"); }
  check(okf, "callsites: the dot product's x87 result comes back through the wrapped call (|(3,4,0)| = 5)");
  check(okc, "callsites: a thiscall copy through the wrapped call (ECX and the stack argument intact, ret 4)");
  check(oki, "callsites: a thiscall without stack arguments (ECX intact, AL returned)");
  check(okle, "imports: the last-error value a wrapped call set is what the caller reads");
  check(okd, "imports: DispatchMessageA through its slot reaches the window procedure, which calls Sleep through its slot (nested), and returns its value");
  {   /* the clock test's arithmetic (measure_read.py): Frame_Render's this with the step +0x28 = 1.0; a reference segment
         moving 0.25 a frame (a tick a frame) and a test segment moving 15 a second of real time: the ratio must be 1 */
    static float cam[0x40]; cam[0x28 / 4] = 1.0f; *(uint32_t *)(uintptr_t)ga(0x104568FCu) = (uint32_t)(uintptr_t)cam;
    /* (28 Nov) the camera object at [this+0x50]: its eye +0x44 moves 0.5 a frame in x below (the frame log's cex..ctz) */
    static float vcam[0x20]; vcam[0x50 / 4] = 7.0f; *(uint32_t *)&cam[0x50 / 4] = (uint32_t)(uintptr_t)vcam;
    LARGE_INTEGER fq, a, b, last; QueryPerformanceFrequency(&fq);
    for (int seg = 0; seg < 2; seg++) {
      FILE *mk = fopen("xikit_mark.txt", "w"); if (mk) { fputs(seg ? "clock test\n" : "clock reference\n", mk); fclose(mk); }
      for (int i = 0; i < 40; i++) present(1);                       /* the kit reads the mark within 30 frames */
      QueryPerformanceCounter(&a); last = a;
      do { QueryPerformanceCounter(&b);
           ment[1] += seg ? (float)(15.0 * (double)(b.QuadPart - last.QuadPart) / (double)fq.QuadPart) : 0.25f; last = b;
           vcam[0x44 / 4] += 0.5f; present(1); Sleep(7); } while ((double)(b.QuadPart - a.QuadPart) / (double)fq.QuadPart < 9.0);
    }
    FILE *mk = fopen("xikit_mark.txt", "w"); if (mk) { fputs("clock done\n", mk); fclose(mk); }
  }
  g_other_stop = 1; WaitForSingleObject(oth, 5000);
  for (int f = 0; f < 70; f++) present(1);           /* a report window after the work */
  Sleep(1500);                                      /* the writer thread's last flush; the sampler and sys threads' lines */
  char name[MAX_PATH], line[2048]; DWORD pid = GetCurrentProcessId();
  snprintf(name, sizeof name, "xikit_frames_%lu.csv", pid); FILE *fr = fopen(name, "r"); int rows = 0, pace = 0, waitcol = 0;
  if (fr) { while (fgets(line, sizeof line, fr)) { if (line[0] >= '0' && line[0] <= '9') { rows++; char *c = line; for (int k = 0; k < 34 && c; k++) c = strchr(c + 1, ',');   /* field 34: wait_ms (after frames_player's 6 and the camera's 6) */ if (c && atof(c + 1) > 1.5) waitcol++; }
                                                  if (strstr(line, ",p28,p2c,p30,")) pace = 1; } fclose(fr); }
  printf("  (frames rows %d, header %d, rows with wait_ms > 1.5 %d)\n", rows, pace, waitcol);
  check(rows >= 300 && pace, "frames=1: xikit_frames_<pid>.csv has a line per frame and the pacing columns");
  { FILE *fp = fopen(name, "r"); char l2[2048]; int col = -1, steps = 0, good = 0; float prev = -1;
    if (fp) { while (fgets(l2, sizeof l2, fp)) {
        if (!strncmp(l2, "frame,", 6)) { int c = 0; for (char *t = strtok(l2, ",\n"); t; t = strtok(NULL, ",\n"), c++) if (!strcmp(t, "me4")) col = c; continue; }
        if (col < 0 || l2[0] < '0' || l2[0] > '9') continue;
        int c = 0; char *t = l2, *f = NULL; for (char *q = l2; ; q++) { if (*q == ',' || !*q) { if (c == col) { f = t; break; } c++; t = q + 1; if (!*q) break; } }
        if (!f || *f == ',') continue;
        uint32_t u = (uint32_t)strtoul(f, NULL, 16); float v; memcpy(&v, &u, 4);
        if (prev >= 0 && v > prev) { steps++; if (v - prev > 0.24f && v - prev < 0.26f) good++; } prev = v; } fclose(fp); }
    printf("  (frames_player: me4 column %d, %d increases, %d of them by 0.25)\n", col, steps, good);
    check(col > 0 && good >= 295, "frames_player=1: the entity's +0x04 in the frame log moves by the 0.25 a frame the host writes"); }
  { FILE *fp = fopen(name, "r"); char l2[2048]; int col = -1, tcol = -1, steps = 0, good = 0, tgt = 0; float prev = -1;
    if (fp) { while (fgets(l2, sizeof l2, fp)) {
        if (!strncmp(l2, "frame,", 6)) { int c = 0; for (char *t = strtok(l2, ",\n"); t; t = strtok(NULL, ",\n"), c++) { if (!strcmp(t, "cex")) col = c; if (!strcmp(t, "ctx")) tcol = c; } continue; }
        if (col < 0 || l2[0] < '0' || l2[0] > '9') continue;
        char *fld[64]; int nf = 0; char *q = l2; fld[nf++] = q; for (; *q && nf < 64; q++) if (*q == ',') { *q = 0; fld[nf++] = q + 1; }
        if (col >= nf || !*fld[col]) continue;
        uint32_t u = (uint32_t)strtoul(fld[col], NULL, 16); float v; memcpy(&v, &u, 4);
        if (tcol < nf && *fld[tcol]) { uint32_t w = (uint32_t)strtoul(fld[tcol], NULL, 16); float tv; memcpy(&tv, &w, 4); if (tv == 0.0f) tgt++; }
        if (prev >= 0 && v > prev) { steps++; if (v - prev > 0.49f && v - prev < 0.51f) good++; } prev = v; } fclose(fp); }
    printf("  (camera: cex column %d, %d increases, %d of them by 0.5)\n", col, steps, good);
    check(col > 0 && good >= 500 && good >= steps * 9 / 10, "frames_player=1: the camera's eye (+0x44 of [this+0x50]) in the frame log moves by the 0.5 a frame the host writes"); }
  { FILE *lg = fopen("xikit.log", "r"); char l[600]; int said = 0;
    if (lg) { while (fgets(l, sizeof l, lg)) if (strstr(l, "measure: mark 1 at frame") && strstr(l, "(mark.bat): plaza")) said = 1; fclose(lg); }
    check(said && GetFileAttributesA("xikit_mark.txt") == INVALID_FILE_ATTRIBUTES, "frames=1: xikit_mark.txt (mark.bat) is a mark, with its name, and is deleted"); }
  check(waitcol >= 250, "frames=1: the render thread's wrapped Sleep(2) each frame shows in its wait_ms column");
  snprintf(name, sizeof name, "xikit_probes_%lu.csv", pid); FILE *pr = fopen(name, "r"); int sleep_r = 0, heap_o = 0, site_r = 0;
  if (pr) { while (fgets(line, sizeof line, pr)) { if (strstr(line, ",Sleep,") && strstr(line, ",render,")) sleep_r = 1; if (strstr(line, ",HeapAlloc,") && strstr(line, ",other,")) heap_o = 1;
                                                  if (strstr(line, ",S,") && strstr(line, ",render,")) site_r++; } fclose(pr); }
  check(sleep_r && heap_o && site_r >= 3, "imports/callsites: xikit_probes_<pid>.csv has Sleep on the render thread, HeapAlloc on the other, and the three call sites");
  printf("%s\n", "measure: done (the reader checks the raw samples)");
  return 0;
}


/* ------------------------------------------------------------------------------------------------ texmod mode
   sdk/examples/texture_replace.dll through the kit, with the game's own TexObj_Create (0x10039A80) and TexObj_Upload
   (0x10039E50, hooked by the mod) on a real Direct3D 8 device. Three texture objects (docs/FORMATS.md 5.3: name +0x0C,
   pixels +0x20, width/height +0x24/+0x26, bpp +0x28, format +0x29, levels +0x2A, class (+0x2C >> 4) 9 = uncompressed),
   8x8 32-bit: "trtest01" (textures\trtest01.dds, 16x16, no mips: replaced, with a generated chain), "trtest02"
   (textures\trtest02_<crc>.dds, 32x32 with 6 levels: replaced by its key), "trtest03" (no file: the game's). tex_dump=1:
   textures_dump\ gets each as the game uploaded it. The test (test_xikit.py) wrote the files and the CRCs. */
typedef uint8_t (__thiscall *TexCreateFn)(void *);
static int texmod_run(IDirect3DDevice8 *dev) {
  static uint32_t px[3][64]; static uint8_t obj[3][0x48];
  const char *names[3] = { "trtest01", "trtest02", "trtest03" };
  for (int i = 0; i < 3; i++) {
    for (int k = 0; k < 64; k++) px[i][k] = 0xFF000000u | (uint32_t)(i * 0x400000 + k * 0x0301);   /* deterministic, per object */
    memset(obj[i], 0, sizeof obj[i]); memset(obj[i] + 0x0C, ' ', 16); memcpy(obj[i] + 0x0C, names[i], strlen(names[i]));
    *(uint32_t *)(obj[i] + 0x04) = 1; *(void **)(obj[i] + 0x20) = px[i];
    *(uint16_t *)(obj[i] + 0x24) = 8; *(uint16_t *)(obj[i] + 0x26) = 8; obj[i][0x28] = 32; obj[i][0x29] = 32; obj[i][0x2A] = 1;
    *(uint32_t *)(obj[i] + 0x2C) = 9u << 4;
  }
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x10039E50u) != 0xE9; t++) {   /* (the kit loads mods on the render thread: frames) */
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x10039E50u) == 0xE9, "texmod: TexObj_Upload's entry jumps (the mod's hook)");
  TexCreateFn create = (TexCreateFn)(void *)ga(0x10039A80u);
  unsigned want_w[3] = { 16, 32, 8 }, want_l[3] = { 5, 6, 0 };
  for (int i = 0; i < 3; i++) {
    uint8_t r = create(obj[i]);
    IDirect3DTexture8 *tx = *(IDirect3DTexture8 **)(obj[i] + 0x40);
    D3DSURFACE_DESC sd; memset(&sd, 0, sizeof sd);
    int ok = r && tx && SUCCEEDED(IDirect3DTexture8_GetLevelDesc(tx, 0, &sd));
    char what[160]; snprintf(what, sizeof what, "texmod: %s: the game's TexObj_Create succeeded and +0x40 is %ux%u (%s)", names[i], ok ? sd.Width : 0, ok ? sd.Height : 0,
                             i < 2 ? "the replacement's size" : "the game's own, no file");
    check(ok && sd.Width == want_w[i] && sd.Height == want_w[i], what);
    if (ok && want_l[i]) { snprintf(what, sizeof what, "texmod: %s: %lu mip levels", names[i], (unsigned long)IDirect3DTexture8_GetLevelCount(tx)); check(IDirect3DTexture8_GetLevelCount(tx) == want_l[i], what); }
    if (ok && i < 2) {                                         /* level 0's first texel is the file's (written as 0xFF000000 | 0x10101 * (i + 1)) */
      D3DLOCKED_RECT lr; uint32_t v = 0;
      if (SUCCEEDED(IDirect3DTexture8_LockRect(tx, 0, &lr, NULL, D3DLOCK_READONLY))) { v = *(uint32_t *)lr.pBits; IDirect3DTexture8_UnlockRect(tx, 0); }
      snprintf(what, sizeof what, "texmod: %s: level 0 holds the file's pixels (%08lx)", names[i], (unsigned long)v);
      check(v == (0xFF000000u | 0x10101u * (uint32_t)(i + 1)), what);
    }
    if (ok && i == 0) {                                        /* the generated chain: the file is two colours in columns, so level 1 is their mean */
      D3DLOCKED_RECT lr; uint32_t v = 0;
      if (SUCCEEDED(IDirect3DTexture8_LockRect(tx, 1, &lr, NULL, D3DLOCK_READONLY))) { v = *(uint32_t *)lr.pBits; IDirect3DTexture8_UnlockRect(tx, 1); }
      snprintf(what, sizeof what, "texmod: trtest01: level 1 is the 2x2 mean of level 0 (%08lx)", (unsigned long)v);
      check(v == 0xFF808080u, what);
    }
  }
  /* the dumps: each object's texture as the game uploaded it, 8x8 A8R8G8B8, the source's rows bottom-up (FORMATS.md 5.1) */
  for (int i = 0; i < 3; i++) {
    char pat[MAX_PATH], what[200]; snprintf(pat, sizeof pat, "textures_dump\\%s_*.dds", names[i]);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd); int ok = 0; char path[MAX_PATH] = "";
    if (h != INVALID_HANDLE_VALUE) {
      snprintf(path, sizeof path, "textures_dump\\%s", fd.cFileName); FindClose(h);
      FILE *f = fopen(path, "rb"); uint32_t hd[32], row[8]; int good = f && fread(hd, 4, 32, f) == 32 && hd[3] == 8 && hd[4] == 8 && hd[22] == 32;
      for (int y = 0; good && y < 8; y++) good = fread(row, 4, 8, f) == 8 && !memcmp(row, &px[i][(7 - y) * 8], 32);
      if (f) fclose(f); ok = good;
    }
    snprintf(what, sizeof what, "texmod: %s: dumped as the game uploaded it (%s)", names[i], path[0] ? path : "no file");
    check(ok, what);
  }
  return 0;
}

/* ------------------------------------------------------------------------------------------------ fxmod mode
   sdk/examples/effect_comfort.dll through the kit on a real Direct3D 8 device, with flash_limit=50, fx_intensity=50,
   fx_all_blended=1 (xikit_mods.ini, written below). 1: the game's own CDx::DrawFadeQuad (0x1000A820) on the host's
   CDx: the colour it writes into its quad's vertices (g_fadeQuadVerts_v0_color, 0x1034FE00) is the limited one for
   an adding colour (alpha above 0x80) and the game's for a darkening one. 2: an adding draw (SRCALPHA, ONE) of white
   onto black, read back: half as bright; the device's stage and factor states are as they were afterwards. */
typedef int (__thiscall *FadeFn)(void *, int, int);
static int fxmod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x1000A820u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x1000A820u) == 0xE9, "fxmod: CDx::DrawFadeQuad's entry jumps (the mod's hook)");
  FadeFn fade = (FadeFn)(void *)ga(0x1000A820u); char what[200];
  IDirect3DDevice8_BeginScene(dev);
  fade(g_cdx, 0, (int)0xFFFFFFFFu); uint32_t v = *(uint32_t *)ga(0x1034FE00u);
  snprintf(what, sizeof what, "fxmod: the game's DrawFadeQuad, an adding white flash: its quad colour is %08lx (half the light)", (unsigned long)v);
  check(v == 0xFF7F7F7Fu, what);
  fade(g_cdx, 0, 0x40FFFFFF); v = *(uint32_t *)ga(0x1034FE00u);
  snprintf(what, sizeof what, "fxmod: a darkening fade is the game's (%08lx: alpha 0x40, the game's code drops the colour)", (unsigned long)v);
  check(v == 0x40000000u, what);
  IDirect3DDevice8_EndScene(dev);
  IDirect3DSurface8 *rt = NULL, *old = NULL, *oldz = NULL;
  HRESULT hr = IDirect3DDevice8_CreateRenderTarget(dev, 4, 4, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, TRUE, &rt);
  check(SUCCEEDED(hr) && rt, "fxmod: a lockable 4x4 render target");
  if (!rt) return 1;
  IDirect3DDevice8_GetRenderTarget(dev, &old); IDirect3DDevice8_GetDepthStencilSurface(dev, &oldz);
  IDirect3DDevice8_SetRenderTarget(dev, rt, NULL);
  IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
  IDirect3DDevice8_SetRenderState(dev, D3DRS_ZENABLE, FALSE); IDirect3DDevice8_SetRenderState(dev, D3DRS_LIGHTING, FALSE);
  IDirect3DDevice8_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE); IDirect3DDevice8_SetRenderState(dev, D3DRS_FOGENABLE, FALSE);
  IDirect3DDevice8_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, TRUE);
  IDirect3DDevice8_SetRenderState(dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA); IDirect3DDevice8_SetRenderState(dev, D3DRS_DESTBLEND, D3DBLEND_ONE);
  IDirect3DDevice8_SetRenderState(dev, D3DRS_TEXTUREFACTOR, 0x12345678);
  IDirect3DDevice8_SetTexture(dev, 0, NULL);
  IDirect3DDevice8_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); IDirect3DDevice8_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
  IDirect3DDevice8_SetTextureStageState(dev, 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1); IDirect3DDevice8_SetTextureStageState(dev, 0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
  IDirect3DDevice8_SetTextureStageState(dev, 1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  IDirect3DDevice8_SetTextureStageState(dev, 2, D3DTSS_COLOROP, D3DTOP_MODULATE);    /* stale, beyond the disabled stage: must stay ignored */
  IDirect3DDevice8_SetVertexShader(dev, D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
  struct { float x, y, z, w; DWORD c; } q[4] = { { -0.5f, -0.5f, 0, 1, 0xFFFFFFFFu }, { 3.5f, -0.5f, 0, 1, 0xFFFFFFFFu }, { -0.5f, 3.5f, 0, 1, 0xFFFFFFFFu }, { 3.5f, 3.5f, 0, 1, 0xFFFFFFFFu } };
  IDirect3DDevice8_BeginScene(dev);
  IDirect3DDevice8_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof q[0]);
  IDirect3DDevice8_EndScene(dev);
  D3DLOCKED_RECT lr; uint32_t px = 0;
  if (SUCCEEDED(IDirect3DSurface8_LockRect(rt, &lr, NULL, D3DLOCK_READONLY))) { px = ((uint32_t *)lr.pBits)[1 * lr.Pitch / 4 + 1]; IDirect3DSurface8_UnlockRect(rt); }
  unsigned g = (px >> 8) & 0xFF;
  snprintf(what, sizeof what, "fxmod: an adding white draw onto black with fx_intensity=50 reads back %08lx (green %u: half, 126..129)", (unsigned long)px, g);
  check(g >= 126 && g <= 129, what);
  DWORD s1 = 0, s2 = 0, tf = 0;
  IDirect3DDevice8_GetTextureStageState(dev, 1, D3DTSS_COLOROP, &s1); IDirect3DDevice8_GetTextureStageState(dev, 2, D3DTSS_COLOROP, &s2);
  IDirect3DDevice8_GetRenderState(dev, D3DRS_TEXTUREFACTOR, &tf);
  check(s1 == D3DTOP_DISABLE && s2 == D3DTOP_MODULATE && tf == 0x12345678, "fxmod: stages 1 and 2 and the texture factor are as they were after the draw");
  /* (25 Nov) a draw set up as the game's model draw (CYyModelDt): stage 1 multiplies by the texture factor (colour
     MODULATE2X, alpha MODULATE4X), the factor holding the element's colour and alpha (0x20808080: alpha 0x20 x 4 = half,
     colour 0x80 x 2 = full). White, SRCALPHA onto ONE, onto black: the game's draw adds half (green about 128); with
     fx_intensity=50 the mod scales the factor's alpha, so a quarter (about 64); the factor is the game's again after */
  IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
  IDirect3DDevice8_SetRenderState(dev, D3DRS_TEXTUREFACTOR, 0x20808080u);
  IDirect3DDevice8_SetTextureStageState(dev, 1, D3DTSS_COLOROP, D3DTOP_MODULATE2X); IDirect3DDevice8_SetTextureStageState(dev, 1, D3DTSS_COLORARG1, D3DTA_CURRENT);
  IDirect3DDevice8_SetTextureStageState(dev, 1, D3DTSS_COLORARG2, D3DTA_TFACTOR);
  IDirect3DDevice8_SetTextureStageState(dev, 1, D3DTSS_ALPHAOP, D3DTOP_MODULATE4X); IDirect3DDevice8_SetTextureStageState(dev, 1, D3DTSS_ALPHAARG1, D3DTA_CURRENT);
  IDirect3DDevice8_SetTextureStageState(dev, 1, D3DTSS_ALPHAARG2, D3DTA_TFACTOR);
  IDirect3DDevice8_SetTextureStageState(dev, 2, D3DTSS_COLOROP, D3DTOP_DISABLE);
  IDirect3DDevice8_BeginScene(dev);
  IDirect3DDevice8_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof q[0]);
  IDirect3DDevice8_EndScene(dev);
  px = 0; if (SUCCEEDED(IDirect3DSurface8_LockRect(rt, &lr, NULL, D3DLOCK_READONLY))) { px = ((uint32_t *)lr.pBits)[1 * lr.Pitch / 4 + 1]; IDirect3DSurface8_UnlockRect(rt); }
  g = (px >> 8) & 0xFF; IDirect3DDevice8_GetRenderState(dev, D3DRS_TEXTUREFACTOR, &tf);
  snprintf(what, sizeof what, "fxmod: a draw that multiplies by its own texture factor (the game's model draw), fx_intensity=50: %08lx (green %u: a quarter, 60..68; the game's half 128); the factor after %08lx (20808080)", (unsigned long)px, g, (unsigned long)tf);
  check(g >= 60 && g <= 68 && tf == 0x20808080u, what);
  IDirect3DDevice8_SetRenderTarget(dev, old, oldz); if (old) IDirect3DSurface8_Release(old); if (oldz) IDirect3DSurface8_Release(oldz); IDirect3DSurface8_Release(rt);
  return 0;
}

/* ------------------------------------------------------------------------------------------------ cammod mode
   sdk/examples/camera_view.dll through the kit (fov_deg=90, far_percent=200, draw_percent=200), with the game's own
   Camera_BuildPerspectiveFov (0x10015490) on a camera object: the projection at +0x154 (D3DXMatrixPerspectiveFovLH:
   _22 = 1 / tan(fov / 2), _33 = -far / (far - near), as run) has the mod's field of view and far distance; building twice does
   not compound the far scaling; a far value the game writes afterwards is the new base. */
typedef void (__thiscall *BuildFn)(void *);
static int cammod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x10015490u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x10015490u) == 0xE9, "cammod: Camera_BuildPerspectiveFov's entry jumps (the mod's hook)");
  static uint8_t cam[0x300]; memset(cam, 0, sizeof cam);
  float *f = (float *)cam; char what[200];
  f[0x2F4 / 4] = 411.7f; f[0x2E8 / 4] = 1.0f; f[0x2F0 / 4] = 0.75f; f[0x2DC / 4] = 0.5f; f[0x2E0 / 4] = 100.0f;
  BuildFn build = (BuildFn)(void *)ga(0x10015490u);
  build(cam); float m22 = f[0x154 / 4 + 5], m33 = f[0x154 / 4 + 10];
  snprintf(what, sizeof what, "cammod: fov_deg=90: the game's matrix has _22 %.5f (1), its focal field %.3f (192)", m22, f[0x2F4 / 4]);
  check(m22 > 0.9999f && m22 < 1.0001f && f[0x2F4 / 4] > 191.99f && f[0x2F4 / 4] < 192.01f, what);
  /* (the game's routine gives _33 = -far / (far - near) and _34 = -1: the right-handed form, whatever its tree name says) */
  snprintf(what, sizeof what, "cammod: far_percent=200: _33 %.6f (-200 / 199.5), _34 %.1f, far field %.1f", m33, f[0x154 / 4 + 11], f[0x2E0 / 4]);
  check(m33 < -1.00250f + 1e-5f && m33 > -1.00250f - 1e-5f && f[0x2E0 / 4] == 200.0f, what);
  build(cam);
  snprintf(what, sizeof what, "cammod: built again: the far field is still %.1f (not compounded)", f[0x2E0 / 4]);
  check(f[0x2E0 / 4] == 200.0f, what);
  f[0x2E0 / 4] = 50.0f; build(cam); m33 = f[0x154 / 4 + 10];
  snprintf(what, sizeof what, "cammod: the game writes far 50: the mod's far is %.1f, _33 %.6f (-100 / 99.5)", f[0x2E0 / 4], m33);
  check(f[0x2E0 / 4] == 100.0f && m33 < -1.005025f + 1e-5f && m33 > -1.005025f - 1e-5f, what);
  /* draw_percent=200 with the game's own XiZone::ComputeFogDistance (0x1018B8F0) on a zone object: no zone record
     (+0x1C 0) and env -0x1C not 1, so Env_FogDistanceFactor gives its constant 1.0 (0x1032961C); +0x1D0 0: the game's
     100 alone; +0x1D0 300: the game's max(1.0 * 100, 300) */
  check(*(uint8_t *)ga(0x1018B8F0u) == 0xE9, "cammod: XiZone::ComputeFogDistance's entry jumps (the mod's hook)");
  static uint8_t zbuf[0x40 + 0x200]; memset(zbuf, 0, sizeof zbuf); uint8_t *zone = zbuf + 0x40;
  typedef float (__thiscall *DistFn)(void *, int);
  DistFn dist = (DistFn)(void *)ga(0x1018B8F0u);
  float d0 = dist(zone, 1);
  *(float *)(zone + 0x1D0) = 300.0f; float d1 = dist(zone, 0);
  snprintf(what, sizeof what, "cammod: draw_percent=200: the zone's draw distance is %.1f (200: the game's 100), %.1f with the floor 300 (600)", d0, d1);
  check(d0 == 200.0f && d1 == 600.0f, what);
  return 0;
}

/* ------------------------------------------------------------------------------------------------ ovlmod mode
   sdk/examples/file_overlay.dll through the kit: opens through the game's own import slot of CreateFileA (0x103291EC
   in the analysed build: the C runtime's open and the other openers call [slot]). test_xikit.py made ROM\1\2.DAT
   ("orig2"), ROM\1\3.DAT ("orig3"), overlay\10_a\ROM\1\2.DAT ("packA"), overlay\20_b\ROM\1\2.DAT ("packB"). */
typedef HANDLE (WINAPI *CFA)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static void read5(CFA cf, const char *path, DWORD access, char *out) {
  HANDLE h = cf(path, access, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL); DWORD n = 0; out[0] = 0;
  if (h != INVALID_HANDLE_VALUE) { ReadFile(h, out, 5, &n, NULL); out[n] = 0; CloseHandle(h); }
}
static int ovlmod_run(IDirect3DDevice8 *dev, HMODULE g) {
  CFA *slot = (CFA *)ga(0x103291ECu); void *orig = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateFileA");
  for (int t = 0; t < 400 && *(void **)slot == orig; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(void **)slot != orig, "ovlmod: the game's CreateFileA import slot goes to the mod");
  char dir[MAX_PATH], p[MAX_PATH + 32], b[8], what[300]; GetModuleFileNameA(g, dir, sizeof dir); *strrchr(dir, '\\') = 0;
  snprintf(p, sizeof p, "%s/ROM/1/2.DAT", dir); read5(*slot, p, GENERIC_READ, b);      /* the game's spelling: "%s%s" with "/ROM/1/2.DAT" */
  snprintf(what, sizeof what, "ovlmod: %s through the game's slot reads \"%s\" (the later pack's)", p, b); check(!strcmp(b, "packB"), what);
  snprintf(p, sizeof p, "%s\\rom\\1\\3.dat", dir); read5(*slot, p, GENERIC_READ, b);
  snprintf(what, sizeof what, "ovlmod: a file no pack has reads \"%s\" (the game's)", b); check(!strcmp(b, "orig3"), what);
  snprintf(p, sizeof p, "%s\\ROM\\1\\2.DAT", dir); read5(*slot, p, GENERIC_READ | GENERIC_WRITE, b);
  snprintf(what, sizeof what, "ovlmod: a write open reads \"%s\" (the game's file, not redirected)", b); check(!strcmp(b, "orig2"), what);
  return 0;
}

/* ------------------------------------------------------------------------------------------------ audmod mode
   sdk/examples/audio_mix.dll through the kit (vol_interface=50, vol_effects=150, vol_ambient=25): the game's own
   SoundElem_SetScaled10351700/04/08 called with level 1.0 and the configured factors [0x103516FC], [0x103516F8] at 1:
   the category values (0x10351700, 0x10351704, 0x10351708) are the mod's share of the game's. Then xikit_mods.ini
   says vol_interface=200: the kit reads it again and the mod sets the interface value from the game's last level.
   The music (vol_music=50), on a ring the host gives the sound thread's writer (0x106690E8/C4/F0) and a sound object
   ([0x1046393C], only tested for non-zero there) with the music on ([0x104638F5] = 1): the game's own
   TextInputFiles_ApplyConfigSetting (0x101AA650) with setting 10 at 100 sends command 8 for all channels (-1) at
   127 x 50% = 63 through the mod's LobbyThread_SendCmd8 hook (the ring's last record); the game's
   Music_LoadTrackIfRunning (0x100382A0) called with volume 100 leaves its argument at 50 (the mod's stub; the queue
   function returns at once on the host's empty file table [0x10669108]). Then vol_music=100 in the file: the mod
   sends the game's last volume again, 127. */
typedef void (__cdecl *SetFn)(float);
typedef int (__cdecl *CfgSetFn)(int, int);
/* call a cdecl (int, int) function and return its second argument's slot as the callee left it */
static int call_arg2_after(void *fn, int a1, int a2) {
  int out;
  __asm__ volatile("pushl %3\n\tpushl %2\n\tcall *%1\n\tmovl 4(%%esp), %0\n\taddl $8, %%esp"
                   : "=&b"(out) : "S"(fn), "D"(a1), "r"(a2) : "eax", "ecx", "edx", "memory", "cc");
  return out;
}
static uint32_t *ring_last(void) {             /* the record before the ring's write pointer */
  uint8_t *b = *(uint8_t **)ga(0x106690E8u), *w = *(uint8_t **)ga(0x106690C4u);
  return (uint32_t *)(w == b ? b + 0x2000 - 0x20 : w - 0x20);
}
static int audmod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x100360A0u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x100360A0u) == 0xE9 && *(uint8_t *)ga(0x10036050u) == 0xE9 && *(uint8_t *)ga(0x10035FB0u) == 0xE9 && *(uint8_t *)ga(0x100360F0u) == 0xE9,
        "audmod: the four volume setters' entries jump (the mod's stubs)");
  *(float *)ga(0x103516FCu) = 1.0f; *(float *)ga(0x103516F8u) = 1.0f; *(uint32_t *)ga(0x10463914u) = 0;
  ((SetFn)(void *)ga(0x100360A0u))(1.0f); ((SetFn)(void *)ga(0x10036050u))(1.0f); ((SetFn)(void *)ga(0x10035FB0u))(1.0f);
  float a = *(float *)ga(0x10351700u), b = *(float *)ga(0x10351704u), c = *(float *)ga(0x10351708u); char what[200];
  snprintf(what, sizeof what, "audmod: the game's setters at level 1.0 leave interface %.3f, effects %.3f, ambient %.3f (0.5, 1.5, 0.25)", a, b, c);
  check(a == 0.5f && b == 1.5f && c == 0.25f, what);
  static uint8_t ring[0x2000], files[0x200]; static uint32_t sound_obj[16];
  *(uint8_t **)ga(0x106690E8u) = ring; *(uint8_t **)ga(0x106690C4u) = ring; *(uint8_t **)ga(0x106690F0u) = ring;
  *(void **)ga(0x1046393Cu) = sound_obj; *(void **)ga(0x10669108u) = files; *(uint8_t *)ga(0x104638F5u) = 1;
  *(float *)ga(0x103517F8u) = 1.0f;
  ((CfgSetFn)(void *)ga(0x101AA650u))(10, 100);
  uint32_t *r = ring_last();
  snprintf(what, sizeof what, "audmod: the game's setting 10 at 100 with vol_music=50: the ring's last record is command %u, track %d, volume %u (8, -1, 63)", r[0], (int)r[1], r[2]);
  check(r[0] == 8 && (int)r[1] == -1 && r[2] == 63, what);
  int lv = call_arg2_after(ga(0x100382A0u), 5, 100);
  snprintf(what, sizeof what, "audmod: Music_LoadTrackIfRunning(5, 100) with vol_music=50: its volume argument is %d (50, the mod's stub)", lv);
  check(lv == 50, what);
  FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[audio_mix]\nvol_interface=200\nvol_effects=150\nvol_ambient=25\nvol_music=100\n", mf); fclose(mf); }
  for (int f = 0; f < 120 && (*(float *)ga(0x10351700u) != 2.0f || ring_last()[2] != 127); f++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(30);
  }
  a = *(float *)ga(0x10351700u);
  snprintf(what, sizeof what, "audmod: vol_interface=200 in xikit_mods.ini while running: the interface value is %.3f (2.0, from the game's last level)", a);
  check(a == 2.0f, what);
  r = ring_last();
  snprintf(what, sizeof what, "audmod: vol_music=100 in xikit_mods.ini while running: the ring's last record is command %u, track %d, volume %u (8, -1, 127: the game's last volume again)", r[0], (int)r[1], r[2]);
  check(r[0] == 8 && (int)r[1] == -1 && r[2] == 127, what);
  *(void **)ga(0x1046393Cu) = NULL; *(uint8_t *)ga(0x104638F5u) = 0;
  return 0;
}

/* ------------------------------------------------------------------------------------------------ envmod mode
   sdk/examples/world_light.dll through the kit (fog_distance=50, fog_r=200, ambient=150, light=200), with the game's own
   Env_ComputeFog (0x10189120) and Env_ComputeAmbient (0x10188E00) on an environment object: a zone record (env -0x1C
   = 1) without fog data (env +0x18 = 0) gives 0x808080, 400, 300 in the game's code; the ambient floats at +0x104
   (0.5) and +0x84 (0.25) give 0x404040 and 0x202020 (128 = 1.0) with g_windowMode 0. */
typedef void (__thiscall *FogFn)(void *, uint32_t *, float *, float *, int);
typedef uint32_t *(__thiscall *AmbFn)(void *, uint32_t *, int);
static int envmod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x10189120u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x10189120u) == 0xE9 && *(uint8_t *)ga(0x10188E00u) == 0xE9, "envmod: Env_ComputeFog's and Env_ComputeAmbient's entries jump (the mod's hooks)");
  static uint8_t buf[0x400]; memset(buf, 0, sizeof buf); uint8_t *env = buf + 0x40; char what[200];
  *(int *)(env - 0x1C) = 1; *(int *)(env + 0x18) = 0;
  for (int i = 0; i < 3; i++) { ((float *)(env + 0x104))[i] = 0.5f; ((float *)(env + 0x84))[i] = 0.25f; }
  *(int *)ga(0x10456A7Cu) = 0;
  uint32_t col = 0; float end = 0, start = 0;
  ((FogFn)(void *)ga(0x10189120u))(env, &col, &end, &start, 0);
  snprintf(what, sizeof what, "envmod: the game's fog 0x808080, 400, 300 comes out %06lx, end %.1f, start %.1f (ff8080, 200, 150)", (unsigned long)col, end, start);
  check(col == 0xFF8080u && end == 200.0f && start == 150.0f, what);
  uint32_t a0 = 0, a1 = 0;
  ((AmbFn)(void *)ga(0x10188E00u))(env, &a0, 0); ((AmbFn)(void *)ga(0x10188E00u))(env, &a1, 1);
  snprintf(what, sizeof what, "envmod: ambient %06lx (0x404040 * 1.5 = 606060), light %06lx (0x202020 * 2 = 404040)", (unsigned long)a0, (unsigned long)a1);
  check(a0 == 0x606060u && a1 == 0x404040u, what);
  { /* (2 Dec, G6) time_of_day=600: the game's own Zone_GetClock (0x10189C60) with g_pCamera +9 set and XiZone +0x1C8 -1
       gives the game's clock 0x1065CB18 (2 days 5:00) with its time replaced: 2 days 10:00 (2 x 5184000 + 600 x 3600);
       with +0x1C8 7 (the game's own override) it gives 7. Acter_UpdateFrame's and ZoneMap_UpdateOrbit's entries hooked. */
    static uint8_t cam[0x40], zone[0x400]; memset(cam, 0, sizeof cam); memset(zone, 0, sizeof zone); cam[9] = 1; *(int32_t *)(zone + 0x1C8) = -1;
    void **pc = (void **)ga(0x104568FCu), *oc = *pc, **pz = (void **)ga(0x1065CB04u), *oz = *pz; int32_t *clk = (int32_t *)ga(0x1065CB18u), ock = *clk;
    *pc = cam; *pz = zone; *clk = 2 * 5184000 + 5 * 216000;
    typedef void (__stdcall *ClockFn)(int *); int t1 = 0, t2 = 0;
    ((ClockFn)(void *)ga(0x10189C60u))(&t1); *(int32_t *)(zone + 0x1C8) = 7; ((ClockFn)(void *)ga(0x10189C60u))(&t2);
    *pc = oc; *pz = oz; *clk = ock;
    snprintf(what, sizeof what, "envmod: time_of_day=600: Zone_GetClock gives %d (%d), with the game's override 7: %d (7); entries of Zone_GetClock, ZoneMap_UpdateOrbit, Acter_UpdateFrame %02x %02x %02x",
             t1, 2 * 5184000 + 600 * 3600, t2, *(uint8_t *)ga(0x10189C60u), *(uint8_t *)ga(0x10187720u), *(uint8_t *)ga(0x10096640u));
    /* (14 Dec) on another build, a function the build map does not prove the same is left out of that build's
       manifest (6AE818B4: Acter_UpdateFrame is only a "!code" line), the kit refuses the hook and world_light says
       "Acter_UpdateFrame not hooked": its entry then keeps the game's byte, and that is the right outcome there */
    int upd = *(uint8_t *)ga(0x10096640u) == 0xE9;
    if (!upd && g_stamp && g_stamp != 0x6A995428u) { FILE *lg = fopen("xikit.log", "r"); char l[600]; int said = 0;
      if (lg) { while (fgets(l, sizeof l, lg)) said |= strstr(l, "hook(Acter_UpdateFrame): not a function of the manifest") != NULL; fclose(lg); }
      if (said) { printf("note: envmod: build %08lX's manifest has no Acter_UpdateFrame: its hook refused, as it should be\n", (unsigned long)g_stamp); upd = 1; } }
    check(t1 == 2 * 5184000 + 600 * 3600 && t2 == 7 && *(uint8_t *)ga(0x10189C60u) == 0xE9 && *(uint8_t *)ga(0x10187720u) == 0xE9 && upd, what); }
  { /* (15 Dec, Prishe 4.9) sky_colour (sk_key0=0xFF0000, sk_key3=0x00FF00, sk_tint=0x808080 in xikit_mods.ini): the
       game's own Sky_DrawDome on a stand-in zone whose +0x18 gives the record S (segments S+0x12 = 2: the game sets
       the clear colour from S+0..2 and draws no dome, so no device state is needed). Its entry hooked; the mod changed
       the 8 colours for the draw (sk_applied) and put the game's back after; sk_compute's sum: key 0 R=0xFF stored as
       bytes R,G,B,A (0x110000FF -> tinted 0x11000080: 255 x 128 / 255), key 3 G (0x4400FF00 -> 0x44008000), the others
       0xFE x 128 / 255 = 0x7F */
    HMODULE sk = GetModuleHandleA("sky_colour.dll");
    typedef void (__cdecl *CompFn)(const uint32_t *, uint32_t *, const int *, int);
    CompFn comp = sk ? (CompFn)(void *)GetProcAddress(sk, "sk_compute") : NULL; volatile long *ap = sk ? (volatile long *)GetProcAddress(sk, "sk_applied") : NULL;
    check(sk && comp && ap && *(uint8_t *)ga(0x1003D9A0u) == 0xE9 && *(uint8_t *)ga(0x1003DB60u) == 0xE9, "envmod: sky_colour loaded; Sky_DrawDome's and Sky_DrawDomeViewCentered's entries jump");
    if (sk && comp && ap) {
      static uint8_t zone[0x400], rec[0x100], cam[0x400]; memset(zone, 0, sizeof zone); memset(rec, 0, sizeof rec); memset(cam, 0, sizeof cam);
      uint8_t *S = rec + 0x4C; *(uint8_t **)(zone + 0x18) = rec; S[0] = 0x12; S[1] = 0x34; S[2] = 0x56; S[0x12] = 2;
      uint32_t *keys = (uint32_t *)(S + 0x20), game[8]; for (int i = 0; i < 8; i++) keys[i] = game[i] = 0x11000000u * (i + 1) + 0x00204060u;
      void **pz = (void **)ga(0x1065CB04u), *oz = *pz, **pc = (void **)ga(0x104568FCu), *oc = *pc; *pz = zone; *pc = cam;
      long n0 = *ap; ((int (__cdecl *)(void))(void *)ga(0x1003D9A0u))();
      *pz = oz; *pc = oc;
      int back = 1; for (int i = 0; i < 8; i++) back &= keys[i] == game[i];
      snprintf(what, sizeof what, "envmod: sky_colour: the game's Sky_DrawDome ran with the mod's colours (%ld change, 1), the game's 8 back after (%d), clear colour %06lx (123456)",
               *ap - n0, back, (unsigned long)(*(uint32_t *)(cam + 0x308) & 0xFFFFFF));
      check(*ap - n0 == 1 && back && (*(uint32_t *)(cam + 0x308) & 0xFFFFFF) == 0x123456u, what);
      uint32_t g2[8], out[8]; int set[8]; for (int i = 0; i < 8; i++) { g2[i] = 0x11000000u * (i + 1) + 0x00FEFEFEu; set[i] = -1; }
      set[0] = 0xFF0000; set[3] = 0x00FF00; comp(g2, out, set, 0x808080);
      snprintf(what, sizeof what, "envmod: sky_colour's sum: key0 %08lx (11000080), key3 %08lx (44008000), key1 %08lx (227F7F7F)", (unsigned long)out[0], (unsigned long)out[3], (unsigned long)out[1]);
      check(out[0] == 0x11000080u && out[3] == 0x44008000u && out[1] == 0x227F7F7Fu, what);
    }
  }
  return 0;
}

/* ------------------------------------------------------------------------------------------------ phomod mode
   sdk/examples/photo_mode.dll through the kit (photo=1, photo_yaw=90, photo_dist=200, photo_shot=1, photo_hide_ui=1).
   1: the game's own Camera_SnapshotState (0x10021B70) on a controller with its eye at (0,0,-10) and look-at point at
   the origin: the view it builds at +4 is the look-at from the mod's eye (-20,0,0) (its forward axis, the third column,
   is +x; the eye 20 from the origin along it), and the game's eye is back at +0x44. 2: the game's own
   CDx::CompositeSceneToBackBuffer (0x1000C0B0) with a world texture filled with 0xFF336699: the picture in
   screenshots\ is 8x8 of that colour, and photo_shot is 0 again. 3: a frame: the cover draws that texture over the
   render target (a lockable one here), read back. */
typedef int (__thiscall *SnapFn)(void *);
typedef int (__thiscall *CompFn)(void *, int, int, int, int);
/* (2 Dec, Prishe PHOTO_MODE.md G2, G3) photo_mode's free flight, nameplates and target arrow. The settings are written
   to xikit_mods.ini while running and the frames played until the kit has read them back (it does within 30).
   1: photo_free=1 with the orbit of the run above (yaw 120, distance 200 %) on a controller whose eye is (0,0,-10)
   and look-at the origin: the game's Camera_SnapshotState makes the mod write the orbit's eye (-17.32, 0, 10) as
   photo_fx/fy/fz (hundredths), its direction to the origin as photo_fyaw 120 / photo_fpitch 0, and photo_free 2.
   2: photo_step_fwd=1000: the eye moves 10 along (sin 120, 0, cos 120) to (-8.66, 0, 5), the step back to 0.
   3: the view the game builds from there: forward (0.866, 0, -0.5) (or its negative), |_43| = 10 (the eye's distance
   along it), the game's eye and look-at put back. 4: photo_hide_names=1: the game's DrawName2IfVisible called with
   eax 0x12345678 on an actor whose +0xB2 is 0 returns at once (the stub) with eax as it was; DrawNameIfVisible's
   entry is hooked. 5: the game's TargetMenu_UpdateTargetMarker on a handler, with a target manager whose target's
   vtable +0x27C puts the target at screen (100, 50): +0xBC/+0xBE are 100, 50 with photo_hide_arrow=0 and 0, 50 with
   photo_hide_arrow=1. */
static int ph_ini(const char *k) { char cwd[MAX_PATH], ini[MAX_PATH + 20], b[32]; GetCurrentDirectoryA(sizeof cwd, cwd); snprintf(ini, sizeof ini, "%s\\xikit_mods.ini", cwd);
  GetPrivateProfileStringA("photo_mode", k, "-99999", b, sizeof b, ini); return atoi(b); }
static void ph_set(const char *k, int v) { char cwd[MAX_PATH], ini[MAX_PATH + 20], b[32]; GetCurrentDirectoryA(sizeof cwd, cwd); snprintf(ini, sizeof ini, "%s\\xikit_mods.ini", cwd);
  snprintf(b, sizeof b, "%d", v); WritePrivateProfileStringA("photo_mode", k, b, ini); }
static void ph_frame(IDirect3DDevice8 *dev) { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(30); }
static uint8_t __attribute__((thiscall)) ph_fake_arrow_pos(void *actor, float *v, void *a, void *b) { (void)actor; (void)a; (void)b; v[0] = 100.0f; v[1] = 50.0f; return 1; }
static void phomod_scene(IDirect3DDevice8 *dev) {
  static uint8_t ctl[0x200]; float *c = (float *)ctl; char what[300];
  #define PH_CTL() do { memset(ctl, 0, sizeof ctl); c[0x44 / 4 + 2] = -10.0f; c[0xA8 / 4 + 1] = 1.0f; } while (0)
  ph_set("photo_free", 1);
  for (int f = 0; f < 120 && ph_ini("photo_free") != 2; f++) { ph_frame(dev); PH_CTL(); ((SnapFn)(void *)ga(0x10021B70u))(ctl); }
  int fx = ph_ini("photo_fx"), fy = ph_ini("photo_fy"), fz = ph_ini("photo_fz"), fyaw = ph_ini("photo_fyaw"), fp = ph_ini("photo_fpitch");
  snprintf(what, sizeof what, "phomod: photo_free=1: free flight starts at the orbit's eye: photo_free %d (2), fx fy fz %d %d %d (-1732 0 1000), fyaw %d (120), fpitch %d (0)", ph_ini("photo_free"), fx, fy, fz, fyaw, fp);
  check(ph_ini("photo_free") == 2 && abs(fx + 1732) <= 1 && fy == 0 && abs(fz - 1000) <= 1 && fyaw == 120 && fp == 0, what);
  ph_set("photo_step_fwd", 1000);
  for (int f = 0; f < 120 && ph_ini("photo_step_fwd") != 0; f++) ph_frame(dev);
  fx = ph_ini("photo_fx"); fz = ph_ini("photo_fz");
  snprintf(what, sizeof what, "phomod: photo_step_fwd=1000: the eye moved to %d %d (-866 500), the step back to %d (0)", fx, fz, ph_ini("photo_step_fwd"));
  check(abs(fx + 866) <= 1 && abs(fz - 500) <= 1 && ph_ini("photo_step_fwd") == 0, what);
  for (int f = 0; f < 40; f++) ph_frame(dev);                 /* the kit's copy of the settings up to date */
  PH_CTL(); ((SnapFn)(void *)ga(0x10021B70u))(ctl);
  float *m = c + 1, s = m[2] > 0 ? 1.0f : -1.0f;
  snprintf(what, sizeof what, "phomod: the free camera's view: forward (%.3f %.3f %.3f) (+-(0.866 0 -0.5)), _43 %.3f (|10|); the game's eye (%.1f %.1f %.1f) and look-at (%.1f %.1f %.1f) back",
           m[2], m[6], m[10], m[14], c[0x44 / 4], c[0x44 / 4 + 1], c[0x44 / 4 + 2], c[0x50 / 4], c[0x50 / 4 + 1], c[0x50 / 4 + 2]);
  check(fabsf(m[2] - s * 0.8660f) < 2e-3f && fabsf(m[6]) < 1e-3f && fabsf(m[10] + s * 0.5f) < 2e-3f && fabsf(fabsf(m[14]) - 10.0f) < 2e-2f &&
        c[0x44 / 4] == 0 && c[0x44 / 4 + 2] == -10.0f && c[0x50 / 4] == 0 && c[0x50 / 4 + 2] == 0, what);
  ph_set("photo_free", 0);
  /* 4: the nameplates */
  ph_set("photo_hide_names", 1);
  for (int f = 0; f < 40; f++) ph_frame(dev);
  static uint8_t actor[0x400]; memset(actor, 0, sizeof actor); uint32_t eax_out = 0; void *n2 = (void *)ga(0x100D08B0u);
  if (*(uint8_t *)n2 == 0xE9)
    __asm__ volatile("pushl $0\n\tpushl $0\n\tpushl $0\n\tmovl %2, %%ecx\n\tmovl $0x12345678, %%eax\n\tcall *%1\n\t"
                     : "=a"(eax_out) : "r"(n2), "r"(actor) : "ecx", "edx", "memory");
  snprintf(what, sizeof what, "phomod: photo_hide_names=1: DrawNameIfVisible's and DrawName2IfVisible's entries jump (%02x %02x); DrawName2IfVisible on an actor with +0xB2 0 returned at once, eax %08lx (12345678)",
           *(uint8_t *)ga(0x100D0880u), *(uint8_t *)n2, (unsigned long)eax_out);
  check(*(uint8_t *)ga(0x100D0880u) == 0xE9 && *(uint8_t *)n2 == 0xE9 && eax_out == 0x12345678u, what);
  /* 5: the target arrow */
  static uint8_t mng[0x100], tgt[0x100], hnd[0x100], cam[0x400]; static void *vt[0x300 / 4];
  memset(mng, 0, sizeof mng); memset(tgt, 0, sizeof tgt); memset(hnd, 0, sizeof hnd); memset(cam, 0, sizeof cam);
  vt[0x27C / 4] = (void *)ph_fake_arrow_pos; *(void **)tgt = vt;
  mng[0x20] = 1; *(void **)(mng + 0xC) = tgt; hnd[0xB9] = 1; *(float *)(cam + 0x28) = 1.0f;
  void **ptm = (void **)ga(0x1057876Cu), *otm = *ptm, **pcam = (void **)ga(0x104568FCu), *ocam = *pcam; *ptm = mng; *pcam = cam;
  typedef void (__thiscall *UpdFn)(void *, int);
  int got[4];
  for (int pass = 0; pass < 2; pass++) {
    ph_set("photo_hide_arrow", pass); for (int f = 0; f < 40; f++) ph_frame(dev);
    *pcam = cam; *ptm = mng;
    ((UpdFn)(void *)ga(0x10150090u))(hnd, 0);
    got[pass * 2] = *(int16_t *)(hnd + 0xBC); got[pass * 2 + 1] = *(int16_t *)(hnd + 0xBE);
  }
  *ptm = otm; *pcam = ocam;
  snprintf(what, sizeof what, "phomod: the game's TargetMenu_UpdateTargetMarker (entry %02x): photo_hide_arrow=0 leaves the arrow at %d,%d (100,50); =1 at %d,%d (0,50)",
           *(uint8_t *)ga(0x10150090u), got[0], got[1], got[2], got[3]);
  check(*(uint8_t *)ga(0x10150090u) == 0xE9 && got[0] == 100 && got[1] == 50 && got[2] == 0 && got[3] == 50, what);
  ph_set("photo_hide_arrow", 0); ph_set("photo_hide_names", 0);
}
static int phomod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x10021B70u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x10021B70u) == 0xE9 && *(uint8_t *)ga(0x1000C0B0u) == 0xE9, "phomod: Camera_SnapshotState's and the composite's entries jump (the mod's hooks)");
  static uint8_t ctl[0x200]; memset(ctl, 0, sizeof ctl); float *c = (float *)ctl; char what[260];
  c[0x44 / 4 + 2] = -10.0f; c[0xA8 / 4 + 1] = 1.0f;
  ((SnapFn)(void *)ga(0x10021B70u))(ctl);
  float *m = c + 1;                                           /* the view at +4, row-major 4x4 */
  snprintf(what, sizeof what, "phomod: the game's view has forward (%.3f %.3f %.3f) and _43 %.3f (|forward| along x, |_43| 20); the game's eye is back (%.1f %.1f %.1f)",
           m[2], m[6], m[10], m[14], c[0x44 / 4], c[0x44 / 4 + 1], c[0x44 / 4 + 2]);
  check(fabsf(fabsf(m[2]) - 1.0f) < 1e-4f && fabsf(m[6]) < 1e-4f && fabsf(m[10]) < 1e-4f && fabsf(fabsf(m[14]) - 20.0f) < 1e-3f &&
        c[0x44 / 4] == 0 && c[0x44 / 4 + 2] == -10.0f, what);
  { /* (28 Nov) the game's own Camera_ApplyViewProjection (0x10015510) on a camera that has not moved: its saved copies
       (+0x60 eye, +0x6C look-at, +0x78 roll) equal the current ones and +0xF4 is 0. First without the mod's frame: the
       game builds no view (Camera_DiffersFromSaved is false), so the mod's hook is never reached (the owner's "the
       camera features do nothing"). Then a Present (the mod's frame sets +0xF4, the game's own request) and the same
       call: the view is built from the mod's eye, and the game has cleared +0xF4. */
    static uint8_t cam[0x400], ctl2[0x200]; memset(cam, 0, sizeof cam); memset(ctl2, 0, sizeof ctl2);
    float *d = (float *)ctl2; d[0x44 / 4 + 2] = -10.0f; d[0x60 / 4 + 2] = -10.0f; d[0xA8 / 4 + 1] = 1.0f;
    *(float *)(cam + 0x28) = 1.0f; *(void **)(cam + 0x50) = ctl2; void *was = *(void **)ga(0x104568FCu); *(void **)ga(0x104568FCu) = cam;   /* g_pCamera */
    typedef void (__cdecl *ApplyFn)(void);
    ((ApplyFn)(void *)ga(0x10015510u))();
    float *v = d + 1; int none = 1; for (int i = 0; i < 16; i++) none &= v[i] == 0.0f;
    check(none && ctl2[0xF4] == 0, "phomod: a camera that has not moved: the game's Camera_ApplyViewProjection builds no view (the hook is not reached)");
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL);
    int asked = ctl2[0xF4];
    ((ApplyFn)(void *)ga(0x10015510u))();
    snprintf(what, sizeof what, "phomod: after the mod's frame (+0xF4 = %d): the game's Camera_ApplyViewProjection builds the view from the mod's eye: forward (%.3f %.3f %.3f), _43 %.3f; +0xF4 now %d; the game's eye back (%.1f %.1f %.1f)",
             asked, v[2], v[6], v[10], v[14], ctl2[0xF4], d[0x44 / 4], d[0x44 / 4 + 1], d[0x44 / 4 + 2]);
    check(asked == 1 && fabsf(fabsf(v[2]) - 1.0f) < 1e-4f && fabsf(v[6]) < 1e-4f && fabsf(v[10]) < 1e-4f && fabsf(fabsf(v[14]) - 20.0f) < 1e-3f &&
          ctl2[0xF4] == 0 && d[0x44 / 4] == 0 && d[0x44 / 4 + 2] == -10.0f, what);
    *(void **)ga(0x104568FCu) = was; }
  IDirect3DTexture8 *tex = NULL; IDirect3DSurface8 *ts = NULL, *old = NULL, *oldz = NULL, *rt = NULL;
  HRESULT hr = IDirect3DDevice8_CreateTexture(dev, 8, 8, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &tex);
  check(SUCCEEDED(hr) && tex, "phomod: an 8x8 render-target texture for the world");
  if (!tex) return 1;
  IDirect3DTexture8_GetSurfaceLevel(tex, 0, &ts);
  IDirect3DDevice8_GetRenderTarget(dev, &old); IDirect3DDevice8_GetDepthStencilSurface(dev, &oldz);
  IDirect3DDevice8_SetRenderTarget(dev, ts, NULL); IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF336699u, 1.0f, 0);
  IDirect3DDevice8_SetRenderTarget(dev, old, oldz);
  static uint8_t env[0x200]; memset(env, 0, sizeof env); *(void **)ga(0x104566E8u) = env;   /* g_pEnv: not stereo */
  void *a1[2] = { NULL, tex }; int r3[4] = { 0, 0, 64, 64 }, r4[4] = { 0, 0, 64, 64 };
  IDirect3DDevice8_BeginScene(dev);
  ((CompFn)(void *)ga(0x1000C0B0u))(g_cdx, (int)(uintptr_t)a1, (int)0x80808080u, (int)(uintptr_t)r3, (int)(uintptr_t)r4);
  IDirect3DDevice8_EndScene(dev);
  WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA("screenshots\\photo_*.bmp", &fd); int good = 0; char path[MAX_PATH] = "";
  if (h != INVALID_HANDLE_VALUE) {
    snprintf(path, sizeof path, "screenshots\\%s", fd.cFileName); FindClose(h);
    FILE *f = fopen(path, "rb"); uint8_t hd[54], px[3];
    if (f && fread(hd, 1, 54, f) == 54 && *(int32_t *)(hd + 18) == 8 && *(int32_t *)(hd + 22) == 8 && fread(px, 1, 3, f) == 3) good = px[0] == 0x99 && px[1] == 0x66 && px[2] == 0x33;
    if (f) fclose(f);
  }
  snprintf(what, sizeof what, "phomod: the game's composite with photo_shot=1 wrote %s, 8x8, 336699", path[0] ? path : "no picture");
  check(good, what);
  for (int f = 0; f < 31; f++) ph_frame(dev);              /* (18 Dec, kit API 7) set_int reaches the file within 30 frames */
  char line[256]; int reset = 0; FILE *mi = fopen("xikit_mods.ini", "r");
  if (mi) { while (fgets(line, sizeof line, mi)) if (!strncmp(line, "photo_shot=0", 12)) reset = 1; fclose(mi); }
  check(reset, "phomod: photo_shot is 0 again in xikit_mods.ini");
  { /* (7 Dec, Prishe G5) photo_shot_alpha's picture: 32-bit, BITMAPV5HEADER with BI_BITFIELDS and an alpha mask, the
       texture's B, G, R, A kept (here the cleared FF336699). The depth pass itself is d3d8on11's (t8 depth_pass);
       Wine's d3d8 here has none */
    typedef int (*Shot32)(void *, void *); HMODULE pm = GetModuleHandleA("photo_mode.dll");
    Shot32 s32 = pm ? (Shot32)(void *)GetProcAddress(pm, "ph_test_shot32") : NULL; int good32 = 0; char p32[MAX_PATH] = "";
    if (s32 && s32(dev, tex)) {
      WIN32_FIND_DATAA f2; HANDLE h2 = FindFirstFileA("screenshots\\photo_*_alpha.bmp", &f2);
      if (h2 != INVALID_HANDLE_VALUE) {
        snprintf(p32, sizeof p32, "screenshots\\%s", f2.cFileName); FindClose(h2);
        FILE *f = fopen(p32, "rb"); uint8_t hd[14 + 124], px[4];
        if (f && fread(hd, 1, sizeof hd, f) == sizeof hd && fread(px, 1, 4, f) == 4)
          good32 = *(uint32_t *)(hd + 10) == 14 + 124 && *(uint32_t *)(hd + 14) == 124 && *(uint16_t *)(hd + 28) == 32 && *(uint32_t *)(hd + 30) == 3 &&
                   *(uint32_t *)(hd + 14 + 52) == 0xFF000000u && px[0] == 0x99 && px[1] == 0x66 && px[2] == 0x33 && px[3] == 0xFF;
        if (f) fclose(f);
      }
    }
    snprintf(what, sizeof what, "phomod: the transparent picture's file (photo_shot_alpha): %s, 32-bit V5 with an alpha mask, pixel 336699 alpha FF", p32[0] ? p32 : "none");
    check(good32, what); }
  { /* (15 Dec, Prishe TODO 4.11 A2) photo_shot_scale=2: the stand-in CDx (g_pCDx 0x1045666C) holds the 8x8 scene texture
       at +0x194 and an 8x8 depth at +0x1A4. With photo_shot=1, the mod's frame (in the kit's Present) puts a 16x16 pair
       there; the game's composite on the 16x16 texture (cleared 112233) writes a 16x16 picture of it, and the game's
       pointers are back after the composite. ProjTex_CaptureToTarget's entry jumps (the mod skips it in that frame). */
    IDirect3DSurface8 *z8 = NULL; void *was_cdx = *(void **)ga(0x1045666Cu);
    hr = IDirect3DDevice8_CreateDepthStencilSurface(dev, 8, 8, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, &z8);
    check(SUCCEEDED(hr) && z8, "phomod: an 8x8 depth surface for the stand-in CDx");
    *(void **)ga(0x1045666Cu) = g_cdx; *(void **)(g_cdx + 0x194) = tex; *(void **)(g_cdx + 0x1A4) = z8;
    ph_set("photo_shot_scale", 2); ph_set("photo_shot", 1);
    for (int f = 0; f < 120 && *(void **)(g_cdx + 0x194) == tex; f++) ph_frame(dev);
    IDirect3DTexture8 *big = *(IDirect3DTexture8 **)(g_cdx + 0x194); IDirect3DSurface8 *bigz = *(IDirect3DSurface8 **)(g_cdx + 0x1A4);
    D3DSURFACE_DESC bd; memset(&bd, 0, sizeof bd); int armed = big && big != tex && SUCCEEDED(IDirect3DTexture8_GetLevelDesc(big, 0, &bd));
    snprintf(what, sizeof what, "phomod: photo_shot_scale=2: the mod's frame put a %ux%u texture (16x16) and another depth (%d) in CDx+0x194/+0x1A4",
             armed ? bd.Width : 0, armed ? bd.Height : 0, bigz && bigz != z8);
    check(armed && bd.Width == 16 && bd.Height == 16 && bigz && bigz != z8, what);
    int good16 = 0, back = 0; char p16[MAX_PATH] = "";
    if (armed) {
      IDirect3DSurface8 *bs = NULL; IDirect3DTexture8_GetSurfaceLevel(big, 0, &bs);
      IDirect3DDevice8_SetRenderTarget(dev, bs, bigz); IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF112233u, 1.0f, 0);
      IDirect3DDevice8_SetRenderTarget(dev, old, oldz); if (bs) IDirect3DSurface8_Release(bs);
      void *b1[2] = { NULL, big };
      IDirect3DDevice8_BeginScene(dev);
      ((CompFn)(void *)ga(0x1000C0B0u))(g_cdx, (int)(uintptr_t)b1, (int)0x80808080u, (int)(uintptr_t)r3, (int)(uintptr_t)r4);
      IDirect3DDevice8_EndScene(dev);
      back = *(void **)(g_cdx + 0x194) == tex && *(void **)(g_cdx + 0x1A4) == z8;
      WIN32_FIND_DATAA f3; HANDLE h3 = FindFirstFileA("screenshots\\photo_*.bmp", &f3);
      if (h3 != INVALID_HANDLE_VALUE) {
        do {
          char q[MAX_PATH]; snprintf(q, sizeof q, "screenshots\\%s", f3.cFileName);
          FILE *f = fopen(q, "rb"); uint8_t hd[54], px[3];
          if (f && fread(hd, 1, 54, f) == 54 && *(uint16_t *)(hd + 28) == 24 && *(int32_t *)(hd + 18) == 16 && *(int32_t *)(hd + 22) == 16 && fread(px, 1, 3, f) == 3 &&
              px[0] == 0x33 && px[1] == 0x22 && px[2] == 0x11) { good16 = 1; snprintf(p16, sizeof p16, "%s", q); }
          if (f) fclose(f);
        } while (!good16 && FindNextFileA(h3, &f3));
        FindClose(h3);
      }
    }
    snprintf(what, sizeof what, "phomod: the game's composite on the larger frame wrote %s, 16x16, 112233; the game's texture and depth back in CDx (%d)", p16[0] ? p16 : "no 16x16 picture", back);
    check(good16 && back, what);
    for (int f = 0; f < 31; f++) ph_frame(dev);               /* the mod releases its pair one frame later; photo_shot's 0
                                                               reaches the file within 30 frames (18 Dec, kit API 7) */
    check(*(void **)(g_cdx + 0x194) == tex && *(void **)(g_cdx + 0x1A4) == z8 && ph_ini("photo_shot") == 0, "phomod: after more frames CDx still holds the game's pair, photo_shot is 0");
    check(*(uint8_t *)ga(0x10025870u) == 0xE9, "phomod: ProjTex_CaptureToTarget's entry jumps (the mod skips it in the larger frame)");
    ph_set("photo_shot_scale", 1);
    *(void **)(g_cdx + 0x194) = NULL; *(void **)(g_cdx + 0x1A4) = NULL; *(void **)ga(0x1045666Cu) = was_cdx;
    if (z8) IDirect3DSurface8_Release(z8); }
  { /* the chat command: "/photo turn 30" through the game's Command_RunLine entry is taken and writes photo_yaw (90 -> 120) */
    typedef int (__cdecl *RunFn)(char *, uint32_t); char cl[] = "/photo turn 30";
    int rr = ((RunFn)(void *)ga(0x10080DC0u))(cl, 0); char cwd[MAX_PATH], ini[MAX_PATH + 20];
    for (int f = 0; f < 31; f++) ph_frame(dev);            /* (18 Dec, kit API 7: the file within 30 frames) */
    GetCurrentDirectoryA(sizeof cwd, cwd); snprintf(ini, sizeof ini, "%s\\xikit_mods.ini", cwd);
    int yaw = GetPrivateProfileIntA("photo_mode", "photo_yaw", -999, ini);
    snprintf(what, sizeof what, "phomod: \"/photo turn 30\" through Command_RunLine: returned %d (0); photo_yaw in xikit_mods.ini %d (120)", rr, yaw);
    check(*(uint8_t *)ga(0x10080DC0u) == 0xE9 && rr == 0 && yaw == 120, what); }
  { /* (8 Dec, the owner: the interface hidden "permanently") photo_hide_ui=1 written before the start is 0 once the mod
       has loaded; "/photo ui" turns it on for the cover checks below */
    typedef int (__cdecl *RunFn)(char *, uint32_t); char cwd[MAX_PATH], ini[MAX_PATH + 20], cl[] = "/photo ui";
    GetCurrentDirectoryA(sizeof cwd, cwd); snprintf(ini, sizeof ini, "%s\\xikit_mods.ini", cwd);
    int at_start = GetPrivateProfileIntA("photo_mode", "photo_hide_ui", -1, ini);
    ((RunFn)(void *)ga(0x10080DC0u))(cl, 0);
    for (int f = 0; f < 31; f++) ph_frame(dev);            /* (18 Dec, kit API 7: the file within 30 frames) */
    int after = GetPrivateProfileIntA("photo_mode", "photo_hide_ui", -1, ini);
    snprintf(what, sizeof what, "phomod: photo_hide_ui written as 1 before the start reads %d once loaded (0); \"/photo ui\" makes it %d (1)", at_start, after);
    check(at_start == 0 && after == 1, what); }
  /* (15 Dec) set_int writes the file; the mod reads the new photo_hide_ui at the kit's next read of it (every 30 frames,
     kit/xikit/xikit.c settings_watch). This check passed with one frame only while the kit still held the 1 written
     before the start; the frames of the checks above let the kit read the 0 first. 40 frames here let it read the 1 */
  for (int f = 0; f < 40; f++) ph_frame(dev);
  hr = IDirect3DDevice8_CreateRenderTarget(dev, 16, 16, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, TRUE, &rt);
  if (SUCCEEDED(hr) && rt) {
    IDirect3DDevice8_SetRenderTarget(dev, rt, NULL); IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
    IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL);                      /* the mod's frame: the cover */
    D3DLOCKED_RECT lr; uint32_t v = 0;
    if (SUCCEEDED(IDirect3DSurface8_LockRect(rt, &lr, NULL, D3DLOCK_READONLY))) { v = ((uint32_t *)lr.pBits)[8 * lr.Pitch / 4 + 8]; IDirect3DSurface8_UnlockRect(rt); }
    snprintf(what, sizeof what, "phomod: photo_hide_ui=1: the frame's render target holds the world texture after the mod's frame (%08lx)", (unsigned long)v);
    check((v & 0xFFFFFF) == 0x336699u, what);
    { /* (8 Dec) photo_mode_cover, the export Prishe calls to draw its windows over the cover: it covers when called, and
         the mod's own frame then skips its cover once (no second cover over what was drawn after it), then covers again */
      typedef int (*CoverFn)(void *); HMODULE pm = GetModuleHandleA("photo_mode.dll");
      CoverFn cv = pm ? (CoverFn)(void *)GetProcAddress(pm, "photo_mode_cover") : NULL;
      uint32_t c1 = 0, c2 = 0, c3 = 0; int rc = -1;
      #define PX(out) do { if (SUCCEEDED(IDirect3DSurface8_LockRect(rt, &lr, NULL, D3DLOCK_READONLY))) { out = ((uint32_t *)lr.pBits)[8 * lr.Pitch / 4 + 8]; IDirect3DSurface8_UnlockRect(rt); } } while (0)
      if (cv) {
        IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
        IDirect3DDevice8_BeginScene(dev); rc = cv(dev); IDirect3DDevice8_EndScene(dev); PX(c1);
        IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
        IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); PX(c2);
        IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
        IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); PX(c3);
      }
      #undef PX
      snprintf(what, sizeof what, "phomod: photo_mode_cover returned %d (1) and covered (%08lx); the next frame not covered again (%08lx, black); the one after covered (%08lx)", rc, (unsigned long)c1, (unsigned long)c2, (unsigned long)c3);
      check(cv && rc == 1 && (c1 & 0xFFFFFF) == 0x336699u && (c2 & 0xFFFFFF) == 0 && (c3 & 0xFFFFFF) == 0x336699u, what); }
    IDirect3DDevice8_SetRenderTarget(dev, old, oldz); IDirect3DSurface8_Release(rt);
  } else check(0, "phomod: a lockable render target");
  phomod_scene(dev);
  if (old) IDirect3DSurface8_Release(old); if (oldz) IDirect3DSurface8_Release(oldz); IDirect3DSurface8_Release(ts);
  return 0;
}

/* ------------------------------------------------------------------------------------------------ cfmod mode
   sdk/examples/color_filter.dll through the kit on kit/d3d8on11's d3d8.dll (cb_mode=2, cb_simulate=1, cb_strength=100):
   a frame cleared to pure red, Present (the mod's frame runs before it: copy, pass, drawn back); the back buffer
   (D3DSWAPEFFECT_COPY, lockable) read back is the deuteranopia simulation's first column, 0.367322 0.280085 -0.011820
   (Machado et al. 2009) times 255: 94, 71, 0 (within 2). */
static int cfmod_run(IDirect3DDevice8 *dev) {
  int ok = 0; char what[200]; uint32_t v = 0;
  for (int f = 0; f < 60; f++) {                              /* (the kit loads the mod on the render thread: frames) */
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFFFF0000u, 1.0f, 0);
    if (f == 0) { IDirect3DSurface8 *bb0 = NULL, *im0 = NULL; uint32_t v0 = 0;        /* the control: the clear read back before Present */
      if (SUCCEEDED(IDirect3DDevice8_GetBackBuffer(dev, 0, D3DBACKBUFFER_TYPE_MONO, &bb0)) && SUCCEEDED(IDirect3DDevice8_CreateImageSurface(dev, 64, 64, D3DFMT_X8R8G8B8, &im0)) &&
          SUCCEEDED(IDirect3DDevice8_CopyRects(dev, bb0, NULL, 0, im0, NULL))) { D3DLOCKED_RECT l0; if (SUCCEEDED(IDirect3DSurface8_LockRect(im0, &l0, NULL, D3DLOCK_READONLY))) { v0 = ((uint32_t *)l0.pBits)[32 * l0.Pitch / 4 + 32]; IDirect3DSurface8_UnlockRect(im0); } }
      printf("  (control: before Present the back buffer reads %08lx)\n", (unsigned long)v0); if (im0) IDirect3DSurface8_Release(im0); if (bb0) IDirect3DSurface8_Release(bb0); }
    IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(30);
    IDirect3DSurface8 *bb = NULL, *img = NULL;
    if (SUCCEEDED(IDirect3DDevice8_GetBackBuffer(dev, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && bb &&
        SUCCEEDED(IDirect3DDevice8_CreateImageSurface(dev, 64, 64, D3DFMT_X8R8G8B8, &img)) && SUCCEEDED(IDirect3DDevice8_CopyRects(dev, bb, NULL, 0, img, NULL))) {
      D3DLOCKED_RECT lr; if (SUCCEEDED(IDirect3DSurface8_LockRect(img, &lr, NULL, D3DLOCK_READONLY))) { v = ((uint32_t *)lr.pBits)[32 * lr.Pitch / 4 + 32]; IDirect3DSurface8_UnlockRect(img); }
    }
    if (img) IDirect3DSurface8_Release(img); if (bb) IDirect3DSurface8_Release(bb);
    int r = (v >> 16) & 0xFF, g = (v >> 8) & 0xFF, b = v & 0xFF;
    if (abs(r - 94) <= 2 && abs(g - 71) <= 2 && b <= 2) { ok = 1; break; }
  }
  (void)ok; (void)what;                                  /* (after Present d3d8on11's back buffer is not kept: the mod's cb_check line is read instead) */
  return 0;
}

/* ------------------------------------------------------------------------------------------------ uimod mode
   sdk/examples/ui_layout.dll through the kit (ui_dx=100; ui_layout.txt: "menuinventor 5 -3"). Two windows in the menu
   manager's own list (g_menuMng 0x10621838 +0: nodes {next +0, window +0x10, free +0x14}; a window's name at
   [+4] +0x46, its rectangle at +0x3A; visible while +0x70 is 0), on layer 9, which Menu_DrawLayers' loop (0..8) does
   not draw. The game's own Menu_DrawLayers runs (the mod moves the windows first), then the game's own hit test
   (NetCellFont_HitTest 0x10118C10) is asked about a point in the moved rectangle; then the game "rebuilds" one window
   and draws again: the offset applies to the new rectangle. */
typedef void (__thiscall *DrawLayersFn)(void *);
typedef uint32_t (__thiscall *HitFn)(void *, uint32_t *);
typedef uint32_t (__thiscall *SetRectFn)(void *, int, int, int, int, int, int, int);
static int uimod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && !(*(uint8_t *)ga(0x1015F6A0u) == 0xE9 && *(uint8_t *)ga(0x1011A5A0u) == 0xE9); t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x1015F6A0u) == 0xE9 && *(uint8_t *)ga(0x1011A5A0u) == 0xE9, "uimod: Menu_DrawLayers' and NetCellFont_SetRectAndUpdateNodes' entries jump (the mod's hooks)");
  /* (25 Nov) two windows as the game has them: the name at [+4]+0x46, a node list at +0x14 whose first node is the
     frame (kind 0); in the menu manager's list (+0) for the draw */
  static uint8_t w1[0x100], w2[0x100], md1[0x80], md2[0x80], n1[0x18], n2[0x18], f1[0x40], f2[0x40], l1[0x18], l2[0x18], cursor[0x400], resmng[0x10000];
  memset(w1, 0, sizeof w1); memset(w2, 0, sizeof w2); memset(f1, 0, sizeof f1); memset(f2, 0, sizeof f2); memset(l1, 0, sizeof l1); memset(l2, 0, sizeof l2);
  memcpy(md1 + 0x46, "menu    inventor", 16); memcpy(md2 + 0x46, "menu    equip   ", 16);
  *(void **)(w1 + 4) = md1; *(void **)(w2 + 4) = md2; w1[0x60] = 9; w2[0x60] = 9;
  /* (25 Nov) inventor's title as the game keeps it: record +8 = its frame, frame +0xC = the title text (0x1011B5BE) */
  static uint8_t uframe1[0x20]; static char utitle1[] = "Items"; memset(uframe1, 0, sizeof uframe1); *(void **)(uframe1 + 0xC) = utitle1;
  *(void **)(md1 + 8) = uframe1; *(void **)(md2 + 8) = 0;
  *(void **)(l1 + 0x10) = f1; *(void **)(l2 + 0x10) = f2; *(void **)(w1 + 0x14) = l1; *(void **)(w2 + 0x14) = l2;
  memset(n1, 0, sizeof n1); memset(n2, 0, sizeof n2); *(void **)n1 = n2; *(void **)(n1 + 0x10) = w1; *(void **)(n2 + 0x10) = w2;
  uint8_t *mng = (uint8_t *)ga(0x10621838u); uint8_t saved[0x60]; memcpy(saved, mng, sizeof saved);
  memset(mng, 0, sizeof saved); *(void **)mng = n1;
  memset(cursor, 0, sizeof cursor); memset(resmng, 0, sizeof resmng);
  void **pcur = (void **)ga(0x104E1D4Cu), **pres = (void **)ga(0x1047BFA8u); void *oc = *pcur, *orr = *pres;
  if (!*pcur) *pcur = cursor;
  if (!*pres) { *pres = resmng; *(IDirect3DDevice8 **)(resmng + 0xEBC) = dev; *(void **)(resmng + 0xDC8) = g_cdx; }
  SetRectFn place = (SetRectFn)(void *)ga(0x1011A5A0u); HitFn hit = (HitFn)(void *)ga(0x10118C10u); char what[260];
  /* the game places them (snap 0): inventor at 10,20 size 100,200; equip at 0,0 size 50,50 */
  place(w1, 10, 20, 100, 200, 0, 0, 0); place(w2, 0, 0, 50, 50, 0, 0, 0);
  short *t1 = (short *)(w1 + 0x8C), *h1 = (short *)(w1 + 0x3A), *t2 = (short *)(w2 + 0x8C), *fr1 = (short *)f1;
  snprintf(what, sizeof what, "uimod: the game's placement offset: inventor drawn at %d,%d size %d,%d (115,17 100,200: ui_dx 100 + its line 5,-3), equip at %d,%d (100,0)", t1[0], t1[1], t1[2], t1[3], t2[0], t2[1]);
  check(t1[0] == 115 && t1[1] == 17 && t1[2] == 100 && t1[3] == 200 && t2[0] == 100 && t2[1] == 0, what);
  snprintf(what, sizeof what, "uimod: the frame node there at once (snap 0): %d,%d; the hit rectangle with it: %d,%d..%d,%d (115,17..215,217)", fr1[0xd], fr1[0xe], h1[0], h1[1], h1[2], h1[3]);
  check(fr1[0xd] == 115 && fr1[0xe] == 17 && h1[0] == 115 && h1[1] == 17 && h1[2] == 215 && h1[3] == 217, what);
  uint32_t pin[2] = { 200, 30 }, pout[2] = { 50, 30 };
  check((hit(w1, pin) & 0xFF) == 1 && (hit(w1, pout) & 0xFF) == 0, "uimod: the game's hit test finds (200,30) in the moved window and not (50,30)");
  /* a settings change: ui_dx 100 -> 40; the next draw places the listed windows again from the game's base */
  { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[ui_layout]\nui_dx=40\nui_list=1\n", mf); fclose(mf); } }
  DrawLayersFn draw = (DrawLayersFn)(void *)ga(0x1015F6A0u);
  for (int i = 0; i < 80 && t1[0] != 55; i++) { IDirect3DDevice8_BeginScene(dev); draw(mng); IDirect3DDevice8_EndScene(dev); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(25); }
  snprintf(what, sizeof what, "uimod: ui_dx 40: placed again at %d,%d (55,17), equip at %d,%d (40,0), frame node %d,%d", t1[0], t1[1], t2[0], t2[1], fr1[0xd], fr1[0xe]);
  check(t1[0] == 55 && t1[1] == 17 && t2[0] == 40 && t2[1] == 0 && fr1[0xd] == 55, what);
  { FILE *lg = fopen("xikit.log", "r"); char l[600]; int t = 0, e = 0;
    while (lg && fgets(l, sizeof l, lg)) { if (strstr(l, "window menuinventor (\"Items\")")) t = 1; if (strstr(l, "window menuequip (\"\")")) e = 1; }
    if (lg) fclose(lg);
    check(t && e, "uimod: ui_list names inventor by the title the game keeps (\"Items\"), equip (no frame) with none"); }
  memcpy(mng, saved, sizeof saved); *pcur = oc; *pres = orr;
  { /* (15 Dec, Prishe 5.14) context_menu (context_menu.txt: Check, Wave; cm_run=0): the game's own
       TargetMenu_FillEntriesFromTable1036F390 (0x1012B2D0: handler in ECX, row class 0; regparm here) on a stand-in
       handler whose vtable is the game's 0x10333318, with no window and the game state 0x104DFD98 NULL (so the game adds
       none of its own): the mod appends its 2 entries as id 0 (count 2), gives the handler its vtable copy (+0x18 not
       the game's 0x1012BD10), and a second fill keeps the list (last count 2). The copy's +0x18 with kind 5 on entry 2
       notes "/wave", on entry 1 "/check <t>"; kind 1 goes on to the game's (with the count past the index: nothing) */
    HMODULE cm = GetModuleHandleA("context_menu.dll");
    char *last = cm ? (char *)GetProcAddress(cm, "cm_last_line") : NULL; volatile long *runs = cm ? (volatile long *)GetProcAddress(cm, "cm_runs") : NULL;
    check(cm && last && runs, "uimod: context_menu loaded with its exports");
    if (cm && last && runs) {
      typedef void (__attribute__((stdcall, regparm(3))) *FillFn)(uint32_t, uint32_t, void *, int, int);
      typedef void (__attribute__((thiscall)) *SelFn)(void *, short, short);
      static uint8_t h[0x80]; memset(h, 0, sizeof h); *(void **)h = (void *)ga(0x10333318u);
      void **gsp = (void **)ga(0x104DFD98u), *gs0 = *gsp; *gsp = NULL;
      FillFn fill = (FillFn)(void *)ga(0x1012B2D0u);
      fill(0, 0, h, 0, 0); int n1 = h[0x53]; void **vt = *(void ***)h;
      fill(0, 0, h, 0, 0); int n2 = h[0x53], prev = h[0x54];
      *gsp = gs0;
      int ids0 = *(uint16_t *)(h + 0x1C) == 0 && *(uint16_t *)(h + 0x1E) == 0;
      snprintf(what, sizeof what, "uimod: context_menu after the game's fill: count %d (2), ids 0 %d, vtable the mod's copy %d, second fill count %d last %d (2 2)",
               n1, ids0, vt != (void **)ga(0x10333318u) && vt[6] != (void *)ga(0x1012BD10u) && vt[4] != (void *)ga(0x1012B3C0u), n2, prev);
      check(n1 == 2 && ids0 && vt != (void **)ga(0x10333318u) && vt[6] != (void *)ga(0x1012BD10u) && n2 == 2 && prev == 2, what);
      long r0 = *runs; SelFn sel = (SelFn)vt[6];
      sel(h, 5, 2); int w = !strcmp(last, "/wave"); sel(h, 5, 1); int c = !strcmp(last, "/check <t>");
      h[0x52] = 0; sel(h, 1, 0);
      snprintf(what, sizeof what, "uimod: context_menu's select: entry 2 \"/wave\" %d, entry 1 \"/check <t>\" %d, %ld lines (2); kind 1 went on to the game's (+0x52 = %d, 1)", w, c, *runs - r0, h[0x52]);
      check(w && c && *runs - r0 == 2 && h[0x52] == 1, what);
    }
  }
  return 0;
}

/* ------------------------------------------------------------------------------------------------ ctmod mode
   sdk/examples/click_target.dll through the kit. (1) The hooks: FindNearestToPoint, Slot244_Unknown, and the nameplate
   pair (DrawNameIfVisible, CDx::DrawPrimitiveUP). (2) The game's own FindNearestToPoint with an empty camera (g_pCamera's
   +0x50 is 0: it returns at once): recorded, nothing picked. (3) The game's own CXiSkeletonActor::Slot244_Unknown on a
   stand-in actor (its vtable's +0x1BC position, +0x1C0 heading, +0x3C8 box are the test's) with an identity view x
   projection: the box the game computes, recorded by the mod, against the box the code's reading gives (x from the box's
   third and fourth floats, y from the first and second, negated). (4) The mod's rule on given boxes and names: a name
   wins over the game's pick; the game's pick stands otherwise; with none, the nearest centre among the boxes grown by
   ct_grow (125%); a point outside every grown box picks nothing. */
typedef int *(__cdecl *FindFn)(float *, uint32_t, uint32_t);
typedef uint32_t (__thiscall *BoxFn)(void *, float *, float *, void *);
static float pv_pos[4] = { 0.1f, 0.2f, 0.5f, 1.0f }, pv_dir[4] = { 0, 0, 0, 0 };
static float pv_tab[6] = { -0.3f, 0.4f, -0.2f, 0.25f, 0.1f, 0.2f };
static void *__attribute__((thiscall)) pv_getpos(void *self) { (void)self; return pv_pos; }
static void *__attribute__((thiscall)) pv_getdir(void *self) { (void)self; return pv_dir; }
static void *__attribute__((thiscall)) pv_gettab(void *self, int k) { (void)self; (void)k; return pv_tab; }
typedef void *(*DecideFn)(float, float, int, void **, const float *, void *, int, void **, const float *, int *);
static int ctmod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x10083750u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x10083750u) == 0xE9 && *(uint8_t *)ga(0x100CFC10u) == 0xE9, "ctmod: FindNearestToPoint's and Slot244_Unknown's entries jump (the mod's hooks)");
  check(*(uint8_t *)ga(0x100D0880u) == 0xE9 && *(uint8_t *)ga(0x1000CD00u) == 0xE9, "ctmod: DrawNameIfVisible's and CDx::DrawPrimitiveUP's entries jump (the nameplate hooks)");
  { /* (14 Dec, TODO 6.18) cursor_calm (cc_mode=2 in xikit_mods.ini, written before the kit started): the game's
       SetCursorPos import slot (found by name) now answers without moving the pointer; cc_mode=0 puts the slot back */
    HMODULE cc = GetModuleHandleA("cursor_calm.dll");
    void ***slotp = cc ? (void ***)GetProcAddress(cc, "cc_slot") : NULL; void **origp = cc ? (void **)GetProcAddress(cc, "cc_original") : NULL;
    volatile LONG *sw = cc ? (volatile LONG *)GetProcAddress(cc, "cc_swallowed") : NULL;
    void *(*rep)(void) = cc ? (void *(*)(void))(void *)GetProcAddress(cc, "cc_replacement") : NULL;
    check(cc && slotp && *slotp && origp && sw && rep, "ctmod: cursor_calm loaded and found the game's SetCursorPos import slot");
    if (cc && slotp && *slotp && rep) {
      void **slot = *slotp;
      if (g_stamp == 0x6A995428u) check((uintptr_t)slot == ga(0x10329374u), "ctmod: cursor_calm's slot is the tree's g_SetCursorPos_10329374 (the analysed build)");
      typedef BOOL (WINAPI *ScpFn)(int, int);
      long n0 = *sw; BOOL r = *slot == rep() ? ((ScpFn)*slot)(5, 7) : FALSE;
      check(*slot == rep() && r == TRUE && *sw == n0 + 1, "ctmod: cc_mode=2: the game's SetCursorPos import answers TRUE through cursor_calm, the pointer not moved");
      Sleep(20); WritePrivateProfileStringA("cursor_calm", "cc_mode", "0", ".\\xikit_mods.ini");
      for (int f = 0; f < 70; f++) { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); }   /* (the real device: the kit's frames, its settings watch) */
      check(*slot == *origp, "ctmod: cc_mode=0: the game's own SetCursorPos slot back");
      /* (15 Dec, cc_mode=1) the two readers through the game's own entries: a key pressed this frame (bit 0x02 at
         0x104E1C40 + DIK) seen at Input_DispatchButtons (self +0xA30 = 0: the game's body loops over no button) lets the
         game's call through; a mouse move of (3,4) through Cursor_HandleMouseMove (self a zeroed stand-in cursor)
         swallows it again */
      volatile LONG *ml = (volatile LONG *)GetProcAddress(cc, "cc_mouse_last"), *ps = (volatile LONG *)GetProcAddress(cc, "cc_passed");
      check(ml && ps && *(uint8_t *)ga(0x100088F0u) == 0xE9 && *(uint8_t *)ga(0x101245D0u) == 0xE9, "ctmod: cursor_calm hooked Input_DispatchButtons and Cursor_HandleMouseMove");
      Sleep(20); WritePrivateProfileStringA("cursor_calm", "cc_mode", "1", ".\\xikit_mods.ini");
      for (int f = 0; f < 70 && *slot != rep(); f++) { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); }
      check(*slot == rep(), "ctmod: cc_mode=1: the slot is cursor_calm's again");
      if (ml && ps && *slot == rep()) {
        typedef BOOL (WINAPI *ScpFn)(int, int);
        typedef void (__attribute__((thiscall)) *DispFn)(void *);
        typedef void (__attribute__((thiscall)) *MoveFn)(void *, int *, uint32_t, uint32_t);
        static uint8_t inp[0xA40], cur[0x100]; memset(inp, 0, sizeof inp); memset(cur, 0, sizeof cur);
        uint8_t *keys = (uint8_t *)ga(0x104E1C40u); uint8_t k0 = keys[0x1E];
        long s0 = *sw, p0 = *ps;
        ((ScpFn)*slot)(5, 7);
        check(*ml == 1 && *sw == s0 + 1 && *ps == p0, "ctmod: cc_mode=1 before any key: swallowed (the mouse taken as in use)");
        keys[0x1E] |= 0x02; ((DispFn)(void *)ga(0x100088F0u))(inp); keys[0x1E] = k0;
        s0 = *sw; ((ScpFn)*slot)(5, 7);
        check(*ml == 0 && *sw == s0 && *ps == p0 + 1, "ctmod: cc_mode=1 after a key pressed this frame: the game's SetCursorPos passed on");
        int delta[2] = { 3, 4 }; ((MoveFn)(void *)ga(0x101245D0u))(cur, delta, 0, 0);
        s0 = *sw; ((ScpFn)*slot)(5, 7);
        check(*ml == 1 && *sw == s0 + 1, "ctmod: cc_mode=1 after a mouse move: swallowed again");
      }
      WritePrivateProfileStringA("cursor_calm", "cc_mode", "0", ".\\xikit_mods.ini");
      for (int f = 0; f < 70 && *slot != *origp; f++) { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); }
    }
  }
  { /* (15 Dec, Prishe 4.21) gear_tint: its four hooks in (AddPartAndMarkSlot, AddPartFromResource, the model base's
       destructor, the part's draw 0x1002A000); its table: a part noted with slot (word >> 12) & 0xF, every part of a
       base forgotten when the base goes, others kept; the colour multiplied per channel, alpha kept. The game's draw
       with a real part is not run here */
    HMODULE gt = GetModuleHandleA("gear_tint.dll");
    typedef void (__cdecl *AddFn)(void *, int, void *, void *); typedef int (__cdecl *PFn)(void *); typedef uint32_t (__cdecl *MixFn)(uint32_t, uint32_t);
    AddFn add = gt ? (AddFn)(void *)GetProcAddress(gt, "gt_test_add") : NULL; PFn slot = gt ? (PFn)(void *)GetProcAddress(gt, "gt_test_slot") : NULL;
    PFn drop = gt ? (PFn)(void *)GetProcAddress(gt, "gt_test_drop") : NULL; MixFn mix = gt ? (MixFn)(void *)GetProcAddress(gt, "gt_mix") : NULL;
    check(gt && add && slot && drop && mix, "ctmod: gear_tint loaded with its test exports");
    check(*(uint8_t *)ga(0x100D0B50u) == 0xE9 && *(uint8_t *)ga(0x10029F70u) == 0xE9 && *(uint8_t *)ga(0x10029DD0u) == 0xE9 && *(uint8_t *)ga(0x1002A000u) == 0xE9,
          "ctmod: gear_tint's four entries jump (AddPartAndMarkSlot, AddPartFromResource, CYyModelBase::Destructor, PrepareRenderStateV2Entry)");
    if (add && slot && drop && mix) {
      static char actor[4], base1[4], base2[4], p1[4], p2[4], p3[4];
      add(actor, 0x3123, base1, p1); add(actor, 0x6456, base2, p2); add(actor, 0x0001, base1, p3);
      int a1 = slot(p1), a2 = slot(p2), a3 = slot(p3), n = drop(base1), b1 = slot(p1), b2 = slot(p2), b3 = slot(p3);
      char what[200]; snprintf(what, sizeof what, "ctmod: gear_tint's table: slots %d %d %d (3 6 0); base 1 dropped %d parts (2); then %d %d %d (-1 6 -1)", a1, a2, a3, n, b1, b2, b3);
      check(a1 == 3 && a2 == 6 && a3 == 0 && n == 2 && b1 == -1 && b2 == 6 && b3 == -1, what);
      drop(base2);
      uint32_t m1 = mix(0x80808080u, 0xFF8000u), m2 = mix(0x40FFFFFFu, 0xFFFFFFu);
      snprintf(what, sizeof what, "ctmod: gear_tint's colour: %08X (80804000), %08X (40FFFFFF: 0xFFFFFF leaves it)", m1, m2);
      check(m1 == 0x80804000u && m2 == 0x40FFFFFFu, what);
    }
  }
  { /* (14 Dec, Prishe 5.8) nameplates: nameplates.txt (written before the kit started) read; a rule's text and colour
       (RGB replaced, the game's alpha kept), "-" keeps the colour, a line with a bad colour left out, the text cut at 35 */
    HMODULE np = GetModuleHandleA("nameplates.dll");
    typedef int (__cdecl *NpFn)(const char *, const char *, uint32_t, char *, int, uint32_t *);
    NpFn t = np ? (NpFn)(void *)GetProcAddress(np, "np_test_apply") : NULL;
    check(np && t, "ctmod: nameplates loaded, its test export");
    if (t) {
      char o[64]; uint32_t c = 0;
      int a = t("Ayame", "Ayame", 0x60808080u, o, sizeof o, &c);
      check(a == 1 && !strcmp(o, "the guard") && c == 0x60FF2010u, "ctmod: nameplates: Ayame's words and colour (RGB FF2010, the game's alpha 0x60 kept)");
      a = t("Bob", "Bob", 0x80808080u, o, sizeof o, &c);
      check(a == 1 && !strcmp(o, "Bob") && c == 0x80808080u, "ctmod: nameplates: \"-\" and no words keep the game's");
      a = t("Cid", "Cid", 0x80808080u, o, sizeof o, &c);
      check(a == 0 && !strcmp(o, "Cid"), "ctmod: nameplates: a line with an empty colour is not read (no rule for Cid)");
      a = t("Zed", "Zed", 0x80808080u, o, sizeof o, &c);
      check(a == 1 && strlen(o) == 35 && c == 0x8080FF80u, "ctmod: nameplates: words cut at 35 bytes (the draw reads 36)");
      a = t("Nobody", "Nobody", 0x80808080u, o, sizeof o, &c);
      check(a == 0 && !strcmp(o, "Nobody"), "ctmod: nameplates: a name with no rule unchanged");
    }
  }
  HMODULE m = GetModuleHandleA("click_target.dll"); char what[300];
  int (*last)(float *, float *, int *, void **, void **) = (int (*)(float *, float *, int *, void **, void **))(void *)GetProcAddress(m, "ct_test_last");
  int (*tbox)(int, float *) = (int (*)(int, float *))(void *)GetProcAddress(m, "ct_test_box");
  void (*inpick)(int) = (void (*)(int))(void *)GetProcAddress(m, "ct_test_inpick");
  DecideFn decide = (DecideFn)(void *)GetProcAddress(m, "ct_test_decide");
  check(m && last && tbox && inpick && decide, "ctmod: the mod's test exports");
  if (!(m && last && tbox && inpick && decide)) return 0;
  float pt[4] = { 0.25f, -0.5f, 0, 0 };
  static uint8_t nocam[0x100]; memset(nocam, 0, sizeof nocam);
  void **pcam = (void **)ga(0x104568FCu), *ocam = *pcam; *pcam = nocam;
  int *won = ((FindFn)(void *)ga(0x10083750u))(pt, 0x11u, 0x22u);
  *pcam = ocam;
  float px = 0, py = 0; int n = -1; void *g = (void *)1, *w = (void *)1; int seq = last(&px, &py, &n, &g, &w);
  snprintf(what, sizeof what, "ctmod: the game's FindNearestToPoint (empty camera) returned %p; the mod recorded pick %d at %.2f,%.2f, %d boxes, result %p", (void *)won, seq, px, py, n, w);
  check(won == NULL && seq == 1 && px == 0.25f && py == -0.5f && n == 0 && w == NULL, what);
  static void *vt[0x400 / 4]; static uint8_t actor[0x800]; memset(actor, 0, sizeof actor);
  vt[0x1BC / 4] = (void *)pv_getpos; vt[0x1C0 / 4] = (void *)pv_getdir; vt[0x3C8 / 4] = (void *)pv_gettab; *(void ***)actor = vt;
  float ident[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 }, mn[4] = { 0 }, mx[4] = { 0 };
  inpick(1);
  uint32_t r = ((BoxFn)(void *)ga(0x100CFC10u))(actor, mn, mx, ident);
  inpick(0);
  float b[5] = { 0 }; int ok = tbox(0, b); last(&px, &py, &n, &g, &w);
  printf("  (the game's box: min %.4f %.4f %.4f %.4f  max %.4f %.4f %.4f %.4f, returned %u)\n", mn[0], mn[1], mn[2], mn[3], mx[0], mx[1], mx[2], mx[3], (unsigned)(r & 0xFF));
  snprintf(what, sizeof what, "ctmod: the mod recorded the game's box (%d box, ok %d): %.4f,%.4f..%.4f,%.4f w %.4f = the game's output", n, ok, b[0], b[1], b[2], b[3], b[4]);
  check(n == 1 && ok == 1 && b[0] == mn[0] && b[1] == mn[1] && b[2] == mx[0] && b[3] == mx[1] && b[4] == mn[3], what);
  float ex0 = 0.1f - 0.2f, ex1 = 0.1f + 0.25f, ey0 = -(0.2f + 0.4f), ey1 = -(0.2f - 0.3f);
  snprintf(what, sizeof what, "ctmod: the game's box is the file's box moved and y negated: x %.4f..%.4f (%.4f..%.4f), y %.4f..%.4f (%.4f..%.4f)", mn[0], mx[0], ex0, ex1, mn[1], mx[1], ey0, ey1);
  check(fabsf(mn[0] - ex0) < 1e-4f && fabsf(mx[0] - ex1) < 1e-4f && fabsf(mn[1] - ey0) < 1e-4f && fabsf(mx[1] - ey1) < 1e-4f, what);
  { /* the box crossing the camera's plane (click_target's box_crosses_near): the same actor under a matrix that puts the
       box's depth in w (w = z, z kept: x, y, z of a corner over w), the actor moved to z -0.15 so its corners' z are
       -0.05 .. 0.05: the game's box divides by w <= 0 for half of them; the mod marks the box crossing (not used). The
       first box (identity, z 0.6 .. 0.7, w 1) is not crossing. */
    int (*tnear)(int) = (int (*)(int))(void *)GetProcAddress(m, "ct_test_near");
    int n0 = tnear ? tnear(0) : -2;
    float persp[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,1, 0,0,0,0 }, z0 = pv_pos[2]; pv_pos[2] = -0.15f;
    inpick(1); ((BoxFn)(void *)ga(0x100CFC10u))(actor, mn, mx, persp); inpick(0); pv_pos[2] = z0;
    int n1 = tnear ? tnear(0) : -2;
    snprintf(what, sizeof what, "ctmod: a box in front of the camera: crossing %d (0); a box whose corners have w -0.05..0.05: crossing %d (1); the game's box for it x %.1f..%.1f", n0, n1, mn[0], mx[0]);
    check(n0 == 0 && n1 == 1, what); }
  /* the rule: A's box 0,0..0.2,0.2 (centre 0.1,0.1; grown 125%: -0.025..0.225), B's 0.3,0..0.5,0.2 (centre 0.4,0.1) */
  void *A = (void *)0xA0, *B = (void *)0xB0, *C = (void *)0xC0; void *acts[2] = { A, B };
  float boxes[8] = { 0, 0, 0.2f, 0.2f, 0.3f, 0, 0.5f, 0.2f };
  void *nacts[2] = { B, C }; float names[8] = { 0.3f, -0.3f, 0.5f, -0.25f, 0.6f, -0.3f, 0.8f, -0.25f };
  int how = -1; void *res;
  res = decide(0.21f, 0.1f, 2, acts, boxes, NULL, 0, NULL, NULL, &how);
  snprintf(what, sizeof what, "ctmod: the game picked nothing; 0.21,0.1 is outside A's box but inside it grown 125%%: %p (A), how %d (2)", res, how); check(res == A && how == 2, what);
  res = decide(0.26f, 0.1f, 2, acts, boxes, NULL, 0, NULL, NULL, &how);
  snprintf(what, sizeof what, "ctmod: 0.26,0.1 is in both grown boxes' reach? A's ends at 0.225, B's starts at 0.275: %p (nothing), how %d (3)", res, how); check(res == NULL && how == 3, what);
  res = decide(0.29f, 0.1f, 2, acts, boxes, NULL, 0, NULL, NULL, &how);
  snprintf(what, sizeof what, "ctmod: 0.29,0.1: B's grown box: %p (B), how %d (2)", res, how); check(res == B && how == 2, what);
  res = decide(0.1f, 0.1f, 2, acts, boxes, B, 0, NULL, NULL, &how);
  snprintf(what, sizeof what, "ctmod: the game's own pick stands: %p (B), how %d (0)", res, how); check(res == B && how == 0, what);
  res = decide(0.4f, -0.27f, 2, acts, boxes, A, 2, nacts, names, &how);
  snprintf(what, sizeof what, "ctmod: a click on B's nameplate wins over the game's pick of A: %p (B), how %d (1)", res, how); check(res == B && how == 1, what);
  res = decide(0.7f, -0.27f, 2, acts, boxes, NULL, 2, nacts, names, &how);
  snprintf(what, sizeof what, "ctmod: C's nameplate, C not among the actors the game's filter let through: %p (nothing), how %d (3)", res, how); check(res == NULL && how == 3, what);
  check(*(uint8_t *)ga(0x101585F0u) == 0xE9 && *(uint8_t *)ga(0x10158DB0u) == 0xE9, "ctmod: Target_RunActiveCommand's and Target_ApplyAction's entries jump (the click hooks)");
  int (*wd)(void *, int, int, int) = (int (*)(void *, int, int, int))(void *)GetProcAddress(m, "ct_test_would_deselect");
  static uint8_t tm[0x200]; memset(tm, 0, sizeof tm);
  if (wd) {
    int a1 = wd(tm, 1, 1, 1), a2 = wd(tm, 1, 0, 1), a3 = wd(tm, 1, 1, 0), a4 = wd(tm, 0, 1, 1);
    *(uint32_t *)(tm + 0xC4) = 0x1000; int a5 = wd(tm, 1, 1, 1); *(uint32_t *)(tm + 0xC4) = 0;
    snprintf(what, sizeof what, "ctmod: deselect only for a click (inside Target_RunActiveCommand) that picked nobody with a target selected and no command waiting: %d (1), no target %d, picked someone %d, not a click %d, a command waiting %d (0s)", a1, a2, a3, a4, a5);
    check(a1 == 1 && !a2 && !a3 && !a4 && !a5, what);
  } else check(0, "ctmod: ct_test_would_deselect");
  for (int f = 0; f < 5; f++) {          /* the mod's frame (ct_show=1 in this test) draws the recorded pick */
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20);
  }
  check(1, "ctmod: five frames drawn with ct_show=1");
  return 0;
}

/* ------------------------------------------------------------------------------------------------ igmod mode
   sdk/examples/imgui_panel.dll (Dear ImGui through sdk/xiimgui) on Wine's Direct3D 8: its window drawn inside the game's
   own Menu_DrawLayers; a press over the window kept from the game (the cursor object's +0x58 untouched), a press
   elsewhere reaching the game's Cursor_EnterMode1; nothing drawn while the interface is hidden; pixels of the window in
   the back buffer when it can be read. */
typedef void (__thiscall *IgCurFn)(void *);
/* (19 Dec, kit API 8; Prishe 4.41/4.42) a stand-in for the game's keyboard device ([g_pAppInputState 0x10455C20] + 0x88,
   docs/INPUT.md 8): GetDeviceState (slot 9) answers every key down (0x80), GetDeviceData (slot 10) three buffered
   presses, W A S (DIK 0x11 0x1E 0x1F), 20-byte DIDEVICEOBJECTDATA as on 32-bit Windows */
static void *g_kbf_vt[32]; static uint8_t g_kbf_st[0x100]; static void *g_kbf_dev[1]; static void *g_kbf_old;
static long __stdcall kbf_state(void *d, unsigned long cb, void *data) { (void)d; memset(data, 0x80, cb < 256 ? cb : 256); return 0; }
static long __stdcall kbf_data(void *d, unsigned long cb, void *r, unsigned long *n, unsigned long fl) {
  (void)d; (void)fl; static const uint32_t k[3] = { 0x11, 0x1E, 0x1F }; unsigned long m = *n < 3 ? *n : 3;
  for (unsigned long i = 0; i < m; i++) { memset((uint8_t *)r + i * cb, 0, cb); *(uint32_t *)((uint8_t *)r + i * cb) = k[i]; }
  *n = m; return 0;
}
static long __stdcall kbf_other(void *d) { (void)d; return 0; }
static void kbf_install(void) {
  for (int i = 0; i < 32; i++) g_kbf_vt[i] = (void *)kbf_other;
  g_kbf_vt[9] = (void *)kbf_state; g_kbf_vt[10] = (void *)kbf_data; g_kbf_dev[0] = g_kbf_vt;
  memset(g_kbf_st, 0, sizeof g_kbf_st); *(void **)(g_kbf_st + 0x88) = g_kbf_dev;
  void **p = (void **)ga(0x10455C20u); g_kbf_old = *p; *p = g_kbf_st;
}
static void kbf_remove(void) { *(void **)ga(0x10455C20u) = g_kbf_old; }
static int kbf_down(int dik) {          /* through the device's table as the game's poll calls it */
  typedef long (__stdcall *St)(void *, unsigned long, void *); uint8_t b[256];
  ((St)(*(void ***)g_kbf_dev)[9])(g_kbf_dev, 256, b); return b[dik] != 0;
}
static int kbf_events(int dik) {        /* presses of dik among the device's buffered events */
  typedef long (__stdcall *Dt)(void *, unsigned long, void *, unsigned long *, unsigned long); uint8_t b[3 * 20]; unsigned long n = 3, c = 0;
  ((Dt)(*(void ***)g_kbf_dev)[10])(g_kbf_dev, 20, b, &n, 0);
  for (unsigned long i = 0; i < n; i++) c += *(uint32_t *)(b + i * 20) == (uint32_t)dik;
  return (int)c;
}
static int kbf_own_table(void) { return *(void ***)g_kbf_dev == g_kbf_vt; }

static int igmod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x1015F6A0u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x1015F6A0u) == 0xE9 && *(uint8_t *)ga(0x10158D90u) == 0xE9 && *(uint8_t *)ga(0x10124930u) == 0xE9 && *(uint8_t *)ga(0x101249E0u) == 0xE9,
        "igmod: Menu_DrawLayers, Target_PickNearestToPoint and the two left-button entries jump (xiimgui's hooks)");
  HMODULE m = GetModuleHandleA("imgui_panel.dll"); char what[300];
  long (*frames)(void) = (long (*)(void))(void *)GetProcAddress(m, "ip_test_frames");
  int (*hadm)(void) = (int (*)(void))(void *)GetProcAddress(m, "ip_test_had_mouse");
  void (*clicks)(long *, long *) = (void (*)(long *, long *))(void *)GetProcAddress(m, "ip_test_clicks");
  check(m && frames && hadm && clicks, "igmod: the mod's test exports");
  if (!(m && frames && hadm && clicks)) return 0;
  long kept = 0, passed = 0;
  void (*ffocus)(int) = (void (*)(int))(void *)GetProcAddress(m, "ip_test_force_focus"); if (ffocus) ffocus(1);   /* (no game window here) */
  uint8_t *mng = (uint8_t *)ga(0x10621838u); uint8_t saved[0xC0]; memcpy(saved, mng, sizeof saved); memset(mng, 0, sizeof saved);
  short *sr = (short *)ga(0x106218B4u); sr[0] = 0; sr[1] = 0; sr[2] = 640; sr[3] = 480;
  static uint8_t cursor[0x400]; memset(cursor, 0, sizeof cursor);
  void **pcur = (void **)ga(0x104E1D4Cu), *oc = *pcur; *pcur = cursor;
  static uint8_t resmng[0x10000]; memset(resmng, 0, sizeof resmng);
  void **pres = (void **)ga(0x1047BFA8u), *orr = *pres; if (!*pres) { *pres = resmng; *(IDirect3DDevice8 **)(resmng + 0xEBC) = dev; *(void **)(resmng + 0xDC8) = g_cdx; }
  if (!*(void **)(g_cdx + 0xC)) *(IDirect3DDevice8 **)(g_cdx + 0xC) = dev;
  DrawLayersFn draw = (DrawLayersFn)(void *)ga(0x1015F6A0u);
  #define IG_FRAME() do { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_BeginScene(dev); draw(mng); IDirect3DDevice8_EndScene(dev); } while (0)
  *(int *)(cursor + 4) = 100; *(int *)(cursor + 8) = 60;              /* inside the window (40,40, 320 wide) */
  long f0 = frames();
  for (int f = 0; f < 10; f++) IG_FRAME();
  snprintf(what, sizeof what, "igmod: 10 frames drawn through Menu_DrawLayers: %ld (10)", frames() - f0); check(frames() - f0 == 10, what);
  snprintf(what, sizeof what, "igmod: the cursor over the window: ImGui wants the mouse (%d)", hadm()); check(hadm() == 1, what);
  { IDirect3DSurface8 *bb = NULL; D3DLOCKED_RECT lr; int lit = -1;
    if (SUCCEEDED(IDirect3DDevice8_GetBackBuffer(dev, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && bb) {
      if (SUCCEEDED(IDirect3DSurface8_LockRect(bb, &lr, NULL, D3DLOCK_READONLY))) {
        uint32_t px = *(uint32_t *)((uint8_t *)lr.pBits + 100 * lr.Pitch + 100 * 4); lit = (px & 0xFFFFFF) != 0;
        IDirect3DSurface8_UnlockRect(bb);
      }
      IDirect3DSurface8_Release(bb);
    }
    if (lit < 0) printf("note: igmod: the back buffer cannot be read here (not lockable): pixels not checked\n");
    else check(lit == 1, "igmod: a pixel inside the window (100,100) is not the cleared black"); }
  *(uint32_t *)(cursor + 0x58) = 0x12340000;
  ((IgCurFn)(void *)ga(0x10124930u))(cursor); IG_FRAME(); ((IgCurFn)(void *)ga(0x101249E0u))(cursor); IG_FRAME();
  clicks(&kept, &passed);
  snprintf(what, sizeof what, "igmod: a press over the window kept from the game: kept %ld (1), passed %ld (0)", kept, passed);
  check(kept == 1 && passed == 0, what);
  /* (18 Dec, Prishe 4.43) the right button (Cursor_EnterMode2/ToggleFlag2) and the wheel (0x1025E210, the camera's
     accumulator [0x1067A298]) over the window: kept from the game */
  void (*kother)(long *, long *) = (void (*)(long *, long *))(void *)GetProcAddress(m, "ip_test_kept_other");
  int *wheel_acc = (int *)ga(0x1067A298u); int acc0 = *wheel_acc; long kr = -1, kw = -1;
  typedef void (__cdecl *IgWheelFn)(int);
  ((IgCurFn)(void *)ga(0x10124A00u))(cursor); IG_FRAME(); ((IgCurFn)(void *)ga(0x10124AB0u))(cursor); ((IgWheelFn)(void *)ga(0x1025E210u))(3); IG_FRAME();
  if (kother) kother(&kr, &kw);
  snprintf(what, sizeof what, "igmod: over the window a right press kept (%ld, 1), a wheel step kept (%ld, 1), the accumulator unchanged (%d, %d)", kr, kw, *wheel_acc, acc0);
  check(kother && kr == 1 && kw == 1 && *wheel_acc == acc0, what);
  *(int *)(cursor + 4) = 600; *(int *)(cursor + 8) = 450; IG_FRAME(); IG_FRAME();
  snprintf(what, sizeof what, "igmod: the cursor away from the window: ImGui does not want the mouse (%d)", hadm()); check(hadm() == 0, what);
  ((IgCurFn)(void *)ga(0x10124930u))(cursor); ((IgCurFn)(void *)ga(0x101249E0u))(cursor);
  clicks(&kept, &passed);
  snprintf(what, sizeof what, "igmod: a press away from the window passed on to the game's Cursor_EnterMode1: kept %ld (1), passed %ld (1)", kept, passed);
  check(kept == 1 && passed == 1, what);
  { int a0 = *wheel_acc; ((IgWheelFn)(void *)ga(0x1025E210u))(3); int a1 = *wheel_acc; *wheel_acc = a0;
    snprintf(what, sizeof what, "igmod: a wheel step away from the window reaches the game (the accumulator +%d, 6)", a1 - a0); check(a1 - a0 == 6, what); }
  mng[0xB4] = 1; long f1 = frames(); IG_FRAME(); IG_FRAME();
  snprintf(what, sizeof what, "igmod: the interface hidden (+0xB4 = 1): no frame drawn (%ld)", frames() - f1); check(frames() == f1, what);
  mng[0xB4] = 0;
  /* (19 Dec, Prishe 4.41) a text field with the keyboard: every key kept from the game (the device's answers), through
     the kit (API 8); given back when it lets go */
  { void (*ftext)(int) = (void (*)(int))(void *)GetProcAddress(m, "ip_test_force_text");
    long (*tframes)(void) = (long (*)(void))(void *)GetProcAddress(m, "ip_test_typing_frames");
    check(ftext && tframes, "igmod: the mod's text-field test exports");
    if (ftext && tframes) {
      kbf_install(); IG_FRAME();
      check(kbf_down(0x11) && kbf_own_table(), "igmod: no text field: W reads down, the device keeps its own table");
      ftext(1); IG_FRAME();
      snprintf(what, sizeof what, "igmod: a text field has the keyboard: W, A and Enter read up (%d %d %d), no buffered press of W (%d), frames %ld",
               kbf_down(0x11), kbf_down(0x1E), kbf_down(0x1C), kbf_events(0x11), tframes());
      check(!kbf_down(0x11) && !kbf_down(0x1E) && !kbf_down(0x1C) && kbf_events(0x11) == 0 && tframes() >= 1 && !kbf_own_table(), what);
      { FILE *lg = fopen("xikit.log", "r"); char l[600]; int said = 0; if (lg) { while (fgets(l, sizeof l, lg)) said |= strstr(l, "take_keys:") != NULL; fclose(lg); }
        check(!said, "igmod: the kit logged no take_keys refusal"); }
      ftext(0); IG_FRAME();
      check(kbf_down(0x11) && kbf_events(0x11) == 1 && kbf_own_table(), "igmod: the field let go: W reads down again, its press buffered, the device's own table back");
      ftext(1); IG_FRAME(); mng[0xB4] = 1; IG_FRAME(); mng[0xB4] = 0;
      check(kbf_down(0x11), "igmod: the interface hidden while a field had the keyboard: the keys given back");
      ftext(0); IG_FRAME();
      kbf_remove();
    } }
  memcpy(mng, saved, sizeof saved); *pcur = oc; *pres = orr;
  return 0;
}

/* ------------------------------------------------------------------------------------------------ xtmod mode
   kit/sessions/experimental_tests' in-game test (xitest.dll, xitest_b.dll) on Wine's Direct3D 8: it starts, draws
   through the game's own Menu_DrawLayers, and writes xitest_results.txt with the kit's checks passed (K1, K2, K4).
   The other checks need the game itself (a window, a cursor, a target): they are the owner's run. */
static int xtmod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x1015F6A0u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(GetModuleHandleA("xitest.dll") && GetModuleHandleA("xitest_b.dll"), "xtmod: xitest.dll and xitest_b.dll loaded");
  uint8_t *mng = (uint8_t *)ga(0x10621838u); uint8_t saved[0xC0]; memcpy(saved, mng, sizeof saved); memset(mng, 0, sizeof saved);
  short *sr = (short *)ga(0x106218B4u); sr[0] = 0; sr[1] = 0; sr[2] = 640; sr[3] = 480;
  static uint8_t cursor[0x400]; memset(cursor, 0, sizeof cursor);       /* (the game's Menu_DrawLayers reads the cursor object) */
  void **pcur = (void **)ga(0x104E1D4Cu), *oc = *pcur; *pcur = cursor;
  static uint8_t resmng[0x10000]; memset(resmng, 0, sizeof resmng);
  void **pres = (void **)ga(0x1047BFA8u), *orr = *pres; if (!*pres) { *pres = resmng; *(IDirect3DDevice8 **)(resmng + 0xEBC) = dev; *(void **)(resmng + 0xDC8) = g_cdx; }
  if (!*(void **)(g_cdx + 0xC)) *(IDirect3DDevice8 **)(g_cdx + 0xC) = dev;
  DrawLayersFn draw = (DrawLayersFn)(void *)ga(0x1015F6A0u);
  for (int f = 0; f < 200; f++) { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_BeginScene(dev); draw(mng); IDirect3DDevice8_EndScene(dev); if (f % 50 == 0) printf("note: xtmod: frame %d\n", f); }
  FILE *f = fopen("xitest_results.txt", "r"); static char t[1 << 16]; size_t n = f ? fread(t, 1, sizeof t - 1, f) : 0; t[n] = 0; if (f) fclose(f);
  check(n > 0, "xtmod: xitest_results.txt written (at frame 160)");
  check(strstr(t, "PASS K1") != NULL, "xtmod: K1 PASS (kit API 5)");
  check(strstr(t, "PASS K2") != NULL, "xtmod: K2 PASS (xitest's and xitest_b's hooks of Menu_DrawLayers both ran, as often)");
  check(strstr(t, "PASS K4") != NULL, "xtmod: K4 PASS (BeginScene through the device hook)");
  check(strstr(t, "PASS G1") != NULL, "xtmod: G1 PASS (xiimgui drew its window)");
  for (char *l = t; *l; ) { char *e = strchr(l, '\n'); if (!e) break; if (!strncmp(l, "FAIL", 4) || !strncmp(l, "WAIT", 4)) printf("note: xtmod: %.*s\n", (int)(e - l), l); l = e + 1; }
  memcpy(mng, saved, sizeof saved); *pres = orr; *pcur = oc;
  return 0;
}

/* ------------------------------------------------------------------------------------------------ hbmod mode
   sdk/examples/hotbar.dll through the kit (hb_dry=1: a slot's line is logged and kept, not run). hotbar.txt: bar 1 of 3
   slots at 100,100; bar 2 of 4 slots down at 10,10; XIVhotbar2's folder "xiv" (written here: General.lua's Root,
   war.lua's Base and Sword, the priv_res tables; icons copied from WGINC/XIVhotbar2 by test_xikit.py); job war, set
   Sword. The interface's size 1280x960 (two pixels a unit). Checks: the hooks (Menu_DrawLayers,
   Target_PickNearestToPoint, Cursor_EnterMode1, Cursor_ToggleFlag1); the layout; XIVhotbar2's rows resolved (a
   spell's line, cost and icon; a weapon skill only from the Sword set; a macro's lines); keys F9 and Ctrl+1 inside
   the game's own Menu_DrawLayers, none while the chat line takes characters; a left press over a slot handled by the
   mod and kept from the game (the cursor object's +0x58, which the game's Cursor_EnterMode1 sets, untouched), its
   release too; a macro's second line 200 ms after its first; the Field/Battle tag; an "hb env" slot; the bars not
   hit while the interface is hidden (menu manager +0xB4 = 1); icons made into textures (WIC). */
typedef uint32_t (__thiscall *PickFn)(void *);
typedef void (__thiscall *CurFn)(void *);
/* hbmod plays another tool that hooked Command_RunLine before the kit (as Windower's Hook.dll does in the owner's game,
   24 Nov): a jmp rel32 at its entry to this stub, written before the kit loads. The kit puts the mod's hook in front
   of it, so a line the mod does not take reaches the stub (it answers 7 and runs no game code). */
static volatile long g_fake_tool_calls;
static char g_fake_tool_line[200]; static uint32_t g_fake_tool_mode;   /* (9 Dec) the last line and mode that reached it */
static int __cdecl fake_tool_runline(char *line, uint32_t mode) { g_fake_tool_calls++; lstrcpynA(g_fake_tool_line, line ? line : "", sizeof g_fake_tool_line); g_fake_tool_mode = mode; return 7; }
/* (25 Nov) the forms another tool's hook can take at an entry (prishe_probe's jump_of): XT_TOOL_FORM = e9 (jmp rel32,
   the instruction's sixth byte left as it was), e990 (jmp rel32 and a nop over the rest of the 6-byte instruction),
   ff25 (jmp [slot]), pushret (push imm32; ret), bad (e990 with a byte after the first instruction changed: refused) */
static void *g_tool_slot;
static void fake_tool_form(const char *form) {
  uint8_t *e = (uint8_t *)ga(0x10080DC0u); DWORD o; VirtualProtect(e, 16, PAGE_EXECUTE_READWRITE, &o);
  void *to = (void *)fake_tool_runline; int32_t d = (int32_t)((uintptr_t)to - ((uintptr_t)e + 5));
  if (!strcmp(form, "ff25")) { g_tool_slot = to; void **sl = &g_tool_slot; e[0] = 0xFF; e[1] = 0x25; memcpy(e + 2, &sl, 4); }
  else if (!strcmp(form, "dyn")) {                /* (28 Nov) a jump into code no module holds: a thunk in allocated memory
                                                     that jumps on to the tool's function (Windower's hook at ChatLog_AddMessage) */
    uint8_t *th = (uint8_t *)VirtualAlloc(NULL, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    int32_t d2 = (int32_t)((uintptr_t)to - ((uintptr_t)th + 5)); th[0] = 0xE9; memcpy(th + 1, &d2, 4);
    FlushInstructionCache(GetCurrentProcess(), th, 5);
    d = (int32_t)((uintptr_t)th - ((uintptr_t)e + 5)); e[0] = 0xE9; memcpy(e + 1, &d, 4); e[5] = 0xCC; }
  else if (!strcmp(form, "pushret")) { uint32_t a = (uint32_t)(uintptr_t)to; e[0] = 0x68; memcpy(e + 1, &a, 4); e[5] = 0xC3; }
  else { e[0] = 0xE9; memcpy(e + 1, &d, 4); if (strcmp(form, "e9")) e[5] = 0x90; if (!strcmp(form, "bad")) e[10] ^= 0x55; }
  VirtualProtect(e, 16, o, &o); FlushInstructionCache(GetCurrentProcess(), e, 16);
}
static void fake_tool_hook(void) {
  uint8_t *e = (uint8_t *)ga(0x10080DC0u); DWORD o; VirtualProtect(e, 5, PAGE_EXECUTE_READWRITE, &o);
  int32_t d = (int32_t)((uintptr_t)fake_tool_runline - ((uintptr_t)e + 5)); e[0] = 0xE9; memcpy(e + 1, &d, 4);
  VirtualProtect(e, 5, o, &o); FlushInstructionCache(GetCurrentProcess(), e, 5);
}

/* (6 Dec) a stand-in for the game's XInputGetState_ (cdecl, as 0x10008EA0 calls it): the left trigger full, the d-pad's up */
static uint32_t __cdecl fake_xinput(uint32_t user, uint8_t *st) { (void)user; memset(st, 0, 16); st[4] = 0x01; st[6] = 255; return 0; }

/* (14 Dec, 6.16) the same with R1 alone (XInput.h's RIGHT_SHOULDER 0x200), no trigger */
static uint32_t __cdecl fake_xinput_r1(uint32_t user, uint8_t *st) { (void)user; memset(st, 0, 16); st[5] = 0x02; return 0; }

/* ------------------------------------------------------------------------------------------------ long runs (8 Dec)
   The owner's 8 Dec runs: the frame time climbed for thousands of frames while kit_ms and present_ms stayed small. A mod
   mode's run ends with XK_LONGRUN=N more frames (Menu_DrawLayers inside a scene, then Present, as the game's frame
   does), and prints, per window of XK_LONGRUN_WIN frames (500): the frame's time, the device calls a frame makes
   (draws, render- and stage-state sets, textures and state blocks made), the process's private bytes and handles, and
   the kit log's size. The counts come from wrappers this host puts in the device's method table (after the kit's and the
   mods' hooks, so every call through the table is counted). Off (0) in the suites' normal runs. */
static volatile long g_lr_draws, g_lr_rs, g_lr_tss, g_lr_tex, g_lr_sb, g_lr_sbdel, g_lr_settex;
static HRESULT (__stdcall *o_DP)(IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, UINT);
static HRESULT (__stdcall *o_DIP)(IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, UINT, UINT, UINT);
static HRESULT (__stdcall *o_DPUP)(IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
static HRESULT (__stdcall *o_DIPUP)(IDirect3DDevice8 *, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void *, D3DFORMAT, const void *, UINT);
static HRESULT (__stdcall *o_RS)(IDirect3DDevice8 *, D3DRENDERSTATETYPE, DWORD);
static HRESULT (__stdcall *o_TSS)(IDirect3DDevice8 *, DWORD, D3DTEXTURESTAGESTATETYPE, DWORD);
static HRESULT (__stdcall *o_ST)(IDirect3DDevice8 *, DWORD, IDirect3DBaseTexture8 *);
static HRESULT (__stdcall *o_CT)(IDirect3DDevice8 *, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture8 **);
static HRESULT (__stdcall *o_CSB)(IDirect3DDevice8 *, D3DSTATEBLOCKTYPE, DWORD *);
static HRESULT (__stdcall *o_ESB)(IDirect3DDevice8 *, DWORD *);
static HRESULT (__stdcall *o_DSB)(IDirect3DDevice8 *, DWORD);
static HRESULT __stdcall w_DP(IDirect3DDevice8 *d, D3DPRIMITIVETYPE t, UINT a, UINT b) { g_lr_draws++; return o_DP(d, t, a, b); }
static HRESULT __stdcall w_DIP(IDirect3DDevice8 *d, D3DPRIMITIVETYPE t, UINT a, UINT b, UINT c, UINT e) { g_lr_draws++; return o_DIP(d, t, a, b, c, e); }
static HRESULT __stdcall w_DPUP(IDirect3DDevice8 *d, D3DPRIMITIVETYPE t, UINT a, const void *v, UINT s) { g_lr_draws++; return o_DPUP(d, t, a, v, s); }
static HRESULT __stdcall w_DIPUP(IDirect3DDevice8 *d, D3DPRIMITIVETYPE t, UINT a, UINT b, UINT c, const void *i, D3DFORMAT f, const void *v, UINT s) { g_lr_draws++; return o_DIPUP(d, t, a, b, c, i, f, v, s); }
static HRESULT __stdcall w_RS(IDirect3DDevice8 *d, D3DRENDERSTATETYPE s, DWORD v) { g_lr_rs++; return o_RS(d, s, v); }
static HRESULT __stdcall w_TSS(IDirect3DDevice8 *d, DWORD st, D3DTEXTURESTAGESTATETYPE s, DWORD v) { g_lr_tss++; return o_TSS(d, st, s, v); }
static HRESULT __stdcall w_ST(IDirect3DDevice8 *d, DWORD st, IDirect3DBaseTexture8 *t) { g_lr_settex++; return o_ST(d, st, t); }
static HRESULT __stdcall w_CT(IDirect3DDevice8 *d, UINT w, UINT h, UINT l, DWORD u, D3DFORMAT f, D3DPOOL p, IDirect3DTexture8 **o) { g_lr_tex++; return o_CT(d, w, h, l, u, f, p, o); }
static HRESULT __stdcall w_CSB(IDirect3DDevice8 *d, D3DSTATEBLOCKTYPE t, DWORD *o) { g_lr_sb++; return o_CSB(d, t, o); }
static HRESULT __stdcall w_ESB(IDirect3DDevice8 *d, DWORD *o) { g_lr_sb++; return o_ESB(d, o); }
static HRESULT __stdcall w_DSB(IDirect3DDevice8 *d, DWORD h) { g_lr_sbdel++; return o_DSB(d, h); }
static void lr_wrap(IDirect3DDevice8 *dev) {
  IDirect3DDevice8Vtbl *vt = (IDirect3DDevice8Vtbl *)dev->lpVtbl; if (o_DP) return;
  DWORD o; VirtualProtect(vt, sizeof *vt, PAGE_READWRITE, &o);
  #define LR_W(f, w, s) do { s = vt->f; vt->f = w; } while (0)
  LR_W(DrawPrimitive, w_DP, o_DP); LR_W(DrawIndexedPrimitive, w_DIP, o_DIP); LR_W(DrawPrimitiveUP, w_DPUP, o_DPUP);
  LR_W(DrawIndexedPrimitiveUP, w_DIPUP, o_DIPUP); LR_W(SetRenderState, w_RS, o_RS); LR_W(SetTextureStageState, w_TSS, o_TSS);
  LR_W(SetTexture, w_ST, o_ST); LR_W(CreateTexture, w_CT, o_CT); LR_W(CreateStateBlock, w_CSB, o_CSB); LR_W(EndStateBlock, w_ESB, o_ESB);
  LR_W(DeleteStateBlock, w_DSB, o_DSB);
  #undef LR_W
  VirtualProtect(vt, sizeof *vt, o, &o);
}
/* The game's text: the host has no font object, so xiui::text draws nothing (it returns while [0x104E1B90] is 0). For a
   long run the host gives it one (a zeroed block) and puts a jump at FontGlyphs_DrawString (0x1011C080; thiscall, ret 32
   in data/purges.json: 8 arguments, the third the string, as xikit_ui.hpp's text() passes them) and at Font_MeasureText
   (0x1011CF70; cdecl, ret 0: text, 0) to stubs that count the strings and their bytes (each glyph is one draw in the game:
   docs/TEXT_FONTS.md 1a, Font_DrawGlyphQuad) and measure 8 pixels a byte. */
static volatile long g_lr_strs, g_lr_chars, g_lr_maxlen;
static int __thiscall lr_drawstr(void *fg, int x, int y, int s, int a4, int color, int flags, int sx, int sy) {
  (void)fg; (void)x; (void)y; (void)a4; (void)color; (void)flags; (void)sx; (void)sy;
  long n = s ? (long)strlen((const char *)(uintptr_t)s) : 0; g_lr_strs++; g_lr_chars += n; if (n > g_lr_maxlen) g_lr_maxlen = n; return 0;
}
static int __cdecl lr_measure(const char *s, unsigned f) { (void)f; return s ? 8 * (int)strlen(s) : 0; }
static void lr_jump(uintptr_t at, void *to) {
  uint8_t *e = (uint8_t *)at; DWORD o; VirtualProtect(e, 5, PAGE_EXECUTE_READWRITE, &o);
  int32_t d = (int32_t)((uintptr_t)to - ((uintptr_t)e + 5)); e[0] = 0xE9; memcpy(e + 1, &d, 4);
  VirtualProtect(e, 5, o, &o); FlushInstructionCache(GetCurrentProcess(), e, 5);
}
static uint8_t g_lr_font[0x1000];
static void lr_text_on(void) {
  void **pf = (void **)ga(0x104E1B90u); if (*pf) return;
  lr_jump(ga(0x1011C080u), (void *)lr_drawstr); lr_jump(ga(0x1011CF70u), (void *)lr_measure); *pf = g_lr_font;
}
static SIZE_T lr_private(void) {     /* committed private memory: the address space walked with VirtualQuery */
  SIZE_T sum = 0; MEMORY_BASIC_INFORMATION mb; uint8_t *p = NULL;
  while (VirtualQuery(p, &mb, sizeof mb) == sizeof mb) {
    if (mb.State == MEM_COMMIT && mb.Type == MEM_PRIVATE) sum += mb.RegionSize;
    uint8_t *n = (uint8_t *)mb.BaseAddress + mb.RegionSize; if (n <= p) break; p = n;
  }
  return sum;
}
static long lr_logsize(void) { WIN32_FILE_ATTRIBUTE_DATA a; return GetFileAttributesExA("xikit.log", GetFileExInfoStandard, &a) ? (long)a.nFileSizeLow : -1; }
typedef struct { double ms, draws, rs, tss, settex, strs, chars; long maxlen, tex, sb, sbdel; SIZE_T priv; DWORD handles; long log; } LrWin;
/* N frames of draw(mng) in a scene and a Present; per window one line; *first and *last the first and last windows (the
   first window after a warm-up one). Returns the number of windows; 0 when XK_LONGRUN is not set. */
static int longrun(IDirect3DDevice8 *dev, const char *mode, void (*frame)(IDirect3DDevice8 *, void *), void *ctx, LrWin *first, LrWin *last) {
  const char *e = getenv("XK_LONGRUN"); int n = e ? atoi(e) : 0; if (n <= 0) return 0;
  const char *ew = getenv("XK_LONGRUN_WIN"); int win = ew && atoi(ew) > 0 ? atoi(ew) : 500;
  lr_wrap(dev); if (!getenv("XK_LONGRUN_NOTEXT")) lr_text_on(); LARGE_INTEGER qf; QueryPerformanceFrequency(&qf); int nw = 0;
  printf("  longrun %s: %d frames, windows of %d: frame_ms draws rs tss settex strings chars /frame; textures and state blocks made (total); private KB; handles; xikit.log bytes\n", mode, n, win);
  for (int f0 = 0; f0 + win <= n; f0 += win) {
    long d0 = g_lr_draws, r0 = g_lr_rs, t0 = g_lr_tss, s0 = g_lr_settex, q0 = g_lr_strs, c0 = g_lr_chars; LARGE_INTEGER a, b; double ms = 0; g_lr_maxlen = 0;
    for (int f = 0; f < win; f++) {
      QueryPerformanceCounter(&a); IDirect3DDevice8_BeginScene(dev); frame(dev, ctx); IDirect3DDevice8_EndScene(dev);
      IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); QueryPerformanceCounter(&b);
      ms += (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)qf.QuadPart;
    }
    DWORD hc = 0; GetProcessHandleCount(GetCurrentProcess(), &hc);
    LrWin w = { ms / win, (double)(g_lr_draws - d0) / win, (double)(g_lr_rs - r0) / win, (double)(g_lr_tss - t0) / win, (double)(g_lr_settex - s0) / win,
                (double)(g_lr_strs - q0) / win, (double)(g_lr_chars - c0) / win, g_lr_maxlen, g_lr_tex, g_lr_sb, g_lr_sbdel, lr_private(), hc, lr_logsize() };
    printf("  longrun %s %6d: %8.3f ms %8.1f draws %8.1f rs %8.1f tss %7.1f settex %6.1f strings %8.1f chars (longest %ld)  tex %ld sb %ld-%ld  %lu KB  %lu handles  log %ld\n", mode, f0 + win,
           w.ms, w.draws, w.rs, w.tss, w.settex, w.strs, w.chars, w.maxlen, w.tex, w.sb, w.sbdel, (unsigned long)(w.priv / 1024), (unsigned long)w.handles, w.log);
    fflush(stdout);
    if (nw == 1) *first = w;
    *last = w; nw++;
  }
  return nw;
}
typedef struct { DrawLayersFn draw; void *mng; } LrCtx;
static void lr_frame(IDirect3DDevice8 *dev, void *c) { (void)dev; ((LrCtx *)c)->draw(((LrCtx *)c)->mng); }
/* the checks a long run makes: nothing a frame does grows (the last window against the first after warm-up): draws and
   state sets per frame equal, no textures or state blocks made after the first window, the frame time not doubled */
static void longrun_check(const char *mode, int nw, const LrWin *a, const LrWin *b) {
  char what[400]; if (nw < 3) return;
  snprintf(what, sizeof what, "%s longrun: draws a frame %.1f -> %.1f, render states %.1f -> %.1f, stage states %.1f -> %.1f (equal)", mode, a->draws, b->draws, a->rs, b->rs, a->tss, b->tss);
  check(fabs(b->draws - a->draws) < 0.5 && fabs(b->rs - a->rs) < 0.5 && fabs(b->tss - a->tss) < 0.5, what);
  snprintf(what, sizeof what, "%s longrun: strings a frame %.1f -> %.1f, their bytes %.1f -> %.1f (a glyph a draw in the game; equal), the longest %ld -> %ld", mode, a->strs, b->strs, a->chars, b->chars, a->maxlen, b->maxlen);
  check(fabs(b->strs - a->strs) < 0.5 && fabs(b->chars - a->chars) < 0.5, what);
  snprintf(what, sizeof what, "%s longrun: textures made %ld -> %ld, state blocks made %ld -> %ld, deleted %ld -> %ld (none more after the first window)", mode, a->tex, b->tex, a->sb, b->sb, a->sbdel, b->sbdel);
  check(b->tex == a->tex && b->sb - b->sbdel == a->sb - a->sbdel, what);
  snprintf(what, sizeof what, "%s longrun: frame %.3f ms -> %.3f ms (not doubled)", mode, a->ms, b->ms); check(b->ms < 2 * a->ms + 0.05, what);
}

/* ------------------------------------------------------------------------------------------------ vdmod mode
   sdk/examples/vanadiel.dll through the kit (vd_dry=1: a chat line logged, not run; vd_log_quiet=30; vd_map=1;
   vd_compass=1). The time, weather and zone given through the mod's vd_test_set (its readers are the game's words:
   xikit_state.hpp); lines typed through the game's Command_RunLine, whose entry the mod's chain takes. Checks: an alarm
   added by "/vana alarm add 6:00 lightsday -- dawn" rings at 6:00 on Lightsday and not before; the weather log writes a
   line when the weather has held 30 frames, and another when it changes; "/vana weather" and "/vana now" answer; the
   map readers on the DLL's own table (West Ronfaure: its entry, file number, not owned with the flags at zero, the
   grid); the draw runs with no font, frame or map objects (nothing the game has not made is touched). */
typedef int (__cdecl *RunLineFn)(char *, uint32_t);
static int vdmod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x1015F6A0u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x1015F6A0u) == 0xE9 && *(uint8_t *)ga(0x10080DC0u) == 0xE9 && *(uint8_t *)ga(0x1021ED90u) == 0xE9, "vdmod: Menu_DrawLayers', Command_RunLine's and the clock panel's (0x1021ED90) entries jump (the mod's hooks)");
  HMODULE m = GetModuleHandleA("vanadiel.dll"); char what[400], said[200];
  void (*set)(uint32_t, int, int) = (void (*)(uint32_t, int, int))(void *)GetProcAddress(m, "vd_test_set");
  int (*says)(char *, int) = (int (*)(char *, int))(void *)GetProcAddress(m, "vd_test_said");
  int (*frames)(void) = (int (*)(void))(void *)GetProcAddress(m, "vd_test_frames");
  int (*widget)(int *) = (int (*)(int *))(void *)GetProcAddress(m, "vd_test_widget");   /* (8 Dec) draw_widget calls, map lookups */
  int (*mapq)(int, int, float, float, int *, int *, float *, float *, char *, char *, int) =
    (int (*)(int, int, float, float, int *, int *, float *, float *, char *, char *, int))(void *)GetProcAddress(m, "vd_test_map");
  check(m && set && says && frames && mapq && widget, "vdmod: the mod's test exports");
  if (!(m && set && says && frames && mapq && widget)) return 0;
  uint8_t *mng = (uint8_t *)ga(0x10621838u); uint8_t saved[0xC0]; memcpy(saved, mng, sizeof saved); memset(mng, 0, sizeof saved);
  short *sr = (short *)ga(0x106218B4u); sr[0] = 0; sr[1] = 0; sr[2] = 1280; sr[3] = 960;
  static uint8_t resmng[0x10000]; memset(resmng, 0, sizeof resmng);      /* as hbmod: the resource manager and the device wrapper */
  void **pres = (void **)ga(0x1047BFA8u), *orr = *pres; if (!*pres) { *pres = resmng; *(IDirect3DDevice8 **)(resmng + 0xEBC) = dev; *(void **)(resmng + 0xDC8) = g_cdx; }
  if (!*(void **)(g_cdx + 0xC)) *(IDirect3DDevice8 **)(g_cdx + 0xC) = dev;
  static uint8_t vcursor[0x400]; memset(vcursor, 0, sizeof vcursor);      /* as hbmod: a cursor object for the game's menu code */
  void **pcur = (void **)ga(0x104E1D4Cu), *ocur = *pcur; if (!*pcur) *pcur = vcursor;
  DrawLayersFn draw = (DrawLayersFn)(void *)ga(0x1015F6A0u); RunLineFn run = (RunLineFn)(void *)ga(0x10080DC0u);
  #define VD_FRAMES(n) do { for (int f_ = 0; f_ < (n); f_++) { IDirect3DDevice8_BeginScene(dev); draw(mng); IDirect3DDevice8_EndScene(dev); } } while (0)
  { /* (7 Dec, the owner's crash at FFXiMain.dll + 0xDBF30) before the game's clock exists ([0x10492E10] null, as at the
       title): frames drawn and "/vana now" asked, the game's clock never called (it reads through that pointer at once) */
    void **ptm = (void **)ga(0x10492E10u), *otm = *ptm; *ptm = NULL; int f0 = frames();
    VD_FRAMES(3); char lnow[] = "/vana now"; run(lnow, 0); says(said, sizeof said);
    snprintf(what, sizeof what, "vdmod: with no game clock, 3 frames drawn (%d) and \"/vana now\" answered \"%s\", no crash", frames() - f0, said);
    check(frames() - f0 == 3 && strstr(said, "not running") != NULL, what); *ptm = otm; }
  uint32_t day46 = 46u * 3456u;                                   /* day 46 of the moon's 84: 100 %; weekday 46 % 8 = 6, Lightsday */
  set(day46 + 5u * 144u + 130u, 6, 100); VD_FRAMES(5);
  char l1[] = "/vana alarm add 6:00 lightsday -- dawn"; int r = run(l1, 0); int n0 = says(said, sizeof said);
  snprintf(what, sizeof what, "vdmod: \"%s\" taken (returns %d, 0) and answered \"%s\"", l1, r, said); check(r == 0 && strstr(said, "Alarm 1: 6:00 Lightsday -- dawn") != NULL, what);
  VD_FRAMES(10); int n1 = says(said, sizeof said);
  snprintf(what, sizeof what, "vdmod: at 5:54 the alarm does not ring (%d lines, %d before)", n1, n0); check(n1 == n0, what);
  set(day46 + 6u * 144u, 6, 100); VD_FRAMES(3); int n2 = says(said, sizeof said);
  snprintf(what, sizeof what, "vdmod: at 6:00 it rings once: \"%s\" (%d lines after %d)", said, n2, n1); check(n2 == n1 + 1 && strstr(said, "[Vana'diel] dawn (Lightsday 6:00)") != NULL, what);
  VD_FRAMES(40);                                                  /* the weather (rain in zone 100) has held 30 frames */
  set(day46 + 7u * 144u, 1, 100); VD_FRAMES(40);                  /* then sunshine */
  FILE *lf = fopen("vanadiel_weather.csv", "r"); char ln[3][80] = { "", "", "" }; int nl = 0;
  if (lf) { char b[80]; while (fgets(b, sizeof b, lf)) { if (nl < 3) { b[strcspn(b, "\r\n")] = 0; snprintf(ln[nl], 80, "%s", b); } nl++; } fclose(lf); }
  snprintf(what, sizeof what, "vdmod: the weather log: %d lines (2), \"%.40s\" ends 100,6; \"%.40s\" ends 100,1", nl, ln[0], ln[1]);
  check(nl == 2 && strstr(ln[0], ",100,6") && strstr(ln[1], ",100,1"), what);
  int nw0 = says(said, sizeof said); char l2[] = "/vana weather"; run(l2, 0); int nw = says(said, sizeof said) - nw0;
  snprintf(what, sizeof what, "vdmod: /vana weather: %d lines (2: Sunshine, then Rain), the last \"%s\" (Rain: 1 of 2 (50%%))", nw, said); check(nw == 2 && strstr(said, "Rain: 1 of 2 (50%)") != NULL, what);
  char l3[] = "/vana now"; run(l3, 0); says(said, sizeof said);
  snprintf(what, sizeof what, "vdmod: /vana now \"%s\"", said); check(strstr(said, "Lightsday, 2/17, 7:00. Full Moon (100%). Sunshine.") != NULL, what);
  { /* (15 Dec) the message tells the state written (vd_north 1 = north up, vanadiel.cpp declare_int), not the value the kit
       still holds until its next read of the file (xikit_mod.h set_int: each 30 of its frames) */
    char said1[200] = "", said2[200] = "", ln[] = "/vana north", ln2[] = "/vana north";
    run(ln, 0); says(said1, sizeof said1);
    for (int q_ = 0; q_ < 40; q_++) { VD_FRAMES(1); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); }
    run(ln2, 0); says(said2, sizeof said2);
    for (int q_ = 0; q_ < 40; q_++) { VD_FRAMES(1); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); }
    snprintf(what, sizeof what, "vdmod: \"/vana north\" from 0 says \"%s\" (north up), again after the kit's read \"%s\" (turns with you)", said1, said2);
    check(!strcmp(said1, "The map is north up.") && !strcmp(said2, "The map turns with you."), what); }
  int file = 0, owned = -1; float mx = 0, my = 0; char grid[8] = "", name[64] = "";
  int e = mapq(100, 0, 0.0f, 0.0f, &file, &owned, &mx, &my, grid, name, sizeof name);
  snprintf(what, sizeof what, "vdmod: West Ronfaure's map: entry %d (0), file %d (5313), owned %d (0: no flags set here), the origin at %.0f,%.0f (312,248) grid %s (J-8), name \"%s\"",
           e, file, owned, mx, my, grid, name);
  check(e == 0 && file == 5313 && owned == 0 && (int)mx == 312 && (int)my == 248 && !strcmp(grid, "J-8") && !strcmp(name, "West Ronfaure"), what);
  { /* (8 Dec, the audit) style 2 (the default): bare "/vana" toggles vd_show and the widget follows it. Whether a frame
       reaches draw_widget is read from the mod's counter; the map lookups are not asked here (no self record in this harness:
       draw_widget returns before them), they are checked in vanadiel_core_test (vd_lookup_due, checks 34 and 35). */
    /* a settings change reaches the mod through the kit's file watch (each 30 of its frames, xikit.c settings_watch), so after
       each "/vana" frames are drawn and presented until the widget's count stops growing (at most 400 frames) */
    #define VD_SETTLE() do { for (int q_ = 0; q_ < 400; q_++) { int a_ = widget(&lk); VD_FRAMES(1); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(2); if (widget(&lk) == a_ && q_ > 2) break; } } while (0)
    int lk = 0; set(day46 + 7u * 144u, 1, 100); VD_FRAMES(2); int w0 = widget(&lk); VD_FRAMES(3); int w1 = widget(&lk);
    char lv[] = "/vana"; run(lv, 0); VD_SETTLE(); int wa = widget(&lk); VD_FRAMES(3); int w2 = widget(&lk);
    run(lv, 0); for (int q_ = 0; q_ < 400; q_++) { int a_ = widget(&lk); VD_FRAMES(1); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(2); if (widget(&lk) > a_) break; }
    VD_FRAMES(3); int w3 = widget(&lk);   /* hidden until the watch has read the file, then drawn again */
    snprintf(what, sizeof what, "vdmod: style 2: the widget is reached by frames while vd_show is 1 (%d -> %d), not after \"/vana\" (%d -> %d), again after a second \"/vana\" (%d)", w0, w1, wa, w2, w3);
    check(w1 > w0 && w2 == wa && w3 > w2, what); }
  snprintf(what, sizeof what, "vdmod: %d frames drawn with the clock, the map and the compass asked for, no game objects made", frames()); check(frames() >= 90, what);
  { /* (8 Dec) XK_LONGRUN: the clock bar and the widget drawn for many frames (longrun above); a player record as hbmod
       gives one (index 3, slot 3 of the record table, zeroed), so draw_widget runs past its self_record test */
    static uint8_t prec[0x300]; memset(prec, 0, sizeof prec);
    int16_t *pidx = (int16_t *)(uintptr_t)ga(0x10485F7Au), oidx = *pidx; uint32_t *ptab = (uint32_t *)(uintptr_t)(ga(0x10480AF0u) + 12), otab = *ptab;
    *pidx = 3; *ptab = (uint32_t)(uintptr_t)prec;
    LrCtx lc = { draw, mng }; LrWin a, b; int nw = longrun(dev, "vdmod", lr_frame, &lc, &a, &b); longrun_check("vdmod", nw, &a, &b);
    *pidx = oidx; *ptab = otab; }
  memcpy(mng, saved, sizeof saved); *pres = orr; *pcur = ocur;
  return 0;
}
static int hbmod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x1015F6A0u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x1015F6A0u) == 0xE9 && *(uint8_t *)ga(0x10158D90u) == 0xE9, "hbmod: Menu_DrawLayers' and Target_PickNearestToPoint's entries jump (the mod's hooks)");
  check(*(uint8_t *)ga(0x10124930u) == 0xE9 && *(uint8_t *)ga(0x101249E0u) == 0xE9, "hbmod: Cursor_EnterMode1's and Cursor_ToggleFlag1's entries jump (the left button)");
  HMODULE m = GetModuleHandleA("hotbar.dll"); char what[400];
  int (*over)(int, int) = (int (*)(int, int))(void *)GetProcAddress(m, "hb_test_over");
  int (*rect)(int, int, float *) = (int (*)(int, int, float *))(void *)GetProcAddress(m, "hb_test_rect");
  int (*state)(int *, int *, char *, int) = (int (*)(int *, int *, char *, int))(void *)GetProcAddress(m, "hb_test_state");
  void (*focus)(int) = (void (*)(int))(void *)GetProcAddress(m, "hb_test_force_focus");
  int (*env)(int) = (int (*)(int))(void *)GetProcAddress(m, "hb_test_env");
  int (*slot)(int, int, char *, char *, int *, int *, int *) = (int (*)(int, int, char *, char *, int *, int *, int *))(void *)GetProcAddress(m, "hb_test_slot");
  int (*texs)(void) = (int (*)(void))(void *)GetProcAddress(m, "hb_test_textures");
  check(m && over && rect && state && focus && env && slot && texs, "hbmod: the mod's test exports");
  if (!(m && over && rect && state && focus && env && slot && texs)) return 0;
  /* (8 Dec) the hotbar hides while there is no player (the game's player record index, the word at 0x10485F7A, is 0: the title
     and login screens): the test gives it one, as measure_run does: index 3, and slot 3 of the record table (0x10480AF0) a zeroed record */
  static uint8_t prec[0x300]; memset(prec, 0, sizeof prec);
  int16_t *pidx = (int16_t *)(uintptr_t)ga(0x10485F7Au), oidx = *pidx; uint32_t *ptab = (uint32_t *)(uintptr_t)(ga(0x10480AF0u) + 12), otab = *ptab;
  *pidx = 3; *ptab = (uint32_t)(uintptr_t)prec;
  short *sr = (short *)ga(0x106218B4u); short osr[4]; memcpy(osr, sr, 8); sr[0] = 0; sr[1] = 0; sr[2] = 1280; sr[3] = 960;
  env(1);
  int nb = 0, ns = 0; char last[256] = ""; int runs = state(&nb, &ns, last, sizeof last);
  snprintf(what, sizeof what, "hbmod: hotbar.txt and the XIVhotbar2 files read: %d bars, %d battle slots (2, 7)", nb, ns); check(nb == 2 && ns == 7 && runs == 0, what);
  float b[4] = { 0 }, s1[4] = { 0 }, v1[4] = { 0 }; rect(1, 0, b); rect(1, 1, s1); rect(2, 2, v1);
  snprintf(what, sizeof what, "hbmod: bar 1 at %.0f,%.0f..%.0f,%.0f (200,200..360,260), slot 1 %.0f,%.0f..%.0f,%.0f (208,208..252,252); bar 2 (down) slot 2 %.0f,%.0f..%.0f,%.0f (28,78..72,122)",
           b[0], b[1], b[2], b[3], s1[0], s1[1], s1[2], s1[3], v1[0], v1[1], v1[2], v1[3]);
  check(b[0] == 200 && b[1] == 200 && b[2] == 360 && b[3] == 260 && s1[0] == 208 && s1[3] == 252 && v1[0] == 28 && v1[1] == 78 && v1[2] == 72 && v1[3] == 122, what);
  snprintf(what, sizeof what, "hbmod: hit test: (220,220) %d (101), (330,220) %d (103), (50,150) %d (203), (150,210) %d (1000, the tag), (10,10) %d (-2: bar 2's frame, gripped 6 units past its edge, 7 Dec), (600,450) %d (0)", over(220, 220), over(330, 220), over(50, 150), over(150, 210), over(10, 10), over(600, 450));
  check(over(220, 220) == 101 && over(330, 220) == 103 && over(50, 150) == 203 && over(150, 210) == 1000 && over(10, 10) == -2 && over(600, 450) == 0, what);
  char lab[64], l0[256]; int nl = 0, ic = 0, mp = 0;
  int u = slot(2, 3, lab, l0, &nl, &ic, &mp);
  snprintf(what, sizeof what, "hbmod: XIVhotbar2 war.lua Base 'battle 2 3' ma Cure stpc: \"%s\" -> \"%s\", %d line, MP %d (8, spells.lua), icon %d", lab, l0, nl, mp, ic);
  check(u && !strcmp(lab, "Cure") && !strcmp(l0, "/ma \"Cure\" <stpc>") && nl == 1 && mp == 8 && ic, what);
  u = slot(2, 4, lab, l0, &nl, &ic, &mp);
  snprintf(what, sizeof what, "hbmod: the Sword set's 'battle 2 4' ws Fast Blade: \"%s\" -> \"%s\", icon %d (weapons/02)", lab, l0, ic);
  check(u && !strcmp(lab, "FB") && !strcmp(l0, "/ws \"Fast Blade\" <t>") && ic, what);
  u = slot(2, 2, lab, l0, &nl, &ic, &mp);
  snprintf(what, sizeof what, "hbmod: General.lua Root 'battle 2 2' macro: \"%s\", %d lines, the first \"%s\" (/sit)", lab, nl, l0);
  check(u && !strcmp(lab, "Sit") && nl == 2 && !strcmp(l0, "/sit"), what);
  u = slot(1, 2, lab, l0, &nl, &ic, &mp);
  snprintf(what, sizeof what, "hbmod: hotbar.txt's own 1.2 wins over war.lua's 'battle 1 2' Provoke: \"%s\" -> \"%s\"", lab, l0);
  check(u && !strcmp(lab, "Check") && !strcmp(l0, "/check <t>"), what);
  static uint8_t cursor[0x400], tmng[0x200]; memset(cursor, 0, sizeof cursor); memset(tmng, 0, sizeof tmng);
  void **pcur = (void **)ga(0x104E1D4Cu), *oc = *pcur; *pcur = cursor;
  void **pcam = (void **)ga(0x104568FCu), *ocam = *pcam; *pcam = NULL;
  *(int *)(cursor + 4) = 220; *(int *)(cursor + 8) = 220; tmng[0x55] = 1;
  uint32_t pk = ((PickFn)(void *)ga(0x10158D90u))(tmng);
  snprintf(what, sizeof what, "hbmod: over a slot the world pick returns %u and clears +0x55 (%d) without the game's code", (unsigned)pk, tmng[0x55]);
  check(pk == 0 && tmng[0x55] == 0, what);
  *pcam = ocam;
  uint8_t *mng = (uint8_t *)ga(0x10621838u); uint8_t saved[0xC0]; memcpy(saved, mng, sizeof saved); memset(mng, 0, sizeof saved);
  sr[0] = 0; sr[1] = 0; sr[2] = 1280; sr[3] = 960;                    /* (the screen rectangle is the manager's +0x7C..+0x82: cleared just now) */
  static uint8_t resmng[0x10000]; memset(resmng, 0, sizeof resmng);
  void **pres = (void **)ga(0x1047BFA8u), *orr = *pres; if (!*pres) { *pres = resmng; *(IDirect3DDevice8 **)(resmng + 0xEBC) = dev; *(void **)(resmng + 0xDC8) = g_cdx; }
  if (!*(void **)(g_cdx + 0xC)) *(IDirect3DDevice8 **)(g_cdx + 0xC) = dev;
  DrawLayersFn draw = (DrawLayersFn)(void *)ga(0x1015F6A0u);
  focus(1);
  #define HB_FRAME() do { IDirect3DDevice8_BeginScene(dev); draw(mng); IDirect3DDevice8_EndScene(dev); } while (0)
  for (int f = 0; f < 30; f++) HB_FRAME();
  snprintf(what, sizeof what, "hbmod: %d icons made into textures (WIC) after 30 frames (3 or more)", texs()); check(texs() >= 3, what);
  #define HB_FRAMES4() do { for (int q_ = 0; q_ < 4; q_++) HB_FRAME(); } while (0)      /* (a key runs 3 frames after its press) */
  /* keys by message (the hotbar's default since 24 Nov): the host has no game window, so the hotbar subclasses a window
     of the test's own (hb_test_msg_window), and the test sends it the messages Windows would: WM_KEYDOWN / WM_KEYUP,
     WM_SYSKEYDOWN with lParam bit 29 for Alt, bit 30 for an auto-repeat */
  int (*msgwin)(void *) = (int (*)(void *))(void *)GetProcAddress(m, "hb_test_msg_window");
  HWND kw = CreateWindowExA(0, "STATIC", "hbkeys", WS_POPUP, 0, 0, 8, 8, NULL, NULL, GetModuleHandleA(NULL), NULL);
  int kok = msgwin && kw && msgwin(kw);
  check(kok, "hbmod: the hotbar subclassed a test window for key messages");
  #define KDN(vk) SendMessageA(kw, WM_KEYDOWN, (WPARAM)(vk), 1)
  #define KUP(vk) SendMessageA(kw, WM_KEYUP, (WPARAM)(vk), (LPARAM)0xC0000001u)
  #define KREP(vk) SendMessageA(kw, WM_KEYDOWN, (WPARAM)(vk), (LPARAM)0x40000001u)
  KDN(VK_F9); HB_FRAME(); KUP(VK_F9); HB_FRAMES4();
  runs = state(&nb, &ns, last, sizeof last);
  snprintf(what, sizeof what, "hbmod: F9: %d run(s), the line \"%s\" (/heal)", runs, last); check(runs == 1 && !strcmp(last, "/heal"), what);
  KDN(VK_CONTROL); KDN('1'); HB_FRAME(); KUP('1'); KUP(VK_CONTROL); HB_FRAMES4();
  runs = state(&nb, &ns, last, sizeof last);
  snprintf(what, sizeof what, "hbmod: Ctrl+1: %d runs, the line \"%s\" (/check <t>)", runs, last); check(runs == 2 && !strcmp(last, "/check <t>"), what);
  { /* a key typed into the chat line: the chat buffer ([0x10578490], text at +0x14, cursor +0x114: Input_HandleChar) is a
       test buffer; its text changes after F9's press, as a typed character would: the slot does not run */
    long (*drops)(void) = (long (*)(void))(void *)GetProcAddress(m, "hb_test_typed_drops");
    static uint8_t chatbuf[0x200]; memset(chatbuf, 0, sizeof chatbuf);
    uint8_t **pc = (uint8_t **)ga(0x10578490u), *oc1 = *pc; *pc = chatbuf; long d0 = drops ? drops() : -1;
    KDN(VK_F9); HB_FRAME();
    chatbuf[0x14] = 'x'; chatbuf[0x114] = 1;                    /* the character the key typed */
    KUP(VK_F9); HB_FRAMES4();
    *pc = oc1;
    runs = state(&nb, &ns, last, sizeof last);
    snprintf(what, sizeof what, "hbmod: F9 typed into the chat line (its text changed): still %d runs (2), %ld dropped as typed (1)", runs, drops ? drops() - d0 : -1);
    check(runs == 2 && drops && drops() - d0 == 1, what); }
  /* a press and release over slot 1.3, through the game's entries (the mod's hooks) */
  *(int *)(cursor + 4) = 330; *(int *)(cursor + 8) = 230; *(uint32_t *)(cursor + 0x58) = 0x12340000;
  ((CurFn)(void *)ga(0x10124930u))(cursor); HB_FRAME(); ((CurFn)(void *)ga(0x101249E0u))(cursor); HB_FRAME();
  runs = state(&nb, &ns, last, sizeof last);
  snprintf(what, sizeof what, "hbmod: a left press on slot 1.3: %d runs, \"%s\" (/wave); the cursor's +0x58 %08x (12340000: the game's code did not run)", runs, last, *(uint32_t *)(cursor + 0x58));
  check(runs == 3 && !strcmp(last, "/wave") && *(uint32_t *)(cursor + 0x58) == 0x12340000u, what);
  /* a macro: 2.1 "/wave; wait 0.2; /bow" */
  *(int *)(cursor + 4) = 50; *(int *)(cursor + 8) = 50;
  ((CurFn)(void *)ga(0x10124930u))(cursor); HB_FRAME(); ((CurFn)(void *)ga(0x101249E0u))(cursor);
  runs = state(&nb, &ns, last, sizeof last); int r1 = runs; char first[64]; snprintf(first, sizeof first, "%s", last);
  for (int f = 0; f < 20; f++) { Sleep(20); HB_FRAME(); }
  runs = state(&nb, &ns, last, sizeof last);
  snprintf(what, sizeof what, "hbmod: the macro on 2.1: at once %d runs \"%s\" (4, /wave); 400 ms later %d runs \"%s\" (5, /bow)", r1, first, runs, last);
  check(r1 == 4 && !strcmp(first, "/wave") && runs == 5 && !strcmp(last, "/bow"), what);
  /* the tag, then an hb command slot in the field set */
  *(int *)(cursor + 4) = 150; *(int *)(cursor + 8) = 210;
  ((CurFn)(void *)ga(0x10124930u))(cursor); HB_FRAME(); ((CurFn)(void *)ga(0x101249E0u))(cursor); HB_FRAME();
  int e1 = env(-1);
  *(int *)(cursor + 4) = 50; *(int *)(cursor + 8) = 100;
  ((CurFn)(void *)ga(0x10124930u))(cursor); HB_FRAME(); ((CurFn)(void *)ga(0x101249E0u))(cursor); HB_FRAME();
  int e2 = env(-1);
  snprintf(what, sizeof what, "hbmod: the tag switched battle to %d (0, field); field's 2.2 \"hb env battle\" back to %d (1)", e1, e2);
  check(e1 == 0 && e2 == 1, what);
  { /* xikit_cmd.hpp: a typed "/HB env field" through the game's Command_RunLine entry reaches the mod's hook, which takes
       it (returns 0) without the game's code */
    typedef int (__cdecl *RunFn)(char *, uint32_t); char line[] = "/HTB env field";
    int rr = ((RunFn)(void *)ga(0x10080DC0u))(line, 0); int e3 = env(-1);
    snprintf(what, sizeof what, "hbmod: \"/HTB env field\" through Command_RunLine: returned %d (0), environment %d (0, field)", rr, e3);
    check(*(uint8_t *)ga(0x10080DC0u) == 0xE9 && rr == 0 && e3 == 0, what);
    /* another tool's hook was at the entry first (fake_tool_hook): a line the hotbar does not take reaches it */
    char other[] = "/wave"; long fc = g_fake_tool_calls; int ro = ((RunFn)(void *)ga(0x10080DC0u))(other, 0);
    snprintf(what, sizeof what, "hbmod: with another tool's jmp at Command_RunLine first: \"/wave\" returned %d (7: the other tool's), the other tool called %ld time(s) (1); \"/HTB env field\" did not reach it", ro, g_fake_tool_calls - fc);
    check(ro == 7 && g_fake_tool_calls - fc == 1, what);
    /* "/htb run 1.1": the slot runs as its key or a click runs it */
    int r0 = state(&nb, &ns, last, sizeof last); char l2[] = "/htb run 1.1";
    rr = ((RunFn)(void *)ga(0x10080DC0u))(l2, 0); HB_FRAME();
    runs = state(&nb, &ns, last, sizeof last);
    snprintf(what, sizeof what, "hbmod: \"/htb run 1.1\": returned %d (0), %d run(s) more (1), the line \"%s\" (/heal)", rr, runs - r0, last);
    check(rr == 0 && runs - r0 == 1 && !strcmp(last, "/heal"), what); }
  { /* the default keys: 1.3 has none of its own ("none"), so it has 3; 1.1 was given f9, so 1 runs nothing */
    int r0 = state(&nb, &ns, last, sizeof last);
    KDN('1'); HB_FRAME(); KUP('1'); HB_FRAMES4();
    int r1 = state(&nb, &ns, last, sizeof last);
    KDN('3'); HB_FRAME(); KUP('3'); HB_FRAMES4();
    runs = state(&nb, &ns, last, sizeof last);
    snprintf(what, sizeof what, "hbmod: default keys: 1 ran %d (0: 1.1 has f9); 3 ran %d (1), the line \"%s\" (/wave)", r1 - r0, runs - r1, last);
    check(r1 == r0 && runs - r1 == 1 && !strcmp(last, "/wave"), what);
    /* a held key's auto-repeat (lParam bit 30) runs nothing more */
    int r2 = state(&nb, &ns, last, sizeof last);
    KDN('3'); HB_FRAME(); KREP('3'); KREP('3'); HB_FRAMES4(); KUP('3'); HB_FRAMES4();
    runs = state(&nb, &ns, last, sizeof last);
    snprintf(what, sizeof what, "hbmod: 3 held (one press, two auto-repeats): %d run(s) (1)", runs - r2); check(runs - r2 == 1, what); }
  { /* (6 Dec) keys taken from the game's actions: Cell_TestFlagKind (0x10123380, cdecl (DIK, kind)) through its entry,
       with the key table 0x104E1C40 (a byte a key: 0x04 held, 0x02 pressed, 0x01 trigger; docs/INPUT.md 3) set for F9
       (DIK 0x43: 1.1's key, no Ctrl/Alt/Shift) and F10 (DIK 0x44: no slot's). F9 answers "not pressed" (0) through the
       mod; F10 the game's own answer (not 0); Shift+F9 the game's answer (1.1 is F9 alone) */
    typedef uint32_t (__cdecl *KeyFn)(uint32_t, uint32_t);
    long (*kt)(void) = (long (*)(void))(void *)GetProcAddress(m, "hb_test_keys_taken");
    uint8_t *tab = (uint8_t *)ga(0x104E1C40u), s43 = tab[0x43], s44 = tab[0x44];
    /* the key query reads the text input's mode word ([0x10662D40]+0xF108: TextInputFiles_IsModeFourOrFive); the host
       has no text input object, so a zeroed one stands in for these calls (mode 0: not typing) */
    static uint8_t tio[0xF110]; uint32_t *tip = (uint32_t *)ga(0x10662D40u), tip0 = *tip; *tip = (uint32_t)(uintptr_t)tio;
    HB_FRAME(); long k0 = kt ? kt() : -1;
    tab[0x43] = 0x07; tab[0x44] = 0x07;
    uint32_t f9 = ((KeyFn)(void *)ga(0x10123380u))(0x43, 1) & 0xFF, f10 = ((KeyFn)(void *)ga(0x10123380u))(0x44, 1) & 0xFF;
    long k1 = kt ? kt() : -1;
    /* with Shift held (LShift 0x2A: 0x04 held) F9 is not 1.1's key (1.1 has F9 alone): the game's answer */
    uint8_t s2a = tab[0x2A]; tab[0x2A] = 0x04;
    uint32_t f9b = ((KeyFn)(void *)ga(0x10123380u))(0x43, 1) & 0xFF;
    tab[0x2A] = s2a;
    tab[0x43] = s43; tab[0x44] = s44; *tip = tip0;
    snprintf(what, sizeof what, "hbmod: taken keys: F9 (1.1's key) pressed %u (0), F10 (no slot's) %u (not 0), taken %ld (1); Shift+F9 %u (not 0: not a slot's key)",
             f9, f10, k1 - k0, f9b);
    check(kt && *(uint8_t *)ga(0x10123380u) == 0xE9 && f9 == 0 && f10 != 0 && k1 - k0 == 1 && f9b != 0, what); }
  { /* (6 Dec) compact mode, 2 slots a row: bar 1 (3 slots) makes rows 1.1-2 and 1.3, bar 2 (4) rows 2.1-2 and 2.3-4:
       two pages. Page 1: slot 1.1 at the block's top row, 1.3 below it, 2.1 off the screen (another page); the block at
       the bottom right; over its upper arrow 1001; a flip: 2.1 on the top row, 1.1 off the screen; then mode back */
    int (*cm)(int, int, int, int *) = (int (*)(int, int, int, int *))(void *)GetProcAddress(m, "hb_test_compact");
    float a1[4], a3[4], b1[4], b1n[4], a1n[4]; int pages = 0, pg1 = 0, pg2 = 0, ov = -1;
    if (cm) {
      pg1 = cm(1, 2, 0, &pages); HB_FRAME();
      rect(1, 1, a1); rect(1, 3, a3); rect(2, 1, b1);
      float ax = a1[0] - 12.0f, ay = a1[1] + 2.0f;   /* the arrows: 12 units left of the slots' padding (4) */ ov = over((int)ax, (int)ay);
      pg2 = cm(1, 2, 1, NULL); rect(2, 1, b1n); rect(1, 1, a1n);
      cm(-1, 0, 0, NULL); while (cm(-1, 0, 0, NULL) != 1) cm(-1, 0, 1, NULL);
    }
    snprintf(what, sizeof what, "hbmod: compact: page %d of %d (1, 2); 1.1 at %.0f,%.0f, 1.3 at %.0f,%.0f (below it), 2.1 at %.0f (off: -10000); "
             "left of 1.1 %d (1001, the upper arrow); after a flip page %d (2), 2.1 at %.0f,%.0f, 1.1 at %.0f (off)",
             pg1, pages, a1[0], a1[1], a3[0], a3[1], b1[0], ov, pg2, b1n[0], b1n[1], a1n[0]);
    check(cm && pg1 == 1 && pages == 2 && a3[0] == a1[0] && a3[1] > a1[1] && b1[0] < -1000 && ov == 1001 && pg2 == 2 &&
          b1n[0] == a1[0] && b1n[1] == a1[1] && a1n[0] < -1000 && a1[0] > 640, what); }
  { /* (6 Dec, the owner's run) compact mode on the number line, 2 slots a row: page 1 is 1.1 1.2 / 1.3, so "1" runs 1.1
       (/heal) and "3" runs 1.3 (/wave), with no modifier; "]" (the default next-page key) turns to page 2; the Cfg tab's
       panel is as tall as its rows */
    int (*cm)(int, int, int, int *) = (int (*)(int, int, int, int *))(void *)GetProcAddress(m, "hb_test_compact");
    int (*pkh)(int, int *) = (int (*)(int, int *))(void *)GetProcAddress(m, "hb_test_pk_h");
    int r0 = 0, r1 = 0, r2 = 0, pg = 0, need = 0, h4 = 0, h0 = 0; char l1[64] = "", l2[64] = "";
    if (cm && pkh) {
      cm(1, 2, 0, NULL); HB_FRAME(); r0 = state(&nb, &ns, last, sizeof last);
      KDN('1'); HB_FRAME(); KUP('1'); HB_FRAMES4(); r1 = state(&nb, &ns, l1, sizeof l1);
      KDN('3'); HB_FRAME(); KUP('3'); HB_FRAMES4(); r2 = state(&nb, &ns, l2, sizeof l2);
      KDN(VK_OEM_6); HB_FRAME(); KUP(VK_OEM_6); HB_FRAMES4(); pg = cm(1, 2, 0, NULL);
      cm(-1, 0, 0, NULL); while (cm(-1, 0, 0, NULL) != 1) cm(-1, 0, 1, NULL);
      h4 = pkh(4, &need); h0 = pkh(0, NULL);
    }
    snprintf(what, sizeof what, "hbmod: compact on the number line: \"1\" ran \"%s\" (/heal), \"3\" ran \"%s\" (/wave) (%d runs after %d: 2); \"]\" page %d (2); "
             "the Cfg panel %d tall for rows needing %d (the grid's %d)", l1, l2, r2 - r0, r0, pg, h4, need, h0);
    check(cm && pkh && !strcmp(l1, "/heal") && !strcmp(l2, "/wave") && r2 - r0 == 2 && pg == 2 && h4 >= need + 4 && h0 > 0, what); }
  { /* (6 Dec) the wallpapers found under xiv\images (an own image in backgrounds\, one named as PlayOnline exports them),
       by path, their " [wp_...]" tag left off; the bars and the panel drawn with them; SCH's gauge with Dark Arts (359),
       Immanence (470) and Sublimation: Complete (188) in the status words (0x10485A30) and the job SCH 99 (0x10485640):
       its images made into textures; a bar of 20 slots (24 allowed now) has its 20th slot on the screen */
    int (*walls)(char *, char *, int) = (int (*)(char *, char *, int))(void *)GetProcAddress(m, "hb_test_walls");
    char w1[40] = "", w2[40] = ""; int nw = walls ? walls(w1, w2, sizeof w1) : -1;
    FILE *mf = fopen("xikit_mods.ini", "a"); if (mf) { fputs("hb_bg=13\nhb_panel_bg=10\n", mf); fclose(mf); }
    uint16_t *stw = (uint16_t *)ga(0x10485A30u), ost[32]; memcpy(ost, stw, sizeof ost); memset(stw, 0, sizeof ost);
    stw[0] = 359; stw[1] = 470; stw[2] = 188;
    void (*gj)(int, int) = (void (*)(int, int))(void *)GetProcAddress(m, "hb_test_gauge_job"); if (gj) gj(20, 99);   /* the gauges' job alone */
    int t0 = texs(); for (int f = 0; f < 60; f++) HB_FRAME(); int t1 = texs();
    memcpy(stw, ost, sizeof ost); if (gj) gj(0, 0);
    mf = fopen("xikit_mods.ini", "a"); if (mf) { fputs("hb_bg=0\nhb_panel_bg=0\n", mf); fclose(mf); }
    for (int f = 0; f < 40; f++) HB_FRAME();                         /* (the kit reads the settings again within 30 frames) */
    snprintf(what, sizeof what, "hbmod: wallpapers %d (2): \"%s\", \"%s\" (Mine, FINAL FANTASY XI LOGO); %d textures made with SCH and the images on (3 or more: 4 before 8 Dec, when the empty gem's image stopped being drawn)",
             nw, w1, w2, t1 - t0);
    check(nw == 2 && !strcmp(w1, "Mine") && !strcmp(w2, "FINAL FANTASY XI LOGO") && t1 - t0 >= 3, what); }
  { /* (6 Dec) the controller: the game's InputDevices_CallPtr10456550IfEnabled (0x10008EA0, stdcall (user, state), ret 8)
       through its entry, with its enable flag 0x1045654C set and its pointer 0x10456550 set to a stand-in for the game's
       XInputGetState_ (cdecl) that gives the left trigger 255 and the d-pad's up: with hb_pad on, slot 1.1 runs ("/heal"),
       and the state the game reads has no d-pad bit and no trigger left; with hb_pad off the state is as given */
    void (*pad)(int, int *, long *, long *) = (void (*)(int, int *, long *, long *))(void *)GetProcAddress(m, "hb_test_pad");
    uint32_t *en = (uint32_t *)ga(0x1045654Cu), *fp = (uint32_t *)ga(0x10456550u), en0 = *en, fp0 = *fp;
    *en = 1; *fp = (uint32_t)(uintptr_t)fake_xinput;
    typedef uint32_t (__stdcall *XGet)(uint32_t, void *);
    uint8_t st[16]; long runs0 = 0, runs1 = 0, tk = 0; int set = -1;
    if (pad) pad(1, NULL, &runs0, NULL);
    int r0 = state(&nb, &ns, last, sizeof last);
    memset(st, 0, sizeof st); uint32_t rv = ((XGet)(void *)ga(0x10008EA0u))(0, st);
    if (pad) pad(1, &set, &runs1, &tk);
    uint16_t btn = *(uint16_t *)(st + 4); uint8_t lt = st[6];
    HB_FRAME(); HB_FRAMES4(); int r1 = state(&nb, &ns, last, sizeof last);
    if (pad) pad(0, NULL, NULL, NULL);
    memset(st, 0, sizeof st); ((XGet)(void *)ga(0x10008EA0u))(0, st); uint16_t btn_off = *(uint16_t *)(st + 4); uint8_t lt_off = st[6];
    if (pad) pad(-1, NULL, NULL, NULL);
    *en = en0; *fp = fp0;
    snprintf(what, sizeof what, "hbmod: controller: returned %u (0), set %d (1: left), pad runs %ld (1), slot runs %d (1) \"%s\" (/heal); the game read buttons %04x trigger %u (0, 0); with hb_pad off %04x %u (0001, 255)",
             rv, set, runs1 - runs0, r1 - r0, last, btn, lt, btn_off, lt_off);
    check(pad && rv == 0 && set == 1 && runs1 - runs0 == 1 && r1 - r0 == 1 && !strcmp(last, "/heal") && btn == 0 && lt == 0 && btn_off == 1 && lt_off == 255, what); }
  { /* (14 Dec, Prishe build plan 6.16) L1/R1 paging: compact mode on (2 slots a row: two pages, as above), the pad with
       hb_pad_page (hb_test_pad(2)), the stand-in giving R1 alone: the page goes from 1 to 2 and the game reads no R1;
       R1 held a second call flips nothing more (a press, not a hold) */
    void (*pad)(int, int *, long *, long *) = (void (*)(int, int *, long *, long *))(void *)GetProcAddress(m, "hb_test_pad");
    int (*cm)(int, int, int, int *) = (int (*)(int, int, int, int *))(void *)GetProcAddress(m, "hb_test_compact");
    uint32_t *en = (uint32_t *)ga(0x1045654Cu), *fp = (uint32_t *)ga(0x10456550u), en0 = *en, fp0 = *fp;
    typedef uint32_t (__stdcall *XGet)(uint32_t, void *);
    uint8_t st[16]; int p0 = -1, p1 = -1, p2 = -1; uint16_t b1 = 0xFFFF;
    if (pad && cm) {
      p0 = cm(1, 2, 0, NULL); pad(2, NULL, NULL, NULL); *en = 1;
      *fp = (uint32_t)(uintptr_t)fake_xinput_r1;
      memset(st, 0, sizeof st); ((XGet)(void *)ga(0x10008EA0u))(0, st); b1 = *(uint16_t *)(st + 4); p1 = cm(1, 2, 0, NULL);
      memset(st, 0, sizeof st); ((XGet)(void *)ga(0x10008EA0u))(0, st); p2 = cm(1, 2, 0, NULL);
      pad(-1, NULL, NULL, NULL); cm(-1, 0, 0, NULL); while (cm(-1, 0, 0, NULL) != 1) cm(-1, 0, 1, NULL);
    }
    *en = en0; *fp = fp0;
    snprintf(what, sizeof what, "hbmod: L1/R1 paging: page %d, after R1 %d (2), R1 still held %d (2); the game read buttons %04x (0000)", p0, p1, p2, b1);
    check(pad && cm && p0 == 1 && p1 == 2 && p2 == 2 && b1 == 0, what); }
  { /* (6 Dec) the picker's role and scope (Petit Trois's lists and rules): Apururu a Healer, Zeid II a Tank, Someone Other;
       Curaga (party 4) AoE, Cure (63: self, player, party, ally, enemy) Single, Firaga (enemy 32) AoE, Comet (32) AoE
       (its list), Stone (32) Single, Provoke (32) Single, Berserk (self 1) Self */
    void (*rs)(const char *, int, char *, char *) = (void (*)(const char *, int, char *, char *))(void *)GetProcAddress(m, "hb_test_role_scope");
    char r1[16] = "", r2[16] = "", r3[16] = "", sc[7][8] = { "" }, d[16];
    const char *nm[7] = { "Curaga", "Cure", "Firaga", "Comet", "Stone", "Provoke", "Berserk" }; int tg[7] = { 4, 63, 32, 32, 32, 32, 1 };
    if (rs) { rs("Apururu", 0, r1, d); rs("Zeid II", 0, r2, d); rs("Someone", 0, r3, d); for (int q = 0; q < 7; q++) rs(nm[q], tg[q], d, sc[q]); }
    snprintf(what, sizeof what, "hbmod: picker roles %s, %s, %s (Healer, Tank, Other); scopes %s %s %s %s %s %s %s (AoE Single AoE AoE Single Single Self)",
             r1, r2, r3, sc[0], sc[1], sc[2], sc[3], sc[4], sc[5], sc[6]);
    check(rs && !strcmp(r1, "Healer") && !strcmp(r2, "Tank") && !strcmp(r3, "Other") && !strcmp(sc[0], "AoE") && !strcmp(sc[1], "Single") &&
          !strcmp(sc[2], "AoE") && !strcmp(sc[3], "AoE") && !strcmp(sc[4], "Single") && !strcmp(sc[5], "Single") && !strcmp(sc[6], "Self"), what); }
  { /* the game's macros (hb_mode 1, the default): TextInputFiles_QueueEntry (0x101A1C60, thiscall, entry 0-19) through its
       entry. Entry 1 (palette 1, macro 2) -> bar 2 slot 2, field's "hb env battle": taken, the game's code not run (+0x21C4
       left as it was); entry 10 (palette 2, macro 1) -> bar 3, which hotbar.txt has not: the game's own QueueEntry runs
       and copies entry 10 (its first line at +4 of the entry, entry n at +4 + n * 0x17C) to the running one at +0x2048 */
    typedef uint32_t (__thiscall *QueueFn)(void *, int);
    void (*mac)(long *, long *) = (void (*)(long *, long *))(void *)GetProcAddress(m, "hb_test_macros");
    static uint8_t tif[0x2400]; memset(tif, 0, sizeof tif); *(uint32_t *)(tif + 0x21C4) = 0xFFFFFFFFu;
    strcpy((char *)tif + 4 + 10 * 0x17C + 4, "/sit");
    long t0 = 0, p0 = 0, t1 = 0, p1 = 0; if (mac) mac(&t0, &p0);
    int e0 = env(-1);
    uint32_t q1 = ((QueueFn)(void *)ga(0x101A1C60u))(tif, 1); HB_FRAME(); int e1 = env(-1); uint32_t run1 = *(uint32_t *)(tif + 0x21C4);
    uint32_t q2 = ((QueueFn)(void *)ga(0x101A1C60u))(tif, 10); if (mac) mac(&t1, &p1);
    snprintf(what, sizeof what, "hbmod: macros: QueueEntry(1) returned %u (1), the set %d -> %d (0 -> 1: bar 2 slot 2 ran), +0x21C4 %08x (ffffffff: the game's code not run); "
             "QueueEntry(10) returned %u (1), +0x21C4 %u (0), the running entry's line \"%s\" (/sit: the game's code ran); taken %ld, passed %ld (1, 1)",
             q1, e0, e1, run1, q2, *(uint32_t *)(tif + 0x21C4), (char *)tif + 0x2048 + 4, t1 - t0, p1 - p0);
    check(mac && *(uint8_t *)ga(0x101A1C60u) == 0xE9 && q1 == 1 && e0 == 0 && e1 == 1 && run1 == 0xFFFFFFFFu && q2 == 1 && *(uint32_t *)(tif + 0x21C4) == 0 &&
          !strcmp((char *)tif + 0x2048 + 4, "/sit") && t1 - t0 == 1 && p1 - p0 == 1, what);
    /* the game's macro palettes in hotbar mode: MenuMng_OpenByName (0x1015E350, thiscall) through its entry with
       "menu    mcr1pall" and "menu    mcr2pall": refused (0) by the mod, counted. (In macro mode the call goes on to the
       game's code, which the host's empty menu manager cannot run: not called here.) */
    typedef int (__thiscall *OpenFn)(void *, char *, uint32_t, uint32_t);
    long (*pal)(void) = (long (*)(void))(void *)GetProcAddress(m, "hb_test_palettes");
    char p1n[] = "menu    mcr1pall", p2n[] = "menu    mcr2pall";
    long pc0 = pal ? pal() : -1;
    int o1 = ((OpenFn)(void *)ga(0x1015E350u))(mng, p1n, 1, 0), o2 = ((OpenFn)(void *)ga(0x1015E350u))(mng, p2n, 1, 0);
    long pc1 = pal ? pal() : -1;
    snprintf(what, sizeof what, "hbmod: hotbar mode: MenuMng_OpenByName(\"%s\") returned %d, (\"%s\") %d (0, 0); refused %ld (2)", p1n, o1, p2n, o2, pc1 - pc0);
    check(pal && *(uint8_t *)ga(0x1015E350u) == 0xE9 && o1 == 0 && o2 == 0 && pc1 - pc0 == 2, what);
    typedef int (__cdecl *RunFn)(char *, uint32_t); char ml[] = "/htb mode macro"; char cwd[MAX_PATH], ini[MAX_PATH + 20];
    int rr = ((RunFn)(void *)ga(0x10080DC0u))(ml, 0);
    for (int f = 0; f < 31; f++) IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL);   /* (18 Dec, kit API 7: the file within 30 frames) */
    GetCurrentDirectoryA(sizeof cwd, cwd); snprintf(ini, sizeof ini, "%s\\xikit_mods.ini", cwd);
    int md = GetPrivateProfileIntA("hotbar", "hb_mode", -1, ini);
    snprintf(what, sizeof what, "hbmod: \"/htb mode macro\": returned %d (0), hb_mode in xikit_mods.ini %d (0)", rr, md); check(rr == 0 && md == 0, what);
  }
  { /* (29 Nov) Petit Trois's commands and layout mode (/htb move): set, rename, clear; slots dragged onto slots and off
       the bars; a bar's handle; the picker's tabs, list and an action dropped on a slot; a bar dragged. The slots go to
       hotbar_slots_war.txt, the bars to hotbar_layout.txt */
    typedef int (__cdecl *RunFn)(char *, uint32_t); typedef void (__attribute__((thiscall)) *CurFn2)(void *);
    int (*hnd)(int, int, float *) = (int (*)(int, int, float *))(void *)GetProcAddress(m, "hb_test_handle");
    int (*pkr)(int, float *) = (int (*)(int, float *))(void *)GetProcAddress(m, "hb_test_pk_rect");
    int (*pick)(int *, char *, int) = (int (*)(int *, char *, int))(void *)GetProcAddress(m, "hb_test_pick");
    int (*edit)(void) = (int (*)(void))(void *)GetProcAddress(m, "hb_test_edit");
    check(hnd && pkr && pick && edit, "hbmod: layout mode's test exports");
    #define RUNL(t) do { char _l[] = t; ((RunFn)(void *)ga(0x10080DC0u))(_l, 0); HB_FRAME(); } while (0)
    #define AT(x_, y_) do { *(int *)(cursor + 4) = (int)(x_); *(int *)(cursor + 8) = (int)(y_); } while (0)
    #define PRESS() do { ((CurFn2)(void *)ga(0x10124930u))(cursor); HB_FRAME(); } while (0)
    #define RELEASE() do { ((CurFn2)(void *)ga(0x101249E0u))(cursor); HB_FRAME(); } while (0)
    char lab[48], l0[200]; int nl, ic, mp;
    env(1); RUNL("/htb set 1 3 ma Cure stpc My_Cure");
    slot(1, 3, lab, l0, &nl, &ic, &mp);
    snprintf(what, sizeof what, "hbmod: \"/htb set 1 3 ma Cure stpc My_Cure\": 1.3 \"%s\" -> \"%s\", MP %d (My Cure, /ma \"Cure\" <stpc>, 8)", lab, l0, mp);
    check(!strcmp(lab, "My Cure") && !strcmp(l0, "/ma \"Cure\" <stpc>") && mp == 8, what);
    { FILE *sf = fopen("hotbar_slots_war.txt", "r"); char buf[2048] = ""; if (sf) { buf[fread(buf, 1, sizeof buf - 1, sf)] = 0; fclose(sf); }
      check(strstr(buf, "put battle 1.3 xiv|ma|Cure|stpc|My Cure|") != NULL, "hbmod: hotbar_slots_war.txt has \"put battle 1.3 xiv|ma|Cure|stpc|My Cure|\""); }
    RUNL("/htb rename 1 3 Heal_Me"); slot(1, 3, lab, l0, &nl, &ic, &mp);
    snprintf(what, sizeof what, "hbmod: \"/htb rename 1 3 Heal_Me\": 1.3 \"%s\" -> \"%s\" (Heal Me, the same line)", lab, l0);
    check(!strcmp(lab, "Heal Me") && !strcmp(l0, "/ma \"Cure\" <stpc>"), what);
    { /* (15 Dec, Prishe build plan 6.16) "bar n 8 cross": a spare bar 9 of 8 slots drawn as two diamonds (1-4 up, right,
         down, left; 5-8 Y, B, A, X), written to hotbar_layout.txt; "h" and "c4" give the row and two-row shapes back, the
         cross word gone from the file; the bar taken away after */
      float q[8][4]; int okr = 1; char lay[4096] = ""; FILE *lf;
      RUNL("/htb bar 9 8 cross");
      for (int i = 0; i < 8; i++) okr &= rect(9, i + 1, q[i]);
      #define CX(i) ((q[i][0] + q[i][2]) / 2)
      #define CY(i) ((q[i][1] + q[i][3]) / 2)
      int dia = okr && CX(0) == CX(2) && CY(1) == CY(3) && CY(0) < CY(1) && CY(2) > CY(1) && CX(3) < CX(0) && CX(1) > CX(0)
                && CX(4) == CX(6) && CY(4) < CY(5) && CY(6) > CY(5) && CX(7) < CX(4) && CX(5) > CX(4) && CX(7) > CX(1) && CY(5) == CY(1);
      lf = fopen("hotbar_layout.txt", "r"); if (lf) { lay[fread(lay, 1, sizeof lay - 1, lf)] = 0; fclose(lf); }
      int saved = strstr(lay, "bar 9 8 ") && strstr(strstr(lay, "bar 9 8 "), "cross") && strchr(strstr(lay, "bar 9 8 "), '\n') > strstr(strstr(lay, "bar 9 8 "), "cross");
      RUNL("/htb bar 9 8 h"); for (int i = 0; i < 8; i++) rect(9, i + 1, q[i]);
      int row = CY(0) == CY(7) && CY(0) == CY(4) && CX(0) < CX(1) && CX(6) < CX(7);
      lay[0] = 0; lf = fopen("hotbar_layout.txt", "r"); if (lf) { lay[fread(lay, 1, sizeof lay - 1, lf)] = 0; fclose(lf); }
      char *l9 = strstr(lay, "bar 9 8 "), *e9 = l9 ? strchr(l9, '\n') : NULL, *c9 = l9 ? strstr(l9, "cross") : NULL; int gone = l9 && (!c9 || (e9 && c9 > e9));
      RUNL("/htb bar 9 8 c4"); for (int i = 0; i < 8; i++) rect(9, i + 1, q[i]);
      int two = CY(0) == CY(3) && CY(4) > CY(0) && CX(4) == CX(0);
      #undef CX
      #undef CY
      RUNL("/htb bar 9 off");
      snprintf(what, sizeof what, "hbmod: bar 9 8 cross: two diamonds %d, \"cross\" kept in hotbar_layout.txt %d; h: one row %d, cross gone from the file %d; c4: two rows of 4 %d",
               dia, saved, row, gone, two);
      check(dia && saved && row && gone && two, what); }
    RUNL("/htb move"); check(edit() == 1, "hbmod: \"/htb move\": layout mode on");
    int runs0 = state(&nb, &ns, last, sizeof last);
    float r[4], r2[4];
    rect(1, 3, r); rect(1, 1, r2);
    AT((r[0] + r[2]) / 2, (r[1] + r[3]) / 2); PRESS(); AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); HB_FRAME(); RELEASE();
    char la[48], lb[48]; slot(1, 1, la, l0, &nl, &ic, &mp); slot(1, 3, lb, l0, &nl, &ic, &mp);
    snprintf(what, sizeof what, "hbmod: layout mode: 1.3 dragged onto 1.1: 1.1 \"%s\", 1.3 \"%s\" (Heal Me, Heal: swapped); nothing ran", la, lb);
    check(!strcmp(la, "Heal Me") && !strcmp(lb, "Heal"), what);
    AT((r[0] + r[2]) / 2, (r[1] + r[3]) / 2); PRESS(); AT(600, 450); HB_FRAME(); RELEASE();
    int u = slot(1, 3, lb, l0, &nl, &ic, &mp);
    snprintf(what, sizeof what, "hbmod: layout mode: 1.3 dragged off the bars: emptied (%d, 0)", u); check(u == 0, what);
    float w0 = r[2] - r[0]; rect(1, 0, r); w0 = r[2] - r[0];
    hnd(1, 3, r2); AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); PRESS(); RELEASE();
    rect(1, 0, r);
    { FILE *lf = fopen("hotbar_layout.txt", "r"); char buf[1024] = ""; if (lf) { buf[fread(buf, 1, sizeof buf - 1, lf)] = 0; fclose(lf); }
      snprintf(what, sizeof what, "hbmod: bar 1's handle +: the bar %.0f px wide (was %.0f: a slot more); hotbar_layout.txt has \"bar 1 4 100 100 c4\" (one row of 4)", r[2] - r[0], w0);
      check(r[2] - r[0] > w0 && strstr(buf, "bar 1 4 100 100 c4\n") != NULL, what); }
    int tab; char first[48];
    pkr(11, r2); AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); PRESS(); RELEASE();
    int nt = pick(&tab, first, sizeof first);
    snprintf(what, sizeof what, "hbmod: the picker's Trusts tab: tab %d, %d action(s), the first \"%s\" (1, 1, Shantotto)", tab, nt, first);
    check(tab == 1 && nt == 1 && !strcmp(first, "Shantotto"), what);
    pkr(10, r2); AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); PRESS(); RELEASE();
    int nm = pick(&tab, first, sizeof first);
    snprintf(what, sizeof what, "hbmod: the picker's Magic tab: %d action(s), the first \"%s\" (2, Cure: Cure and Stone, no trusts; no job known in the test, so no level filter)", nm, first);
    check(tab == 0 && nm == 2 && !strcmp(first, "Cure"), what);
    pkr(100, r2); rect(1, 4, r);
    AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); PRESS(); AT((r[0] + r[2]) / 2, (r[1] + r[3]) / 2); HB_FRAME(); RELEASE();
    u = slot(1, 4, lb, l0, &nl, &ic, &mp);
    snprintf(what, sizeof what, "hbmod: the picker's Cure dropped on 1.4: %d \"%s\" -> \"%s\" (1, Cure, /ma \"Cure\" <t>: Cure's targets 63 hold Enemy, so Petit Trois's rule gives t)", u, lb, l0);
    check(u == 1 && !strcmp(lb, "Cure") && !strcmp(l0, "/ma \"Cure\" <t>"), what);
    rect(1, 0, r); hnd(1, 0, r2);
    AT(r2[0] + 2, r2[1] + 2); PRESS(); AT(r2[0] + 42, r2[1] + 22); HB_FRAME(); RELEASE();
    float rn[4]; rect(1, 0, rn);
    { FILE *lf = fopen("hotbar_layout.txt", "r"); char buf[1024] = ""; if (lf) { buf[fread(buf, 1, sizeof buf - 1, lf)] = 0; fclose(lf); }
      snprintf(what, sizeof what, "hbmod: bar 1 dragged by its handle 40,20 px: now at %.0f,%.0f (240,220); hotbar_layout.txt has \"bar 1 4 120 110 c4\"", rn[0], rn[1]);
      check(rn[0] == r[0] + 40 && rn[1] == r[1] + 20 && strstr(buf, "bar 1 4 120 110 c4\n") != NULL, what); }
    int runs1 = state(&nb, &ns, last, sizeof last);
    snprintf(what, sizeof what, "hbmod: in layout mode presses on slots ran nothing (%d runs, %d before)", runs1, runs0); check(runs1 == runs0, what);
    RUNL("/htb move"); check(edit() == 0, "hbmod: \"/htb move\" again: layout mode off");
    RUNL("/htb clear 1 4"); u = slot(1, 4, lb, l0, &nl, &ic, &mp);
    snprintf(what, sizeof what, "hbmod: \"/htb clear 1 4\": emptied (%d, 0)", u); check(u == 0, what);
    remove("hotbar_layout.txt"); remove("hotbar_slots_war.txt");
    /* (29 Nov) bar shapes (FFXIV's 12x1 .. 1x12): /htb bar 2 4 c2 makes bar 2 two by two; the handle's shape steps it */
    RUNL("/htb bar 2 4 c2"); float s1[4], s2[4], s3[4];
    rect(2, 1, s1); rect(2, 2, s2); rect(2, 3, s3);
    snprintf(what, sizeof what, "hbmod: \"/htb bar 2 4 c2\": slot 2 right of slot 1 (%.0f > %.0f, same row %.0f), slot 3 under slot 1 (%.0f > %.0f, same column %.0f)", s2[0], s1[0], s2[1], s3[1], s1[1], s3[0]);
    check(s2[0] > s1[0] && s2[1] == s1[1] && s3[1] > s1[1] && s3[0] == s1[0], what);
    RUNL("/htb move"); hnd(2, 1, r2); AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); PRESS(); RELEASE(); RUNL("/htb move");
    rect(2, 1, s1); rect(2, 2, s2);
    { FILE *lf = fopen("hotbar_layout.txt", "r"); char buf[1024] = ""; if (lf) { buf[fread(buf, 1, sizeof buf - 1, lf)] = 0; fclose(lf); }
      snprintf(what, sizeof what, "hbmod: bar 2's shape handle: 2x2 -> 1x4 (slot 2 under slot 1: %.0f > %.0f, same column); hotbar_layout.txt has \"bar 2 4 10 10 c1\"", s2[1], s1[1]);
      check(s2[1] > s1[1] && s2[0] == s1[0] && strstr(buf, "bar 2 4 10 10 c1\n") != NULL, what); }
    /* shared bars: their slots go to hotbar_slots.txt, for every job */
    RUNL("/htb bar 1 4 shared"); RUNL("/htb set 1 1 ma Cure t");
    { FILE *a1 = fopen("hotbar_slots.txt", "r"), *a2 = fopen("hotbar_slots_war.txt", "r"); char b1[1024] = "", b2[1024] = "";
      if (a1) { b1[fread(b1, 1, sizeof b1 - 1, a1)] = 0; fclose(a1); } if (a2) { b2[fread(b2, 1, sizeof b2 - 1, a2)] = 0; fclose(a2); }
      slot(1, 1, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: bar 1 shared: \"/htb set 1 1 ma Cure t\" in hotbar_slots.txt (%d), not in hotbar_slots_war.txt (%d); 1.1 \"%s\"", strstr(b1, "put battle 1.1 xiv|ma|Cure|t||") != NULL, strstr(b2, "1.1") != NULL, lb);
      check(strstr(b1, "put battle 1.1 xiv|ma|Cure|t||") != NULL && strstr(b2, "1.1") == NULL && !strcmp(lb, "Cure"), what); }
    /* tooltips: Petit Trois's lines (text_formatter.lua) from the tables and descriptions */
    int (*tip)(int, int, char *, int) = (int (*)(int, int, char *, int))(void *)GetProcAddress(m, "hb_test_tip");
    int (*sst)(int, int, int *) = (int (*)(int, int, int *))(void *)GetProcAddress(m, "hb_test_slotstate");
    check(tip && sst, "hbmod: the tooltip's and the slot state's test exports");
    RUNL("/htb set 1 2 ws Fast_Blade t"); RUNL("/htb set 1 3 ja Provoke t");
    static char tt[2048];
    tip(1, 1, tt, sizeof tt);
    snprintf(what, sizeof what, "hbmod: Cure's tooltip: [Cure], Target, the description, Range 20.4y and MP Cost 8MP, Cast 2s Recast 5s (%s)", tt);
    check(strstr(tt, "[Cure]   Target: <t>") && strstr(tt, "Restores target's HP.") && strstr(tt, "Range: 20.4y    MP Cost: 8MP") && strstr(tt, "Cast: 2s    Recast: 5s"), what);
    tip(1, 2, tt, sizeof tt);
    snprintf(what, sizeof what, "hbmod: Fast Blade's tooltip: its description (ability_descriptions [32]), SC: Scission, Range 3.4y (%s)", tt);
    check(strstr(tt, "[Fast Blade]") && strstr(tt, "Delivers a two-hit attack.") && strstr(tt, "SC: Scission") && strstr(tt, "Range: 3.4y"), what);
    tip(1, 3, tt, sizeof tt);
    snprintf(what, sizeof what, "hbmod: Provoke's tooltip: its description (ability_descriptions [35 + 512]), Range 16.4y (%s)", tt);
    check(strstr(tt, "[Provoke]") && strstr(tt, "Goads an enemy into attacking you.") && strstr(tt, "Range: 16.4y"), what);
    /* the slot state from the game's code: with no abilities' table, Provoke is not confirmed (rec -1 after the check) and
       keeps Petit Trois's recast_id; then the table with record 0x223 (35 + 0x200: id 35, type 1, timer 5) and the recast
       object 0x10666EC0 with timer 5 at 600 ticks: the game's record, its countdown, its check (2: recast) */
    int o7[7];
    HB_FRAME(); sst(1, 3, o7);
    snprintf(what, sizeof what, "hbmod: Provoke with no abilities' table: kind %d, record %d (2, -2: not checked yet); its timer by Petit Trois's recast_id", o7[0], o7[1]);
    check(o7[0] == 2 && o7[1] == -2, what);
    void **pab = (void **)ga(0x1066714Cu); void *kab = *pab; static uint8_t abt[0xB00 * 0x30]; memset(abt, 0, sizeof abt); *pab = abt;
    uint8_t *rec = abt + 0x223 * 0x30; *(uint16_t *)rec = 35; rec[2] = 1; *(uint16_t *)(rec + 8) = 5; rec[0xF] = 1;
    uint8_t *ro = (uint8_t *)ga(0x10666EC0u), kro[0x180]; memcpy(kro, ro, sizeof kro);
    for (int e = 0; e < 0x1F; e++) { ro[e * 8 + 2] = 0; ro[e * 8 + 3] = 0xFF; *(int16_t *)(ro + e * 8 + 4) = 0; }
    ro[3] = 5; *(int *)(ro + 0xF8) = 600;
    RUNL("/htb set 1 3 ja Provoke t");                              /* (the slot set again: its state checked afresh) */
    for (int f = 0; f < 7; f++) HB_FRAME();
    sst(1, 3, o7);
    /* (the game's check gives 1 here: this host has no player entry, NetCellFont_SetByte9800AndGetEntry(0); its 2 and 0 for
       a running and an ended recast are checked in staterun, which has one) */
    snprintf(what, sizeof what, "hbmod: Provoke with the game's table: kind %d, record 0x%X (0x223), ticks %d (600), total %d, charges %d (-1), state %d (1: the game's check, no player entry here)", o7[0], o7[1], o7[2], o7[3], o7[4], o7[6]);
    check(o7[0] == 2 && o7[1] == 0x223 && o7[2] == 600 && o7[3] == 600 && o7[4] == -1 && o7[6] == 1, what);
    tip(1, 3, tt, sizeof tt);
    snprintf(what, sizeof what, "hbmod: Provoke's tooltip has \"Recast: 10\" and the game's answer \"Cannot use now: not there (the game's check: 1)\" (%s)", tt);
    check(strstr(tt, "Recast: 10") && strstr(tt, "Cannot use now: not there (the game's check: 1)"), what);
    *(int *)(ro + 0xF8) = 300; for (int f = 0; f < 7; f++) HB_FRAME(); sst(1, 3, o7);
    snprintf(what, sizeof what, "hbmod: the countdown at 300: ticks %d, total %d (300, 600: the sweep half)", o7[2], o7[3]); check(o7[2] == 300 && o7[3] == 600, what);
    *(int *)(ro + 0xF8) = 0; for (int f = 0; f < 7; f++) HB_FRAME(); sst(1, 3, o7);
    snprintf(what, sizeof what, "hbmod: the countdown at 0: ticks %d (0), total %d (0: no sweep)", o7[2], o7[3]); check(o7[2] == 0 && o7[3] == 0, what);
    /* a record that does not match (id 99 at 0x223): not the game's record, not dimmed */
    *(uint16_t *)rec = 99; RUNL("/htb clear 1 3"); RUNL("/htb set 1 3 ja Provoke t"); for (int f = 0; f < 7; f++) HB_FRAME(); sst(1, 3, o7);
    snprintf(what, sizeof what, "hbmod: record 0x223 with id 99: record %d (-1: not the same, Petit Trois's recast_id kept), state %d (-1)", o7[1], o7[6]);
    check(o7[1] == -1 && o7[6] == -1, what);
    memcpy(ro, kro, sizeof kro); *pab = kab;
    /* the picker's Ability and WSkills tabs by the game's lists: game state +0x2CDE8 (one bit a record; +0x2CF49 and
       +0x2CF4A set when they came): record 0x223 (Provoke, 35 + 0x200) and 32 (Fast Blade) on; Sic (255 + 0x200) off */
    RUNL("/htb move");
    int tab2; char first2[48];
    pkr(12, r2); AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); PRESS(); RELEASE();
    int na0 = pick(&tab2, first2, sizeof first2);
    uint8_t **gsp2 = (uint8_t **)ga(0x104DFD98u); uint8_t *kgs = *gsp2; static uint8_t gst2[0x30000]; memset(gst2, 0, sizeof gst2); *gsp2 = gst2;
    gst2[0x2CDE8 + (0x223 >> 3)] |= 1 << (0x223 & 7); gst2[0x2CDE8 + (32 >> 3)] |= 1 << (32 & 7); gst2[0x2CF49] = gst2[0x2CF4A] = 1;
    int na1 = pick(&tab2, first2, sizeof first2);
    snprintf(what, sizeof what, "hbmod: the picker's Ability tab: %d before the game's list (3: Provoke, Sic, Geocrush; not Foot Kick, a Monster row), %d after it, the first \"%s\" (1, Provoke)", na0, na1, first2);
    check(tab2 == 2 && na0 == 3 && na1 == 1 && !strcmp(first2, "Provoke"), what);
    pkr(13, r2); AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); PRESS(); RELEASE();
    int nw = pick(&tab2, first2, sizeof first2);
    snprintf(what, sizeof what, "hbmod: the picker's WSkills tab by the game's list: %d, \"%s\" (1, Fast Blade)", nw, first2);
    check(tab2 == 3 && nw == 1 && !strcmp(first2, "Fast Blade"), what);
    gst2[0x2CDE8 + (32 >> 3)] = 0; nw = pick(&tab2, first2, sizeof first2);
    snprintf(what, sizeof what, "hbmod: Fast Blade's bit off: %d weapon skills (0)", nw); check(nw == 0, what);
    *gsp2 = kgs; RUNL("/htb move");
    /* (29 Nov) skillchains: a message 0x028 built field by field as the game's reader reads it (LSB first from byte 5:
       actor 32, targets 6, 4, category 4, param 32, 32; a target's id 32 and actions 4; an action's 3, 2, 12, 5, 5, param 17,
       message 10, 31, the added effect's and the spike's flag bits), parsed by the game's own 0x1018CA40 (thiscall (status,
       message + 4), ret 4: data/purges.json) into a status the game's 0x1018C610 made: the parser hands the record to
       fn_1018D170, which the hotbar hooks. Petit Trois's rules then: Burning Blade (Liquefaction), 3 s .. 10 s later Fast
       Blade (Scission) makes Scission (level 1); Stone (earth) bursts on it for 10 s. */
    { void (*sct)(unsigned, int, long *, long *) = (void (*)(unsigned, int, long *, long *))(void *)GetProcAddress(m, "hb_test_sc");
      int (*scs)(int, int, char *, int, int *) = (int (*)(int, int, char *, int, int *))(void *)GetProcAddress(m, "hb_test_scslot");
      void (*clk)(int) = (void (*)(int))(void *)GetProcAddress(m, "hb_test_clock");
      check(sct && scs && clk, "hbmod: the skillchain test exports");
      typedef void *(__attribute__((fastcall)) *StCtor)(void *);
      typedef int (__attribute__((thiscall)) *Parse)(void *, void *);
      RUNL("/htb set 1 1 ma Stone t"); RUNL("/htb set 1 2 ws Fast_Blade t");
      const unsigned tgt = 0x01020304u; long seen0 = 0, used0 = 0, seen1 = 0, used1 = 0;
      sct(tgt, 0, &seen0, &used0);
      int hooked_sc = 0; { FILE *lf = fopen("xikit.log", "r"); char lb2[512]; if (lf) { while (fgets(lb2, sizeof lb2, lf)) if (strstr(lb2, "fn_1018D170") && strstr(lb2, "refused")) hooked_sc = -1; fclose(lf); } }
      check(hooked_sc == 0, "hbmod: the action message hook (fn_1018D170) taken (no \"refused\" line in xikit.log)");
      #define SC_ACT(param_, msg_) do { static uint8_t pk[256]; memset(pk, 0, sizeof pk); int bp = 5 * 8; \
        uint32_t fv[] = { 0x0A0B0C0Du, 1, 0, 3, (param_), 0, tgt, 1, 0, 0, 0, 0, 0, 0, (msg_), 0, 0, 0 }; \
        int fw[] = { 32, 6, 4, 4, 32, 32, 32, 4, 3, 2, 12, 5, 5, 17, 10, 31, 1, 1 }; \
        for (int f_ = 0; f_ < (int)(sizeof fw / sizeof fw[0]); f_++) for (int k_ = 0; k_ < fw[f_]; k_++, bp++) if ((fv[f_] >> k_) & 1) pk[bp >> 3] |= (uint8_t)(1 << (bp & 7)); \
        static uint8_t st[16]; ((StCtor)(void *)ga(0x1018C610u))(st); ((Parse)(void *)ga(0x1018CA40u))(st, pk + 4); } while (0)
      host_allocator(1);
      SC_ACT(33, 185);                                                   /* Burning Blade, message 185 (a weapon skill's, Petit Trois's number) */
      sct(tgt, 0, &seen1, &used1);
      snprintf(what, sizeof what, "hbmod: the game's parser handed the record to the hook: seen %ld -> %ld, used %ld -> %ld (one more each)", seen0, seen1, used0, used1);
      check(seen1 == seen0 + 1 && used1 == used0 + 1, what);
      char pr[24]; int lvl = 0, r0 = scs(1, 2, pr, sizeof pr, &lvl);
      snprintf(what, sizeof what, "hbmod: Fast Blade at once after Burning Blade: %d (0: under 3 s, no chain)", r0); check(r0 == 0, what);
      clk(4000); r0 = scs(1, 2, pr, sizeof pr, &lvl);
      snprintf(what, sizeof what, "hbmod: Fast Blade 4 s after: %d \"%s\" level %d (1, Scission, 1)", r0, pr, lvl); check(r0 == 1 && !strcmp(pr, "Scission") && lvl == 1, what);
      tip(1, 2, tt, sizeof tt);
      snprintf(what, sizeof what, "hbmod: Fast Blade's tooltip says \"Skillchain: Scission (level 1)\" (%s)", tt); check(strstr(tt, "Skillchain: Scission (level 1)") != NULL, what);
      r0 = scs(1, 1, pr, sizeof pr, &lvl);
      snprintf(what, sizeof what, "hbmod: Stone before a chain formed: %d (0)", r0); check(r0 == 0, what);
      SC_ACT(32, 185);                                                   /* Fast Blade lands: Scission forms */
      r0 = scs(1, 1, pr, sizeof pr, &lvl);
      snprintf(what, sizeof what, "hbmod: Stone after Scission formed: %d (2: a magic burst, earth)", r0); check(r0 == 2, what);
      /* (29 Nov) the rest of Petit Trois's: a blood pact rage that bloodpacts.lua calls magic bursts by its element (Geocrush,
         earth); a BST pet's command (Foot Kick, type Monster) chains as the monster ability 3840 of that name in Windower's
         res\monster_abilities.lua (Reverberation: Scission -> Reverberation, level 1); a monster ability's id (3840)
         in a weapon skill's message applies its properties */
      RUNL("/htb set 1 3 ja Geocrush t"); RUNL("/htb set 1 4 ja Foot_Kick t");
      r0 = scs(1, 3, pr, sizeof pr, &lvl);
      snprintf(what, sizeof what, "hbmod: Geocrush after Scission formed: %d (2: a magic burst, its bloodpacts.lua row magic)", r0); check(r0 == 2, what);
      r0 = scs(1, 4, pr, sizeof pr, &lvl);
      snprintf(what, sizeof what, "hbmod: Foot Kick at once after Fast Blade: %d (0: under 3 s)", r0); check(r0 == 0, what);
      clk(4000); r0 = scs(1, 4, pr, sizeof pr, &lvl);
      snprintf(what, sizeof what, "hbmod: Foot Kick (the pet's, as Windower's monster ability 3840) 4 s after: %d \"%s\" level %d (1, Reverberation, 1)", r0, pr, lvl);
      check(r0 == 1 && !strcmp(pr, "Reverberation") && lvl == 1, what);
      SC_ACT(3840, 185);                                                 /* the pet's Foot Kick lands: Reverberation forms */
      char scp[64] = ""; int (*scprops)(char *, int) = (int (*)(char *, int))(void *)GetProcAddress(m, "hb_test_scprops");
      if (scprops) scprops(scp, sizeof scp);
      r0 = scs(1, 1, pr, sizeof pr, &lvl);
      snprintf(what, sizeof what, "hbmod: after monster ability 3840: the target's property \"%s\" (Reverberation), Stone %d (0: earth does not burst on it)", scp, r0);
      check(!strcmp(scp, "Reverberation") && r0 == 0, what);
      SC_ACT(32, 15);                                                    /* (message 15, not a weapon skill's: seen, not used) */
      host_allocator(0);
      sct(tgt, 0, &seen1, &used1);
      snprintf(what, sizeof what, "hbmod: a message 15 action: seen %ld, used %ld (seen +4, used +3)", seen1, used1); check(seen1 == seen0 + 4 && used1 == used0 + 3, what);
      RUNL("/htb sc");
      clk(11000); r0 = scs(1, 1, pr, sizeof pr, &lvl);
      snprintf(what, sizeof what, "hbmod: Stone 11 s after the chain: %d (0: the burst window is 10 s)", r0); check(r0 == 0, what);
      sct(0, -1, NULL, NULL);
      #undef SC_ACT
    }
    /* (29 Nov) items, from the game's inventory table (game state +0x9868 + (bag x 0x51 + index) x 0x2C: id, count) and
       Windower's items.lua: an item slot's count is bag 3's and bag 0's together (Petit Trois), its icon Petit Trois's
       images/icons/items/<id>.bmp; an autoitem slot is the first usable item whose name holds the filter, labelled as
       shorten_ability_name labels it; the main weapon's skill reads the job file's table of that name as a set. */
    { uint8_t **gsp = (uint8_t **)ga(0x104DFD98u); uint8_t *kgs = *gsp; static uint8_t gst[0x30000]; memset(gst, 0, sizeof gst); *gsp = gst;
      #define INV(bag_, idx_, id_, n_) do { uint8_t *e_ = gst + 0x9868 + ((bag_) * 0x51 + (idx_)) * 0x2C; *(uint16_t *)e_ = (id_); *(int32_t *)(e_ + 4) = (n_); } while (0)
      INV(0, 1, 4112, 12); INV(3, 1, 4112, 3); INV(0, 2, 16535, 1);
      int (*itm)(int, int, int *, int *) = (int (*)(int, int, int *, int *))(void *)GetProcAddress(m, "hb_test_item");
      void (*wpn)(int) = (void (*)(int))(void *)GetProcAddress(m, "hb_test_weapon");
      check(itm && wpn, "hbmod: the item test exports");
      RUNL("/htb set 1 1 item Potion me"); RUNL("/htb set 1 2 autoitem Pot");
      int iid = 0, icn = 0; itm(1, 1, &iid, &icn); slot(1, 1, lb, l0, &nl, &ic, &mp);
      { const char *ipath = NULL; (void)ipath; }
      snprintf(what, sizeof what, "hbmod: item slot Potion: id %d (4112, Windower's items.lua), count %d (15: 12 in bag 0, 3 in bag 3), icon %d", iid, icn, ic);
      check(iid == 4112 && icn == 15 && ic, what);
      itm(1, 2, &iid, &icn); slot(1, 2, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: autoitem \"Pot\": \"%s\" runs \"%s\", id %d (Potn, /item \"Potion\" <me>, 4112)", lb, l0, iid);
      check(!strcmp(lb, "Potn") && !strcmp(l0, "/item \"Potion\" <me>") && iid == 4112, what);
      INV(0, 1, 0, 0); INV(3, 1, 0, 0); INV(0, 3, 4128, 2); for (int f = 0; f < 31; f++) HB_FRAME();
      itm(1, 2, &iid, &icn); slot(1, 2, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: the Potions gone, an Ether there: autoitem \"Pot\" %s (none matches: the slot empty); item slot Potion count %d", nl ? l0 : "empty", (itm(1, 1, &iid, &icn), icn));
      check(nl == 0 && icn == 0, what);
      RUNL("/htb set 1 2 autoitem 1"); slot(1, 2, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: autoitem \"1\": \"%s\" (the first usable item: Ether)", l0); check(!strcmp(l0, "/item \"Ether\" <me>"), what);
      /* weapon switching: hotbar.txt reads the Sword set; a club as the main weapon reads Club too (2.4: BS, Club's) */
      slot(2, 4, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: 2.4 before a weapon: \"%s\" (FB, hotbar.txt's set Sword)", lb); check(!strcmp(lb, "FB"), what);
      wpn(17024); for (int f = 0; f < 31; f++) HB_FRAME(); slot(2, 4, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: the main weapon an Ash Club (skill 11): 2.4 \"%s\" (BS: the job file's Club table read as a set)", lb); check(!strcmp(lb, "BS"), what);
      wpn(-1); for (int f = 0; f < 31; f++) HB_FRAME(); slot(2, 4, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: no weapon again: 2.4 \"%s\" (FB: Club's table off)", lb); check(!strcmp(lb, "FB"), what);
      /* bstpet N: the N-th learned /pet ability that is not a PetCommand, by id (Foot Kick 672; Sic 255 is a PetCommand),
         by the game's learned list (game state +0x2CDE8, record id + 0x200) */
      gst[0x2CDE8 + ((672 + 0x200) >> 3)] |= 1 << ((672 + 0x200) & 7); gst[0x2CDE8 + ((255 + 0x200) >> 3)] |= 1 << ((255 + 0x200) & 7); gst[0x2CF49] = gst[0x2CF4A] = 1;
      RUNL("/htb set 1 1 bstpet 1"); slot(1, 1, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: bstpet 1: \"%s\" runs \"%s\" (FotKic, /ja \"Foot Kick\" <t>: Sic, a PetCommand, not counted)", lb, l0);
      check(!strcmp(lb, "FotKic") && !strcmp(l0, "/ja \"Foot Kick\" <t>"), what);
      RUNL("/htb set 1 2 bstpet 2"); slot(1, 2, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: bstpet 2: %s (empty: one pet ability learned)", nl ? l0 : "empty"); check(nl == 0, what);
      gst[0x2CDE8 + ((672 + 0x200) >> 3)] = 0; for (int f = 0; f < 31; f++) HB_FRAME(); slot(1, 1, lb, l0, &nl, &ic, &mp);
      snprintf(what, sizeof what, "hbmod: Foot Kick's bit off: bstpet 1 %s (empty, made again when the learned list changed)", nl ? l0 : "empty"); check(nl == 0, what);
      #undef INV
      RUNL("/htb clear 1 1"); RUNL("/htb clear 1 2");
      *gsp = kgs;
    }
    /* (29 Nov) Horizon's spells: /htb horizon on reads priv_res/horizon_spells.lua instead of spells.lua (the picker's
       Magic tab lists its spell "Horizon Glow"; Stone, only in spells.lua, is gone) */
    { RUNL("/htb horizon on"); RUNL("/htb move"); pkr(10, r2); AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); PRESS(); RELEASE();
      int tabh; char firsth[48]; int nh = pick(&tabh, firsth, sizeof firsth);
      snprintf(what, sizeof what, "hbmod: Horizon's spells: the Magic tab %d action(s), the first \"%s\" (2: Cure, Horizon Glow)", nh, firsth); check(nh == 2 && !strcmp(firsth, "Cure"), what);
      RUNL("/htb move"); RUNL("/htb horizon off");
      RUNL("/htb move"); pkr(10, r2); AT((r2[0] + r2[2]) / 2, (r2[1] + r2[3]) / 2); PRESS(); RELEASE(); nh = pick(&tabh, firsth, sizeof firsth); RUNL("/htb move");
      snprintf(what, sizeof what, "hbmod: Horizon's spells off: %d (2: Cure, Stone)", nh); check(nh == 2, what); }
    RUNL("/htb bar 1 4 own");
    remove("hotbar_layout.txt"); remove("hotbar_slots_war.txt"); remove("hotbar_slots.txt");
  }
  mng[0xB4] = 1;
  snprintf(what, sizeof what, "hbmod: the interface hidden (menu manager +0xB4 = 1): (220,220) hits %d (0)", over(220, 220)); check(over(220, 220) == 0, what);
  mng[0xB4] = 0;
  { /* (8 Dec, the owner's requests 1 to 4 and 7) the title screen, the lock button, the grip strips, the gauges together or split,
       the compact block previewed in layout mode */
    typedef int (__cdecl *RunFn)(char *, uint32_t); typedef void (__attribute__((thiscall)) *CurFn2)(void *);
    int (*edit)(void) = (int (*)(void))(void *)GetProcAddress(m, "hb_test_edit");
    int (*hnd)(int, int, float *) = (int (*)(int, int, float *))(void *)GetProcAddress(m, "hb_test_handle");
    int (*lockq)(float *, float *) = (int (*)(float *, float *))(void *)GetProcAddress(m, "hb_test_lock");
    int (*gq)(int, float *, float *) = (int (*)(int, float *, float *))(void *)GetProcAddress(m, "hb_test_gauge_rect");
    void (*cstrip)(float *) = (void (*)(float *))(void *)GetProcAddress(m, "hb_test_compact_strip");
    int (*cm)(int, int, int, int *) = (int (*)(int, int, int, int *))(void *)GetProcAddress(m, "hb_test_compact");
    void (*gj)(int, int) = (void (*)(int, int))(void *)GetProcAddress(m, "hb_test_gauge_job");
    check(edit && hnd && lockq && gq && cstrip && cm && gj, "hbmod: the 8 Dec test exports");
    #define RUNL(t) do { char _l[] = t; ((RunFn)(void *)ga(0x10080DC0u))(_l, 0); HB_FRAME(); } while (0)
    #define AT(x_, y_) do { *(int *)(cursor + 4) = (int)(x_); *(int *)(cursor + 8) = (int)(y_); } while (0)
    #define PRESS() do { ((CurFn2)(void *)ga(0x10124930u))(cursor); HB_FRAME(); } while (0)
    #define RELEASE() do { ((CurFn2)(void *)ga(0x101249E0u))(cursor); HB_FRAME(); } while (0)
    #define ATD(r_, dx_, dy_) AT(((r_)[0] + (r_)[2]) / 2 + (dx_), ((r_)[1] + (r_)[3]) / 2 + (dy_))
    #define OVM(r_) over((int)(((r_)[0] + (r_)[2]) / 2), (int)(((r_)[1] + (r_)[3]) / 2))
    /* a press in the middle of r_, moved by (dx_, dy_) and released */
    #define SETTLE() do { for (int f_ = 0; f_ < 40; f_++) HB_FRAME(); } while (0)     /* (the kit reads a changed setting within 30 frames) */
    #define DRAG(r_, dx_, dy_) do { ATD(r_, 0, 0); PRESS(); ATD(r_, dx_, dy_); HB_FRAME(); RELEASE(); } while (0)
    RUNL("/htb reload"); SETTLE();      /* (the earlier layout test removed hotbar_layout.txt: the bars are read again now, before any setting change does it mid-test) */
    float sl[4], lk[4], lks[4], lk2[4], lks2[4];
    /* 1: no player, no bars (and no hit, no key) */
    rect(1, 1, sl); int o_on = OVM(sl);
    *pidx = 0; HB_FRAME(); int o_off = OVM(sl);
    int rn0 = state(&nb, &ns, last, sizeof last); KDN(VK_F9); HB_FRAME(); KUP(VK_F9); HB_FRAMES4(); int rn1 = state(&nb, &ns, last, sizeof last);
    *pidx = 3; HB_FRAME(); int o_back = OVM(sl);
    snprintf(what, sizeof what, "hbmod: with the player's record index 0 (title screen): slot 1.1 hits %d (0; with a player %d, 101), F9 ran %d slots (0); with the index back %d (101)", o_off, o_on, rn1 - rn0, o_back);
    check(o_on == 101 && o_off == 0 && rn1 == rn0 && o_back == 101, what);
    /* 2: the lock button */
    int has = lockq(lk, lks); float lw = lk[2] - lk[0], lh = lk[3] - lk[1], bar1[4]; rect(1, 0, bar1);
    snprintf(what, sizeof what, "hbmod: the lock button %.0f,%.0f..%.0f,%.0f (%.0f x %.0f px: 14 units), left of bar 1 (at %.0f), hit %d (1003)", lk[0], lk[1], lk[2], lk[3], lw, lh, bar1[0], OVM(lk));
    check(has && lw > 20 && lw == lh && lk[2] < bar1[0] && OVM(lk) == 1003, what);
    ATD(lk, 0, 0); PRESS(); RELEASE(); int e1 = edit();
    snprintf(what, sizeof what, "hbmod: a click on the lock button: layout mode %d (1)", e1); check(e1 == 1, what);
    int ostrip = OVM(lks); DRAG(lks, 40, 20); lockq(lk2, lks2);
    snprintf(what, sizeof what, "hbmod: the lock's grip strip (hit %d, 1004) dragged 40,20 px: the button moved %.0f,%.0f (40,20), layout mode still %d (1)", ostrip, lk2[0] - lk[0], lk2[1] - lk[1], edit());
    check(ostrip == 1004 && lk2[0] - lk[0] == 40 && lk2[1] - lk[1] == 20 && edit() == 1, what);
    DRAG(lks2, -40, -20); lockq(lk2, lks2);                                  /* back where it was */
    check(lk2[0] == lk[0] && lk2[1] == lk[1], "hbmod: the lock button dragged back to its place");
    ATD(lk, 0, 0); PRESS(); ATD(lk, 1, 1); HB_FRAME(); RELEASE(); lockq(lk2, lks2);
    snprintf(what, sizeof what, "hbmod: the button pressed and released 1 px off (a click): layout mode %d (0), the button stayed (%.0f, %.0f)", edit(), lk2[0] - lk[0], lk2[1] - lk[1]);
    check(edit() == 0 && lk2[0] == lk[0] && lk2[1] == lk[1], what);
    DRAG(lk, -40, -20); int e2 = edit(); lockq(lk2, lks2); if (e2) { RUNL("/htb move"); }     /* outside layout mode a press turns it on, whatever follows */
    snprintf(what, sizeof what, "hbmod: pressing the lock button outside layout mode turns layout mode on (%d, 1); the button did not move (%.0f, 0)", e2, lk2[0] - lk[0]);
    check(e2 == 1 && lk2[0] == lk[0] && edit() == 0, what);
    /* 3: a bar's grip strip drags the bar */
    RUNL("/htb move"); float hs[4], bb0[4], bb1[4]; hnd(1, 5, hs); rect(1, 0, bb0); int ohs = OVM(hs); DRAG(hs, 30, 20); rect(1, 0, bb1);
    snprintf(what, sizeof what, "hbmod: bar 1's grip strip %.0f px wide (hit %d, 2005) dragged 30,20: the bar moved %.0f,%.0f (30,20)", hs[2] - hs[0], ohs, bb1[0] - bb0[0], bb1[1] - bb0[1]);
    check(hs[2] - hs[0] > 20 && ohs == 2005 && bb1[0] - bb0[0] == 30 && bb1[1] - bb0[1] == 20, what);
    hnd(1, 5, hs); DRAG(hs, -30, -20); rect(1, 0, bb1); check(bb1[0] == bb0[0] && bb1[1] == bb0[1], "hbmod: bar 1 dragged back by its grip strip");
    RUNL("/htb move");
    /* 4: the job gauges, split and together (SCH 99 with Dark Arts, Immanence and Sublimation: Complete: parts 2, 3 and 4) */
    uint16_t *stw = (uint16_t *)(uintptr_t)ga(0x10485A30u), ost[32]; memcpy(ost, stw, sizeof ost); memset(stw, 0, sizeof ost); stw[0] = 359; stw[1] = 470; stw[2] = 188;
    gj(20, 99); RUNL("/htb gauges split"); SETTLE(); RUNL("/htb move");
    float g2[4], g2s[4], g3[4], g3s[4], gu[4], gus[4], h2[4], h2s[4], h3[4], h3s[4];
    int on2 = gq(2, g2, g2s), on3 = gq(3, g3, g3s); int og = OVM(g2s);
    DRAG(g2s, 40, 10); gq(2, h2, h2s); gq(3, h3, h3s);
    snprintf(what, sizeof what, "hbmod: split: gem gauge (part 2) and stratagems (3) drawn (%d, %d); its strip hit %d (3002) dragged 40,10: the gems moved %.0f,%.0f (40,10), the stratagems %.0f,%.0f (0,0)",
             on2, on3, og, h2[0] - g2[0], h2[1] - g2[1], h3[0] - g3[0], h3[1] - g3[1]);
    check(on2 && on3 && og == 3002 && h2[0] - g2[0] == 40 && h2[1] - g2[1] == 10 && h3[0] == g3[0] && h3[1] == g3[1], what);
    RUNL("/htb gauges together"); SETTLE(); float k2[4], k2s[4], k3[4], k3s[4]; gq(2, k2, k2s); gq(3, k3, k3s); gq(7, gu, gus);
    snprintf(what, sizeof what, "hbmod: together: the gems' own offset (40,10) ignored: they are at %.0f,%.0f from where they began (0,0); the set's rectangle %.0f..%.0f holds both parts", k2[0] - g2[0], k2[1] - g2[1], gu[0], gu[2]);
    check(k2[0] == g2[0] && k2[1] == g2[1] && gu[0] <= k2[0] && gu[0] <= k3[0] && gu[2] >= k2[2] && gu[2] >= k3[2], what);
    int ogu = OVM(gus), ogp = OVM(g2); DRAG(gus, 26, 6); float m2[4], m2s[4], m3[4], m3s[4]; gq(2, m2, m2s); gq(3, m3, m3s);
    snprintf(what, sizeof what, "hbmod: together: the set's strip hit %d, a part's hit %d (3007 both), dragged 26,6 px: the gems moved %.0f,%.0f and the stratagems %.0f,%.0f (26,6 both)", ogu, ogp, m2[0] - k2[0], m2[1] - k2[1], m3[0] - k3[0], m3[1] - k3[1]);
    check(ogu == 3007 && ogp == 3007 && m2[0] - k2[0] == 26 && m2[1] - k2[1] == 6 && m3[0] - k3[0] == 26 && m3[1] - k3[1] == 6, what);
    { float u2[4], u2s[4]; gq(7, u2, u2s); DRAG(u2s, -26, -6); }                                 /* the set back */
    RUNL("/htb gauges split"); SETTLE(); gq(2, h2, h2s); DRAG(h2s, -40, -10); gq(2, k2, k2s);              /* and the gems */
    check(k2[0] == g2[0] && k2[1] == g2[1], "hbmod: the gauges back where they began");
    RUNL("/htb move"); gj(0, 0); memcpy(stw, ost, sizeof ost);
    /* 7: the compact block previewed in layout mode, with its arrows, a page flip and a drag by its strip */
    int pages = 0, pgc = cm(1, 2, 0, &pages); HB_FRAME(); RUNL("/htb move");
    float c11[4], c11b[4], cs[4], pg2r[4]; rect(1, 1, c11); cstrip(cs);
    float ax = c11[0] - 12.0f, ay = c11[1] + 2.0f; int oarr = over((int)ax, (int)ay), oslot = OVM(c11), ocs = OVM(cs);
    AT(ax, ay); PRESS(); RELEASE(); int pgf = cm(1, 2, 0, NULL); rect(2, 1, pg2r);
    while (cm(1, 2, 0, NULL) != 1) cm(1, 2, 1, NULL);
    cstrip(cs); DRAG(cs, -30, -20); rect(1, 1, c11b);
    int lkc = lockq(lk, lks);
    snprintf(what, sizeof what, "hbmod: compact in layout mode: page %d of %d, 1.1 on the screen at %.0f,%.0f, hit %d (101), over the arrow %d (1001), over its strip %d (-1); a press on the arrow flipped to page %d (2), 2.1 then at %.0f; "
             "the strip dragged -30,-20: the block moved %.0f,%.0f (-30,-20); the lock button %s at %.0f,%.0f", pgc, pages, c11[0], c11[1], oslot, oarr, ocs, pgf, pg2r[0], c11b[0] - c11[0], c11b[1] - c11[1], lkc ? "there" : "missing", lk[0], lk[1]);
    check(pgc == 1 && pages == 2 && c11[0] > 0 && c11[0] < 1280 && oslot == 101 && oarr == 1001 && ocs == -1 && pgf == 2 && pg2r[0] == c11[0] && c11b[0] - c11[0] == -30 && c11b[1] - c11[1] == -20 && lkc, what);
    cstrip(cs); DRAG(cs, 30, 20); rect(1, 1, c11b); check(c11b[0] == c11[0] && c11b[1] == c11[1], "hbmod: the compact block dragged back");
    RUNL("/htb move"); cm(-1, 0, 0, NULL); while (cm(-1, 0, 0, NULL) != 1) cm(-1, 0, 1, NULL);
    check(edit() == 0, "hbmod: layout mode off again after the 8 Dec checks");
    remove("hotbar_layout.txt");
  }
  { /* (6 Dec) 24 slots a bar now: "/htb bar 1 20" makes bar 1 twenty slots; its 20th is on the screen (last: it changes the layout) */
    RunLineFn run = (RunLineFn)(void *)ga(0x10080DC0u); char bl[] = "/htb bar 1 20"; run(bl, 0); HB_FRAME();
    float s20[4] = { 0 }; rect(1, 20, s20);
    snprintf(what, sizeof what, "hbmod: bar 1 of 20 slots: slot 20 at %.0f,%.0f (on the screen)", s20[0], s20[1]); check(s20[0] > 0 && s20[0] < 5000, what); }
  { /* (8 Dec) XK_LONGRUN: the bars drawn for many frames (longrun above) */
    LrCtx lc = { draw, mng }; LrWin a, b; int nw = longrun(dev, "hbmod", lr_frame, &lc, &a, &b); longrun_check("hbmod", nw, &a, &b); }
  focus(0); if (kw) DestroyWindow(kw);
  memcpy(mng, saved, sizeof saved); *pcur = oc; *pres = orr; memcpy(sr, osr, 8); *pidx = oidx; *ptab = otab;
  return 0;
}

/* a watchdog for finding where game code stops in a test: after `ms`, the main thread's EIP and the return-looking
   dwords on its stack (inside FFXiMain.dll) are printed, then the process ends */
static HANDLE g_wd_main; static DWORD g_wd_ms;
static DWORD WINAPI wd_thread(void *p) {
  (void)p; Sleep(g_wd_ms);
  SuspendThread(g_wd_main); CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_FULL;
  GetThreadContext(g_wd_main, &c);
  printf("  watchdog: main thread at eip %08lx (analysed %08lx), esp %08lx\n", (unsigned long)c.Eip, (unsigned long)(c.Eip - g_hrel), (unsigned long)c.Esp);
  uint32_t *sp = (uint32_t *)(uintptr_t)c.Esp; int n = 0;
  for (int i = 0; i < 2048 && n < 24; i++) { uint32_t v = sp[i]; if (v - g_hrel >= 0x10001000u && v - g_hrel < 0x10330000u) { printf("    [esp+%x] %08lx\n", i * 4, (unsigned long)(v - g_hrel)); n++; } }
  ExitProcess(3); return 0;
}
static LONG WINAPI wd_fault(EXCEPTION_POINTERS *e) {
  printf("  fault: code %08lx at %08lx (analysed %08lx), address %08lx\n", (unsigned long)e->ExceptionRecord->ExceptionCode,
         (unsigned long)(uintptr_t)e->ExceptionRecord->ExceptionAddress, (unsigned long)((uintptr_t)e->ExceptionRecord->ExceptionAddress - g_hrel),
         (unsigned long)(e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0));
  ExitProcess(4); return 0;
}
static void watchdog(DWORD ms) { SetUnhandledExceptionFilter(wd_fault); DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_wd_main, 0, FALSE, DUPLICATE_SAME_ACCESS); g_wd_ms = ms; CreateThread(NULL, 0, wd_thread, NULL, 0, NULL); }

/* ------------------------------------------------------------------------------------------------ fx2mod mode
   sdk/examples/effect_comfort.dll's per-effect control (effects.txt: "spel/fire 0"; fx_list=1): an element whose
   resource (element +0xFC, a handle) is chunk "fire" (type 5) under the scope "spel" (type 1, its parent at +0x28);
   the game's own YmElem_SetupDevice (0x100467E0) on it, then a white draw onto black is left out; the game's own
   YmElem_RestoreDevice (0x100472F0), then the same draw is drawn. Stand-ins: the processor (g_pProcessor: the game's
   CMoProcessorX87 vtable, a scratch matrix stack) and the CMoDX (g_pResourceMng) with the real device; the element
   has no fog (+0x10C bit 0x2000000), so SetupDevice does not ask the zone. */
typedef int (__thiscall *SetupFn)(void *, int);
typedef int (__thiscall *RestoreFn)(void *, int);
static uint32_t fx2_draw(IDirect3DDevice8 *dev, IDirect3DSurface8 *rt) {
  IDirect3DDevice8_SetRenderTarget(dev, rt, NULL); IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0);
  IDirect3DDevice8_SetRenderState(dev, D3DRS_ALPHABLENDENABLE, FALSE); IDirect3DDevice8_SetRenderState(dev, D3DRS_ZENABLE, FALSE);
  IDirect3DDevice8_SetRenderState(dev, D3DRS_LIGHTING, FALSE); IDirect3DDevice8_SetRenderState(dev, D3DRS_CULLMODE, D3DCULL_NONE);
  IDirect3DDevice8_SetRenderState(dev, D3DRS_FOGENABLE, FALSE); IDirect3DDevice8_SetRenderState(dev, D3DRS_ALPHATESTENABLE, FALSE);
  IDirect3DDevice8_SetTexture(dev, 0, NULL);
  IDirect3DDevice8_SetTextureStageState(dev, 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); IDirect3DDevice8_SetTextureStageState(dev, 0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
  IDirect3DDevice8_SetTextureStageState(dev, 1, D3DTSS_COLOROP, D3DTOP_DISABLE);
  IDirect3DDevice8_SetVertexShader(dev, D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
  struct { float x, y, z, w; DWORD c; } q[4] = { { -0.5f, -0.5f, 0, 1, 0xFFFFFFFFu }, { 3.5f, -0.5f, 0, 1, 0xFFFFFFFFu }, { -0.5f, 3.5f, 0, 1, 0xFFFFFFFFu }, { 3.5f, 3.5f, 0, 1, 0xFFFFFFFFu } };
  IDirect3DDevice8_BeginScene(dev); IDirect3DDevice8_DrawPrimitiveUP(dev, D3DPT_TRIANGLESTRIP, 2, q, sizeof q[0]); IDirect3DDevice8_EndScene(dev);
  D3DLOCKED_RECT lr; uint32_t v = 0;
  if (SUCCEEDED(IDirect3DSurface8_LockRect(rt, &lr, NULL, D3DLOCK_READONLY))) { v = ((uint32_t *)lr.pBits)[lr.Pitch / 4 + 1]; IDirect3DSurface8_UnlockRect(rt); }
  return v & 0xFFFFFF;
}
static int fx2mod_run(IDirect3DDevice8 *dev) {
  for (int t = 0; t < 400 && *(uint8_t *)ga(0x100467E0u) != 0xE9; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(uint8_t *)ga(0x100467E0u) == 0xE9 && *(uint8_t *)ga(0x100472F0u) == 0xE9, "fx2mod: YmElem_SetupDevice's and RestoreDevice's entries jump (the mod's hooks)");
  
  static uint8_t elem[0x400], res[0x80], scope[0x80], proc[0x1000], mats[16][64], resmng[0x10000]; static void *hres, *hscope;
  memset(elem, 0, sizeof elem); memset(res, 0, sizeof res); memset(scope, 0, sizeof scope); memset(proc, 0, sizeof proc); memset(resmng, 0, sizeof resmng);
  memcpy(res + 0x20, "fire", 4); *(uint32_t *)(res + 0x24) = 5; memcpy(scope + 0x20, "spel", 4); *(uint32_t *)(scope + 0x24) = 1;
  hres = res; hscope = scope; *(void **)(res + 0x28) = &hscope; *(void **)(elem + 0xFC) = &hres;
  for (int i = 0; i < 16; i++) { ((void **)(proc + 0xA10))[i] = mats[i]; memset(mats[i], 0, 64); }
  *(void **)proc = (void *)ga(0x1032C368u);                  /* the game's CMoProcessorX87 vtable (data/class_vtables.json) */
  *(uint32_t *)(elem + 0x10C) |= 0x2000000u;                  /* an element without fog (SetupDevice's branch: no XiZone needed) */
  *(IDirect3DDevice8 **)(resmng + 0xEBC) = dev; *(void **)(resmng + 0xDC8) = g_cdx;
  void **pp = (void **)ga(0x1047CF7Cu), **pr = (void **)ga(0x1047BFA8u); void *op = *pp, *orr = *pr; *pp = proc; *pr = resmng;
  IDirect3DSurface8 *rt = NULL, *old = NULL, *oldz = NULL; char what[160];
  IDirect3DDevice8_GetRenderTarget(dev, &old); IDirect3DDevice8_GetDepthStencilSurface(dev, &oldz);
  IDirect3DDevice8_CreateRenderTarget(dev, 4, 4, D3DFMT_A8R8G8B8, D3DMULTISAMPLE_NONE, TRUE, &rt);
  /* the two function-local statics these functions set up on first use (a guard bit, then MoDX_SetInvalid on the state
     block, then atexit for its destructor): done here as the game does them, without the atexit (this host does not run
     the DLL's C runtime start-up, and atexit waits on its lock) */
  typedef void (__thiscall *InvFn)(void *);
  static uint8_t sblist[0x40]; void **psb = (void **)ga(0x1047BFF4u), *osb = *psb; if (!*psb) *psb = sblist;   /* the state blocks' list owner (0x1006ADF0 links each block at +0xC) */
  *(uint8_t *)ga(0x1047BBE4u) |= 1; ((InvFn)(void *)ga(0x1006AD90u))((void *)ga(0x1047BBB8u));
  *(uint8_t *)ga(0x1047BBC4u) |= 1; ((InvFn)(void *)ga(0x1006AD90u))((void *)ga(0x1047BC1Cu));
  watchdog(60000);
  ((SetupFn)(void *)ga(0x100467E0u))(elem, 0);              /* the game's own; the mod's hook names the element after it */
  uint32_t in = fx2_draw(dev, rt);
  ((RestoreFn)(void *)ga(0x100472F0u))(elem, 0);
  uint32_t out = fx2_draw(dev, rt);
  snprintf(what, sizeof what, "fx2mod: inside the element (spel/fire at 0%%) the white draw is left out (%06lx); after RestoreDevice it is drawn (%06lx)", (unsigned long)in, (unsigned long)out);
  check(in == 0 && out == 0xFFFFFF, what);
  /* a second element, chunk "wind" under a scope "efct" that is a file's root as the game's ResourceLoadTask_Step
     leaves it (+0x1A bit 1, the file number 4321 at +0x34): effects.txt "file:4321 0" leaves its draw out */
  static uint8_t elem2[0x400], res2[0x80], root2[0x80]; static void *hres2, *hroot2;
  memcpy(elem2, elem, sizeof elem2); memset(res2, 0, sizeof res2); memset(root2, 0, sizeof root2);
  memcpy(res2 + 0x20, "wind", 4); *(uint32_t *)(res2 + 0x24) = 5; memcpy(root2 + 0x20, "efct", 4); *(uint32_t *)(root2 + 0x24) = 1;
  root2[0x1A] |= 1; *(uint32_t *)(root2 + 0x34) = 4321;
  hres2 = res2; hroot2 = root2; *(void **)(res2 + 0x28) = &hroot2; *(void **)(elem2 + 0xFC) = &hres2;
  ((SetupFn)(void *)ga(0x100467E0u))(elem2, 0);
  in = fx2_draw(dev, rt);
  ((RestoreFn)(void *)ga(0x100472F0u))(elem2, 0);
  out = fx2_draw(dev, rt);
  snprintf(what, sizeof what, "fx2mod: an element of file 4321 (efct/wind, \"file:4321 0\") is left out (%06lx); after RestoreDevice drawn (%06lx)", (unsigned long)in, (unsigned long)out);
  check(in == 0 && out == 0xFFFFFF, what);
  IDirect3DDevice8_SetRenderTarget(dev, old, oldz); if (old) IDirect3DSurface8_Release(old); if (oldz) IDirect3DSurface8_Release(oldz); if (rt) IDirect3DSurface8_Release(rt);
  *pp = op; *pr = orr; *psb = osb;
  return 0;
}

/* ------------------------------------------------------------------------------------------------ prishe mode
   Prishe's probe/prishe_probe.dll (WGINC/Prishe) through the kit, with this host acting as "another tool" before the probe's first
   frame: the game's CreateFileA import slot (0x103291EC in the analysed build) holds this host's function instead of
   kernel32's, and App_ForceForegroundWindow's entry (0x100014A0) starts with a jmp into this host. The probe's report
   must name host.exe as the owner of both, call the device's Present the kit's (xikit.dll, the kit's vtable copy),
   and count the jump as another module's. */
static HANDLE WINAPI other_createfile(LPCSTR a, DWORD b, DWORD c, LPSECURITY_ATTRIBUTES d, DWORD e, DWORD f, HANDLE g) { return CreateFileA(a, b, c, d, e, f, g); }
static void other_entry(void) {}
static int prishe_patch(void) {
  void **slot = (void **)ga(0x103291ECu);
  FARPROC k = GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateFileA");
  check(*slot == (void *)k, "prishe: the game's CreateFileA slot holds kernel32's before the other tool");
  DWORD old; VirtualProtect(slot, 4, PAGE_READWRITE, &old); *slot = (void *)other_createfile;
  uint8_t *e = (uint8_t *)ga(0x100014A0u);
  VirtualProtect(e, 8, PAGE_EXECUTE_READWRITE, &old);
  e[0] = 0xE9; *(int32_t *)(e + 1) = (int32_t)((uint8_t *)other_entry - (e + 5));
  return 0;
}
static int prishe_run(IDirect3DDevice8 *dev) {
  FILE *f = NULL;
  for (int t = 0; t < 400 && !(f = fopen("prishe_probe.txt", "r")); t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(f != NULL, "prishe: the probe wrote prishe_probe.txt at the first frame");
  if (!f) return 0;
  static char txt[1 << 20]; size_t n = fread(txt, 1, sizeof txt - 1, f); txt[n] = 0; fclose(f);
  const char *ss[][2] = {
    { "[modules]", "prishe: the report lists the modules" },
    { "FFXiMain.dll", "prishe: the game's module is among them" },
    { "not d3d8on11's", "prishe: Wine's d3d8.dll is told apart from d3d8on11's" },
    { "in host.exe", "prishe: an owner outside the kit is named by its module" },
    { "something replaced it", "prishe: the CreateFileA slot is reported as replaced" },
  };
  for (size_t i = 0; i < sizeof ss / sizeof ss[0]; i++) check(strstr(txt, ss[i][0]) != NULL, ss[i][1]);
  const char *cf = strstr(txt, "FFXiMain.dll's import slot");
  check(cf && strstr(cf, "in host.exe") && strstr(cf, "in host.exe") < strstr(cf, "\n"), "prishe: the slot's owner is host.exe");
  const char *ap = strstr(txt, "App_ForceForegroundWindow ");
  check(ap && strstr(ap, "starts with a jump to") && strstr(ap, "in host.exe") < strchr(ap, '\n'), "prishe: App_ForceForegroundWindow's entry jumps into host.exe (another tool's hook)");
  const char *pr = strstr(txt, "Present ");
  check(pr && strstr(pr, "xikit.dll (ours)") && strstr(pr, "xikit.dll (ours)") < strchr(pr, '\n'), "prishe: the device's Present is the kit's (ours)");
  const char *sm = strstr(txt, "functions: ");
  check(sm && strstr(sm, " 1 jump elsewhere") && strstr(sm, " 1 jump elsewhere") < strchr(sm, '\n'), "prishe: the summary counts one jump to another module");
  check(strstr(txt, "[windows]") != NULL, "prishe: the window section is written");
  { const char *m = strstr(txt, "[manifest]"); int k = 0;   /* the jumps the probe saw, for reading */
    for (const char *l = m; l && *l && k < 40; l = strchr(l, '\n'), l = l ? l + 1 : NULL)
      if (strstr(l, "jump to") && strstr(l, "jump to") < strchr(l, '\n')) { printf("note: %.*s\n", (int)(strchr(l, '\n') - l), l); k++; } }
  return 0;
}

/* ------------------------------------------------------------------------------------------------ prishert mode
   Prishe's runtime/prishe.dll (WGINC/Prishe) through the kit, opens through the game's own CreateFileA import slot. test_xikit.py made
   ROM\1\2.DAT ("orig2"), ROM\1\3.DAT ("orig3") and three packs under prishe\packs: a_one (files\ROM\1\2.DAT "packA"),
   b_two (files\rom\1\2.dat "packB"), c_off (files\ROM\1\3.DAT "packC"); profile.json: a_one priority 20, b_two 10,
   c_off turned off. Then the profile is rewritten (b_two 30) while running: the new winner is read. */
static int prishert_run(IDirect3DDevice8 *dev, HMODULE g) {
  CFA *slot = (CFA *)ga(0x103291ECu); void *orig = (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "CreateFileA");
  for (int t = 0; t < 400 && *(void **)slot == orig; t++) {
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(50);
  }
  check(*(void **)slot != orig, "prishert: the game's CreateFileA import slot goes to prishe.dll");
  char dir[MAX_PATH], p[MAX_PATH + 32], b[8], what[300]; GetModuleFileNameA(g, dir, sizeof dir); *strrchr(dir, '\\') = 0;
  snprintf(p, sizeof p, "%s/ROM/1/2.DAT", dir); read5(*slot, p, GENERIC_READ, b);
  snprintf(what, sizeof what, "prishert: ROM/1/2.DAT reads \"%s\" (a_one: priority 20 over b_two's 10, although b_two's folder name is later)", b); check(!strcmp(b, "packA"), what);
  snprintf(p, sizeof p, "%s\\rom\\1\\3.dat", dir); read5(*slot, p, GENERIC_READ, b);
  snprintf(what, sizeof what, "prishert: ROM/1/3.DAT reads \"%s\" (the game's: c_off is turned off)", b); check(!strcmp(b, "orig3"), what);
  snprintf(p, sizeof p, "%s\\ROM\\1\\2.DAT", dir); read5(*slot, p, GENERIC_READ | GENERIC_WRITE, b);
  snprintf(what, sizeof what, "prishert: a write open reads \"%s\" (the game's file, never redirected)", b); check(!strcmp(b, "orig2"), what);
  { /* (28 Nov) the game takes a file's size from _stat, which finds the file through the game's FindFirstFileA import
       (0x103124F2's call through slot 0x10329128): a pack's file of another size than the game's is found as itself */
    typedef HANDLE (WINAPI *FFA)(LPCSTR, LPWIN32_FIND_DATAA); FFA *fs = (FFA *)ga(0x10329128u); WIN32_FIND_DATAA fd; HANDLE h;
    check(*(void **)fs != (void *)GetProcAddress(GetModuleHandleA("kernel32.dll"), "FindFirstFileA"), "prishert: the game's FindFirstFileA import slot goes to prishe.dll");
    snprintf(p, sizeof p, "%s\\ROM\\1\\2.DAT", dir); h = (*fs)(p, &fd); if (h != INVALID_HANDLE_VALUE) FindClose(h);
    snprintf(what, sizeof what, "prishert: ROM/1/2.DAT is found at %ld bytes (a_one's file, 12; the game's is 5)", h != INVALID_HANDLE_VALUE ? (long)fd.nFileSizeLow : -1L);
    check(h != INVALID_HANDLE_VALUE && fd.nFileSizeLow == 12, what);
    snprintf(p, sizeof p, "%s\\ROM\\1\\3.DAT", dir); h = (*fs)(p, &fd); if (h != INVALID_HANDLE_VALUE) FindClose(h);
    snprintf(what, sizeof what, "prishert: ROM/1/3.DAT is found at %ld bytes (the game's: c_off is off)", h != INVALID_HANDLE_VALUE ? (long)fd.nFileSizeLow : -1L);
    check(h != INVALID_HANDLE_VALUE && fd.nFileSizeLow == 5, what);
    snprintf(p, sizeof p, "%s\\ROM\\1\\2.D?T", dir); h = (*fs)(p, &fd); if (h != INVALID_HANDLE_VALUE) FindClose(h);
    snprintf(what, sizeof what, "prishert: a search with a wildcard finds %ld bytes (the game's own, never redirected)", h != INVALID_HANDLE_VALUE ? (long)fd.nFileSizeLow : -1L);
    check(h != INVALID_HANDLE_VALUE && fd.nFileSizeLow == 5, what); }
  FILE *r = fopen("prishe\\report.txt", "r"); static char rep[1 << 16]; size_t n = r ? fread(rep, 1, sizeof rep - 1, r) : 0; rep[n] = 0; if (r) fclose(r);
  check(strstr(rep, "file rom\\1\\2.dat: a_one wins (priority 20 over 10) over b_two") != NULL, "prishert: prishe\\report.txt names the conflict and its winner");
  Sleep(1100);                                                  /* (a later last-write time than the first profile's) */
  FILE *pf = fopen("prishe\\profile.json", "w");
  if (pf) { fputs("{\"prishe\": 1, \"packs\": [{\"folder\": \"a_one\", \"priority\": 20}, {\"folder\": \"b_two\", \"priority\": 30}, {\"folder\": \"c_off\", \"enabled\": false}]}", pf); fclose(pf); }
  snprintf(p, sizeof p, "%s/ROM/1/2.DAT", dir);
  for (int t = 0; t < 600; t++) {
    read5(*slot, p, GENERIC_READ, b); if (!strcmp(b, "packB")) break;
    IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20);
  }
  snprintf(what, sizeof what, "prishert: after profile.json gives b_two priority 30 while running, ROM/1/2.DAT reads \"%s\" (b_two's)", b); check(!strcmp(b, "packB"), what);
  { /* (28 Nov, live reloading) a file put into a pack while the game runs, with nothing else touched: prishe.dll sees the
       folder change and reads the packs again by itself */
    FILE *nf = fopen("prishe\\packs\\b_two\\files\\ROM\\1\\5.DAT", "wb"); if (nf) { fputs("new5x", nf); fclose(nf); }
    snprintf(p, sizeof p, "%s/ROM/1/5.DAT", dir); b[0] = 0; int t;
    for (t = 0; t < 1500; t++) {
      read5(*slot, p, GENERIC_READ, b); if (!strcmp(b, "new5x")) break;
      IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20);
    }
    snprintf(what, sizeof what, "prishert: a file added to b_two while running is served without a button or a profile change: ROM/1/5.DAT reads \"%s\" (after %d frames)", b, t);
    check(!strcmp(b, "new5x"), what); }
  { int (*lg)(const char *, char *, int) = (int (*)(const char *, char *, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_log");
    char pk[64] = "";
    if (!lg) printf("note: prishert: prishe.dll has no resource log (an older Prishe)\n");
    else { int f = lg("rom\\1\\2.dat", pk, sizeof pk); snprintf(what, sizeof what, "prishert: the resource log has rom\\1\\2.dat from \"%s\" (b_two)", f ? pk : "(not logged)"); check(f && !strcmp(pk, "b_two"), what);
           f = lg("rom\\1\\3.dat", pk, sizeof pk); snprintf(what, sizeof what, "prishert: the resource log has rom\\1\\3.dat as the game's own (\"%s\")", f ? pk : "(not logged)"); check(f && !pk[0], what); } }
  /* textures (runtime/textures.cpp): an 8x8 32-bit object named prtex01 through the game's own TexObj_Create; b_two now has
     priority 30, so its prtex01.dds (16x16, 0xFF445566) wins over a_one's (0xFF112233) */
  check(*(uint8_t *)ga(0x10039E50u) == 0xE9, "prishert: TexObj_Upload's entry jumps (Prishe's texture hook)");
  { static uint32_t px[64]; static uint8_t obj[0x48];
    for (int k = 0; k < 64; k++) px[k] = 0xFF000000u | (uint32_t)(k * 0x0301);
    memset(obj, 0, sizeof obj); memset(obj + 0x0C, ' ', 16); memcpy(obj + 0x0C, "prtex01", 7);
    *(uint32_t *)(obj + 0x04) = 1; *(void **)(obj + 0x20) = px;
    *(uint16_t *)(obj + 0x24) = 8; *(uint16_t *)(obj + 0x26) = 8; obj[0x28] = 32; obj[0x29] = 32; obj[0x2A] = 1; *(uint32_t *)(obj + 0x2C) = 9u << 4;
    uint8_t rc = ((TexCreateFn)(void *)ga(0x10039A80u))(obj);
    IDirect3DTexture8 *tx = *(IDirect3DTexture8 **)(obj + 0x40); D3DSURFACE_DESC sd; memset(&sd, 0, sizeof sd); uint32_t v = 0;
    int ok = rc && tx && SUCCEEDED(IDirect3DTexture8_GetLevelDesc(tx, 0, &sd));
    if (ok) { D3DLOCKED_RECT lr; if (SUCCEEDED(IDirect3DTexture8_LockRect(tx, 0, &lr, NULL, D3DLOCK_READONLY))) { v = *(uint32_t *)lr.pBits; IDirect3DTexture8_UnlockRect(tx, 0); } }
    snprintf(what, sizeof what, "prishert: prtex01 through the game's TexObj_Create: %ux%u, first texel %08lx (16x16, ff445566: b_two's, priority 30)", ok ? sd.Width : 0, ok ? sd.Height : 0, (unsigned long)v);
    check(ok && sd.Width == 16 && sd.Height == 16 && v == 0xFF445566u, what); }
  /* (Prishe V2) the on-screen view's two hooks by name: LoadSkeletonSync (which character) and FindOrCreateTask (which
     file number); no character is loaded here, so the view holds none */
  check(*(uint8_t *)ga(0x100730E0u) == 0xE9 && *(uint8_t *)ga(0x100D2F60u) == 0xE9, "prishert: CMoResource::FindOrCreateTask's and CXiSkeletonActor::LoadSkeletonSync's entries jump (Prishe's on-screen view)");
  { int (*os)(void) = (int (*)(void))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_onscreen");
    if (os) check(os() == 0, "prishert: the on-screen view holds no character (none was loaded)"); }
  /* (Prishe C1, S1) the look override: looks\mine.json (written by test_xikit.py) gives "Alice" slot 2 word 0x2077. A
     stand-in record named Alice in the game DLL's record array, its actor's vtable +0x3B4 returning 0 (the record
     path of GetModelPartWord); a few frames for Prishe to match it; then the game's own GetModelPartWord, called on
     that actor, gives the look's word for slot 2 and the record's for slot 1 */
  check(*(uint8_t *)ga(0x10084480u) == 0xE9, "prishert: CXiActor::GetModelPartWord's entry jumps (Prishe's look override)");
  check(*(uint8_t *)ga(0x10127C00u) == 0xE9, "prishert: ChatLog_AddMessage's entry jumps (Prishe's chat events for plugins, P3)");
  { static uint8_t rec[0x300]; static void *vt[0x100]; static void *act[0x40];
    for (int k = 0; k < 0x100; k++) vt[k] = (void *)vt_zero;
    act[0] = vt; *(void **)((uint8_t *)act + 0x70) = rec; *(void **)(rec + 0xA0) = act;
    strcpy((char *)rec + 0x7C, "Alice"); rec[0xEF] = 2;
    for (int s2 = 0; s2 < 9; s2++) *(uint16_t *)(rec + 0xFC + 2 * s2) = (uint16_t)(0x1000 * s2 + 0x11);
    void **arr = (void **)(uintptr_t)ga(0x10480AF0u); arr[3] = rec;
    for (int f = 0; f < 4; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
    { /* (2 Dec, Prishe S8; xifx) prishe\effects\redirects.txt has "Alice|3405|4919" (prishert_files): the game's own
         call of FindOrCreateTask in UseMagic_SchStatus (0x100A94C8, run by use_magic_file_call) for Alice's actor is
         given file 4919 by Prishe's hook; for another actor, 3405. Files 3405 and 4919: type-1 stand-ins in the list
         FindOrCreateTask searches (DAT_1047CF84), as in staterun */
      static uint8_t f1[0x40], f2[0x40], other[0x100]; static void *sf1, *sf2, *ovt[0x40];
      void **pl = (void **)ga(0x1047CF84u), *kl = *pl; sf1 = f1; sf2 = f2;
      *(void **)(f1 + 0x14) = &sf1; *(void **)(f1 + 0x28) = &sf1; *(uint32_t *)(f1 + 0x24) = 1; *(int *)(f1 + 0x34) = 3405; *(void **)(f1 + 0x10) = &sf2;
      *(void **)(f2 + 0x14) = &sf2; *(void **)(f2 + 0x28) = &sf2; *(uint32_t *)(f2 + 0x24) = 1; *(int *)(f2 + 0x34) = 4919;
      *pl = &sf1; *(void ***)other = ovt;
      typedef void (__cdecl *Reload)(void); typedef long (__cdecl *Cnt)(void);
      HMODULE pr = GetModuleHandleA("prishe.dll");
      Reload rl = (Reload)(void *)GetProcAddress(pr, "prishe_test_effects_reload"); Cnt rc = (Cnt)(void *)GetProcAddress(pr, "prishe_test_effects_redirected");
      if (!rl || !rc) printf("note: prishert: prishe.dll has no effects redirect (an older Prishe)\n");
      else {
        rl(); uintptr_t h1 = use_magic_file_call(act, 3405), h2 = use_magic_file_call(other, 3405);
        snprintf(what, sizeof what, "prishert: S8: UseMagic_SchStatus's file request for Alice's actor gets file %s, for another actor file %s (4919, 3405); %ld redirected",
                 h1 == (uintptr_t)&sf2 ? "4919" : h1 == (uintptr_t)&sf1 ? "3405" : "?", h2 == (uintptr_t)&sf2 ? "4919" : h2 == (uintptr_t)&sf1 ? "3405" : "?", rc());
        check(h1 == (uintptr_t)&sf2 && h2 == (uintptr_t)&sf1 && rc() == 1, what);
      }
      *pl = kl; }
    typedef unsigned (__attribute__((thiscall)) *WordFn)(void *, int);
    unsigned w2 = ((WordFn)(uintptr_t)ga(0x10084480u))(act, 2), w1 = ((WordFn)(uintptr_t)ga(0x10084480u))(act, 1);
    long (*lk)(void) = (long (*)(void))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_looks");
    { long (*st)(int) = (long (*)(int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_state");
      if (st) printf("  prishe state: %ld frames, %ld matched, %ld looks, record 3 %p (ours %p)\n", st(0), st(1), st(2), (void *)st(3), (void *)rec); }
    snprintf(what, sizeof what, "prishert: the game's GetModelPartWord on Alice's actor: slot 2 %04x (the look's 2077), slot 1 %04x (the record's 1011); %ld replaced", w2 & 0xFFFF, w1 & 0xFFFF, lk ? lk() : -1);
    check((w2 & 0xFFFF) == 0x2077 && (w1 & 0xFFFF) == 0x1011 && lk && lk() >= 1, what);
    /* (1 Dec, Prishe C2; the analysis repository's RECORD.md 6a) Alice's record holds an actor (+0xA0) when her look
       is first matched, so Prishe asks the game to rebuild her: xistate::request_rebuild sets the look's slot's bit (2)
       in the record's word +0xF4. Then the game's own Acter_ClearPendingState (0x10095DD0, cdecl (record), ret 0:
       data/purges.json) on that record: with +0xF4 0 it does nothing; with the bit (and +0x120 bit 0x200, the actor
       built) it releases the actor (its virtual +0x18 with 1), sets +0xA0 to 0, and zeroes +0xF4 and bit 0x200
       (RECORD.md 6a step 2; Acter_CanClearPendingState allows it: every field it tests is 0 here) */
    { long (*rb)(void) = (long (*)(void))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_rebuilds");
      if (!rb) printf("note: prishert: prishe.dll asks no rebuilds (an older Prishe)\n");
      else {
        uint16_t bits = *(uint16_t *)(rec + 0xF4);
        snprintf(what, sizeof what, "prishert: Alice's look matched while her actor is built: Prishe asked a rebuild (%ld) and her record's +0xF4 is %04x (bit 2, the look's slot)", rb(), bits);
        check(rb() >= 1 && bits == 0x0004, what);
        typedef void (__cdecl *ClearFn)(void *); ClearFn clear = (ClearFn)(void *)ga(0x10095DD0u);
        vt[6] = (void *)vt_release; *(uint32_t *)(rec + 0x120) |= 0x200; g_released = -1;
        *(uint16_t *)(rec + 0xF4) = 0; clear(rec);
        snprintf(what, sizeof what, "prishert: the game's Acter_ClearPendingState with +0xF4 0: the actor kept (%s), not released (%d)", *(void **)(rec + 0xA0) == act ? "yes" : "no", g_released);
        check(*(void **)(rec + 0xA0) == act && g_released == -1 && (*(uint32_t *)(rec + 0x120) & 0x200), what);
        *(uint16_t *)(rec + 0xF4) = bits; clear(rec);
        snprintf(what, sizeof what, "prishert: the game's Acter_ClearPendingState with Prishe's bit: the actor released (its +0x18 called with %d), +0xA0 %p, +0xF4 %04x, +0x120 %08lx",
                 g_released, *(void **)(rec + 0xA0), *(uint16_t *)(rec + 0xF4), (unsigned long)*(uint32_t *)(rec + 0x120));
        check(g_released == 1 && *(void **)(rec + 0xA0) == NULL && *(uint16_t *)(rec + 0xF4) == 0 && !(*(uint32_t *)(rec + 0x120) & 0x201), what);
        *(void **)(rec + 0xA0) = act; vt[6] = (void *)vt_zero;
      } }
    /* (2 Dec, Prishe M2/S2, M7, V6; XIKit xikit_files.hpp, docs/RECORD.md 10) models of one's own for one character.
       test_xikit.py wrote looks\local.json for Bob (race 2): slot 2's model bob_body.dat (prishe\models\, "cust1"),
       and file 500 replaced by the game's 600. Here: a stand-in file manager in g_pFileMng ([0x10662DCC]; its [+4] the
       implementation: +4 mode 1, 8 numbers with byte 1 and word 0x80 + n, so /ROM/1/n.DAT) and the game's CRT heap
       handle (0x109F8404: the C runtime is not started in this host) for its Allocator_Generic. Prishe asks XIKit's
       xifiles::add for 64 numbers: the first is 8, and the game's own _getFileName (0x101C3A90) gives it
       /ROM240/0/0.DAT, which the game's CreateFileA slot opens as bob_body.dat. Then the slot loop's two calls as
       LoadSkeletonSync makes them: GetModelPartWord returning to 0x100D3C21 on Bob's actor for slot 2, then
       FindOrCreateTask returning to 0x100D3E1D with the game's number 3000: the game's own lookup finds the stand-in
       cache entry of number 8 (ours), not that of 3000; for slot 1 it finds 3000's. Then /prishe reload (V6) */
    { int (*tf)(int) = (int (*)(int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_files");
      if (!tf) printf("note: prishert: prishe.dll has no models of one's own (an older Prishe)\n");
      else {
        *(HANDLE *)ga(0x109F8404u) = GetProcessHeap(); *(int *)ga(0x109F8408u) = 1;
        static uint8_t fm[8], impl[0x600], vb[8]; static uint16_t vw[8];
        for (int k = 0; k < 8; k++) { vb[k] = 1; vw[k] = (uint16_t)(0x80 + k); }
        *(void **)(fm + 4) = impl; *(int *)(impl + 4) = 1; *(uint8_t **)(impl + 0xBC) = vb; *(int *)(impl + 0xC0) = 8;
        *(uint16_t **)(impl + 0xC4) = vw; *(int *)(impl + 0xCC) = 16; *(int *)(impl + 0xC8) = 8;
        *(void **)ga(0x10662DCCu) = fm;
        static uint8_t brec[0x300]; static void *bact[0x40];
        bact[0] = vt; *(void **)((uint8_t *)bact + 0x70) = brec; *(void **)(brec + 0xA0) = bact;
        strcpy((char *)brec + 0x7C, "Bob"); brec[0xEF] = 2;
        for (int s2 = 0; s2 < 9; s2++) *(uint16_t *)(brec + 0xFC + 2 * s2) = (uint16_t)(0x1000 * s2 + 0x22);
        void **arr2 = (void **)(uintptr_t)ga(0x10480AF0u); arr2[4] = brec;
        int first = -1; for (int f = 0; f < 60 && first < 0; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); first = tf(0); }
        typedef int (__attribute__((thiscall)) *PathFn)(void *, int, char *);   /* (impl, number, out): xikit_files.hpp */ char gp[300] = "";
        int pr = first >= 0 ? ((PathFn)(uintptr_t)ga(0x101C3A90u))(impl, first, gp) : 0;
        snprintf(what, sizeof what, "prishert: Bob's model got file number %d (8: right after the game's 8), the count is %d (72), ROM byte %d; the game's _getFileName gives %d \"%s\" (/ROM240/0/0.DAT)",
                 first, *(int *)(impl + 0xC8), tf(-1), pr, gp);
        check(first == 8 && *(int *)(impl + 0xC8) == 72 && tf(-1) == 240 && pr == 1 && !strcmp(gp, "/ROM240/0/0.DAT"), what);
        char gp2[300] = ""; ((PathFn)(uintptr_t)ga(0x101C3A90u))(impl, 3, gp2);
        check(!strcmp(gp2, "/ROM/1/3.DAT"), "prishert: a game number keeps its path through the extended tables (/ROM/1/3.DAT)");
        snprintf(p, sizeof p, "%s\\ROM240\\0\\0.DAT", dir); read5(*slot, p, GENERIC_READ, b);
        snprintf(what, sizeof what, "prishert: the game's CreateFileA slot opens ROM240\\0\\0.DAT (no such folder) as Bob's model: \"%s\" (cust1)", b); check(!strcmp(b, "cust1"), what);
        /* the cache: two top-level stand-in entries (GetParent gives themselves: +0x28 points to a cell holding the entry),
           numbers 8 and 3000 at +0x34, handles at +0x14, linked by +0x10 (a cell holding the next) */
        static uint8_t e8[0x40], e3[0x40]; static void *c8[1], *c3[1], *l8[1], *head[1], *h8[1], *h3[1];
        memset(e8, 0, sizeof e8); memset(e3, 0, sizeof e3);
        c8[0] = e8; c3[0] = e3; *(void **)(e8 + 0x28) = c8; *(void **)(e3 + 0x28) = c3;
        *(int *)(e8 + 0x34) = 8; *(int *)(e3 + 0x34) = 3000; h8[0] = e8; h3[0] = e3; *(void **)(e8 + 0x14) = h8; *(void **)(e3 + 0x14) = h3;   /* (a handle: a cell holding its entry) */
        l8[0] = e3; *(void **)(e8 + 0x10) = l8; head[0] = e8;
        void **lh = (void **)ga(0x1047CF84u); void *keep_head = *lh; *lh = head;
        typedef unsigned (__attribute__((thiscall)) *WordFn3)(void *, int); (void)sizeof(WordFn3);
        long (*sb)(void) = (long (*)(void))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_substitutions");
        long s0 = sb ? sb() : -1; void *out = NULL;
        call_returning_to((uintptr_t)ga(0x10084480u), (uintptr_t)ga(0x100D3C21u), bact, 1, 2);
        call_returning_to2((uintptr_t)ga(0x100730E0u), (uintptr_t)ga(0x100D3E1Du), NULL, (uint32_t)(uintptr_t)&out, 3000);
        snprintf(what, sizeof what, "prishert: Bob's slot 2 as LoadSkeletonSync asks it (number 3000): the game's FindOrCreateTask gives %s (number 8's, our model), %ld substituted",
                 out == (void *)h8 ? "number 8's entry" : out == (void *)h3 ? "number 3000's entry" : "something else", sb ? sb() - s0 : -1);
        check(out == (void *)h8 && sb && sb() - s0 == 1, what);
        out = NULL; call_returning_to((uintptr_t)ga(0x10084480u), (uintptr_t)ga(0x100D3C21u), bact, 1, 1);
        call_returning_to2((uintptr_t)ga(0x100730E0u), (uintptr_t)ga(0x100D3E1Du), NULL, (uint32_t)(uintptr_t)&out, 3000);
        check(out == (void *)h3, "prishert: Bob's slot 1 (no model) gets the game's 3000 from the game's FindOrCreateTask");
        out = NULL; call_returning_to((uintptr_t)ga(0x10084480u), (uintptr_t)ga(0x100D3C21u), act, 1, 2);
        call_returning_to2((uintptr_t)ga(0x100730E0u), (uintptr_t)ga(0x100D3E1Du), NULL, (uint32_t)(uintptr_t)&out, 3000);
        check(out == (void *)h3, "prishert: Alice's slot 2 (her look has no model) gets the game's 3000: the model is Bob's only");
        int (*ff)(void *, void *, int) = (int (*)(void *, void *, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_file_for");
        int r1 = ff((void *)ga(0x100D1521u), bact, 500), r2 = ff((void *)ga(0x100D1521u), act, 500), r3 = ff((void *)ga(0x10001000u), bact, 500);
        snprintf(what, sizeof what, "prishert: (M7) Bob's file 500 asked by RequestModelParts (0x100D1521) gives %d (600); Alice's %d (500); Bob's from a site that is not a character's %d (500)", r1, r2, r3);
        check(r1 == 600 && r2 == 500 && r3 == 500, what);
        /* V6: /prishe reload through prishe_reload: 3000 in use (+0x18 = 1), asked again (0x8000), 4000 not cached, 3000
           unused (0): the game's MoRes_FreeIfUnreferenced is called (the entry marked destroyed already, +0x1A bit 1, so
           CMoResource_Destroy does nothing on the stand-in and it stays listed); 8 (our model): a new number, 9, whose
           path opens the same model */
        void (*rl)(int, char *, int) = (void (*)(int, char *, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_reload");
        char t1[300], t2[300], t3[300], t4[300], t5[300];
        *(uint16_t *)(e3 + 0x18) = 1; rl(3000, t1, sizeof t1);
        *(uint16_t *)(e3 + 0x18) = 0x8000; rl(3000, t2, sizeof t2);
        rl(4000, t3, sizeof t3);
        *(uint16_t *)(e3 + 0x18) = 0; *(uint16_t *)(e3 + 0x1A) = 2; rl(3000, t4, sizeof t4);
        rl(8, t5, sizeof t5);
        printf("  reload: %s | %s | %s | %s | %s\n", t1, t2, t3, t4, t5);
        check(strstr(t1, "in use") && strstr(t2, "asked for again") && strstr(t3, "not in the cache") && strstr(t4, "still listed") && strstr(t5, "new number"),
              "prishert: /prishe reload: in use, asked again, not cached and the game's free each said; our model read again under a new number");
        for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
        snprintf(p, sizeof p, "%s\\ROM240\\0\\1.DAT", dir); read5(*slot, p, GENERIC_READ, b);
        snprintf(what, sizeof what, "prishert: after the reload Bob's model is number %d (9), its path ROM240\\0\\1.DAT reads \"%s\" (cust1)", tf(1), b);
        check(tf(1) == 9 && !strcmp(b, "cust1"), what);
        *lh = keep_head; arr2[4] = NULL;
      } }
    /* (1 Dec, Prishe H3, P2) through the host channel, as PrisheHost writes it: a look for Alice from an extension (slot 3
       0x3099) is shown over looks\mine.json's (slot 2) and her drawn actor is rebuilt for slots 2 and 3; clearing it
       brings mine.json's back (again 2 and 3); a /word taken for an extension: "/Hello there" through the game's
       Command_RunLine is taken (0) and comes back as an event of kind 6; an echo line is logged (replies_in_chat=0: not
       run here). Then the party: a stand-in table in the game DLL's 18 slots (0x10663AD8, 0x7C each; RECORD.md 7) and a
       zeroed game state block (so the word +0x32 equals the state's +0x3C350, +0x3C400 in 6AE818B4), read by Prishe
       into the block's party */
    { char nm[64]; snprintf(nm, sizeof nm, "Local\\PrisheHost_%lu", GetCurrentProcessId());
      HANDLE hm = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, nm); uint8_t *blk = hm ? (uint8_t *)MapViewOfFile(hm, FILE_MAP_ALL_ACCESS, 0, 0, 0x1EB10) : NULL;
      long (*xl)(void) = (long (*)(void))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_ext_lines");
      if (!blk || *(uint32_t *)(blk + 8) < 3 || !xl) printf("note: prishert: no host channel of version 3 or later (an older Prishe): its services not tested\n");
      else {
        /* (14 Dec, Prishe build plan 1.3+) the two Acter_ClearPendingState calls above ran through Prishe's hook of
           0x10095DD0: the one with +0xF4 = 4 and an actor built (+0x120 bit 0x200, +0xA0) fired: event 12 "Alice|4|1" */
        { uint32_t eh = *(volatile uint32_t *)(blk + 0x6030); char got[120] = "-";
          for (uint32_t k = 0; k < 256 && k < eh; k++) { const uint8_t *e2 = blk + 0x6040 + ((eh - 1 - k) % 256) * 128;
            if (*(const uint32_t *)(e2 + 4) == 12) { snprintf(got, sizeof got, "%d %s", *(const int32_t *)(e2 + 8), (const char *)e2 + 12); if (!strncmp((const char *)e2 + 12, "Alice|", 6)) break; } }
          snprintf(what, sizeof what, "prishert: the look-rebuild hook: Acter_ClearPendingState with Prishe's bit gave event 12 \"%s\" (Alice|4|1)", got);
          if (*(uint32_t *)(blk + 8) < 6) printf("note: prishert: the channel is older than version 6: Rebuilt not checked\n"); else check(strstr(got, "Alice|4|1") != NULL, what); }
        /* (14 Dec, Prishe build plan 4.6, 4.21) Phantasia's face on a second stand-in (record 5, an actor of 0x900 bytes):
           looking at the camera puts the controller's eye ([0x104568FC] + 0x44, CAMERA.md 1) into act +0x848.. and sets
           act +0x840 bit 0 (bit 1 cleared); off puts the two bits back. No blinking: act +0x8AA + 1, then - 1. Mouth
           still: rec +0x14E 0 after a frame. An emote: the game's 0x100A0B90 (B10a 3) on the record: wave (8) -> rec
           +0x1BC = 0xC, +0x1C0 = 10 (the normal table's N, emote_table.out.txt) */
        { int (*fc)(int, int, int) = (int (*)(int, int, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_face");
          int (*em)(int, int, int) = (int (*)(int, int, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_emote");
          if (!fc || !em) printf("note: prishert: prishe.dll has no face functions (an older Prishe)\n");
          else {
            static uint8_t r5[0x300], a5[0x900], cam[0x80]; static void *vt5[0x100];
            for (int k = 0; k < 0x100; k++) vt5[k] = (void *)vt_zero;   /* (every virtual a stand-in: Prishe's frame and the game's calls reach them) */
            *(void **)a5 = vt5; *(void **)(a5 + 0x70) = r5; *(void **)(r5 + 0xA0) = a5; strcpy((char *)r5 + 0x7C, "Faye"); r5[0xEF] = 4;
            *(uint32_t *)(a5 + 0x840) = 2; a5[0x8AA] = 0;
            void **arr5 = (void **)(uintptr_t)ga(0x10480AF0u); void *keep5 = arr5[5]; arr5[5] = r5;
            void **pcam = (void **)(uintptr_t)ga(0x104568FCu); void *kcam = *pcam; *pcam = cam; float eye[3] = { 1.5f, 2.5f, -3.5f }; memcpy(cam + 0x44, eye, sizeof eye);
            int r1 = fc(5, 0, -1), r2 = fc(5, 1, 1), r3 = fc(5, 2, 1); *(uint16_t *)(r5 + 0x14E) = 7;
            for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
            float *pt = (float *)(a5 + 0x848); uint32_t fl = *(uint32_t *)(a5 + 0x840);
            snprintf(what, sizeof what, "prishert: face: looking at the camera: act +0x848 %.1f,%.1f,%.1f (1.5,2.5,-3.5), +0x840 %lx (bit 0 set, bit 1 clear), +0x8AA %d (1), rec +0x14E %d (0); calls %d %d %d",
                     pt[0], pt[1], pt[2], (unsigned long)fl, a5[0x8AA], *(uint16_t *)(r5 + 0x14E), r1, r2, r3);
            check(r1 && r2 && r3 && pt[0] == 1.5f && pt[1] == 2.5f && pt[2] == -3.5f && (fl & 3) == 1 && a5[0x8AA] == 1 && *(uint16_t *)(r5 + 0x14E) == 0, what);
            fc(5, 0, 0); fc(5, 1, 0); fc(5, 2, 0); *(uint16_t *)(r5 + 0x14E) = 7;
            for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
            snprintf(what, sizeof what, "prishert: face off: +0x840 %lx (2, as before), +0x8AA %d (0), rec +0x14E %d (7: left alone)", (unsigned long)*(uint32_t *)(a5 + 0x840), a5[0x8AA], *(uint16_t *)(r5 + 0x14E));
            check(*(uint32_t *)(a5 + 0x840) == 2 && a5[0x8AA] == 0 && *(uint16_t *)(r5 + 0x14E) == 7, what);
            int er = em(5, -1, 8);
            snprintf(what, sizeof what, "prishert: an emote through the game's 0x100A0B90 (wave, 8): returned %d, rec +0x1BC %d (12), +0x1C0 %d (10)", er, *(uint16_t *)(r5 + 0x1BC), *(uint16_t *)(r5 + 0x1C0));
            check(er >= 0 && *(uint16_t *)(r5 + 0x1BC) == 0xC && *(uint16_t *)(r5 + 0x1C0) == 10, what);
            *pcam = kcam; arr5[5] = keep5;
          } }
        typedef unsigned (__attribute__((thiscall)) *WordFn2)(void *, int);
        *(uint16_t *)(rec + 0xF4) = 0; prishe_cmd(blk, 3, "Alice|-1|3=3099");
        for (int f = 0; f < 4; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
        unsigned a2 = ((WordFn2)(uintptr_t)ga(0x10084480u))(act, 2), a3 = ((WordFn2)(uintptr_t)ga(0x10084480u))(act, 3); uint16_t bits = *(uint16_t *)(rec + 0xF4);
        snprintf(what, sizeof what, "prishert: an extension's look for Alice (3 Alice|-1|3=3099): slot 3 %04x (3099), slot 2 %04x (the record's 2011), +0xF4 %04x (000c)", a3 & 0xFFFF, a2 & 0xFFFF, bits);
        check((a3 & 0xFFFF) == 0x3099 && (a2 & 0xFFFF) == 0x2011 && bits == 0x000C, what);
        *(uint16_t *)(rec + 0xF4) = 0; prishe_cmd(blk, 4, "Alice");
        for (int f = 0; f < 4; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
        a2 = ((WordFn2)(uintptr_t)ga(0x10084480u))(act, 2); a3 = ((WordFn2)(uintptr_t)ga(0x10084480u))(act, 3); bits = *(uint16_t *)(rec + 0xF4);
        snprintf(what, sizeof what, "prishert: cleared (4 Alice): mine.json's look again, slot 2 %04x (2077), slot 3 %04x (3011), +0xF4 %04x (000c)", a2 & 0xFFFF, a3 & 0xFFFF, bits);
        check((a2 & 0xFFFF) == 0x2077 && (a3 & 0xFFFF) == 0x3011 && bits == 0x000C, what);
        *(uint16_t *)(rec + 0xF4) = 0;
        prishe_cmd(blk, 6, "hello"); prishe_cmd(blk, 5, "hi from an extension");
        for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
        typedef int (__cdecl *RunFn2)(char *, uint32_t); char hl[] = "/Hello there"; long x0 = xl();
        int rr = ((RunFn2)(void *)ga(0x10080DC0u))(hl, 0);
        for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
        uint32_t eh = *(volatile uint32_t *)(blk + 0x6030); const uint8_t *ev = eh ? blk + 0x6040 + ((eh - 1) % 256) * 128 : NULL; int got = 0;
        for (uint32_t k = 0; k < 8 && k < eh && !got; k++) { const uint8_t *e2 = blk + 0x6040 + ((eh - 1 - k) % 256) * 128; if (*(const uint32_t *)(e2 + 4) == 6) { ev = e2; got = 1; } }
        snprintf(what, sizeof what, "prishert: /hello taken for an extension (6 hello): \"/Hello there\" through Command_RunLine returned %d (0), %ld taken (1), event kind %u \"%s\" (6, hello there)",
                 rr, xl() - x0, ev ? *(const uint32_t *)(ev + 4) : 0, ev ? (const char *)ev + 12 : "-");
        check(rr == 0 && xl() - x0 == 1 && got && !strcmp((const char *)ev + 12, "hello there"), what);
        { FILE *lg = fopen("xikit.log", "r"); char l[600]; int seen = 0; if (lg) { while (fgets(l, sizeof l, lg)) if (strstr(l, "an extension's line for the chat log: hi from an extension")) seen = 1; fclose(lg); }
          check(seen, "prishert: an echo line (5) reached prishe.dll's chat queue (xikit.log names it)"); }
        /* (8 Dec) a game line (8): /equip queued and, with extension_lines=0, logged and not run (the game's /equip is not
           run in this host); any other line refused */
        prishe_cmd(blk, 8, "/equip main \"Joyeuse\""); prishe_cmd(blk, 8, "/say hi"); prishe_cmd(blk, 8, "/ma \"Cure\" <me>");
        prishe_cmd(blk, 8, "/macro book 3"); prishe_cmd(blk, 8, "//lua unload gearswap"); prishe_cmd(blk, 8, "//lua load gearswap");   /* (10 Dec) */
        for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
        { FILE *lg = fopen("xikit.log", "r"); char l[600]; int q = 0, nr = 0, rf = 0, ma = 0, mc = 0, un = 0, ld = 0;
          if (lg) { while (fgets(l, sizeof l, lg)) { if (strstr(l, "game line queued: /equip main \"Joyeuse\"")) q = 1;
                                                     if (strstr(l, "game line not run (extension_lines=0): /equip main")) nr = 1;
                                                     if (strstr(l, "game line queued: /ma \"Cure\" <me>")) ma = 1;
                                                     if (strstr(l, "game line refused (only /equip") && strstr(l, "): /say hi")) rf = 1;
                                                     if (strstr(l, "game line queued: /macro book 3")) mc = 1;
                                                     if (strstr(l, "game line queued: //lua unload gearswap")) un = 1;
                                                     if (strstr(l, "game line refused (only /equip") && strstr(l, "): //lua load gearswap")) ld = 1; } fclose(lg); }
          snprintf(what, sizeof what, "prishert: a game line (8): /equip queued %d (1), not run with extension_lines=0 %d (1); /say refused %d (1); /ma queued %d (1); "
                   "(10 Dec) /macro queued %d (1), //lua unload gearswap queued %d (1), //lua load gearswap refused %d (1)", q, nr, rf, ma, mc, un, ld);
          check(q && nr && rf && ma && mc && un && ld, what); }
        /* (9 Dec, GearSwap's variant B) held action lines: with "hold 1" (10) a "/ma" line typed in mode 2 is taken (0) and
           comes back as event 8 (index its number, the line); a release (11) whose replacement is not an action line is
           refused; the release runs the line in its own mode 2 (the stand-in at Command_RunLine sees it); without a
           release a held line runs by itself after 2 s; after "hold 0" a line is not held */
        { typedef int (__cdecl *RunFn3)(char *, uint32_t); RunFn3 rl = (RunFn3)(void *)ga(0x10080DC0u);
          prishe_cmd(blk, 10, "1"); for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          char ml[] = "/ma \"Cure\" <me>"; long fc = g_fake_tool_calls; int r1 = rl(ml, 2);
          for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          uint32_t eh = *(volatile uint32_t *)(blk + 0x6030); int id = 0; char got[120] = "-";
          for (uint32_t k = 0; k < 8 && k < eh; k++) { const uint8_t *e2 = blk + 0x6040 + ((eh - 1 - k) % 256) * 128; if (*(const uint32_t *)(e2 + 4) == 8) { id = *(const int32_t *)(e2 + 8); lstrcpynA(got, (const char *)e2 + 12, sizeof got); break; } }
          snprintf(what, sizeof what, "prishert: hold (10 1): \"/ma \"Cure\" <me>\" in mode 2 returned %d (0), reached the game %ld times (0); event 8 #%d \"%s\"", r1, g_fake_tool_calls - fc, id, got);
          check(r1 == 0 && g_fake_tool_calls == fc && id > 0 && !strcmp(got, "/ma \"Cure\" <me>"), what);
          char rel[64]; snprintf(rel, sizeof rel, "%d|/say hi", id); prishe_cmd(blk, 11, rel);
          for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          { FILE *lg = fopen("xikit.log", "r"); char l[600]; int seen = 0; if (lg) { while (fgets(l, sizeof l, lg)) if (strstr(l, "not released: a replacement must start with an action command")) seen = 1; fclose(lg); }
            check(seen && g_fake_tool_calls == fc, "prishert: release (11 \"n|/say hi\") refused: a replacement must be an action line; nothing run"); }
          snprintf(rel, sizeof rel, "%d|/ma \"Cure\" <t>", id); prishe_cmd(blk, 11, rel);
          for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          snprintf(what, sizeof what, "prishert: release (11 \"n|/ma \"Cure\" <t>\"): run once %ld (1), the line \"%s\" (the replacement's place taken by the player's own, extension_lines=0), mode %u (2)", g_fake_tool_calls - fc, g_fake_tool_line, g_fake_tool_mode);
          check(g_fake_tool_calls - fc == 1 && !strcmp(g_fake_tool_line, "/ma \"Cure\" <me>") && g_fake_tool_mode == 2, what);
          char ml2[] = "/ja \"Provoke\" <t>"; fc = g_fake_tool_calls; prishe_cmd(blk, 10, "1"); for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          int r2 = rl(ml2, 0); DWORD t0 = GetTickCount(); long before = 0;
          while (GetTickCount() - t0 < 3500 && g_fake_tool_calls == fc) { if (GetTickCount() - t0 < 1500) before = g_fake_tool_calls - fc; IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          snprintf(what, sizeof what, "prishert: a held line never released: returned %d (0), run by itself after %lu ms (2000..3500), not before 1.5 s (%ld: 0), \"%s\"", r2, GetTickCount() - t0, before, g_fake_tool_line);
          check(r2 == 0 && before == 0 && g_fake_tool_calls - fc == 1 && GetTickCount() - t0 >= 1900 && !strcmp(g_fake_tool_line, "/ja \"Provoke\" <t>"), what);
          /* "-n" (GearSwap's cancel_spell) drops a held line: nothing runs, even after 2 s */
          { char ml4[] = "/ma \"Stone\" <t>"; prishe_cmd(blk, 10, "1"); for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
            fc = g_fake_tool_calls; int r4 = rl(ml4, 0); for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
            uint32_t eh2 = *(volatile uint32_t *)(blk + 0x6030); int id4 = 0;
            for (uint32_t k = 0; k < 8 && k < eh2; k++) { const uint8_t *e2 = blk + 0x6040 + ((eh2 - 1 - k) % 256) * 128; if (*(const uint32_t *)(e2 + 4) == 8) { id4 = *(const int32_t *)(e2 + 8); break; } }
            char dr[16]; snprintf(dr, sizeof dr, "-%d", id4); prishe_cmd(blk, 11, dr);
            DWORD t1 = GetTickCount(); while (GetTickCount() - t1 < 2600) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
            FILE *lg = fopen("xikit.log", "r"); char l[600]; int seen = 0; if (lg) { while (fgets(l, sizeof l, lg)) if (strstr(l, "dropped by the extension") && strstr(l, "Stone")) seen = 1; fclose(lg); }
            snprintf(what, sizeof what, "prishert: a held line dropped (11 \"-%d\"): returned %d (0), run %ld times in 2.6 s (0), xikit.log names it %d (1)", id4, r4, g_fake_tool_calls - fc, seen);
            check(r4 == 0 && id4 > 0 && g_fake_tool_calls == fc && seen, what); }
          prishe_cmd(blk, 10, "0"); for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          char ml3[] = "/ws \"Fast Blade\" <t>"; fc = g_fake_tool_calls; int r3 = rl(ml3, 0);
          snprintf(what, sizeof what, "prishert: after hold 0 an action line goes on at once: returned %d (7, the stand-in's), reached it %ld (1)", r3, g_fake_tool_calls - fc);
          check(r3 == 7 && g_fake_tool_calls - fc == 1, what); }
        /* (9 Dec) the action-message classifier 0x1009E700 (cdecl: actor index, target index, message id), hooked by
           prishe.dll: a call with record index 0 (no record: the game's code returns at once) becomes event 7 "0|0|6|<class>" */
        { typedef uint32_t (__cdecl *MsgFn)(uint32_t, uint32_t, uint32_t);
          ((MsgFn)(void *)ga(0x1009E700u))(0, 0, 6);
          for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          uint32_t eh2 = *(volatile uint32_t *)(blk + 0x6030); int gotm = 0; char mt[120] = "-";
          for (uint32_t k = 0; k < 8 && k < eh2 && !gotm; k++) { const uint8_t *e2 = blk + 0x6040 + ((eh2 - 1 - k) % 256) * 128;
            if (*(const uint32_t *)(e2 + 4) == 7) { gotm = *(const int32_t *)(e2 + 8) == 6 && !strncmp((const char *)e2 + 12, "0|0|6|", 6); snprintf(mt, sizeof mt, "%s", (const char *)e2 + 12); } }
          snprintf(what, sizeof what, "prishert: the action-message hook: a call of 0x1009E700(0, 0, 6) came back as event 7 index 6 \"%s\" (0|0|6|class)", mt);
          check(gotm, what); }
        /* (9 Dec) cancel (9): refused when the buff is not up; with buff 40 put in the 32 status words (0x10485A30), refused
           next because this host has no language object ([0x10456A28] null): the request 0x100A0590 is never called here */
        { prishe_cmd(blk, 9, "40");
          for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          uint16_t *bw = (uint16_t *)ga(0x10485A30u); uint16_t keepw = bw[0]; bw[0] = 40; prishe_cmd(blk, 9, "40");
          for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          bw[0] = keepw;
          FILE *lg = fopen("xikit.log", "r"); char l[600]; int c1 = 0, c2 = 0;
          if (lg) { while (fgets(l, sizeof l, lg)) { if (strstr(l, "buff 40 not cancelled: that buff is not up")) c1 = 1;
                                                     if (strstr(l, "buff 40 not cancelled: the game's language is not known yet")) c2 = 1; } fclose(lg); }
          snprintf(what, sizeof what, "prishert: cancel (9): refused while buff 40 is not up %d (1), then for want of the game's language %d (1)", c1, c2);
          check(c1 && c2, what); }
        prishe_cmd(blk, 7, "*");
        uint8_t **gsp = (uint8_t **)ga(0x104DFD98u); uint8_t *keep = *gsp; static uint8_t gst[0x40000]; memset(gst, 0, sizeof gst); *gsp = gst;
        uint8_t *pt = (uint8_t *)ga(0x10663AD8u); static uint8_t savep[18 * 0x7C + 0x18]; memcpy(savep, pt, sizeof savep);
        memset(pt, 0, 18 * 0x7C);
        uint8_t *s0 = pt, *s1 = pt + 0x7C, *s6 = pt + 6 * 0x7C;
        s0[0x7A] = 1; *(uint32_t *)(s0 + 0x18) = 0x1001; *(uint16_t *)(s0 + 0x1C) = 3; s0[0x38] = 0x0D;           /* Alice: record 3, party 1, leader, alliance leader */
        s1[0x7A] = 1; *(uint32_t *)(s1 + 0x18) = 0x2002; *(uint16_t *)(s1 + 0x1C) = 0x10; s1[0x38] = 0x01;        /* record 0x10 empty: not present */
        s6[0x7A] = 1; *(uint32_t *)(s6 + 0x18) = 0x3003; *(uint16_t *)(s6 + 0x1C) = 3; *(uint16_t *)(s6 + 0x34) = 1; s6[0x38] = 0x06;   /* +0x34 not 0: the game gives no record */
        /* (2 Dec, RECORD.md 7a) the members' own bytes: names at +6, HP/MP/TP at +0x24/+0x28/+0x2C, percents +0x30/+0x31,
           jobs and levels +0x6D..+0x70, zone +0x32 (Alice's 0: the zeroed state's +0x3C350, so she stays present) */
        strcpy((char *)s0 + 6, "Alice"); strcpy((char *)s1 + 6, "Bob"); strcpy((char *)s6 + 6, "Carol");
        *(uint32_t *)(s0 + 0x24) = 1234; *(uint32_t *)(s0 + 0x28) = 567; *(uint32_t *)(s0 + 0x2C) = 1500; s0[0x30] = 88; s0[0x31] = 42;
        s0[0x6D] = 3; s0[0x6E] = 75; s0[0x6F] = 5; s0[0x70] = 37; *(uint32_t *)(s6 + 0x24) = 900; *(uint16_t *)(s6 + 0x32) = 231;
        *(uint32_t *)ga(0x10664390u) = 0x1001; ((uint32_t *)ga(0x10664394u))[0] = 0x1001; ((uint32_t *)ga(0x10664394u))[1] = 0x3003;
        ((uint8_t *)ga(0x106643A0u))[0] = 1; ((uint8_t *)ga(0x106643A0u))[1] = 2; ((uint8_t *)ga(0x106643A0u))[2] = 0xF;
        ((int8_t *)ga(0x106643A3u))[0] = 2; ((int8_t *)ga(0x106643A3u))[1] = 1; ((int8_t *)ga(0x106643A3u))[2] = 0;
        for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
        const uint8_t *pb = blk + 0x10050, *m0 = pb + 0x20, *m1 = m0 + 96, *m2 = m1 + 96;
        snprintf(what, sizeof what, "prishert: the party in the block: %u members; slot %d \"%s\" record %d present %d flags %x; slot %d present %d; slot %d record %d present %d; alliance leader %x, counts %d %d",
                 *(const uint32_t *)pb, *(const int32_t *)m0, (const char *)m0 + 0x14, *(const int32_t *)(m0 + 12), *(const int32_t *)(m0 + 16), *(const int32_t *)(m0 + 4),
                 *(const int32_t *)m1, *(const int32_t *)(m1 + 16), *(const int32_t *)m2, *(const int32_t *)(m2 + 12), *(const int32_t *)(m2 + 16), *(const uint32_t *)(pb + 4), (int8_t)pb[0x17], (int8_t)pb[0x18]);
        check(*(const uint32_t *)pb == 3 && *(const int32_t *)m0 == 0 && !strcmp((const char *)m0 + 0x14, "Alice") && *(const int32_t *)(m0 + 12) == 3 && *(const int32_t *)(m0 + 16) == 1 && *(const int32_t *)(m0 + 4) == 0x0D && *(const uint32_t *)(m0 + 8) == 0x1001 &&
              *(const int32_t *)m1 == 1 && *(const int32_t *)(m1 + 16) == 0 && *(const int32_t *)(m1 + 12) == 0x10 &&
              *(const int32_t *)m2 == 6 && *(const int32_t *)(m2 + 12) == 3 && *(const int32_t *)(m2 + 16) == 0 && !strcmp((const char *)m2 + 0x14, "Carol") &&
              *(const uint32_t *)(pb + 4) == 0x1001 && *(const uint32_t *)(pb + 12) == 0x3003 && pb[0x14] == 1 && pb[0x16] == 0xF && (int8_t)pb[0x17] == 2 && (int8_t)pb[0x18] == 1, what);
        snprintf(what, sizeof what, "prishert: (2 Dec) the members' own bytes in the block: Alice HP %d MP %d TP %d %d%% %d%% job %d/%d sub %d/%d zone %d; Bob \"%s\"; Carol HP %d zone %d",
                 *(const int32_t *)(m0 + 52), *(const int32_t *)(m0 + 56), *(const int32_t *)(m0 + 60), m0[64], m0[65], m0[66], m0[67], m0[68], m0[69], *(const uint16_t *)(m0 + 70),
                 (const char *)m1 + 0x14, *(const int32_t *)(m2 + 52), *(const uint16_t *)(m2 + 70));
        check(*(const int32_t *)(m0 + 52) == 1234 && *(const int32_t *)(m0 + 56) == 567 && *(const int32_t *)(m0 + 60) == 1500 && m0[64] == 88 && m0[65] == 42 &&
              m0[66] == 3 && m0[67] == 75 && m0[68] == 5 && m0[69] == 37 && *(const uint16_t *)(m0 + 70) == 0 && !strcmp((const char *)m1 + 0x14, "Bob") &&
              *(const int32_t *)(m2 + 52) == 900 && *(const uint16_t *)(m2 + 70) == 231, what);
        snprintf(what, sizeof what, "prishert: the target in the block: %d (-1: no target manager here)", *(const int32_t *)(blk + 0x24));
        check(*(const int32_t *)(blk + 0x24) == -1, what);
        memcpy(pt, savep, sizeof savep); *gsp = keep;
        for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
      }
      if (blk) UnmapViewOfFile(blk); if (hm) CloseHandle(hm); }
    arr[3] = NULL; for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
    w2 = ((WordFn)(uintptr_t)ga(0x10084480u))(act, 2);
    snprintf(what, sizeof what, "prishert: after Alice's record left the array, slot 2 is the record's own again (%04x)", w2 & 0xFFFF);
    check((w2 & 0xFFFF) == 0x2011, what);
    /* (26 Nov) looks go only to records of kind 0 (+0xEE): an "Alice" of kind 1 (an NPC, as seen in the game) gets none */
    rec[0xEE] = 1; arr[3] = rec; for (int f = 0; f < 4; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
    w2 = ((WordFn)(uintptr_t)ga(0x10084480u))(act, 2);
    snprintf(what, sizeof what, "prishert: an Alice of kind 1 keeps the record's slot 2 (%04x, not the look's 2077)", w2 & 0xFFFF);
    check((w2 & 0xFFFF) == 0x2011, what);
    arr[3] = NULL; rec[0xEE] = 0; for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); } }
  /* (Prishe H1) host=1: the shared memory "Local\PrisheHost_<pid>" made by prishe.dll, its magic, and frames written */
  { char nm[64]; snprintf(nm, sizeof nm, "Local\\PrisheHost_%lu", GetCurrentProcessId());
    HANDLE hm = OpenFileMappingA(FILE_MAP_READ, FALSE, nm); const uint8_t *blk = hm ? (const uint8_t *)MapViewOfFile(hm, FILE_MAP_READ, 0, 0, 0x1EB10) : NULL;
    /* (9 Dec, version 6) the game's own stores as T28.md reads them, set by hand: 0x061's max HP 1500 (0x10485638), max MP
       900 (0x1048563C), nation 2 (0x10485684); 0x063 type 9's copy (flag 0x10485824 bit 0x10, id 33 at 0x10485904 slot 0,
       end time at 0x10485944) agreeing with the status word at 0x10485A30 slot 0, and slot 1's copy disagreeing (not known) */
    uint8_t *g61 = (uint8_t *)ga(0x10485638u), *gfl = (uint8_t *)ga(0x10485824u), *g63 = (uint8_t *)ga(0x10485904u), *gst = (uint8_t *)ga(0x10485A30u);
    uint8_t keep61[0x50], keepfl = *gfl, keep63[0xC0], keepst[0x40]; memcpy(keep61, g61, sizeof keep61); memcpy(keep63, g63, sizeof keep63); memcpy(keepst, gst, sizeof keepst);
    *(uint32_t *)g61 = 1500; *(uint32_t *)(g61 + 4) = 900; g61[0x4C] = 2; *gfl |= 0x10;
    ((uint16_t *)gst)[0] = 33; ((uint16_t *)g63)[0] = 33; ((uint32_t *)(g63 + 0x40))[0] = 7407360u;
    ((uint16_t *)gst)[1] = 40; ((uint16_t *)g63)[1] = 41; ((uint32_t *)(g63 + 0x40))[1] = 99u;
    uint32_t f1 = blk ? *(const uint32_t *)(blk + 0x14) : 0;
    for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
    uint32_t f2 = blk ? *(const uint32_t *)(blk + 0x14) : 0;
    uint32_t invf = blk ? *(const uint32_t *)(blk + 0x127F4) : 0;   /* (9 Dec, version 4) the inventory's frame (core/host_channel.h: inv at 0x127F0) */
    snprintf(what, sizeof what, "prishert: host=1: %s exists, magic %.7s, version %u (7), size %u (0x1EB10), frames %u then %u, the inventory written at frame %u", nm, blk ? (const char *)blk : "-", blk ? *(const uint32_t *)(blk + 8) : 0, blk ? *(const uint32_t *)(blk + 12) : 0, f1, f2, invf);
    check(blk && !memcmp(blk, "PRISHE1", 8) && *(const uint32_t *)(blk + 8) == 7 && *(const uint32_t *)(blk + 12) == 0x1EB10 && f2 >= f1 + 3 && invf > 0, what);
    { const uint32_t *px = blk ? (const uint32_t *)(blk + 0x1E050) : NULL;   /* PlayerEx: max_hp, max_mp, nation, clock, language, times_ok, end_times[32] */
      snprintf(what, sizeof what, "prishert: version 6: max HP %u (1500), max MP %u (900), nation %d (2), end times known 0x%x (0x1: slot 1's copy disagrees), slot 0's %u (7407360)",
               px ? px[0] : 0, px ? px[1] : 0, px ? (int)px[2] : -9, px ? px[5] : 0, px ? px[6] : 0);
      check(px && px[0] == 1500 && px[1] == 900 && (int)px[2] == 2 && (px[5] & 3) == 1 && px[6] == 7407360u, what); }
    memcpy(g61, keep61, sizeof keep61); *gfl = keepfl; memcpy(g63, keep63, sizeof keep63); memcpy(gst, keepst, sizeof keepst);   /* (1 Dec) version 2: the party after the commands; (2 Dec) version 3: members of 96 bytes */
    if (blk) UnmapViewOfFile(blk); if (hm) CloseHandle(hm); }
  /* (Prishe M4) dump_textures=1: the game's own prtex01 (8x8, before Prishe's replacement) written once to
     prishe\textures_dump\prtex01_<crc>.dds, when this Prishe has the dump (built with the SDK's texture_replace_core) */
  { WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA("prishe\\textures_dump\\prtex01_*.dds", &fd);
    if (h == INVALID_HANDLE_VALUE) check(0, "prishert: dump_textures=1 wrote prishe\\textures_dump\\prtex01_<crc>.dds");
    else { FindClose(h); char p[MAX_PATH]; snprintf(p, sizeof p, "prishe\\textures_dump\\%s", fd.cFileName);
      FILE *f = fopen(p, "rb"); uint8_t hd[128] = {0}; size_t n = f ? fread(hd, 1, sizeof hd, f) : 0; if (f) fclose(f);
      uint32_t w = 0, hh = 0; memcpy(&hh, hd + 12, 4); memcpy(&w, hd + 16, 4);
      snprintf(what, sizeof what, "prishert: dump_textures=1 wrote %s, a DDS of %ux%u (the game's own 8x8, not the pack's 16x16)", fd.cFileName, w, hh);
      check(n == 128 && !memcmp(hd, "DDS ", 4) && w == 8 && hh == 8, what); } }
  /* the in-game panel (runtime/panel.cpp, when Prishe was built with the SDK's xiimgui): panel_show=1 (xikit_mods.ini),
     five frames through the game's Menu_DrawLayers */
  { int (*panel)(int) = (int (*)(int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_panel");
    if (!panel) printf("note: prishert: prishe.dll has no in-game panel (built without the SDK's xiimgui)\n");
    else {
      uint8_t *mng = (uint8_t *)ga(0x10621838u); uint8_t saved[0xC0]; memcpy(saved, mng, sizeof saved); memset(mng, 0, sizeof saved);
      short *sr = (short *)ga(0x106218B4u); sr[0] = 0; sr[1] = 0; sr[2] = 640; sr[3] = 480;
      static uint8_t cursor[0x400]; memset(cursor, 0, sizeof cursor); void **pcur = (void **)ga(0x104E1D4Cu), *oc = *pcur; *pcur = cursor;
      static uint8_t resmng[0x10000]; memset(resmng, 0, sizeof resmng);
      void **pres = (void **)ga(0x1047BFA8u), *orr = *pres; if (!*pres) { *pres = resmng; *(IDirect3DDevice8 **)(resmng + 0xEBC) = dev; *(void **)(resmng + 0xDC8) = g_cdx; }
      if (!*(void **)(g_cdx + 0xC)) *(IDirect3DDevice8 **)(g_cdx + 0xC) = dev;
      DrawLayersFn draw = (DrawLayersFn)(void *)ga(0x1015F6A0u);
      int f0 = panel(1);
      for (int f = 0; f < 5; f++) { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_BeginScene(dev); draw(mng); IDirect3DDevice8_EndScene(dev); }
      snprintf(what, sizeof what, "prishert: the in-game panel drew 5 frames through Menu_DrawLayers (%d)", panel(1) - f0); check(panel(1) - f0 == 5, what);
      { /* (8 Dec) XK_LONGRUN: the panel drawn for many frames (longrun above) */
        LrCtx lc = { draw, mng }; LrWin a, b; int nw = longrun(dev, "prishert", lr_frame, &lc, &a, &b); longrun_check("prishert", nw, &a, &b); }
      /* (1 Dec, Prishe Studio G1 and T1; XIKit xikit_anim.hpp's hold cap) 20 stand-in skeleton actors (records 100-119,
         each its own part and one motion of the game's CYyMotionQue vtable, as staterun's), more than the 16 the
         Freezer held before. S00 is held first by hand. "/studio" through Command_RunLine: the panel shown (hidden
         first with /prishe panel hide), everyone held and counted, the Studio tab drawn; a frame and a speed written
         through Prishe's setter as the panel calls it; "/studio off": the 19 it held let go with their speeds back,
         S00 still held (held before), panel_show back to 0 */
      { int (*st)(int) = (int (*)(int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_studio");
        int (*sset)(int, int, int, float) = (int (*)(int, int, int, float))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_studio_set");
        void (*scmd)(int, int) = (void (*)(int, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_studio_cmd");
        if (!st || !sset || !scmd) printf("note: prishert: prishe.dll has no /studio (an older Prishe)\n");
        else {
          enum { NS = 20 }; static uint8_t srec[NS][0x300], sact[NS][0x800], spart[NS][0x100], sel_[NS][0x40]; static void *svt[0x100]; float sp0[NS];
          typedef int (__cdecl *RunFn)(char *, uint32_t); RunFn run = (RunFn)(void *)ga(0x10080DC0u);
          for (int k = 0; k < 0x100; k++) svt[k] = (void *)vt_zero;
          svt[0] = (void *)runtime_class_skeleton;
          void **arr = (void **)(uintptr_t)ga(0x10480AF0u);
          for (int i = 0; i < NS; i++) {
            memset(srec[i], 0, sizeof srec[i]); memset(sact[i], 0, sizeof sact[i]); memset(spart[i], 0, sizeof spart[i]); memset(sel_[i], 0, sizeof sel_[i]);
            *(void ***)sact[i] = svt; *(void **)(sact[i] + 0x70) = srec[i]; *(void **)(srec[i] + 0xA0) = sact[i];
            snprintf((char *)srec[i] + 0x7C, 24, "S%02d", i); srec[i][0xEE] = 1; srec[i][0xEF] = 2;
            *(void **)(sact[i] + 0x674 + 0x44) = spart[i]; *(void **)(spart[i] + 0x24 + 0x78 + 4) = sel_[i];
            *(uintptr_t *)sel_[i] = (uintptr_t)ga(0x1032A1C0u); sp0[i] = 1.0f + 0.05f * i;
            *(float *)(sel_[i] + 0x24) = 10.0f + i; *(float *)(sel_[i] + 0x28) = sp0[i];
            arr[100 + i] = srec[i];
          }
          for (int f = 0; f < 3; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          scmd(100, 1);                                                   /* S00 held before /studio */
          /* (2 Dec) the tab drawn before /studio, to be shown again after /studio off */
          void (*ptab)(char *, int) = (void (*)(char *, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_panel_tab");
          char tab0[64] = "", tab1[64] = "", tab2[64] = "";
          if (ptab) ptab(tab0, sizeof tab0);
          /* (set_int is read back at the kit's next check, every 30 frames: xikit_mod.h) */
          { char l1[] = "/prishe panel hide"; run(l1, 0); }
          for (int f = 0; f < 90 && st(5) != 0; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(10); }
          check(st(5) == 0, "prishert: /prishe panel hide: panel_show 0");
          { char l2[] = "/studio"; int rr = run(l2, 0); check(rr == 0, "prishert: \"/studio\" through Command_RunLine returns 0 (taken)"); }
          for (int f = 0; f < 90 && (f < 3 || st(5) != 1); f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(10); }
          int f1 = panel(1);
          for (int f = 0; f < 2; f++) { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_BeginScene(dev); draw(mng); IDirect3DDevice8_EndScene(dev); }
          int zero = 0; for (int i = 0; i < NS; i++) zero += *(float *)(sel_[i] + 0x28) == 0.0f;
          snprintf(what, sizeof what, "prishert: /studio: in the Studio (%d), panel_show %d (1), %d held (20: past the old cap of 16), %d not held, %d newly (19: S00 was held), %d of 20 speeds 0; the Studio tab drew 2 frames (%d)",
                   st(0), st(5), st(1), st(2), st(3), zero, panel(1) - f1);
          check(st(0) == 1 && st(5) == 1 && st(1) == NS && st(2) == 0 && st(3) == NS - 1 && zero == NS && panel(1) - f1 == 2, what);
          /* (18 Dec, Prishe 4.46) Phantasia's state for other mods: prishe's declared phantasia_on (the file within 70 frames) */
          { int on = 0; for (int f = 0; f < 70 && on != 1; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(10); on = (int)GetPrivateProfileIntA("prishe", "phantasia_on", -1, ".\\xikit_mods.ini"); }
            check(on == 1, "prishert: /studio: prishe's phantasia_on is 1 in xikit_mods.ini"); }
          /* (Dear ImGui applies a tab selection at the next BeginTabBar, so the Tools bar's own Studio tab shows one frame after Tools does) */
          if (ptab) { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_BeginScene(dev); draw(mng); IDirect3DDevice8_EndScene(dev); ptab(tab1, sizeof tab1); }
          int w1 = sset(101, 0, 0, 42.5f);
          snprintf(what, sizeof what, "prishert: the panel's frame setter on S01's motion: written %d, frame %.2f (42.50)", w1, *(float *)(sel_[1] + 0x24));
          check(w1 == 1 && *(float *)(sel_[1] + 0x24) == 42.5f, what);
          check(sset(101, 1, 0, 1.0f) == 0, "prishert: the setter writes nothing for a motion the actor does not have (index 1 of one)");
          { char l3[] = "/studio off"; run(l3, 0); }
          for (int f = 0; f < 90 && (f < 3 || st(5) != 0); f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(10); }
          int back = 0; for (int i = 1; i < NS; i++) back += *(float *)(sel_[i] + 0x28) == sp0[i];
          snprintf(what, sizeof what, "prishert: /studio off: out (%d), %d of 19 speeds back, S00 still held (speed %.2f), panel_show %d (0, as before), holds kept %d",
                   st(0), back, *(float *)(sel_[0] + 0x28), st(5), st(4));
          check(st(0) == 0 && back == NS - 1 && *(float *)(sel_[0] + 0x28) == 0.0f && st(5) == 0 && st(4) == 0, what);
          int w2 = sset(101, 0, 1, 0.25f); for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          snprintf(what, sizeof what, "prishert: the panel's speed setter on S01 (not held): written %d, speed %.3f (0.250) two frames later", w2, *(float *)(sel_[1] + 0x28));
          check(w2 == 1 && *(float *)(sel_[1] + 0x28) == 0.25f, what);
          /* (18 Dec, Prishe 4.38) the speed set by hand is kept when the game sets its own rate again, and let go when another
             motion takes the element (its resource handle at +0x34 changes) */
          { *(float *)(sel_[1] + 0x28) = 1.0f; for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
            float kept = *(float *)(sel_[1] + 0x28);
            *(uint32_t *)(sel_[1] + 0x34) = 0x1234u; *(float *)(sel_[1] + 0x28) = 1.0f; for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
            float other = *(float *)(sel_[1] + 0x28); *(uint32_t *)(sel_[1] + 0x34) = 0;
            snprintf(what, sizeof what, "prishert: a speed set by hand kept against the game's rate (%.3f, 0.250), let go for another motion (%.3f, 1.000)", kept, other);
            check(kept == 0.25f && other == 1.0f, what);
            int on = -1; for (int f = 0; f < 70 && on != 0; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(10); on = (int)GetPrivateProfileIntA("prishe", "phantasia_on", -1, ".\\xikit_mods.ini"); }
            check(on == 0, "prishert: /studio off: prishe's phantasia_on is 0 in xikit_mods.ini"); }
          scmd(100, 2); for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          check(*(float *)(sel_[0] + 0x28) == sp0[0], "prishert: S00 let go by hand: its speed back");
          /* (18 Dec, Prishe 4.36) the game rebuilds a held character's actor: the hold comes onto the record's new actor */
          { int (*pc)(int, int) = (int (*)(int, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_carry");
            if (!pc) printf("note: prishert: prishe.dll has no prishe_test_carry (an older Prishe)\n");
            else {
              static uint8_t snew[0x800]; check(pc(0, 2) == 1, "prishert: Acter_ReleaseAllSlots hooked (the rebuild carry)");
              scmd(102, 1); for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
              int fx_on = pc(102, 4), fx_again = pc(102, 4), fx_n = pc(102, 3);        /* (19 Dec, 4.48) its effects held with it */
              int waiting = pc(102, 0), held_gone = pc(102, 1), fx_gone = pc(102, 3);
              memcpy(snew, sact[2], sizeof snew); *(float *)(sel_[2] + 0x28) = 0.75f;          /* the new actor, its motion running */
              for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
              int still = pc(102, 1);                                                             /* no actor yet: waiting */
              *(void **)(srec[2] + 0xA0) = snew;
              for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
              int held_new = pc(102, 1); float sp_new = *(float *)(sel_[2] + 0x28);
              snprintf(what, sizeof what, "prishert: a held actor released: %d waiting (1), held %d (0) and %d (0) with no actor; the new actor held %d (1), its motion's speed %.2f (0.00)",
                       waiting, held_gone, still, held_new, sp_new);
              check(waiting == 1 && held_gone == 0 && still == 0 && held_new == 1 && sp_new == 0.0f, what);
              { int fx_new = pc(102, 3), fx_let = pc(102, 5), fx_after = pc(102, 3);
                snprintf(what, sizeof what, "prishert: 4.48 a character's effects held with it: held %d (1), again %d (0), kept %d (1); the actor released: kept %d (0); "
                         "the new actor's held again %d (1); let go %d (1), kept %d (0)", fx_on, fx_again, fx_n, fx_gone, fx_new, fx_let, fx_after);
                check(fx_on == 1 && fx_again == 0 && fx_n == 1 && fx_gone == 0 && fx_new == 1 && fx_let == 1 && fx_after == 0, what); }
              scmd(102, 2); *(void **)(srec[2] + 0xA0) = sact[2]; *(float *)(sel_[2] + 0x28) = sp0[2];
              for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
            } }
          /* (18 Dec, Prishe 4.45) a window Phantasia hides takes no clicks: the game's NetCellFont_HitTest (0x10118C10,
             thiscall (window, POINT *)) on a stand-in window named "menu    inventor", rectangle 10,20 to 110,120 */
          { int (*phw)(const char *, int, int) = (int (*)(const char *, int, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_hide_windows");
            if (!phw) printf("note: prishert: prishe.dll has no prishe_test_hide_windows (an older Prishe)\n");
            else {
              static uint8_t win[0x100], def[0x80]; memset(win, 0, sizeof win); memset(def, 0, sizeof def);
              memcpy(def + 0x46, "menu    inventor", 16); *(void **)(win + 4) = def;
              *(short *)(win + 0x3A) = 10; *(short *)(win + 0x3C) = 20; *(short *)(win + 0x3E) = 110; *(short *)(win + 0x40) = 120;
              int pt[2] = { 50, 60 };
              typedef uint32_t (__attribute__((thiscall)) *HitFn)(void *, int *); HitFn hit = (HitFn)(void *)ga(0x10118C10u);
              int h0 = (int)(hit(win, pt) & 0xFF); int hooked = phw("menu    inventor", 1, 1);
              int h1 = (int)(hit(win, pt) & 0xFF); phw("menu    inventor", 1, 0); int h2 = (int)(hit(win, pt) & 0xFF);
              snprintf(what, sizeof what, "prishert: a hidden window's hit test: before %d (1), hidden %d (0), shown again %d (1); hook taken %d", h0, h1, h2, hooked);
              check(h0 == 1 && h1 == 0 && h2 == 1 && hooked == 1, what);
            } }
          { char l4[] = "/prishe panel show"; run(l4, 0); }
          for (int i = 0; i < NS; i++) arr[100 + i] = NULL;
          for (int f = 0; f < 90 && (f < 3 || st(5) != 1); f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
          if (ptab) {
            for (int f = 0; f < 2; f++) { IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_BeginScene(dev); draw(mng); IDirect3DDevice8_EndScene(dev); }
            ptab(tab2, sizeof tab2);
            snprintf(what, sizeof what, "prishert: /studio showed \"%s\"; /studio off went back to the tab before it: \"%s\" (\"%s\")", tab1, tab2, tab0);
            check(strcmp(tab1, "Tools/Phantasia (experimental)") == 0 && tab0[0] && strcmp(tab2, tab0) == 0, what);
          } else printf("note: prishert: prishe.dll has no prishe_test_panel_tab (an older Prishe)\n");
        } }
      memcpy(mng, saved, sizeof saved); *pcur = oc; *pres = orr;
    } }
  /* (2 Dec, Prishe Studio G7/G8; XIKit xikit_anim.hpp L22/L23) the animation browser and the pose as the panel calls
     them (prishe_test_studio_pose): record 120's actor (a skeleton actor whose virtual +0x1DC hands back a stand-in
     resource with the motions "idl0" and "wlk1", as staterun's; one part with a mirrored Os2 piece pairing bones 1 and
     6 on axis 1): the names listed, "wlk" played (0: started on the game's own walk); bone 1 turned by 90 degrees
     about x, undone, redone, mirrored onto bone 6, each time the pose's text */
  { int (*sp)(int, int, int, char *, int) = (int (*)(int, int, int, char *, int))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_studio_pose");
    if (!sp) printf("note: prishert: prishe.dll has no animation browser or poses (an older Prishe)\n");
    else {
      char what[600], out[512];
      uint8_t *big = (uint8_t *)VirtualAlloc(NULL, 0x50000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
      uint8_t *mgr = big, *root = big + 0x40100, *na = big + 0x40200, *nb = big + 0x40300;
      void **hroot = (void **)(mgr + 0x100), **ha = (void **)(mgr + 0x104), **hb = (void **)(mgr + 0x108);
      void **gmgr = (void **)(uintptr_t)ga(0x1047D128u); void *mgr0 = *gmgr; *gmgr = mgr;
      *hroot = root; *ha = na; *hb = nb;
      *(uint32_t *)(root + 0x24) = 1; *(void **)(root + 0x28) = hroot; *(void **)(root + 0x14) = hroot; *(void **)(root + 8) = ha;
      memcpy(na + 0x20, "idl0", 4); *(uint32_t *)(na + 0x24) = 0x2B; *(void **)(na + 0x14) = ha; *(void **)(na + 8) = hb; *(void **)(na + 0x28) = hroot;
      memcpy(nb + 0x20, "wlk1", 4); *(uint32_t *)(nb + 0x24) = 0x2B; *(void **)(nb + 0x14) = hb; *(void **)(nb + 0x28) = hroot;
      g_motion_handle = hroot;
      static uint8_t rec[0x300], act[0xA00], part[0x100], piece[0x40], os2[0x80]; static void *vt[0x120], *pvt[0x20], *hos2;
      static uint16_t blist[4] = { 1, 6, 7, 9 }, cnt[2] = { 1, 0 }, words[2];
      for (int k = 0; k < 0x120; k++) vt[k] = (void *)vt_zero;
      vt[0] = (void *)runtime_class_skeleton; vt[0x400 / 4] = (void *)vt_handle_none; vt[0x1DC / 4] = (void *)vt_handle_motion;
      *(void ***)act = vt; *(void **)(rec + 0xA0) = act; strcpy((char *)rec + 0x7C, "Poser");   /* (its part after Play: with
         no part SetMotionFromSources starts nothing, the stand-in has no motion queues) */
      for (int k = 0; k < 0x20; k++) pvt[k] = (void *)vt_zero;
      pvt[0x28 / 4] = (void *)(uintptr_t)ga(0x100251A0u); *(void ***)piece = pvt; hos2 = os2; *(void **)(piece + 8) = &hos2; *(void **)(part + 0x20) = piece;
      *(uint32_t *)(os2 + 0x24) = 0x2A; os2[0x31] = 1; os2[0x32] = 0x80; os2[0x34] = 1; words[0] = (uint16_t)(0 | 1 << 7 | 1 << 14);
      { uint16_t *lp = blist, *cp = cnt, *wp = words; memcpy(os2 + 0x3C, &lp, 4); memcpy(os2 + 0x42, &cp, 4); memcpy(os2 + 0x48, &wp, 4); }
      void **arr = (void **)(uintptr_t)ga(0x10480AF0u); arr[120] = rec;
      int n = sp(120, 0, 0, out, sizeof out);
      snprintf(what, sizeof what, "prishert: the animation browser's list: %d (%s)", n, out); check(n == 2 && !strcmp(out, "idl0 wlk1"), what);
      strcpy(out, "wlk"); int pr = sp(120, 1, 0, out, sizeof out);
      snprintf(what, sizeof what, "prishert: Play \"wlk\": %d (0: SetMotionFromSources found it)", pr); check(pr == 0, what);
      *(void **)(act + 0x674 + 0x44) = part;
      const char *t1 = "xipose 1\n1 turn 0.707107 0.000000 0.000000 0.707107\n";
      int r = sp(120, 2, 1, out, sizeof out); snprintf(what, sizeof what, "prishert: bone 1 turned 90 degrees about x: %d [%s]", r, out); check(r == 1 && !strcmp(out, t1), what);
      r = sp(120, 3, 0, out, sizeof out); snprintf(what, sizeof what, "prishert: undone: %d [%s]", r, out); check(r == 1 && !strcmp(out, "xipose 1\n"), what);
      r = sp(120, 4, 0, out, sizeof out); snprintf(what, sizeof what, "prishert: redone: %d [%s]", r, out); check(r == 1 && !strcmp(out, t1), what);
      r = sp(120, 5, 0, out, sizeof out); snprintf(what, sizeof what, "prishert: mirrored (1 pair, 1>6 on x): %d [%s]", r, out);
      check(r == 1 && !strcmp(out, "xipose 1\n1 turn 0.707107 0.000000 0.000000 0.707107\n6 turn 0.707107 0.000000 0.000000 0.707107\n"), what);
      arr[120] = NULL; for (int f = 0; f < 2; f++) { IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20); }
      r = sp(120, 3, 0, out, sizeof out); check(r == 0, "prishert: the record left: its pose and undo steps forgotten (nothing to undo)");
      *gmgr = mgr0;
    } }
  /* the chat command (runtime/commands.cpp): "/Prishe off b_two" through the game's Command_RunLine entry is taken
     (returns 0, the game's code not run), b_two turned off in profile.json, and the runtime follows: ROM/1/2.DAT is
     a_one's again. (replies_in_chat=0: the reply's /echo is not run in this host) */
  { long (*taken)(void) = (long (*)(void))(void *)GetProcAddress(GetModuleHandleA("prishe.dll"), "prishe_test_commands");
    if (!taken) printf("note: prishert: prishe.dll has no chat commands (an older Prishe)\n");
    else {
      typedef int (__cdecl *RunFn)(char *, uint32_t); char line[] = "/Prishe off b_two"; long t0 = taken();
      Sleep(1100);                                              /* (a later last-write time for profile.json) */
      int rr = ((RunFn)(void *)ga(0x10080DC0u))(line, 0);
      snprintf(p, sizeof p, "%s/ROM/1/2.DAT", dir);
      for (int t = 0; t < 600; t++) {
        read5(*slot, p, GENERIC_READ, b); if (!strcmp(b, "packA")) break;
        IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u, 1.0f, 0); IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL); Sleep(20);
      }
      snprintf(what, sizeof what, "prishert: \"/Prishe off b_two\" through Command_RunLine: returned %d (0), %ld line taken (1); ROM/1/2.DAT then reads \"%s\" (packA: b_two off)", rr, taken() - t0, b);
      check(*(uint8_t *)ga(0x10080DC0u) == 0xE9 && rr == 0 && taken() - t0 == 1 && !strcmp(b, "packA"), what);
    } }
  return 0;
}

int main(int argc, char **argv) {
  int reloadrun = argc > 1 && !strcmp(argv[1], "reload"), chainrun = argc > 1 && !strcmp(argv[1], "chain");
  int strun = argc > 1 && !strcmp(argv[1], "stmod");        /* (16 Dec) the self tracer (kit/self_trace, docs/SELF_TRACE.md) */
  int faultrun = argc > 1 && !strcmp(argv[1], "modfault");   /* (27 Nov, Prishe P4) a mod that faults stays alone */
  int saferun = argc > 1 && !strcmp(argv[1], "safemode");    /* (10 Dec, Prishe build plan 0.1) xikit_safe_mode_once.txt: no mods */
  int staterun = argc > 1 && !strcmp(argv[1], "staterun");   /* (27 Nov) xistate's record, player, zone readers and watchers */
  int toolrun = argc > 1 && !strcmp(argv[1], "toolhook");   /* (25 Nov) another tool's jump at Command_RunLine first */
  int modrun = argc > 1 && (!strcmp(argv[1], "mod") || !strcmp(argv[1], "modrel") || reloadrun);
  int caprun = argc > 1 && !strcmp(argv[1], "capture");
  int factrun = argc > 1 && !strcmp(argv[1], "facts");
  int abrun = argc > 1 && !strcmp(argv[1], "ab");
  int texrun = argc > 1 && !strcmp(argv[1], "texmod"), fxrun = argc > 1 && !strcmp(argv[1], "fxmod");
  int camrun = argc > 1 && !strcmp(argv[1], "cammod"), ovlrun = argc > 1 && !strcmp(argv[1], "ovlmod");
  int audrun = argc > 1 && !strcmp(argv[1], "audmod"), envrun = argc > 1 && !strcmp(argv[1], "envmod");
  int phorun = argc > 1 && !strcmp(argv[1], "phomod"), cfrun = argc > 1 && !strcmp(argv[1], "cfmod");
  int pvrun = argc > 1 && !strcmp(argv[1], "ctmod"), hbrun = argc > 1 && !strcmp(argv[1], "hbmod"), vdrun = argc > 1 && !strcmp(argv[1], "vdmod");
  int uirun = argc > 1 && !strcmp(argv[1], "uimod"), fx2run = argc > 1 && !strcmp(argv[1], "fx2mod"), igrun = argc > 1 && !strcmp(argv[1], "igmod"), xtrun = argc > 1 && !strcmp(argv[1], "xtmod");
  int prirun = argc > 1 && !strcmp(argv[1], "prishe"), prtrun = argc > 1 && !strcmp(argv[1], "prishert");
  int realrun = argc > 1 && (!strcmp(argv[1], "realdev") || texrun || fxrun || camrun || ovlrun || audrun || envrun || phorun || cfrun || uirun || pvrun || hbrun || vdrun || fx2run || igrun || xtrun || prirun || prtrun);
  int nativerun = argc > 1 && !strcmp(argv[1], "native");
  int blockrun = argc > 1 && !strcmp(argv[1], "traceblock");
  int measrun = argc > 1 && !strcmp(argv[1], "measure");
  int pubrun = argc > 1 && !strcmp(argv[1], "public");   /* the public kit (sdk/public_prune.py): no reconstruction DLL, swap=0, mod_public.dll */
  g_faketex[0] = (uint32_t)(uintptr_t)g_texvt;
  int relocated = argc > 1 && (!strcmp(argv[1], "relocated") || !strcmp(argv[1], "modrel")), profile = argc > 1 && !strcmp(argv[1], "profile");
  const char *ini = "xikit.ini";
  setvbuf(stdout, NULL, _IONBF, 0);
  if (relocated && !VirtualAlloc((void *)0x10000000, 0x01000000, MEM_RESERVE, PAGE_NOACCESS)) printf("note: could not reserve 0x10000000\n");
  HMODULE g = LoadLibraryExA("FFXiMain.dll", NULL, DONT_RESOLVE_DLL_REFERENCES);
  if (!g) { printf("FAIL: FFXiMain.dll not mapped (%lu)\n", GetLastError()); return 2; }
  uint32_t rel = (uint32_t)(uintptr_t)g - 0x10000000u;
  g_hrel = rel; load_shifts(g);
  /* Wine maps a DONT_RESOLVE_DLL_REFERENCES image without applying its base relocations, and the unpacked file's
     header directory covers only the last 87 blocks of its table (not .text). In the game every relocation of
     the whole chain is applied, as the dumps show (pipeline/dump_verify.py checks every relocated dword). Apply
     the same chain, read from the .reloc section's start, so the image is as the game would have it. */
  if (rel && *(uint32_t *)(uintptr_t)(ga(GAMMA) + 1) == (uint32_t)(ga(G_PCDX) - g_hrel)) {   /* (its operand: G_PCDX where it is in this build, at the preferred base) */
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)((char *)g + ((IMAGE_DOS_HEADER *)g)->e_lfanew);
    IMAGE_SECTION_HEADER *sh = IMAGE_FIRST_SECTION(nt), *rs = NULL;
    for (int k = 0; k < nt->FileHeader.NumberOfSections; k++) if (!memcmp(sh[k].Name, ".reloc", 7)) rs = &sh[k];
    if (!rs) { printf("FAIL: no .reloc section\n"); return 2; }
    DWORD old; VirtualProtect(g, nt->OptionalHeader.SizeOfImage, PAGE_EXECUTE_READWRITE, &old);
    uint8_t *p = (uint8_t *)g + rs->VirtualAddress, *end = p + rs->Misc.VirtualSize; int n = 0;
    while (p + 8 <= end) {
      IMAGE_BASE_RELOCATION *b = (IMAGE_BASE_RELOCATION *)p;
      if (b->SizeOfBlock < 8 || b->SizeOfBlock % 2 || p + b->SizeOfBlock > end) break;
      WORD *e = (WORD *)(b + 1);
      for (DWORD k = 0; k < (b->SizeOfBlock - sizeof *b) / 2; k++)
        if ((e[k] >> 12) == IMAGE_REL_BASED_HIGHLOW) { *(uint32_t *)((uint8_t *)g + b->VirtualAddress + (e[k] & 0xFFF)) += rel; n++; }
      p += b->SizeOfBlock;
    }
    printf("note: applied %d base relocations (the loader's job; Wine skips it for this load mode); entry dword now %08x\n", n, *(uint32_t *)(uintptr_t)(ga(GAMMA) + 1));
  }
  printf("FFXiMain.dll at %p (delta %+ld)\n", g, (long)rel);
  check(!relocated || rel != 0, relocated ? "the game DLL was loaded away from its analysed base" : "the game DLL at its analysed base");
  uint8_t orig_set[5], orig_gam[5];
  memcpy(orig_set, (void *)(uintptr_t)ga(SETCOLOR), 5); memcpy(orig_gam, (void *)(uintptr_t)ga(GAMMA), 5);
  uint8_t orig_ecb[9]; memcpy(orig_ecb, (void *)(uintptr_t)ga(0x100096B0u), 9);     /* CDx::EndClearBegin (the mod run) */
  for (int k = 0; k < 97; k++) g_vtbl[k] = (void *)other_slot;
  g_vtbl[15] = (void *)fake_present;
  g_vtbl[3] = (void *)d_tcl; g_vtbl[34] = (void *)d_beginscene; g_vtbl[20] = (void *)d_createtex; g_vtbl[75] = (void *)d_createvs;
  g_vtbl[16] = (void *)d_getbb; g_vtbl[27] = (void *)d_createimg; g_vtbl[28] = (void *)d_copyrects;
  for (int k = 0; k < 11; k++) g_svt[k] = (void *)other_slot;
  g_svt[2] = (void *)s_release; g_svt[8] = (void *)s_desc; g_svt[9] = (void *)s_lock; g_svt[10] = (void *)s_unlock;
  g_paint_site = (uint8_t *)(uintptr_t)ga(GETCOLOR);   /* (SetColor is quarantined by the crash checks before the trace) */
  *(void **)(g_cdx + 0xC) = &g_dev; g_cdx[0x915] = 0x5A;
  *(void **)(uintptr_t)ga(G_PCDX) = g_cdx;
  if (measrun) {
    fill_iat(g);
    int r = measure_run(g, rel);
    printf("%s\n", fails || r ? "FAILED" : "ALL OK");
    ExitProcess(fails || r ? 1 : 0);
  }
  if (realrun) {
    /* a real Direct3D 8 device in the game's place (whichever d3d8.dll loads: Wine's, or kit/d3d8on11 next to this
       program): the kit must hook it as it hooks the game's (its own vtable copy) and write its frame times */
    WNDCLASSA wc; memset(&wc, 0, sizeof wc); wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "xh"; RegisterClassA(&wc);
    HWND w = CreateWindowA("xh", "xh", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 160, 120, NULL, NULL, wc.hInstance, NULL);
    typedef IDirect3D8 *(WINAPI *Create8)(UINT);
    HMODULE d8 = LoadLibraryA("d3d8.dll"); Create8 c8 = d8 ? (Create8)(void *)GetProcAddress(d8, "Direct3DCreate8") : NULL;
    IDirect3D8 *d3d = c8 ? c8(D3D_SDK_VERSION) : NULL;
    if (!d3d) { printf("FAIL: Direct3DCreate8\n"); return 2; }
    D3DPRESENT_PARAMETERS pp; memset(&pp, 0, sizeof pp);
    pp.BackBufferWidth = 64; pp.BackBufferHeight = 64; pp.BackBufferFormat = D3DFMT_X8R8G8B8; pp.BackBufferCount = 1;
    pp.SwapEffect = cfrun ? D3DSWAPEFFECT_COPY : D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = w; pp.Windowed = TRUE;
    if (cfrun) pp.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
    IDirect3DDevice8 *dev = NULL;
    HRESULT hr = IDirect3D8_CreateDevice(d3d, D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, w, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev);
    if (FAILED(hr) || !dev) { printf("FAIL: CreateDevice 0x%08lX\n", (unsigned long)hr); return 2; }
    void *vt0 = *(void **)dev;
    *(void **)(g_cdx + 0xC) = dev;
    touch_ini(ini, prtrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=0\nreport_every=60\nhotkey=0\nmods=prishe.dll\n"
                 : prirun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=0\nreport_every=60\nhotkey=0\nmods=prishe_probe.dll\n"
                 : texrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=texture_replace.dll\n"
                 : fx2run ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=effect_comfort.dll\n"
                 : hbrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=hotbar.dll\n"
                 : vdrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=vanadiel.dll\n"
                 : xtrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=xitest.dll,xitest_b.dll\n"
                 : igrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=imgui_panel.dll\n"
                 : pvrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=click_target.dll,cursor_calm.dll,nameplates.dll,gear_tint.dll\n"
                 : uirun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=ui_layout.dll,context_menu.dll\n"
                 : cfrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=color_filter.dll\n"
                 : phorun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=photo_mode.dll\n"
                 : envrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=world_light.dll,sky_colour.dll\n"
                 : audrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=audio_mix.dll\n"
                 : ovlrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=file_overlay.dll\n"
                 : camrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=camera_view.dll\n"
                 : fxrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nmods=effect_comfort.dll\n"
                          : "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\n");
    if (fx2run) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[effect_comfort]\nfx_list=1\n", mf); fclose(mf); }
                  mf = fopen("effects.txt", "w"); if (mf) { fputs("# path-prefix percent\nspel/fire 0\nfile:4321 0\n", mf); fclose(mf); } fill_iat(g); }
    if (uirun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[ui_layout]\nui_dx=100\nui_list=1\n[context_menu]\ncm_run=0\n", mf); fclose(mf); }
      { FILE *cf = fopen("context_menu.txt", "w"); if (cf) { fputs("# (15 Dec) context_menu's entries for uimod\nCheck|/check <t>|Check the target\nWave|/wave\n", cf); fclose(cf); } }
                 mf = fopen("ui_layout.txt", "w"); if (mf) { fputs("# window dx dy\nmenuinventor 5 -3\n", mf); fclose(mf); } fill_iat(g); }
    if (prtrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[prishe]\npanel_show=1\nreplies_in_chat=0\nextension_lines=0\ndump_textures=1\nhost=1\n", mf); fclose(mf); } }   /* (Prishe's in-game panel shown) */
    if (vdrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[vanadiel]\nvd_dry=1\nvd_log_quiet=30\nvd_map=1\nvd_compass=1\n", mf); fclose(mf); } remove("vanadiel_weather.csv"); remove("vanadiel_alarms.txt"); }
    if (hbrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[hotbar]\nhb_dry=1\n", mf); fclose(mf); }
                 mf = fopen("hotbar.txt", "w"); if (mf) { fputs("bar 1 3 100 100\nbar 2 4 10 10 v\nxiv xiv\nwindower win\njob war\nset Sword\n"
                   "1.1 f9 Heal = /heal\n1.2 c-1 Check = /check <t>\n1.3 none Wave = /wave\nbattle 2.1 none Seq = /wave; wait 0.2; /bow\n"
                   "field 2.2 none Tag = hb env battle\n", mf); fclose(mf); }
                 CreateDirectoryA("xiv", NULL); CreateDirectoryA("xiv\\data", NULL); CreateDirectoryA("xiv\\priv_res", NULL);
                 mf = fopen("xiv\\data\\General.lua", "w"); if (mf) { fputs("xivhotbar_keybinds_general['Root'] = {\n  { 'battle 2 2', 'macro', 'input /sit;wait 0.1;input /stand', '', 'Sit' },\n}\n", mf); fclose(mf); }
                 mf = fopen("xiv\\data\\war.lua", "w"); if (mf) { fputs("xivhotbar_keybinds_job['Base'] = {\n  { 'battle 1 2', 'ja', 'Provoke', 't', 'Prov' },\n"
                   "  { 'battle 2 3', 'ma', 'Cure', 'stpc', 'Cure' },\n}\nxivhotbar_keybinds_job['Sword'] = {\n  { 'battle 2 4', 'ws', \"Fast Blade\", 't', 'FB' },\n}\n"
                   "xivhotbar_keybinds_job['Club'] = {\n  { 'battle 2 4', 'ws', 'Brainshaker', 't', 'BS' },\n}\n", mf); fclose(mf); }
                 mf = fopen("xiv\\priv_res\\spells.lua", "w"); if (mf) { fputs("return {\n  [1] = { id = 1, en = \"Cure\", ja = \"x\", levels = { [3] = 1, [5] = 3 }, mp_cost = 8, prefix = \"/magic\", range = 12, cast_time = 2, recast = 5, recast_id = 1, skill = 33, targets = 63, type = \"WhiteMagic\" },\n"
                   "  [159] = { id = 159, en = \"Stone\", ja = \"x\", element = 3, mp_cost = 4, prefix = \"/magic\", range = 12, recast_id = 159, skill = 36, targets = 32, type = \"BlackMagic\" },\n"
                   "  [896] = { id = 896, en = \"Shantotto\", ja = \"x\", levels = { [1] = 1 }, mp_cost = 0, targets = 1, type = \"Trust\" },\n}\n", mf); fclose(mf); }
                 mf = fopen("xiv\\priv_res\\job_abilities.lua", "w"); if (mf) { fputs("return {\n  [35] = { id = 35, en = \"Provoke\", element = 1, mp_cost = 0, prefix = \"/jobability\", range = 11, recast_id = 5, targets = 32, tp_cost = 0, type = \"JobAbility\" },\n"
                   "  [255] = { id = 255, en = \"Sic\", element = 0, mp_cost = 0, prefix = \"/pet\", range = 11, recast_id = 102, targets = 32, tp_cost = 0, type = \"PetCommand\" },\n"
                   "  [600] = { id = 600, en = \"Geocrush\", element = 3, mp_cost = 0, prefix = \"/pet\", range = 4, recast_id = 173, targets = 32, tp_cost = 0, type = \"BloodPactRage\" },\n"
                   "  [672] = { id = 672, en = \"Foot Kick\", element = 0, mp_cost = 1, prefix = \"/pet\", range = 4, recast_id = 102, targets = 32, tp_cost = 0, type = \"Monster\" },\n}\n", mf); fclose(mf); }
                 mf = fopen("xiv\\priv_res\\weapon_skills.lua", "w"); if (mf) { fputs("return {\n  [32] = { id = 32, en = \"Fast Blade\", element = 0, range = 2, skill = 3, skillchain_a = \"Scission\", skillchain_b = \"\", skillchain_c = \"\", targets = 32 },\n"
                   "  [33] = { id = 33, en = \"Burning Blade\", element = 0, range = 2, skill = 3, skillchain_a = \"Liquefaction\", skillchain_b = \"\", skillchain_c = \"\", targets = 32 },\n"
                   "  [162] = { id = 162, en = \"Brainshaker\", element = 4, range = 2, skill = 11, skillchain_a = \"Reverberation\", skillchain_b = \"\", skillchain_c = \"\", targets = 32 },\n}\n", mf); fclose(mf); }
                 CreateDirectoryA("xiv\\lib", NULL); CreateDirectoryA("win", NULL); CreateDirectoryA("win\\res", NULL);
                 mf = fopen("xiv\\lib\\bloodpacts.lua", "w"); if (mf) { fputs("return {\n  [600] = { id = 600, en = \"Geocrush\", damage = \"magic\" },\n}\n", mf); fclose(mf); }
                 /* Windower's res\monster_abilities.lua, written as Windower writes it (no spaces) */
                 mf = fopen("win\\res\\monster_abilities.lua", "w"); if (mf) { fputs("return {\n    [3840] = {id=3840,en=\"Foot Kick\",ja=\"x\",skillchain_a=\"Reverberation\",skillchain_b=\"\",skillchain_c=\"\"},\n    [3841] = {id=3841,en=\"Dust Cloud\",ja=\"x\"},\n}\n", mf); fclose(mf); }
                 /* Windower's res\items.lua (no spaces), and Petit Trois's icon for the Potion: a 2x2 BMP */
                 mf = fopen("win\\res\\items.lua", "w"); if (mf) { fputs("return {\n    [4112] = {id=4112,en=\"Potion\",ja=\"x\",category=\"Usable\",targets=1,type=7},\n"
                   "    [4128] = {id=4128,en=\"Ether\",ja=\"x\",category=\"Usable\",targets=1,type=7},\n    [16535] = {id=16535,en=\"Bronze Sword\",ja=\"x\",category=\"Weapon\",skill=3,targets=0,type=4},\n"
                   "    [17024] = {id=17024,en=\"Ash Club\",ja=\"x\",category=\"Weapon\",skill=11,targets=0,type=4},\n}\n", mf); fclose(mf); }
                 CreateDirectoryA("xiv\\images", NULL); CreateDirectoryA("xiv\\images\\icons", NULL); CreateDirectoryA("xiv\\images\\icons\\items", NULL);
                 mf = fopen("xiv\\images\\icons\\items\\4112.bmp", "wb");
                 if (mf) { static const unsigned char bmp[70] = { 'B','M',70,0,0,0,0,0,0,0,54,0,0,0, 40,0,0,0, 2,0,0,0, 2,0,0,0, 1,0, 24,0, 0,0,0,0, 16,0,0,0, 0x13,0x0B,0,0, 0x13,0x0B,0,0, 0,0,0,0, 0,0,0,0,
                     0,0,255, 0,255,0, 0,0, 255,0,0, 255,255,255, 0,0 }; fwrite(bmp, 1, sizeof bmp, mf); fclose(mf); }
                 /* (29 Nov) Horizon's spell list (Windower's no-space form): a spell only it has */
                 mf = fopen("xiv\\priv_res\\horizon_spells.lua", "w"); if (mf) { fputs("return {\n    [1] = {id=1,en=\"Cure\",ja=\"x\",levels={[3]=1,[5]=3},mp_cost=8,prefix=\"/magic\",range=12,targets=63,type=\"WhiteMagic\"},\n"
                   "    [990] = {id=990,en=\"Horizon Glow\",ja=\"x\",mp_cost=1,prefix=\"/magic\",range=12,targets=1,type=\"WhiteMagic\"},\n}\n", mf); fclose(mf); }
                 mf = fopen("xiv\\priv_res\\spell_descriptions.lua", "w"); if (mf) { fputs("return {\n  [1] = { id = 1, en = \"Restores target's HP.\" },\n}\n", mf); fclose(mf); }
                 mf = fopen("xiv\\priv_res\\ability_descriptions.lua", "w"); if (mf) { fputs("return {\n  [32] = { id = 32, en = \"Delivers a two-hit attack.\" },\n  [547] = { id = 547, en = \"Goads an enemy into attacking you.\" },\n}\n", mf); fclose(mf); }
                 fill_iat(g); fake_tool_hook(); }
    if (pvrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[click_target]\nct_show=1\nct_log=1\n[cursor_calm]\ncc_mode=2\n", mf); fclose(mf); }
                 mf = fopen("nameplates.txt", "w"); if (mf) { fputs("# test\nAyame|FF2010|the guard\nBob|-|\nCid||x\nZed|80FF80|a name far too long for the plate to hold\n", mf); fclose(mf); } fill_iat(g); }
    if (cfrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[color_filter]\ncb_mode=2\ncb_simulate=1\ncb_strength=100\ncb_check=1\n", mf); fclose(mf); } }
    if (phorun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[photo_mode]\nphoto=1\nphoto_yaw=90\nphoto_dist=200\nphoto_shot=1\nphoto_hide_ui=1\n", mf); fclose(mf); } fill_iat(g); }
    if (envrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[world_light]\nfog_distance=50\nfog_r=200\nambient=150\nlight=200\ntime_of_day=600\n[sky_colour]\nsk_key0=16711680\nsk_key3=65280\nsk_tint=8421504\n", mf); fclose(mf); } fill_iat(g); }
    if (audrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[audio_mix]\nvol_interface=50\nvol_effects=150\nvol_ambient=25\nvol_music=50\n", mf); fclose(mf); } fill_iat(g); }
    if (ovlrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[file_overlay]\noverlay_log=1\n", mf); fclose(mf); } fill_iat(g); }
    if (camrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[camera_view]\nfov_deg=90\nfar_percent=200\ndraw_percent=200\n", mf); fclose(mf); } fill_iat(g); }
    if (fxrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[effect_comfort]\nflash_limit=50\nfx_intensity=50\nfx_all_blended=1\n", mf); fclose(mf); } fill_iat(g); }
    if (texrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[texture_replace]\ntex_dump=1\ntex_log=1\n", mf); fclose(mf); } fill_iat(g); }
    if (prtrun) { fill_iat(g); fake_tool_hook(); }   /* (9 Dec) a line prishe.dll passes on reaches the stand-in, not the game's handlers */
    if (prirun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[prishe_probe]\nprobe_again=0\n", mf); fclose(mf); } fill_iat(g); prishe_patch(); }
    if (!LoadLibraryA("xikit.dll")) { printf("FAIL: xikit.dll not loaded (%lu)\n", GetLastError()); return 2; }
    for (int t = 0; t < 400 && *(void **)dev == vt0; t++) Sleep(50);
    if (texrun || fxrun || camrun || ovlrun || audrun || envrun || phorun || cfrun || uirun || pvrun || hbrun || vdrun || fx2run || igrun || xtrun || prirun || prtrun) {
      if (prtrun) prishert_run(dev, g); else if (prirun) prishe_run(dev); else if (texrun) texmod_run(dev); else if (fxrun) fxmod_run(dev); else if (camrun) cammod_run(dev); else if (ovlrun) ovlmod_run(dev, g); else if (audrun) audmod_run(dev); else if (envrun) envmod_run(dev); else if (phorun) phomod_run(dev); else if (cfrun) cfmod_run(dev); else if (uirun) uimod_run(dev); else if (pvrun) ctmod_run(dev); else if (hbrun) hbmod_run(dev); else if (vdrun) vdmod_run(dev); else if (igrun) igmod_run(dev); else if (xtrun) xtmod_run(dev); else fx2mod_run(dev);
      printf("%s\n", fails ? "FAILED" : "ALL OK");
      ExitProcess(fails ? 1 : 0);
    }
    check(*(void **)dev != vt0, "the kit hooked the real device (its own vtable copy)");
    int okp = 1;
    for (int f = 0; f < 200; f++) {                         /* through the object's vtable, as the game calls it */
      IDirect3DDevice8_Clear(dev, 0, NULL, D3DCLEAR_TARGET, 0xFF000000u | (DWORD)f, 1.0f, 0);
      okp &= SUCCEEDED(IDirect3DDevice8_Present(dev, NULL, NULL, NULL, NULL));
    }
    check(okp, "200 frames presented through the hooked device");
    char name[MAX_PATH], line[512]; snprintf(name, sizeof name, "xikit_timing_%lu.csv", GetCurrentProcessId());
    FILE *tm = fopen(name, "r"); int trows = 0;
    if (tm) { while (fgets(line, sizeof line, tm)) if (line[0] >= '0' && line[0] <= '9') trows++; fclose(tm); }
    check(trows >= 3, "xikit_timing_<pid>.csv has a line per 60 frames");
    IDirect3DDevice8_Release(dev); IDirect3D8_Release(d3d);
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  /* include_untested=1: these checks are about how the kit patches, so they use functions whatever their gate
     coverage; the default (untested functions left out) is checked below */
  uint8_t orig_frame[5]; memcpy(orig_frame, (void *)(uintptr_t)ga(FRAME_RENDER), 5);
  if (saferun) { FILE *sf = fopen("xikit_safe_mode_once.txt", "w"); if (sf) fclose(sf); }
  if (modrun && !reloadrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[mod_test]\nmt_level=5\n", mf); fclose(mf); } }   /* (settings, below) */
  if (pubrun) { FILE *mf = fopen("xikit_mods.ini", "w"); if (mf) { fputs("[mod_public]\nmp_level=5\n", mf); fclose(mf); } }
  touch_ini(ini, pubrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nmods=mod_public.dll\n"
                 : toolrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nmods=mod_cmd.dll\n"
                 : strun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=0\nmods=self_trace.dll\n"
                 : chainrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nmods=mod_test.dll,mod_chain.dll\nmod_reload=1\n"
                 : faultrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nmods=mod_test.dll,mod_fault.dll,mod_hookfault.dll,mod_future.dll\n"
                 : saferun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nmods=mod_test.dll\n"
                 : staterun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nmods=mod_state.dll\n"
                 : abrun ? "[xikit]\nlog_folder=1\nswap=1\ninclude_untested=1\ncount_calls=1\nreport_every=60\nhotkey=0\nab=1\nab_after=0\nab_phase=1\nab_rounds=2\nab_settle=3\n"
                 : profile ? "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nprofile=1\ncall_time=1\nkernel_calls=2\ntrace=1\ntrace_after=4\ntrace_count=1\nsample=1\ntrace_pictures=1\n"
                 : reloadrun ? "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nmods=mod_test.dll\nmod_reload=1\n"
                 : modrun ? "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nprofile=1\nmods=mod_test.dll\n"
                 : factrun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nfacts=1\n"
                 : blockrun ? "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\ncount_calls=1\nreport_every=60\nhotkey=0\ntrace=1\ntrace_after=4\ntrace_count=1\ntrace_alternate=4\n"
                 : nativerun ? "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nsample=2\nsample_ms=1\nsample_window=1\n"
                 : caprun ? "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\ncapture=CXiSkeletonActor::GetColor,CXiSkeletonActor::SetColor\ncapture_count=1\ncapture_pages=4096\n"
                         : "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\n");
  const char *tform = getenv("XT_TOOL_FORM"); if (!tform) tform = "e9";
  if (toolrun) fake_tool_form(tform);
  if (!LoadLibraryA("xikit.dll")) { printf("FAIL: xikit.dll not loaded (%lu)\n", GetLastError()); return 2; }
  for (int t = 0; t < 400 && g_dev.vt == g_vtbl; t++) Sleep(50);
  check(g_dev.vt != g_vtbl, "the kit hooked the device (its own vtable copy)");
  if (blockrun) {
    /* trace_alternate=4: 20 frames, the swaps flipped every 4 (frames 0-3 off, 4-7 on, 8-11 off, 12-15 on, 16-19 off);
       trace_after counts from the first frame the kit sees: frames every 20 ms for 7 s, so the timer and the 28 frames
       of the trace (8 to settle, 20 recorded) fall inside them whenever the kit's start-up ends */
    for (int i = 0; i < 350; i++) { present(1); Sleep(20); }
    char name[64], line[512]; snprintf(name, sizeof name, "xikit_trace_%lu_1.txt", GetCurrentProcessId());
    FILE *tr = fopen(name, "r"); int hdr = 0, last = -1, bad = 0, seen = 0;
    if (tr) { while (fgets(line, sizeof line, tr)) { if (!strncmp(line, "# d3d trace v1: alternating", 27) && strstr(line, "; 20 frames; block 4;")) hdr = 1;
                unsigned lab, fr; if (line[0] != '#' && sscanf(line, "%u %u 15", &lab, &fr) == 2) { seen++; if (lab != ((fr / 4) & 1)) bad = 1; if ((int)fr > last) last = fr; } } fclose(tr); }
    if (!(hdr && seen >= 20 && last == 19 && !bad)) printf("  (header %d, Present lines %d, last frame %d, wrong label %d)\n", hdr, seen, last, bad);
    check(hdr && seen >= 20 && last == 19 && !bad, "trace_alternate=4: the trace has 20 frames, the swaps off in frames 0-3, 8-11, 16-19 and on in 4-7, 12-15");
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  check(g_vtbl[15] == (void *)fake_present, "the original vtable was not written");
  if (pubrun) {
    /* the public kit: no gfx_recon_ingame.dll and swap=0. mod_public.dll (mod_public.cpp, built against the cut SDK)
       hooks CDx::EndClearBegin (in the cut manifest) with a pass-through, and BeginScene at the device; settings */
    present(4);
    char line[256]; HMODULE m = GetModuleHandleA("mod_public.dll");
    check(GetModuleHandleA("gfx_recon_ingame.dll") == NULL, "no reconstruction DLL is loaded");
    check(m != NULL, "mods=mod_public.dll: the kit loaded the mod");
    if (!m) { printf("FAILED\n"); ExitProcess(1); }
    check(*(volatile long *)GetProcAddress(m, "mod_init_rel") == (long)rel, "the mod's xi_rel was the game's load delta when its init ran");
    check(*(volatile long *)GetProcAddress(m, "mod_hook_result") == 0, "XI_HOOK(CDx::EndClearBegin) returned XIKIT_OK");
    uint8_t *ecb = (uint8_t *)(uintptr_t)ga(0x100096B0u), *tr = *(uint8_t **)GetProcAddress(m, "mod_prev_ecb");
    IMAGE_NT_HEADERS *mnt = (IMAGE_NT_HEADERS *)((char *)m + ((IMAGE_DOS_HEADER *)m)->e_lfanew);
    int32_t d; memcpy(&d, ecb + 1, 4); uintptr_t to = (uintptr_t)ecb + 5 + d;
    { typedef void *(__cdecl *HtFn)(void *); HtFn ht = (HtFn)GetProcAddress(GetModuleHandleA("xikit.dll"), "xikit_hook_target"); if (ht) to = (uintptr_t)ht((void *)to); }   /* (11 Dec, 0.7: past the guard) */
    check(ecb[0] == 0xE9 && to >= (uintptr_t)m && to < (uintptr_t)m + mnt->OptionalHeader.SizeOfImage, "CDx::EndClearBegin's entry jumps into the mod");
    int ok = tr != NULL;
    if (ok) {                                   /* the trampoline: 9 bytes copied, its call re-aimed, jmp entry+9 */
      int32_t dg, dt, dj; memcpy(&dt, tr + 5, 4); memcpy(&dj, tr + 10, 4); memcpy(&dg, ecb + 5, 4);
      ok = tr[4] == 0xE8 && (uintptr_t)tr + 9 + dt == (uintptr_t)ecb + 9 + dg && tr[9] == 0xE9 && (uintptr_t)tr + 14 + dj == (uintptr_t)ecb + 9
           && !memcmp(tr, orig_ecb, 4);
    }
    check(ok, "its previous is a trampoline to the game's own code (copied call re-aimed, jump back to entry+9)");
    check(!memcmp((void *)(uintptr_t)ga(SETCOLOR), orig_set, 5) && !memcmp((void *)(uintptr_t)ga(GAMMA), orig_gam, 5),
          "nothing else is patched: SetColor and FontGlyphCache_GetDevice keep the game's bytes");
    check(*(volatile long *)GetProcAddress(m, "mod_frames") >= 2, "xikit_mod_frame ran each frame");
    typedef HRESULT (__stdcall *Dev0Fn)(void *);
    volatile long *begins = (volatile long *)GetProcAddress(m, "mod_begins"); long b0 = *begins; int bs0 = bs_calls;
    HRESULT h1 = ((Dev0Fn)g_dev.vt[34])(&g_dev);
    check(*(volatile long *)GetProcAddress(m, "mod_dev_result") == 0 && *begins == b0 + 1 && bs_calls == bs0 + 1 && h1 == 0,
          "the BeginScene device hook ran, and its previous reached the device's own BeginScene");
    volatile long *v0 = (volatile long *)GetProcAddress(m, "mod_set_v0"), *told = (volatile long *)GetProcAddress(m, "mod_set_told"),
                  *val = (volatile long *)GetProcAddress(m, "mod_set_val");
    check(*v0 == 5, "settings: declare_int read 5 from xikit_mods.ini ([mod_public] mp_level)");
    Sleep(20); WritePrivateProfileStringA("mod_public", "mp_level", "7", ".\\xikit_mods.ini"); present(70);
    check(*told >= 1 && *val == 7, "settings: the file changed to 7: the kit read it and called xikit_mod_settings");
    FILE *lg = fopen("xikit.log", "r"); int norec = 0, hooked = 0;
    if (lg) { while (fgets(line, sizeof line, lg)) {
                if (strstr(line, "no gfx_recon_ingame.dll and swap=0")) norec = 1;
                if (strstr(line, "mod mod_public.dll: hooked CDx::EndClearBegin") && strstr(line, "previous = the game's code (trampoline)")) hooked = 1; } fclose(lg); }
    check(norec && hooked, "xikit.log: no reconstruction and swap=0; the hook, with the game's code as previous");
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  {   /* build translation: the moved code ranges the kit read from this build's manifest reach the reconstruction */
    int32_t *xs = (int32_t *)GetProcAddress(GetModuleHandleA("gfx_recon_ingame.dll"), "xi_shift");
    printf("xi_shift:");
    if (xs) for (int i = 0; i <= 3 * xs[0] && i < 1 + 3 * 64; i++) printf(" %ld", (long)xs[i]);
    printf("\n");
    int swap0 = 0; { FILE *ki = fopen("xikit.ini", "r"); char kl[256];      /* (28 Nov) this mode's kit configuration */
      if (ki) { while (fgets(kl, sizeof kl, ki)) if (!strncmp(kl, "swap=0", 6)) swap0 = 1; fclose(ki); } }
    if (swap0 && !GetModuleHandleA("gfx_recon_ingame.dll"))      /* swap=0: the kit loads no reconstruction to fill */
      printf("note: swap=0 and no reconstruction loaded, so its xi_shift is not checked here\n");
    else check(xs != NULL, "the reconstruction exports xi_shift and the kit filled it (its ranges: the xi_shift line)");
  }
  present(2);
  uint8_t *set = (uint8_t *)(uintptr_t)ga(SETCOLOR), *gam = (uint8_t *)(uintptr_t)ga(GAMMA);
  if (g_no_swap && (argc < 2 || !strcmp(argv[1], "base") || !strcmp(argv[1], "relocated"))) {     /* a build where some functions changed: nothing of the reconstruction is swapped in (the mod runs go on below: mods work there) */
    present(2); Sleep(200); present(2);
    check(!memcmp(set, orig_set, 5) && !memcmp(gam, orig_gam, 5), "no_swap build: with swap=1 the entries stay the game's code");
    FILE *lf = fopen("xikit.log", "r"); char line[600]; int said = 0;
    if (lf) { while (fgets(line, sizeof line, lf)) if (strstr(line, "this build swaps nothing in from the reconstruction")) said = 1; fclose(lf); }
    check(said, "no_swap build: xikit.log says why nothing is swapped");
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (abrun) {
    /* ab=1 with log_folder=1: 4 phases of 1 s, A B B A; the swapped entries follow the phases; everything the kit writes
       goes to one new folder under xikit_logs */
    char seq[64] = ""; int ns = 0; int last = -1; DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < 6500) {
      present(1); Sleep(5);
      int on = set[0] == 0xE9;
      if (on != last && ns < 60) { seq[ns++] = on ? 'B' : 'A'; last = on; }
    }
    seq[ns] = 0;
    check(!strncmp(seq, "BABAB", 5) || !strncmp(seq, "ABAB", 4), "ab: the swaps went off and on with the phases");
    printf("note: entry states seen in order: %s (A B B A: off, on, on, off, then on again after the test)\n", seq);
    check(GetFileAttributesA("xikit.log") == INVALID_FILE_ATTRIBUTES, "log_folder=1: no xikit.log next to xikit.dll");
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA("xikit_logs\\*_*", &fd); char dir[MAX_PATH] = "";
    if (h != INVALID_HANDLE_VALUE) { snprintf(dir, sizeof dir, "xikit_logs\\%s", fd.cFileName); FindClose(h); }
    check(dir[0] != 0, "log_folder=1: a folder xikit_logs\\<date>_<time>_<pid> was made");
    char p2[MAX_PATH], line[512]; int rows = 0, labels_ok = 1, summary = 0; const char *want = "ABBA";
    snprintf(p2, sizeof p2, "%s\\xikit_ab_%lu_1.csv", dir, GetCurrentProcessId());
    FILE *af = fopen(p2, "r");
    if (af) { while (fgets(line, sizeof line, af)) {
        int ph, n; char lab; double mean;
        if (sscanf(line, "%d,%c,%d,%lf", &ph, &lab, &n, &mean) == 4) { if (ph < 1 || ph > 4 || lab != want[ph - 1] || n < 1 || mean <= 0) labels_ok = 0; rows++; }
        if (!strncmp(line, "# A (off):", 10)) summary = 1; } fclose(af); }
    check(rows == 4 && labels_ok && summary, "ab: xikit_ab_<pid>_1.csv in that folder has 4 phases A B B A with frames, and the summary");
    snprintf(p2, sizeof p2, "%s\\xikit.log", dir); int done = 0; FILE *lf = fopen(p2, "r");
    if (lf) { while (fgets(line, sizeof line, lf)) if (strstr(line, "ab: done. A (off)")) done = 1; fclose(lf); }
    check(done, "ab: xikit.log (in that folder) has the comparison");
    present(1); Sleep(150); present(1);                     /* a stutter: one frame of 150 ms */
    snprintf(p2, sizeof p2, "%s\\xikit_spikes_%lu.csv", dir, GetCurrentProcessId()); int spike = 0; FILE *sf = fopen(p2, "r");
    if (sf) { while (fgets(line, sizeof line, sf)) { unsigned fr; double ms; if (sscanf(line, "%u,%lf", &fr, &ms) == 2 && ms > 140) spike = 1; } fclose(sf); }
    check(spike, "spike_ms=50: a 150 ms frame is in xikit_spikes_<pid>.csv with its frame number");
    printf(fails ? "FAILED (%d)\n" : "ALL OK\n", fails);
    ExitProcess(fails ? 1 : 0);
  }
  if (!caprun && !factrun && !toolrun && !chainrun && !strun && !faultrun && !saferun && !staterun && !g_no_swap && !(set[0] == 0xE9 && gam[0] == 0xE9)) printf("note: entry bytes SetColor %02X, FontGlyphCache_GetDevice %02X\n", set[0], gam[0]);
  if (!caprun && !factrun && !toolrun && !chainrun && !strun && !faultrun && !saferun && !staterun && !g_no_swap) check(set[0] == 0xE9 && gam[0] == 0xE9, "swap=1: the entries now jump to the reconstruction");
  if (g_swap_set && (argc < 2 || !strcmp(argv[1], "base"))) {      /* (at its base: the manifest's bytes are the preferred-base ones) */
    check(g_keep32 && !memcmp((uint8_t *)(uintptr_t)ga(g_keep32), g_keep32_bytes, 5), "swap_set build: a function of flag 32 keeps the game's code while the others swap");
    FILE *lf = fopen("xikit.log", "r"); char line[600]; int said = 0;
    if (lf) { while (fgets(line, sizeof line, lf)) if (strstr(line, "keep the game's code in this build")) said = 1; fclose(lf); }
    check(said, "swap_set build: xikit.log says how many functions keep the game's code");
  }
  if (g_no_swap) check(!memcmp(gam, orig_gam, 5), "no_swap build: FontGlyphCache_GetDevice stays the game's code (only the mod's own hooks change entries)");
  check(presents == 2, "Present still reaches the device's own method");
  static uint8_t actor[0xA10];
  if (factrun) {
    /* facts=1 with xikit_facts.txt listing the calls in CDx::TestCooperativeLevel (0x10009716, call [ecx+0xC], 3 bytes: the
       region starts 2 bytes earlier) and CDx::BeginScene (0x10009736, call [ecx+0x88]): the game's own code (swap=0) runs them */
    char line[256]; int k;
    typedef BOOL (__attribute__((thiscall)) *CdxFn)(void *);
    for (k = 0; k < 5; k++) { ((CdxFn)(uintptr_t)ga(0x10009710u))(g_cdx); ((CdxFn)(uintptr_t)ga(0x10009730u))(g_cdx); }
    check(tcl_calls == 5 && bs_calls == 5, "facts=1: the patched call sites still reach the device's methods");
    present(60);
    char name[96]; snprintf(name, sizeof name, "xikit_facts_%lu.csv", GetCurrentProcessId());
    FILE *fc = fopen(name, "r"); int a = 0, b = 0;
    if (fc) { while (fgets(line, sizeof line, fc)) {
                if (!strncmp(line, "0x10009716,4,5,", 15) && strstr(line, ",3,0x10009710")) a = 1;
                if (!strncmp(line, "0x10009736,4,5,", 15) && strstr(line, ",34,0x10009730")) b = 1; } fclose(fc); }
    check(a && b, "xikit_facts_<pid>.csv: both sites, 5 calls each, the callee popped 4, through vtable slots 3 and 34");
    /* kind out: 0x10027C70 makes a local identity matrix (call 0x10027C7A, ECX = the local: the callee writes 1.0f at
       its start) and passes the local to a matrix product that only reads it (call 0x10027C94, stack dword 0);
       kind jmp: 0x101AFB40's switch (0x101AFB56) for the arguments 0..13 (13 is past its bound: no jump) */
    static float m_this[32], m_arg[16];
    typedef void (__attribute__((thiscall)) *MatFn)(void *, void *);
    typedef int (__attribute__((thiscall)) *SwFn)(void *, int);
    for (k = 0; k < 5; k++) ((MatFn)(uintptr_t)ga(0x10027C70u))(m_this, m_arg);
    static uint8_t swobj[0x40];
    for (k = 0; k <= 13; k++) ((SwFn)(uintptr_t)ga(0x101AFB40u))(swobj, k);
    present(60);
    long ecxc = -1, ecxw = -1, argc_ = -1, argw = -1, jn = 0; int jt = 0;
    fc = fopen(name, "r");
    if (fc) { while (fgets(line, sizeof line, fc)) {
                long c1, c2; char cls[8];
                if (sscanf(line, "out,0x10027C7A,ecx0,%7[a-z],%ld,%ld", cls, &c1, &c2) == 3) { ecxc = c1; ecxw = c2; }
                if (sscanf(line, "out,0x10027C94,arg0,%7[a-z],%ld,%ld", cls, &c1, &c2) == 3) { argc_ = c1; argw = c2; }
                if (!strncmp(line, "0x101AFB56,jmp,", 15)) { jn += strtol(line + 15, NULL, 10); jt++; } } fclose(fc); }
    printf("out: 0x10027C7A ecx %ld calls %ld changed; 0x10027C94 arg0 %ld calls %ld changed; jmp 0x101AFB56 %ld jumps to %d targets\n", ecxc, ecxw, argc_, argw, jn, jt);
    check(ecxc == 5 && ecxw >= 1, "kind out: the local `this` the identity constructor writes is seen changed");
    check(argc_ == 5 && argw == 0, "kind out: the local the matrix product only reads is never seen changed");
    if (g_hshift[0] && ga(0x101AFB56u) != 0x101AFB56u + g_hrel) {   /* the switch moved in this build: its bytes hold a moved table address */
      FILE *lf = fopen("xikit.log", "r"); char ln[600]; int refused = 0;
      if (lf) { while (fgets(ln, sizeof ln, lf)) if (strstr(ln, "101AFB56") && (strstr(ln, "refus") || strstr(ln, "differ"))) refused = 1; fclose(lf); }
      check(jn == 0 && refused, "kind jmp: on a build where the switch moved, its site is refused (its bytes hold the moved table's address) and nothing recorded");
    } else
    check(jn == 13 && jt >= 2, "kind jmp: the switch's 13 jumps (arguments 0..12) recorded, with their targets");
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (caprun) {
    /* capture=: the first call of the game's GetColor (swap=0: the game's code) is captured; the call still returns
       the game's value; after capture_count calls the entry has its own bytes again. test_xikit.py replays the
       .xcap through the gate (pipeline/xcap.py) */
    char line[256];
    uint8_t *get = (uint8_t *)(uintptr_t)ga(GETCOLOR);
    check(get[0] == 0xE9, "capture=: GetColor's entry jumps to the capture stub");
    ((SetColorFn)(uintptr_t)ga(SETCOLOR))(actor, 0x5566AABBu);           /* captured too: one argument */
    check(*(uint32_t *)(actor + 0x660) == 0x5566AABBu, "the captured SetColor ran the game's code");
    check(((GetColorFn)get)(actor) == 0x5566AABBu, "the captured call returned the game's value");
    present(4);
    check(get[0] != 0xE9, "after capture_count calls the entry has its own bytes again");
    char name[96]; snprintf(name, sizeof name, "xikit_capture_%lu_A4840_1.xcap", GetCurrentProcessId());
    FILE *x = fopen(name, "rb"); long size = 0; uint32_t head[16] = {0};
    if (x) { fread(head, 4, 16, x); fseek(x, 0, SEEK_END); size = ftell(x); fclose(x); }
    check(x && head[0] == 0x50414358u && head[2] == GETCOLOR && head[8] > 0 && size == 64 + 36 + 72L * head[7] + 4L * head[8] + 4096L * head[8],
          "the .xcap holds the entry, the modules and the pages, sized as its header says");
    /* capture_follow (16): the pages after `this` (ECX) are taken, while readable */
    { uint32_t want = ((uint32_t)(uintptr_t)actor & ~0xFFFu) + 0x1000u; MEMORY_BASIC_INFORMATION mb; int have = 0;
      int readable = VirtualQuery((void *)(uintptr_t)want, &mb, sizeof mb) && mb.State == MEM_COMMIT && (mb.Protect & 0xEE) && !(mb.Protect & (PAGE_GUARD | PAGE_NOACCESS));
      x = fopen(name, "rb");
      if (x && head[8]) { uint32_t *pg = malloc(4 * head[8]); fseek(x, 64 + 36 + 72L * head[7], SEEK_SET);
                          if (pg && fread(pg, 4, head[8], x) == head[8]) for (uint32_t i = 0; i < head[8]; i++) have |= pg[i] == want;
                          free(pg); }
      if (x) fclose(x);
      check(!readable || have, "capture_follow: the page after the captured call's `this` is in the .xcap"); }
    FILE *lg = fopen("xikit.log", "r"); int logged = 0;
    if (lg) { while (fgets(line, sizeof line, lg)) if (strstr(line, "capture 1 of CXiSkeletonActor::GetColor")) logged = 1; fclose(lg); }
    check(logged, "xikit.log has the capture");
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (toolrun) {
    /* (25 Nov) another tool's jump was at Command_RunLine's entry before the kit (Windower's, in the owner's game):
       mod_cmd.dll hooks it through xikit_cmd.hpp. Every form but "bad" goes in front of the other tool: /xtcmd is the
       mod's, /wave reaches the other tool; "bad" is refused and the log names the bytes it saw */
    present(4);
    HMODULE c = GetModuleHandleA("mod_cmd.dll"); char what[400], l[900];
    check(c != NULL, "toolhook: mod_cmd.dll loaded");
    if (!c) { printf("FAILED\n"); ExitProcess(1); }
    long inst = *(volatile long *)GetProcAddress(c, "cmd_install");
    int said_front = 0, said_bytes = 0; FILE *lg = fopen("xikit.log", "r");
    if (lg) { while (fgets(l, sizeof l, lg)) { said_front |= strstr(l, strcmp(tform, "dyn") ? "previous = another tool's hook in host.exe" : "previous = another tool's hook in memory no module holds") != NULL; said_bytes |= strstr(l, "live bytes entry-4..+15:") != NULL; } fclose(lg); }
    typedef int (__cdecl *TRunFn)(char *, uint32_t);
    if (!strcmp(tform, "bad")) {
      snprintf(what, sizeof what, "toolhook %s: a byte after the other tool's jump differs from the game's: refused (%ld, not 0), the log names the live bytes", tform, inst);
      check(inst != 0 && said_bytes, what);
    } else {
      snprintf(what, sizeof what, "toolhook %s: the mod's hook went in front of the other tool's (%ld), logged", tform, inst);
      check(inst == 0 && said_front, what);
      char a[] = "/XTCMD hello", b[] = "/wave"; long t0 = g_fake_tool_calls, s0 = *(volatile long *)GetProcAddress(c, "cmd_seen");
      ((TRunFn)(void *)ga(0x10080DC0u))(a, 0); long t1 = g_fake_tool_calls, s1 = *(volatile long *)GetProcAddress(c, "cmd_seen");
      int rb = ((TRunFn)(void *)ga(0x10080DC0u))(b, 0); long t2 = g_fake_tool_calls;
      snprintf(what, sizeof what, "toolhook %s: /XTCMD taken by the mod (%ld) and not passed on (%ld); /wave reached the other tool (%ld, returned %d: 7)", tform, s1 - s0, t1 - t0, t2 - t1, rb);
      check(s1 - s0 == 1 && t1 == t0 && t2 - t1 == 1 && rb == 7, what);
    }
    { FILE *lg2 = fopen("xikit.log", "r"); if (lg2) { while (fgets(l, sizeof l, lg2)) if (strstr(l, "Command_RunLine")) printf("  log: %s", l); fclose(lg2); } }
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (staterun) {
    /* stand-in records in the game DLL's own record array (ActerBuffPtr 0x10480AF0, 0x900 pointers), its player
       index (0x10485F7A) and g_pXiZone (0x1065CB04, the zone number at +0x1B4): written before the first frame, then
       changed between frames; mod_state.dll reads them through xistate and counts the watchers' events */
    static uint8_t rec[2][0x300], zone[0x200]; static void *avt[0x100]; static void *act[0x40];
    void **arr = (void **)(uintptr_t)ga(0x10480AF0u); int16_t *self = (int16_t *)(uintptr_t)ga(0x10485F7Au); void **gz = (void **)(uintptr_t)ga(0x1065CB04u);
    HMODULE m = GetModuleHandleA("mod_state.dll");
    check(m != NULL, "mods=mod_state.dll: loaded");
    if (!m) { printf("FAILED\n"); ExitProcess(1); }
    const char *txt = (const char *)GetProcAddress(m, "state_text");
    volatile long *ap = (volatile long *)GetProcAddress(m, "ev_appeared"), *lf = (volatile long *)GetProcAddress(m, "ev_left"), *gr = (volatile long *)GetProcAddress(m, "ev_gear"), *zn = (volatile long *)GetProcAddress(m, "ev_zone");
    volatile long *gs = (volatile long *)GetProcAddress(m, "gear_slot"), *ga2 = (volatile long *)GetProcAddress(m, "gear_after");
    for (int k = 0; k < 0x100; k++) avt[k] = NULL;
    avt[0xCC / 4] = (void *)actor_drawn_name; avt[0] = (void *)runtime_class_skeleton; act[0] = avt;
    /* Bob's actor: another class, with junk where a skeleton actor's part list would be (actor +0x674 +0x44) */
    static void *bvt[0x100]; static uint8_t bobact[0x800];
    for (int k = 0; k < 0x100; k++) bvt[k] = NULL;
    bvt[0] = (void *)runtime_class_other; bvt[0xCC / 4] = (void *)actor_drawn_name_bob; *(void ***)bobact = bvt;
    *(uintptr_t *)(bobact + 0x674 + 0x44) = 0x10;
    strcpy((char *)rec[0] + 0x7C, "Alice"); rec[0][0xEE] = 0; rec[0][0xEF] = 2; *(uint32_t *)(rec[0] + 0x78) = 0x01000123u;
    for (int s2 = 0; s2 < 9; s2++) *(uint16_t *)(rec[0] + 0xFC + 2 * s2) = (uint16_t)(0x1000 * s2 + 0x11);
    float pos[3] = { 1.5f, 2.5f, -3.5f }, ang[3] = { 0.1f, 0.2f, 0.3f }; memcpy(rec[0] + 4, pos, 12); memcpy(rec[0] + 0x14, ang, 12);
    *(void **)(rec[0] + 0xA0) = act;
    strcpy((char *)rec[1] + 0x7C, "Bob"); *(int16_t *)(rec[1] + 0x210) = 1; strcpy((char *)rec[1] + 0x214, "Bob the Mithra"); rec[1][0xEF] = 7;
    *(void **)(rec[1] + 0xA0) = bobact;
    *(int *)(zone + 0x1B4) = 230;
    long ap0 = *ap, zn0 = *zn;                                   /* (the mod may have run frames already: counts from here) */
    /* (L21, xianim) the actor's model at +0x674: its parts' list at model +0x44; one part, its queue 0's list at part
       +0x24 +0x78 +4, holding two motions whose vtable is the game's CYyMotionQue (0x1032A1C0) */
    static uint8_t bigact[0x800], part[0x100], el1[0x40], el2[0x40];
    memcpy(bigact, act, sizeof act); *(void **)(rec[0] + 0xA0) = bigact;
    *(void **)(bigact + 0x674 + 0x44) = part; *(void **)(part + 0x24 + 0x78 + 4) = el1; *(void **)(el1 + 4) = el2;
    *(uintptr_t *)el1 = (uintptr_t)ga(0x1032A1C0u); *(uintptr_t *)el2 = (uintptr_t)ga(0x1032A1C0u);
    *(float *)(el1 + 0x24) = 10.0f; *(float *)(el1 + 0x28) = 1.0f; *(float *)(el2 + 0x24) = 3.0f; *(float *)(el2 + 0x28) = 0.5f;
    arr[5] = rec[0]; arr[7] = rec[1]; *self = 5; *gz = zone;
    present(2);
    char what[700];
    snprintf(what, sizeof what, "the readers: %s", txt); 
    check(strstr(txt, "self=Alice drawn=Alice kind=0 race=2 id=01000123 w0=0011 w8=8011 pos=1.5,2.5,-3.5 ang=0.10,0.20,0.30 zone=230 known=-2 rec7=1") != NULL, what);
    snprintf(what, sizeof what, "both stand-in records reported as appearing (%ld), the zone as one change (%ld)", *ap - ap0, *zn - zn0);
    check(*ap - ap0 == 2 && *lf == 0 && *gr == 0 && *zn - zn0 == 1, what);
    { /* (A9) the zone known only once the zone change has stored it: Actor_ResetDrawLists returning to the zone change's
         site after its store (0x1018B4D8) marks the object; SetPtr1D8FromTable returning into XiZone's constructor
         (0x1018B337) unmarks it. Both entries are the game's own, hooked by mod_state through install_zone_hooks */
      volatile long *zh = (volatile long *)GetProcAddress(m, "zone_hooks");
      snprintf(what, sizeof what, "install_zone_hooks: Actor_ResetDrawLists and XiZone::SetPtr1D8FromTable hooked (%ld)", zh ? *zh : -99);
      check(zh && *zh == 0, what);
      call_returning_to(ga(0x10081A50u), ga(0x1018B4D8u), NULL, 0, 0); present(1);
      snprintf(what, sizeof what, "the zone change's call after its store marks the zone known (%s)", txt); check(strstr(txt, "zone=230 known=230") != NULL, what);
      call_returning_to(ga(0x10081A50u), ga(0x10013B15u), NULL, 0, 0); present(1);
      check(strstr(txt, "known=230") != NULL, "Actor_ResetDrawLists from another caller changes nothing");
      call_returning_to(ga(0x1018BAE0u), ga(0x1018B337u), zone, 1, 0); present(1);
      snprintf(what, sizeof what, "XiZone's constructor (a new zone object) makes it unknown again (%s)", txt); check(strstr(txt, "zone=230 known=-2") != NULL, what);
      check(*(uintptr_t *)(zone + 0x1D8) == *(uintptr_t *)ga(0x10377C58u + 0), "and SetPtr1D8FromTable itself still ran (its +0x1D8 written from its table)");
      call_returning_to(ga(0x10081A50u), ga(0x1018B4D8u), NULL, 0, 0); present(1);
      check(strstr(txt, "known=230") != NULL, "stored again: known"); }
    { const char *at = (const char *)GetProcAddress(m, "anim_text"); volatile long *ac = (volatile long *)GetProcAddress(m, "anim_cmd");
      snprintf(what, sizeof what, "xianim: the player's actor's motions: %s", at); check(strstr(at, "motions=2 frozen=0 [q0 f=10.0 s=1.00] [q0 f=3.0 s=0.50]") != NULL, what);
      *ac = 1; present(2);
      snprintf(what, sizeof what, "xianim: frozen: both speeds 0 (%s)", at); check(strstr(at, "frozen=1 [q0 f=10.0 s=0.00] [q0 f=3.0 s=0.00]") != NULL, what);
      *ac = 3; present(1);
      snprintf(what, sizeof what, "xianim: stepped 5 frames while frozen (%s)", at); check(strstr(at, "[q0 f=15.0 s=0.00] [q0 f=8.0 s=0.00]") != NULL, what);
      *ac = 2; present(1);
      snprintf(what, sizeof what, "xianim: let go: the speeds back (%s)", at); check(strstr(at, "frozen=0 [q0 f=15.0 s=1.00] [q0 f=8.0 s=0.50]") != NULL, what); }
    { /* (2 Dec, L26: xifx) stand-in effect sequences in a stand-in task manager ([0x1047D140], its list at +0xD50 linked
         at +0xC): T1 runs resource 'main' of file 3405 for the player's actor (its attachments at +0x34 made by the game's
         CMoAttachments::Construct and SetCaster, which links them into the actor's +0x68), T2 resource 'subx' of file
         4919 for no actor. Both have CMoSchedularTask's own vtable (T2 a copy whose slot 6 is fx_task_release) and the
         game's key 0x4D730000 at +0x1C. Files are type-1 nodes in FindOrCreateTask's list (DAT_1047CF84) */
      typedef void *(__attribute__((thiscall)) *T1f)(void *); typedef void *(__attribute__((thiscall)) *T2f)(void *, void *);
      static uint8_t mgr[0xD64], f1[0x40], f2[0x40], s1[0x40], s2[0x40], t1[0x150], t2[0x150]; static void *sf1, *sf2, *ss1, *ss2, *vt2[16];
      void **pm = (void **)ga(0x1047D140u), *km = *pm; void **pl = (void **)ga(0x1047CF84u), *kl = *pl;
      sf1 = f1; sf2 = f2; ss1 = s1; ss2 = s2; g_fx_mgr = mgr;
      *(void **)(f1 + 0x14) = &sf1; *(void **)(f1 + 0x28) = &sf1; *(uint32_t *)(f1 + 0x24) = 1; *(int *)(f1 + 0x34) = 3405; *(void **)(f1 + 0x10) = &sf2;
      *(void **)(f2 + 0x14) = &sf2; *(void **)(f2 + 0x28) = &sf2; *(uint32_t *)(f2 + 0x24) = 1; *(int *)(f2 + 0x34) = 4919;
      memcpy(s1 + 0x20, "main", 4); *(uint32_t *)(s1 + 0x24) = 7; *(void **)(s1 + 0x28) = &sf1; *(void **)(s1 + 0x14) = &ss1;
      memcpy(s2 + 0x20, "subx", 4); *(uint32_t *)(s2 + 0x24) = 7; *(void **)(s2 + 0x28) = &sf2; *(void **)(s2 + 0x14) = &ss2;
      memcpy(vt2, (void *)ga(0x1032B860u), sizeof vt2); vt2[6] = (void *)fx_task_release;
      uint8_t *ts[2] = { t1, t2 };
      for (int i = 0; i < 2; i++) {
        uint8_t *t = ts[i]; *(uintptr_t *)t = i ? (uintptr_t)vt2 : ga(0x1032B860u);
        *(uint32_t *)(t + 0x1C) = 0x4D730000u; *(void **)(t + 0x80) = i ? (void *)&ss2 : (void *)&ss1; t[0x20] = (uint8_t)i;
        ((T1f)(void *)ga(0x1003B540u))(t + 0x34); *(uintptr_t *)(t + 0x34) = ga(0x1032B844u);
      }
      ((T2f)(void *)ga(0x1003B7B0u))(t1 + 0x34, bigact);
      *(void **)(mgr + 0xD50) = t1; *(void **)(t1 + 0xC) = t2; *(void **)(t2 + 8) = t1; *(void **)(mgr + 0xD54) = t2;
      *pm = mgr; *pl = &sf1;
      const char *ft = (const char *)GetProcAddress(m, "fx_text");
      volatile long *fc = (volatile long *)GetProcAddress(m, "fx_cmd"), *fr = (volatile long *)GetProcAddress(m, "fx_result"), *fh = (volatile long *)GetProcAddress(m, "fx_hook");
      present(1);
      snprintf(what, sizeof what, "xifx: the sequences in the task list and the player's actor's attachments (%s)", ft);
      check(strstr(ft, "n=2 attached=1 [file=3405 id=main first=Alice held=0] [file=4919 id=subx first=- held=0]") != NULL, what);
      *fc = 1; present(1);
      snprintf(what, sizeof what, "xifx::hold: the game's suspend (0x10074A30) on T1: its +0x22 %d (1), returned %ld (%s)", *(uint16_t *)(t1 + 0x22), *fr, ft);
      check(*(uint16_t *)(t1 + 0x22) == 1 && *fr == 1 && strstr(ft, "id=main first=Alice held=1") != NULL, what);
      *fc = 1; present(1);
      check(*fr == 0 && *(uint16_t *)(t1 + 0x22) == 1, "xifx::hold again: refused (the word is not 0, the game's own test), the count stays 1");
      *fc = 2; present(1);
      check(*fr == 1 && *(uint16_t *)(t1 + 0x22) == 0, "xifx::release: the game's resume (0x10074A50): back to 0");
      *fc = 3; present(1);
      snprintf(what, sizeof what, "xifx::hold_actor: the game's 0x10085820 on the player's actor suspends T1 through the actor's +0x68 (%d), not T2 (%d)", *(uint16_t *)(t1 + 0x22), *(uint16_t *)(t2 + 0x22));
      check(*(uint16_t *)(t1 + 0x22) == 1 && *(uint16_t *)(t2 + 0x22) == 0, what);
      *fc = 4; present(1);
      check(*(uint16_t *)(t1 + 0x22) == 0, "xifx::release_actor: the game's 0x100858F0 resumes it");
      f1[0x1A] = 0x10; *fc = 1; present(1);
      check(*fr == 0 && *(uint16_t *)(t1 + 0x22) == 0, "xifx::hold refused when the file node's +0x1A bit 4 is set (0x10085820's test)");
      f1[0x1A] = 0;
      if (fh) { snprintf(what, sizeof what, "xifx S8: the mod hooks CMoResource::FindOrCreateTask (%ld)", *fh); check(*fh == 0, what); }
      typedef void *(__cdecl *LastA)(void); LastA la = (LastA)(void *)GetProcAddress(m, "fx_last_actor");
      uintptr_t h = use_magic_file_call(bigact, 3405);
      snprintf(what, sizeof what, "xifx S8: the game's call in UseMagic_SchStatus (0x100A94C8) for the player's actor: action_file_actor gives it (%s), and the hook's 3405 -> 4919 makes the game's FindOrCreateTask return file 4919's handle (%s)",
               la && la() == bigact ? "yes" : "no", h == (uintptr_t)&sf2 ? "yes" : h == (uintptr_t)&sf1 ? "no: 3405's" : "neither");
      check(la && la() == bigact && h == (uintptr_t)&sf2, what);
      h = use_magic_file_call(bobact, 3405);
      check(la && la() == bobact && h == (uintptr_t)&sf1, "xifx S8: the same call for another actor: that actor, and file 3405 unchanged");
      { void **pout = NULL; typedef void **(__stdcall *Find)(void **, int); Find fnd = (Find)(void *)ga(0x100730E0u);
        void *hh = NULL; pout = fnd(&hh, 3405); (void)pout;
        check(la && la() == NULL && hh == &sf1, "xifx S8: FindOrCreateTask called from anywhere else: no actor, the number as asked"); }
      *fc = 5; present(1);
      snprintf(what, sizeof what, "xifx::end_kind on T2's resource: the game's Scheduler_RemoveTasksFor released it (%d release, returned %ld), T1 stays (%s)", g_fx_released, *fr, ft);
      check(g_fx_released == 1 && *fr == 1 && strstr(ft, "n=1 ") != NULL && strstr(ft, "id=main") != NULL, what);
      *(void **)(bigact + 0x68) = NULL; *pm = km; *pl = kl; present(1);
    }
    *(uint16_t *)(rec[0] + 0xFC + 2 * 4) = 0x4055; present(1);
    snprintf(what, sizeof what, "gear: slot 4 changed to 0x4055: one gear event (%ld), slot %ld, word %lx", *gr, *gs, *ga2);
    check(*gr == 1 && *gs == 4 && *ga2 == 0x4055, what);
    *self = 7; present(1);
    check(strstr(txt, "self=Bob the Mithra") != NULL && strstr(txt, "race=7") != NULL, "the player index set to 7: the record's second name (+0x214, its word at +0x210 set)");
    { const char *at = (const char *)GetProcAddress(m, "anim_text");
      snprintf(what, sizeof what, "xianim: an actor that is not a CXiSkeletonActor (junk at +0x6B8) has no motions and is not walked (%s)", at);
      check(strncmp(at, "motions=0 frozen=0", 18) == 0, what); }
    { /* (2 Dec, L22) xianim::motion_chunks and play on a stand-in resource the game's own code walks: a manager at
         [0x1047D128] whose handle table (+8 .. +0x40004) holds the handles; a root (type 1, its own parent: +0x28
         its handle, +0x1C 0 = resident for ResourceHandle_IsResident 0x10071060) and two motion chunks (type 0x2B)
         "idl0" (30 frames, rate 1) and "wlk1" (20, rate 2) linked at +8. The actor's virtual +0x1DC hands back the
         root's handle; +0x70 0, +0x88 0, no parts (SetMotionFromSources then starts nothing, but marks the queue each
         chunk's fourth character names in 0x1048A38C: the name and the arguments as the game reads them) */
      uint32_t keep_mask = *(uint32_t *)(uintptr_t)ga(0x1048A38Cu); int keep_depth = *(int *)(uintptr_t)ga(0x1047D130u);   /* (put back after) */
      int (*mc)(void *, char *, int) = (int (*)(void *, char *, int))(void *)GetProcAddress(m, "st_motion_chunks");
      int (*pl)(void *, const char *, int) = (int (*)(void *, const char *, int))(void *)GetProcAddress(m, "st_play");
      uint8_t *big = (uint8_t *)VirtualAlloc(NULL, 0x50000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
      uint8_t *mgr = big, *root = big + 0x40100, *na = big + 0x40200, *nb = big + 0x40300;
      void **hroot = (void **)(mgr + 0x100), **ha = (void **)(mgr + 0x104), **hb = (void **)(mgr + 0x108);
      void **gmgr = (void **)(uintptr_t)ga(0x1047D128u); void *mgr0 = *gmgr; *gmgr = mgr;
      *hroot = root; *ha = na; *hb = nb;
      *(uint32_t *)(root + 0x24) = 1; *(void **)(root + 0x28) = hroot; *(void **)(root + 0x14) = hroot; *(void **)(root + 8) = ha;
      memcpy(na + 0x20, "idl0", 4); *(uint32_t *)(na + 0x24) = 0x2B; *(void **)(na + 0x14) = ha; *(void **)(na + 8) = hb; *(void **)(na + 0x28) = hroot;
      *(int16_t *)(na + 0x34) = 30; { float r = 1.0f; memcpy(na + 0x36, &r, 4); }
      memcpy(nb + 0x20, "wlk1", 4); *(uint32_t *)(nb + 0x24) = 0x2B; *(void **)(nb + 0x14) = hb; *(void **)(nb + 0x28) = hroot;
      *(int16_t *)(nb + 0x34) = 20; { float r = 2.0f; memcpy(nb + 0x36, &r, 4); }
      g_motion_handle = hroot;
      static void *mvt[0x120]; static uint8_t mact[0xA00];
      for (int k = 0; k < 0x120; k++) mvt[k] = (void *)vt_zero;
      mvt[0] = (void *)runtime_class_skeleton; mvt[0x400 / 4] = (void *)vt_handle_none; mvt[0x1DC / 4] = (void *)vt_handle_motion;
      *(void ***)mact = mvt;
      char out[256]; int n = mc ? mc(mact, out, sizeof out) : -9;
      snprintf(what, sizeof what, "xianim::motion_chunks: the stand-in's two motions through the game's ResourceIter (%s)", mc ? out : "no export");
      check(n == 2 && strcmp(out, "2 idl0:30:1.00 wlk1:20:2.00") == 0, what);
      volatile uint32_t *qmask = (volatile uint32_t *)(uintptr_t)ga(0x1048A38Cu);
      int r1 = pl ? pl(mact, "idl", 1) : -9; uint32_t m1 = *qmask;
      int r2 = pl ? pl(mact, "wlk", 0) : -9; uint32_t m2 = *qmask;
      int r3 = pl ? pl(mact, "xyz", 0) : -9; uint32_t m3 = *qmask;
      snprintf(what, sizeof what, "xianim::play through SetMotionFromSources (0x100CD920, 11 dwords): idl %d, queues %x (0, 1: queue 0); wlk %d, %x (0, 2: queue 1); "
               "xyz %d, %x (1, 0: none)", r1, m1, r2, m2, r3, m3);
      check(r1 == 0 && m1 == 1 && r2 == 0 && m2 == 2 && r3 == 1 && m3 == 0, what);
      *gmgr = mgr0; *(uint32_t *)(uintptr_t)ga(0x1048A38Cu) = keep_mask; *(int *)(uintptr_t)ga(0x1047D130u) = keep_depth; }
    { /* (2 Dec, L23) the pose hook: a stand-in actor with one part whose skeleton binding (part +8: +4 the skeleton's
         handle, +8 and +0x14 set) holds 3 bones with identity bind rotations; 0x1045EC24 pointed at it as
         Skel_BindShared does; the scratch's quaternions written; then the game's Skel_LoadBoneRotTrans (hooked by
         mod_state through install_pose_hook) run on part +8. Bone 1 set to (0,0,s,s); bone 2, at (0,0,s,s), turned by
         (s,0,0,s): q x r is (0.5,0.5,0.5,0.5) (r x q would be (0.5,-0.5,0.5,0.5)) */
      volatile long *ph = (volatile long *)GetProcAddress(m, "pose_hook");
      int (*bones)(void *, int) = (int (*)(void *, int))(void *)GetProcAddress(m, "st_bones");
      int (*pset)(void *, int, int, float, float, float, float) = (int (*)(void *, int, int, float, float, float, float))(void *)GetProcAddress(m, "st_pose_set");
      long (*papp)(void) = (long (*)(void))(void *)GetProcAddress(m, "st_pose_applied");
      int (*mir)(void *, char *, int, int) = (int (*)(void *, char *, int, int))(void *)GetProcAddress(m, "st_mirror");
      int (*ptx)(void *, char *, int) = (int (*)(void *, char *, int))(void *)GetProcAddress(m, "st_pose_text");
      int (*prd)(void *, const char *) = (int (*)(void *, const char *))(void *)GetProcAddress(m, "st_pose_read");
      snprintf(what, sizeof what, "install_pose_hook: Skel_LoadBoneRotTrans hooked (%ld)", ph ? *ph : -99); check(ph && *ph == 0, what);
      static uint8_t pact[0xA00], ppart[0x100], skel[0x34 + 3 * 0x1E], piece[0x40], os2[0x80];
      static void *pvt[0x120], *piecevt[0x20], *hskel, *hos2; static uint16_t blist[4] = { 5, 6, 7, 9 }, cnt[2] = { 1, 1 }, words[4];
      for (int k = 0; k < 0x120; k++) pvt[k] = (void *)vt_zero;
      pvt[0] = (void *)runtime_class_skeleton; *(void ***)pact = pvt;
      *(void **)(pact + 0x674 + 0x44) = ppart; hskel = skel;
      *(void **)(ppart + 8 + 4) = &hskel; *(uint32_t *)(ppart + 8 + 8) = 1; *(uint32_t *)(ppart + 8 + 0x14) = 1;
      *(uint16_t *)(skel + 0x32) = 3;
      for (int b = 0; b < 3; b++) { uint8_t *r = skel + 0x34 + 0x1E * b; r[0] = (uint8_t)(b ? b - 1 : 0); float q[4] = { 0, 0, 0, 1 }; memcpy(r + 2, q, 16); }
      int nb = bones ? bones(pact, -1) : -9, p2 = bones ? bones(pact, 2) : -9;
      snprintf(what, sizeof what, "xianim::bone_count %d (3), bone_parent(2) %d (1)", nb, p2); check(nb == 3 && p2 == 1, what);
      const float s = 0.70710678f;
      if (pset) { pset(pact, 1, 2, 0, 0, s, s); pset(pact, 2, 1, s, 0, 0, s); }
      present(1);                                                       /* (the kit writes the hook's patch in Present) */
      void *keep_skel = *(void **)(uintptr_t)ga(0x1045EC24u); static float keep_sc[13 * 3]; memcpy(keep_sc, (void *)(uintptr_t)ga(0x1045F030u), sizeof keep_sc);
      *(void **)(uintptr_t)ga(0x1045EC24u) = skel;
      float *sc = (float *)(uintptr_t)ga(0x1045F030u);
      for (int b = 0; b < 3; b++) { float *q = sc + 13 * b; q[0] = q[1] = q[3] = 0; q[2] = 0; q[3] = 1; q[4] = q[5] = q[6] = 0; }
      sc[13 * 2 + 2] = s; sc[13 * 2 + 3] = s;
      long a0 = papp ? papp() : -1;
      int (*pcap)(void *, int, float *, int) = (int (*)(void *, int, float *, int))(void *)GetProcAddress(m, "st_pose_capture");
      if (pcap) pcap(pact, 1, NULL, 0);                                 /* (18 Dec, Prishe 4.40) taken at this drawing */
      ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)ga(0x10034620u))(ppart + 8);
      long a1 = papp ? papp() : -1;
      #define PNEAR_(a, b) ((a) - (b) < 1e-4f && (b) - (a) < 1e-4f)
      { float cq[12] = { 0 }; int cn = pcap ? pcap(pact, 0, cq, 3) : -9;
        snprintf(what, sizeof what, "pose hook capture: %d bones (3); bone 0 %.3f %.3f %.3f %.3f (0 0 0 1), bone 1 %.3f %.3f %.3f %.3f (0 0 .707 .707), bone 2 %.3f %.3f %.3f %.3f (.5 .5 .5 .5)",
                 cn, cq[0], cq[1], cq[2], cq[3], cq[4], cq[5], cq[6], cq[7], cq[8], cq[9], cq[10], cq[11]);
        check(cn == 3 && PNEAR_(cq[3], 1.0f) && PNEAR_(cq[6], s) && PNEAR_(cq[7], s) && PNEAR_(cq[8], 0.5f) && PNEAR_(cq[11], 0.5f), what); }
      float *q1 = sc + 13, *q2 = sc + 26;
      snprintf(what, sizeof what, "pose hook after the game's Skel_LoadBoneRotTrans: %ld bones written (2); bone 1 %.3f %.3f %.3f %.3f (0 0 .707 .707); "
               "bone 2 %.3f %.3f %.3f %.3f (.5 .5 .5 .5); bone 0 %.3f %.3f %.3f %.3f (0 0 0 1)", a1 - a0, q1[0], q1[1], q1[2], q1[3], q2[0], q2[1], q2[2], q2[3], sc[0], sc[1], sc[2], sc[3]);
      #define PNEAR(a, b) ((a) - (b) < 1e-4f && (b) - (a) < 1e-4f)
      check(a1 - a0 == 2 && PNEAR(q1[2], s) && PNEAR(q1[3], s) && PNEAR(q1[0], 0) && PNEAR(q2[0], 0.5f) && PNEAR(q2[1], 0.5f) && PNEAR(q2[2], 0.5f) && PNEAR(q2[3], 0.5f)
            && PNEAR(sc[3], 1.0f), what);
      /* a part of another actor: nothing written */
      static uint8_t other[0x100]; *(void **)(other + 8 + 4) = &hskel;
      ((void (__attribute__((thiscall)) *)(void *))(uintptr_t)ga(0x10034620u))(other + 8);
      check(papp && papp() == a1, "pose hook: a part no posed actor has is left as the game made it");
      *(void **)(uintptr_t)ga(0x1045EC24u) = keep_skel; memcpy((void *)(uintptr_t)ga(0x1045F030u), keep_sc, sizeof keep_sc);
      /* (mirror) a mesh piece whose virtual +0x28 is the game's CYyModelDt::MarkReferencedBones (0x100251A0), its Os2
         (type 0x2A, set up, kind 0 with the bone list, mirrored): a one-bone vertex 0|1<<7|1<<14 and a two-bone one
         with that word and 2|3<<7|1<<14: through the list (5 6 7 9) the pairs 5>6 axis 1 twice, 7>9 axis 1 once */
      for (int k = 0; k < 0x20; k++) piecevt[k] = (void *)vt_zero;
      piecevt[0x28 / 4] = (void *)(uintptr_t)ga(0x100251A0u); *(void ***)piece = piecevt; hos2 = os2;
      *(void **)(piece + 8) = &hos2; *(void **)(ppart + 0x20) = piece;
      *(uint32_t *)(os2 + 0x24) = 0x2A; os2[0x31] = 1; os2[0x32] = 0x80; os2[0x34] = 1;
      words[0] = (uint16_t)(0 | 1 << 7 | 1 << 14); words[2] = words[0]; words[3] = (uint16_t)(2 | 3 << 7 | 1 << 14);
      { uint16_t *lp = blist, *cp = cnt, *wp = words; memcpy(os2 + 0x3C, &lp, 4); memcpy(os2 + 0x42, &cp, 4); memcpy(os2 + 0x48, &wp, 4); }
      char out[512]; int n = mir ? mir(pact, out, sizeof out, 0) : -9;
      snprintf(what, sizeof what, "xianim::mirror_pairs from the stand-in's mirrored Os2 (%s)", mir ? out : "no export"); check(n == 2 && strcmp(out, "2 5>6/1:2 7>9/1:1") == 0, what);
      pset(pact, 5, 2, 0.1f, 0.2f, 0.3f, 0.9f); mir(pact, out, sizeof out, 1);
      int tl = ptx ? ptx(pact, out, sizeof out) : -9;
      snprintf(what, sizeof what, "pose_write after mirror_pose (bone 6 = bone 5 reflected through x: 0.1 -0.2 -0.3 0.9): [%s]", out);
      check(tl > 0 && strstr(out, "xipose 1\n1 set 0.000000 0.000000 0.707107 0.707107\n2 turn 0.707107 0.000000 0.000000 0.707107\n5 set 0.100000 0.200000 0.300000 0.900000\n6 set 0.100000 -0.200000 -0.300000 0.900000\n") == out, what);
      static uint8_t qact[0xA00]; *(void ***)qact = pvt;                /* another skeleton actor, no parts */
      char back[512]; int rn = prd ? prd(qact, out) : -9; int bl = ptx ? ptx(qact, back, sizeof back) : -9;
      snprintf(what, sizeof what, "pose_read of that text into another actor: %d bones (4), written again the same (%d)", rn, bl > 0 && !strcmp(back, out));
      check(rn == 4 && bl > 0 && !strcmp(back, out), what);
      check(prd(qact, "xipose 1\n3 sit 0 0 0 1\n") == -102, "pose_read refuses a line not of the format (line 2)"); }
    arr[7] = NULL; present(1);
    check(*lf == 1 && strstr(txt, "self= ") != NULL && strstr(txt, "rec7=0") != NULL, "a record left: one event; the player's record then none (its slot empty)");
    *(int *)(zone + 0x1B4) = 231; present(1);
    check(*zn - zn0 == 2 && strstr(txt, "zone=231") != NULL, "the zone number changed: one zone event");
    *gz = NULL; present(1);
    check(*zn - zn0 == 3 && strstr(txt, "zone=-1 known=-1") != NULL, "g_pXiZone NULL (between zones): -1 (and known -1), one more event");
    arr[5] = NULL; *self = 0; present(1);
    { /* (29 Nov) the learned spells: the game's own handler of message 0xAA (0x100F00C0, cdecl: game state, -, message)
         fills game state +0x2CF54 from the message's +4 and sets +0x2CFD4; its accessor (0x100F00A0) then gives the
         block; xistate::spell_learned reads it as the magic menu does (bits[i >> 3] & (1 << (i & 7))) */
      typedef int (__cdecl *SpellLearned)(int);
      SpellLearned sl = (SpellLearned)(void *)GetProcAddress(m, "state_spell_learned");
      uint8_t **gsp = (uint8_t **)ga(0x104DFD98u); uint8_t *keep = *gsp;
      static uint8_t gstate[0x40000]; *gsp = gstate;   /* (2 Dec) 0x40000: the check 0x10224B70 below reads the flags at
         +0x3C35C (NetCellFont_GetFlags 0x100FC160); with 0x30000 that read went past this array into whatever static
         followed it, and the staterun's new statics (L22/L23) made it return 6 */
      check(sl && sl(1) == -1, "learned spells: before message 0xAA, xistate::spell_learned says -1 (the list has not come)");
      static uint8_t msg[0x84]; msg[4 + 0] = 0x06; msg[4 + 7] = 0x02; msg[4 + 127] = 0x80;   /* spells 1, 2, 57, 1023 */
      typedef char (__cdecl *Handler)(void *, void *, void *);
      char r = ((Handler)(void *)ga(0x100F00C0u))(gstate, NULL, msg);
      typedef uint8_t *(__cdecl *Block)(void);
      uint8_t *blk = ((Block)(void *)ga(0x100F00A0u))();
      snprintf(what, sizeof what, "learned spells: the game's 0xAA handler returned %d (1); its accessor gives game state +0x%X (+0x2CF54)", r, blk ? (unsigned)(blk - gstate) : 0);
      check(r == 1 && blk == gstate + 0x2CF54, what);
      int ok = sl && sl(1) == 1 && sl(2) == 1 && sl(57) == 1 && sl(1023) == 1 && sl(0) == 0 && sl(3) == 0 && sl(56) == 0 && sl(58) == 0 && sl(1022) == 0 && sl(1024) == -1;
      check(ok, "learned spells: after it, spells 1, 2, 57 and 1023 learned and 0, 3, 56, 58 and 1022 not, as the message's bits say");
      { /* (15 Dec, RECORD.md 14) xistate::merit_highlight: -1 until bit 1 of the flag byte 0x10485824 (the getter
           0x100991D0 non-null); then bit 0x40 of 0x10485829 (the merit word's bit 14), the bit the game's three colour
           picks test. The game's own getter is called too: it must give 0x10485826 exactly when the bit is set */
        typedef int (__cdecl *I0)(void); I0 mh = (I0)(void *)GetProcAddress(m, "state_merit_highlight");
        typedef uint8_t *(__cdecl *Getter)(void); Getter g = (Getter)(void *)ga(0x100991D0u);
        uint8_t *fl = (uint8_t *)ga(0x10485824u), *b3 = (uint8_t *)ga(0x10485829u); uint8_t f0 = *fl, v0 = *b3;
        *fl = f0 & ~2; *b3 = 0x40; int a = mh ? mh() : -9; uint8_t *ga0 = g();
        *fl = f0 | 2; *b3 = 0x00; int b = mh ? mh() : -9; uint8_t *ga1 = g();
        *b3 = 0x40; int c = mh ? mh() : -9;
        *b3 = 0xBF; int d = mh ? mh() : -9;
        *fl = f0; *b3 = v0;
        snprintf(what, sizeof what, "merit highlight: no block %d (-1), clear %d (0), bit 0x40 %d (1), all other bits %d (0); the game's getter NULL then 0x10485826 (%d, %d)", a, b, c, d, ga0 == NULL, ga1 == (uint8_t *)ga(0x10485826u));
        check(a == -1 && b == 0 && c == 1 && d == 0 && ga0 == NULL && ga1 == (uint8_t *)ga(0x10485826u), what);
      }
      { /* (29 Nov) the abilities: message 0xAC's handler (0x100E6120: 0xE0 bytes to +0x2CDE8, +0x2CF49) and the id-list
           writer 0x100E6080 (cdecl: game state, ids, count; +0x2CEC8 cleared, its bits set, +0x2CF4A); then the game's
           MenuPanels_GetSlotInfo on a record of the abilities' table [0x1066714C] whose timer id has a count in the recast
           object 0x10666EC0 (entries of 8 bytes, timer id at +3; counts at +0xF8 + 4i, in 1/60 s) */
        typedef int (__cdecl *I1)(int); typedef int (__cdecl *I2)(int, int *);
        I1 al = (I1)(void *)GetProcAddress(m, "state_ability_learned"); I2 ar = (I2)(void *)GetProcAddress(m, "state_ability_recast");
        I1 as = (I1)(void *)GetProcAddress(m, "state_ability_state"); I1 ss = (I1)(void *)GetProcAddress(m, "state_spell_state");
        check(al && ar && as && ss, "abilities: mod_state's exports");
        static uint8_t m2[0xE4]; m2[4 + (0x223 >> 3)] = 1 << (0x223 & 7);          /* record 0x223: job ability 0x23 */
        ((Handler)(void *)ga(0x100E6120u))(gstate, NULL, m2);
        int b0 = al ? al(0x223) : -2;
        typedef void (__cdecl *IdList)(void *, uint16_t *, int); static uint16_t ids[1] = { 0x701 };
        ((IdList)(void *)ga(0x100E6080u))(gstate, ids, 1);
        int b1 = al(0x223), b2 = al(0x224), b3 = al(0x701), b4 = al(0x700);
        snprintf(what, sizeof what, "abilities: after 0xAC alone %d (-1: the id list not yet); after the id list too: 0x223 %d, 0x224 %d, 0x701 %d, 0x700 %d (1 0 1 0)", b0, b1, b2, b3, b4);
        check(b0 == -1 && b1 == 1 && b2 == 0 && b3 == 1 && b4 == 0, what);
        void **pab = (void **)ga(0x1066714Cu); void *kab = *pab; static uint8_t abt[0xB00 * 0x30]; *pab = abt;
        uint8_t *rec = abt + 0x223 * 0x30; *(uint16_t *)rec = 0x23; rec[2] = 1; *(uint16_t *)(rec + 8) = 5; rec[0xF] = 1;
        uint8_t *ro = (uint8_t *)ga(0x10666EC0u), kro[0x180]; memcpy(kro, ro, sizeof kro);
        for (int e = 0; e < 0x1F; e++) { ro[e * 8 + 2] = 0; ro[e * 8 + 3] = 0xFF; *(int16_t *)(ro + e * 8 + 4) = 0; }
        ro[3] = 5; *(int *)(ro + 0xF8) = 600;                                    /* timer 5: 600/60 s left */
        int ch = 7, sec = ar(0x223, &ch);
        snprintf(what, sizeof what, "abilities: the game's MenuPanels_GetSlotInfo on record 0x223 (timer 5, 600 ticks): %d s, charges %d (10, -1)", sec, ch);
        check(sec == 10 && ch == -1, what);
        uint8_t *pl = (uint8_t *)ga(0x10485638u), kpl[0x200]; memcpy(kpl, pl, sizeof kpl);
        pl[0x1EC] |= 1; pl[8] = 9; pl[9] = 30; rec[2] = 0x12; rec[0xE] = 0;     /* 0x10485824 bit 0; main job 9 at 30; type 0x12 */
        sec = ar(0x223, &ch);
        snprintf(what, sizeof what, "abilities: type 0x12 with main job 9 at level 30: %d s to the next charge, %d charges (10, 2: 3 charges in 90 s, 10 s left)", sec, ch);
        check(sec == 10 && ch == 2, what);
        memcpy(pl, kpl, sizeof kpl); rec[2] = 1;
        /* type 1's case is 2 (the table at 0x1038615A + 3 x type: 02): only the recast; 2 while it runs, 0 when it is 0 */
        int st = as(0x223); *(int *)(ro + 0xF8) = 0; int st0 = as(0x223);
        snprintf(what, sizeof what, "abilities: the game's check 0x10224B70 on record 0x223 (type 1): %d with the recast running, %d at 0 (2, 0)", st, st0);
        check(st == 2 && st0 == 0, what);
        int sp = ss(1);
        snprintf(what, sizeof what, "spells: xistate::spell_state with no spell table: %d (-1)", sp); check(sp == -1, what);
        memcpy(ro, kro, sizeof kro); *pab = kab;
      }
      *gsp = keep;
    }
    { /* (2 Dec) the party members' names, HP, MP, TP and jobs: the game's own message 0x0DD handler (0x100EA390, cdecl:
         game state, -, message; RECORD.md 7a) writes the player's member (its id is game state +0x3C390: list 0's first
         member, game state +0x57D8, 0x70 bytes); the game's own copier sub_10202B80 (stdcall (party, member), ret 8:
         data/purges.json) puts it into party slot 0 (0x10663AD8 + 4); xistate's party_* readers then read the slot. The
         member's zone word +0x2E (slot +0x32) is not the 0x0DD handler's (0x0C8's and 0x0E2's write it): set before */
      typedef int (__cdecl *PartyFn)(int, char *, int);
      PartyFn pf = (PartyFn)(void *)GetProcAddress(m, "state_party");
      uint8_t **gsp = (uint8_t **)ga(0x104DFD98u); uint8_t *keep = *gsp;
      static uint8_t gs2[0x41000]; memset(gs2, 0, sizeof gs2); *gsp = gs2;
      void **clk = (void **)ga(0x10492E10u); void *kclk = *clk; static uint8_t clko[0x20];   /* the handlers' clock 0x100DC060 reads [0x10492E10] +0xC, +0x10 */
      if (!kclk) *clk = clko;
      *(uint32_t *)(gs2 + gs_hi(0x3C390)) = 0x00ABCDEF; *(uint16_t *)(gs2 + 0x57D8 + 0x2E) = 231;
      uint8_t *pt = (uint8_t *)ga(0x10663AD8u); static uint8_t savep[18 * 0x7C + 0x18]; memcpy(savep, pt, sizeof savep);
      memset(pt, 0, 18 * 0x7C); memset(pt + 18 * 0x7C, 0, 0x14); ((uint8_t *)ga(0x106643A0u))[0] = 0xF; ((uint8_t *)ga(0x106643A0u))[1] = 0xF; ((uint8_t *)ga(0x106643A0u))[2] = 0xF;
      static uint8_t msg[0x40]; memset(msg, 0, sizeof msg);
      *(uint16_t *)msg = (uint16_t)(0xDD | (0x10 << 9));                      /* type 0x0DD, 0x10 dwords */
      *(uint32_t *)(msg + 4) = 0x00ABCDEF; *(uint32_t *)(msg + 8) = 1234; *(uint32_t *)(msg + 0xC) = 567; *(uint32_t *)(msg + 0x10) = 1500;
      *(uint32_t *)(msg + 0x14) = 0x0D; *(uint16_t *)(msg + 0x18) = 0x55; msg[0x1C] = 5; msg[0x1D] = 88; msg[0x1E] = 42;
      msg[0x22] = 3; msg[0x23] = 75; msg[0x24] = 5; msg[0x25] = 37; memcpy(msg + 0x28, "Alicepartytest_long", 19);   /* 15 bytes kept */
      typedef char (__cdecl *Handler)(void *, void *, void *);
      char r = ((Handler)(void *)ga(0x100EA390u))(gs2, NULL, msg);
      typedef void (__stdcall *Copy)(int, void *);
      ((Copy)(void *)ga(0x10202B80u))(0, gs2 + 0x57D8);
      char pb[200] = "-"; if (pf) pf(0, pb, sizeof pb);
      const char *want = "in=1 name=Alicepartytest_ hp=1234 mp=567 tp=1500 hpp=88 mpp=42 main=3/75 sub=5/37 zone=231 id=abcdef";
      snprintf(what, sizeof what, "party: the game's 0x0DD handler returned %d (1), then sub_10202B80 to slot 0; xistate reads: %s", r, pb);
      check(r == 1 && !strcmp(pb, want), what);
      char pb1[200] = "-"; if (pf) pf(1, pb1, sizeof pb1);
      snprintf(what, sizeof what, "party: slot 1 (not in use) reads empty: %s", pb1);
      check(!strcmp(pb1, "in=0 name= hp=0 mp=0 tp=0 hpp=0 mpp=0 main=0/0 sub=0/0 zone=0 id=0"), what);
      /* message 0x0DF (0x100E9CC0, cdecl as 0x0DD's): HP, MP, TP, percentages and jobs of a member already listed */
      static uint8_t m3[0x30]; memset(m3, 0, sizeof m3); *(uint16_t *)m3 = (uint16_t)(0xDF | (0xC << 9));
      *(uint32_t *)(m3 + 4) = 0x00ABCDEF; *(uint32_t *)(m3 + 8) = 999; *(uint32_t *)(m3 + 0xC) = 12; *(uint32_t *)(m3 + 0x10) = 3000;
      *(uint16_t *)(m3 + 0x14) = 0x55; m3[0x16] = 50; m3[0x17] = 7; m3[0x18] = 5; m3[0x20] = 4; m3[0x21] = 76; m3[0x22] = 6; m3[0x23] = 38;
      r = ((Handler)(void *)ga(0x100E9CC0u))(gs2, NULL, m3);
      memset(pt, 0, 18 * 0x7C); memset(pt + 18 * 0x7C, 0, 0x14); ((uint8_t *)ga(0x106643A0u))[0] = 0xF;
      ((Copy)(void *)ga(0x10202B80u))(0, gs2 + 0x57D8);
      if (pf) pf(0, pb, sizeof pb);
      snprintf(what, sizeof what, "party: after the game's 0x0DF handler (returned %d, 1) and the copy: %s", r, pb);
      check(r == 1 && !strcmp(pb, "in=1 name=Alicepartytest_ hp=999 mp=12 tp=3000 hpp=50 mpp=7 main=4/76 sub=6/38 zone=231 id=abcdef"), what);
      memcpy(pt, savep, sizeof savep); *gsp = keep; *clk = kclk;
    }
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (saferun) {
    check(GetModuleHandleA("mod_test.dll") == NULL, "safe mode (xikit_safe_mode_once.txt): mods= is not loaded");
    check(GetFileAttributesA("xikit_safe_mode_once.txt") == INVALID_FILE_ATTRIBUTES, "the once file is deleted (the next start loads the mods)");
    { FILE *lg = fopen("xikit.log", "r"); char l[900]; int said = 0; if (lg) { while (fgets(l, sizeof l, lg)) said |= strstr(l, "SAFE MODE (xikit_safe_mode_once.txt") != NULL; fclose(lg); }
      check(said, "xikit.log says safe mode and why"); }
    long before = presents; present(5); check(presents == before + 5, "the frames go on in safe mode");
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (faultrun) {
    /* mod_test.dll (game + 1) and mod_fault.dll (+ 1000, faulting in its third frame) both hook GetColor. Before the
       fault both run; the fault turns mod_fault off (hook taken off, no more frames), the game's frames go on, and
       mod_test's hook still runs */
    HMODULE m = GetModuleHandleA("mod_test.dll"), fm = GetModuleHandleA("mod_fault.dll");
    check(m && fm, "mods=mod_test.dll,mod_fault.dll: both loaded");
    if (!m || !fm) { printf("FAILED\n"); ExitProcess(1); }
    uint8_t *get = (uint8_t *)(uintptr_t)ga(GETCOLOR);
    ((SetColorFn)(uintptr_t)ga(SETCOLOR))(actor, 0x11223344u);
    check(*(volatile long *)GetProcAddress(fm, "fault_hooked") == 0 && ((GetColorFn)get)(actor) == 0x11223344u + 1001, "before the fault: both hooks run (+ 1 + 1000)");
    /* (10 Dec, build plan 0.7) mod_hookfault.dll, hooked last (outermost), faults inside its hook when the call below it
       returns 0xDEADBEEF + 1001: the guard sends the game's call on past it, so the caller still gets that value */
    HMODULE hfm = GetModuleHandleA("mod_hookfault.dll");
    check(hfm && *(volatile long *)GetProcAddress(hfm, "hookfault_hooked") == 0, "mod_hookfault.dll loaded and hooked GetColor");
    ((SetColorFn)(uintptr_t)ga(SETCOLOR))(actor, 0xDEADBEEFu);
    { volatile unsigned int v = ((GetColorFn)get)(actor);
      check(v == 0xDEADBEEFu + 1001, "a fault in a mod's hook during the game's call: the call went on past the hook (+ 1 + 1000, no crash)"); }
    { volatile unsigned int v = ((GetColorFn)get)(actor);
      check(v == 0xDEADBEEFu + 1001 && hfm && *(volatile long *)GetProcAddress(hfm, "hookfault_calls") == 2, "the faulted mod's hook is bypassed from then on (2 calls: the one before and the faulting one)"); }
    ((SetColorFn)(uintptr_t)ga(SETCOLOR))(actor, 0x11223344u);
    long before = presents;
    present(20);
    check(presents == before + 20, "the frames went on through the mod's fault (20 presents)");
    check(*(volatile long *)GetProcAddress(fm, "fault_frames") == 3, "the faulting mod's frame callback ran 3 times, then no more");
    check(((GetColorFn)get)(actor) == 0x11223344u + 1, "its hook is taken off: only mod_test's + 1 runs");
    { FILE *lg = fopen("xikit.log", "r"); char l[900]; int said = 0; if (lg) { while (fgets(l, sizeof l, lg)) said |= strstr(l, "mod mod_fault.dll turned off: exception 0xC0000005") && strstr(l, "frame callback") && strstr(l, "1 function hooks"); fclose(lg); }
      check(said, "xikit.log: the mod turned off, the exception, the callback and the hook taken off"); }
    { FILE *lg = fopen("xikit.log", "r"); char l[900]; int said = 0; if (lg) { while (fgets(l, sizeof l, lg)) said |= strstr(l, "mod mod_hookfault.dll turned off: exception 0xC0000005") && strstr(l, "hook of CXiSkeletonActor::GetColor, called by the game") != NULL; fclose(lg); }
      check(said, "xikit.log: the mod whose hook faulted turned off at the next frame, naming the hook"); }
    /* (10 Dec, build plan 0.4) the crash report, written as the kit's filter would (xikit_test_crash_report: without
       going on to the next filter, which in this host is the watchdog's) */
    { typedef void (__cdecl *CrashFn)(EXCEPTION_POINTERS *); CrashFn cf = (CrashFn)GetProcAddress(GetModuleHandleA("xikit.dll"), "xikit_test_crash_report");
      check(cf != NULL, "the kit exports xikit_test_crash_report");
      if (cf) {
        EXCEPTION_RECORD er; CONTEXT cx; memset(&er, 0, sizeof er); memset(&cx, 0, sizeof cx);
        cx.ContextFlags = CONTEXT_FULL; RtlCaptureContext(&cx);
        er.ExceptionCode = EXCEPTION_ACCESS_VIOLATION; er.ExceptionAddress = (void *)(uintptr_t)ga(GETCOLOR); er.NumberParameters = 2; er.ExceptionInformation[0] = 0; er.ExceptionInformation[1] = 0x10;
        cx.Eip = (DWORD)(uintptr_t)ga(GETCOLOR); cx.Eax = (DWORD)(uintptr_t)actor;
        EXCEPTION_POINTERS ep = { &er, &cx }; cf(&ep);
        char rp[MAX_PATH] = ""; FILE *lc = fopen("crash\\last_crash.txt", "r"); if (lc) { if (!fgets(rp, sizeof rp, lc)) rp[0] = 0; fclose(lc); }
        check(rp[0] != 0, "crash\\last_crash.txt names the report");
        FILE *rf = rp[0] ? fopen(rp, "r") : NULL; char l[900]; int av = 0, an = 0, mods = 0, dmp = 0, mem = 0;
        if (rf) { while (fgets(l, sizeof l, rf)) { av |= strstr(l, "(access violation)") != NULL; an |= strstr(l, "(analysed 0x") != NULL; mods |= strstr(l, "mod_test.dll at 0x") != NULL;
                                                  dmp |= strstr(l, "minidump: ") && !strstr(l, "NOT written"); mem |= strstr(l, "memory at eax 0x") != NULL; } fclose(rf); }
        check(av && an, "the report names the exception and its place in the game as an analysed address");
        check(mods && mem, "the report lists the mods and the memory at the registers");
        check(dmp, "the report says the minidump was written");
        char dp[MAX_PATH]; snprintf(dp, sizeof dp, "%.*s.dmp", (int)(strlen(rp) > 4 ? strlen(rp) - 4 : 0), rp);
        WIN32_FILE_ATTRIBUTE_DATA da; check(GetFileAttributesExA(dp, GetFileExInfoStandard, &da) && da.nFileSizeLow > 1000, "the minidump file is there");
      } }
    volatile long *mf = (volatile long *)GetProcAddress(m, "mod_frames"); long f0 = mf ? *mf : -1; present(5);
    check(mf && *mf == f0 + 5, "the other mod's frame callback still runs");
    /* (14 Dec, XIKit TODO 6.14) mod_future.dll asks for kit API 99: refused at load; never initialised, never given a frame */
    { HMODULE fu = GetModuleHandleA("mod_future.dll"); long fi = -1, ff = -1;
      if (fu) { fi = *(volatile long *)GetProcAddress(fu, "future_inits"); ff = *(volatile long *)GetProcAddress(fu, "future_frames"); }
      FILE *lg = fopen("xikit.log", "r"); char l[600]; int said = 0; if (lg) { while (fgets(l, sizeof l, lg)) said |= strstr(l, "mod mod_future.dll: needs kit API 99") != NULL; fclose(lg); }
      char w2[200]; snprintf(w2, sizeof w2, "a mod needing kit API 99: refused (xikit.log says so %d), init called %ld times, frame callback %ld times (0, 0; -1: not loaded)", said, fi, ff);
      check(said && fi <= 0 && ff <= 0, w2); }
    /* (14 Dec, the owner: freezes were not counted) the freeze watchdog (last: its frames would
       use up mod_fault's three frame callbacks before the hook-fault checks above): with its threshold at 1 s, a frame, then 2.5 s
       with none (this thread is the render thread: the watchdog stops it while it sleeps, reads it and lets it go): a
       crash\xikit_freeze_*.txt naming the freeze, last_crash.txt pointing at it; frames again: the log says the freeze
       ended and last_crash.txt is taken away */
    { typedef void (__cdecl *FreezeFn)(int); FreezeFn ff = (FreezeFn)GetProcAddress(GetModuleHandleA("xikit.dll"), "xikit_test_freeze_ms");
      check(ff != NULL, "the kit exports xikit_test_freeze_ms");
      if (ff) {
        DeleteFileA("crash\\last_crash.txt");
        ff(1000); present(1); Sleep(2500);
        char rp[MAX_PATH] = ""; FILE *lc = fopen("crash\\last_crash.txt", "r"); if (lc) { if (!fgets(rp, sizeof rp, lc)) rp[0] = 0; fclose(lc); }
        FILE *rf = rp[0] ? fopen(rp, "r") : NULL; char l[900], what[MAX_PATH + 200]; int fr = 0, dmp = 0, mods = 0;
        if (rf) { while (fgets(l, sizeof l, rf)) { fr |= strstr(l, "FREEZE: the render thread drew no frame for") != NULL; dmp |= strstr(l, "minidump: ") && !strstr(l, "NOT written"); mods |= strstr(l, "mod_test.dll at 0x") != NULL; } fclose(rf); }
        snprintf(what, sizeof what, "freeze report: %s names the freeze %d (1), lists the mods %d (1), minidump %d (1)", rp[0] ? rp : "(no last_crash.txt)", fr, mods, dmp);
        check(strstr(rp, "xikit_freeze_") && fr && mods && dmp, what);
        present(2); Sleep(900);
        FILE *lg = fopen("xikit.log", "r"); int ended = 0; if (lg) { while (fgets(l, sizeof l, lg)) ended |= strstr(l, "FREEZE ended: frames again after") != NULL; fclose(lg); }
        check(ended && GetFileAttributesA("crash\\last_crash.txt") == INVALID_FILE_ATTRIBUTES, "frames again: the log says the freeze ended, last_crash.txt taken away (the report stays)");
        ff(0);
      } }
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (strun) {
    /* the self tracer (kit/self_trace/self_trace.cpp): it hooks the functions of its table with hook_keeping_registers;
       a hooked function must return what the game's code returns, leave the registers it does not write as they were,
       and the trace must hold each call's class (ECX's first dword when it is in .rdata), call site and count */
    present(4);
    HMODULE m = GetModuleHandleA("self_trace.dll");
    check(m != NULL, "mods=self_trace.dll: loaded");
    if (!m) { printf("FAILED\n"); ExitProcess(1); }
    long hooked = *(volatile long *)GetProcAddress(m, "st_hooked"), refused = *(volatile long *)GetProcAddress(m, "st_refused");
    printf("note: self_trace hooked %ld functions, refused %ld\n", hooked, refused);
    check(hooked > 1500, "self_trace: over 1,500 functions hooked in one session (the kit's link limit is past 1,024)");
    /* GeneratorClone_Get9C (0x10052AB0): mov eax, [ecx+0x9C]; ret -- one of the traced functions */
    uint8_t *g9 = (uint8_t *)(uintptr_t)ga(0x10052AB0u);
    check(g9[0] == 0xE9, "GeneratorClone_Get9C's entry jumps to a hook");
    static uint32_t objA[64], objB[64];
    objA[0] = (uint32_t)ga(0x1032AF44u); objA[0x9C / 4] = 0xA11CEu;      /* CMoSchOp0DAttachments' vtable (data/class_vtables.json) */
    objB[0] = 0x12345678u; objB[0x9C / 4] = 0xB0Bu;                       /* a first dword outside .rdata */
    typedef uint32_t (__attribute__((thiscall)) *G9)(void *);
    uint32_t a1 = ((G9)g9)(objA), a2 = ((G9)g9)(objA), b1 = ((G9)g9)(objB);
    check(a1 == 0xA11CEu && a2 == 0xA11CEu && b1 == 0xB0Bu, "through the hook, the function returns what the game's code returns");
    uint32_t edx = 0, ebx = 0; void *pa = objA; void *fa = g9;
    __asm__ volatile("pushl %%ebx\n\tmovl $0x5EED5EED, %%edx\n\tmovl $0xB0B0B0B0, %%ebx\n\tcall *%%eax\n\tmovl %%ebx, %%esi\n\tpopl %%ebx"
                     : "=d"(edx), "=S"(ebx), "+c"(pa), "+a"(fa) : : "memory", "cc");
    check(edx == 0x5EED5EEDu && ebx == 0xB0B0B0B0u, "registers the game's code does not write (EDX, EBX) come back unchanged through the hook");
    uint32_t sobj = (uint32_t)ga(0x10621838u);
    ((G9)g9)((void *)(uintptr_t)sobj);                                     /* a static object of the game's .data */
    int (__cdecl *rd)(uint32_t) = (int (__cdecl *)(uint32_t))(void *)GetProcAddress(m, "st_test_read");
    check(rd && rd((uint32_t)(uintptr_t)objA) == 1 && rd(0x10u) == 0, "the guarded read: a live object reads; address 0x10 does not, and nothing crashes");
    int (__cdecl *wr)(void) = (int (__cdecl *)(void))(void *)GetProcAddress(m, "st_write");
    check(wr && wr() == 0, "self_trace.txt written");
    FILE *tf = fopen("self_trace.txt", "r"); char l[300]; int fA = 0, nA = 0, fB = 0, fS = 0, fF = 0;
    uint32_t sobj_a = sobj - (uint32_t)g_hrel, vtA = (uint32_t)ga(0x1032AF44u) - (uint32_t)g_hrel;   /* (the trace's numbering: this build, less the load offset) */
    while (tf && fgets(l, sizeof l, tf)) {
      unsigned fn, kind, site, obj, val; long cnt, calls; int hk, off;
      if (sscanf(l, "O %x %u %x %x %x %ld", &fn, &kind, &site, &obj, &val, &cnt) == 6 && fn == 0x10052AB0u) {
        if (kind == 8 && val == vtA) { fA += (int)cnt; nA++; }               /* objA: twice above, once in the register check: 3 call sites */
        if (kind == 12 && val == 0 && cnt == 1) fB = 1;                     /* objB: first dword not in .rdata */
        if ((kind & 9) == 9 && obj == sobj_a && cnt == 1) fS = 1;            /* the static object, named by its address */
      }
      if (sscanf(l, "F %x %d %ld %d", &fn, &hk, &calls, &off) == 4 && fn == 0x10052AB0u && hk == 1 && calls == 5 && off == 0) fF = 1;
    }
    if (tf) fclose(tf);
    check(fA == 3 && nA == 3, "the trace holds objA's class (vtable 0x1032AF44 on 6A995428): 3 calls, one from each of its 3 call sites, outside the game (kind 8)");
    check(fB, "the trace holds objB as 'first dword not in .rdata' (kind 12), 1 call");
    check(fS, "the trace holds the static object by its analysed address (kind 1)");
    check(fF, "the trace counts 5 calls of GeneratorClone_Get9C, hooked, not off");
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (chainrun) {
    char line[300];
    /* API 5, hook chains: mod_test.dll (game + 1) and mod_chain.dll (+ 100) both hook CXiSkeletonActor::GetColor; the
       later one runs first, its previous runs the earlier one's hook, whose previous is the game's code. A reload of
       either re-aims the chain without breaking the other's previous */
    present(4);
    HMODULE m = GetModuleHandleA("mod_test.0.dll"), c = GetModuleHandleA("mod_chain.0.dll");
    check(m && c, "mods=mod_test.dll,mod_chain.dll (mod_reload=1): both loaded (copies .0)");
    if (!m || !c) { printf("FAILED\n"); ExitProcess(1); }
    check(*(volatile long *)GetProcAddress(c, "chain_api") >= 5 && *(volatile long *)GetProcAddress(c, "chain_result") == 0,   /* (14 Dec: >= 5, the kit is version 6 now) */
          "the second mod's hook of the same function returned XIKIT_OK (kit API 5)");
    uint8_t *get = (uint8_t *)(uintptr_t)ga(GETCOLOR); int32_t d; memcpy(&d, get + 1, 4); uintptr_t to = (uintptr_t)get + 5 + d;
    IMAGE_NT_HEADERS *cn = (IMAGE_NT_HEADERS *)((char *)c + ((IMAGE_DOS_HEADER *)c)->e_lfanew);
    /* (10 Dec, build plan 0.7) with guard_hooks=1 (the default) the entry goes to the kit's guard stub of that hook
       (push 0; pushad: 6A 00 60), which goes on to the mod; the values below show which mod runs first */
    { typedef void *(__cdecl *HtFn)(void *); HtFn ht = (HtFn)GetProcAddress(GetModuleHandleA("xikit.dll"), "xikit_hook_target"); if (ht) to = (uintptr_t)ht((void *)to); }
    check(get[0] == 0xE9 && to >= (uintptr_t)c && to < (uintptr_t)c + cn->OptionalHeader.SizeOfImage, "GetColor's entry jumps into the mod that hooked it last (through its hook guard)");
    ((SetColorFn)(uintptr_t)ga(SETCOLOR))(actor, 0x11223344u);
    check(((GetColorFn)get)(actor) == 0x11223344u + 101, "both hooks ran: the game's value + 1 + 100");
    void *cp = *(void **)GetProcAddress(c, "chain_prev"), *mp = *(void **)GetProcAddress(m, "mod_prev");
    check(cp && ((GetColorFn)cp)(actor) == 0x11223345u, "the last mod's previous runs the first mod's hook (+ 1)");
    check(mp && ((GetColorFn)mp)(actor) == 0x11223344u, "the first mod's previous is the game's own code");
    { FILE *lg = fopen("xikit.log", "r"); char l[600]; int said = 0; if (lg) { while (fgets(l, sizeof l, lg)) said |= strstr(l, "previous = mod_test.dll's hook (chained") != NULL; fclose(lg); }
      check(said, "logged as chained"); }
    { FILE *lg = fopen("xikit.log", "r"); char l[600]; int said = 0; if (lg) { while (fgets(l, sizeof l, lg)) said |= strstr(l, "mod mod_chain.dll: mod_chain 1 (kit API 5 or later): the chain test's second mod") != NULL; fclose(lg); }
      check(said, "xikit_mod_info: the mod's name, version, API and description logged"); }
    /* (19 Dec, kit API 8; Prishe 4.42) two mods take keys: the kit wraps the keyboard device once and takes the union;
       a mod's keys go back when it is reloaded (below); a wrap of a mod's own is not wrapped over */
    typedef int (__cdecl *KeyFn)(int); KeyFn mk = (KeyFn)(void *)GetProcAddress(m, "mod_take_key"), ck = (KeyFn)(void *)GetProcAddress(c, "chain_take_key"),
      cw = (KeyFn)(void *)GetProcAddress(c, "chain_self_wrap");
    int (*cbk)(void) = (int (*)(void))(void *)GetProcAddress(c, "chain_keys_by_kit"); void (*cu)(void) = (void (*)(void))(void *)GetProcAddress(c, "chain_self_unwrap");
    check(mk && ck && cw && cbk && cu, "the two mods' key exports");
    int keys_ok = mk && ck && cw && cbk && cu;
    if (keys_ok) {
      kbf_install();
      check(cbk() == 1, "kit API 8: xiui::take_keys goes to the kit (keys_init called)");
      int r1 = mk(0x11), r2 = ck(0x1E);
      snprintf(line, sizeof line, "mod_test takes W, mod_chain takes A (returned %d %d): both read up (%d %d), S still down (%d), the device wrapped once", r1, r2, kbf_down(0x11), kbf_down(0x1E), kbf_down(0x1F));
      check(r1 == 1 && r2 == 1 && !kbf_down(0x11) && !kbf_down(0x1E) && kbf_down(0x1F) && !kbf_own_table(), line);
      check(kbf_events(0x11) == 0 && kbf_events(0x1E) == 0 && kbf_events(0x1F) == 1, "the buffered presses of W and A dropped, S kept");
      void *t1 = *(void **)g_kbf_dev; mk(0x11); ck(0x1E); present(2);
      check(*(void **)g_kbf_dev == t1, "taking again and two frames: the same wrap (not wrapped over itself)");
      ck(-1); check(kbf_down(0x1E) && !kbf_down(0x11), "mod_chain gives A back: A down, W still up (mod_test's)");
    }
    /* only the inner mod rebuilt (mod_test2.dll: + 2): its hook comes off and goes on again, now outermost */
    check(CopyFileA("mod_test2.dll", "mod_test.dll", FALSE), "the inner mod rebuilt (mod_test2.dll written over mod_test.dll)");
    present(100);
    HMODULE m1 = GetModuleHandleA("mod_test.1.dll");
    check(m1 != NULL, "the kit loaded the inner mod's new build (mod_test.1.dll)");
    check(((GetColorFn)get)(actor) == 0x11223344u + 102, "after the reload: the game's value + 100 + 2, both hooks still run");
    check(((GetColorFn)cp)(actor) == 0x11223344u, "the other mod's previous, unchanged, now runs the game's own code (its link re-aimed)");
    if (keys_ok) {
      check(kbf_down(0x11) && kbf_own_table(), "mod_test reloaded: its W given back, nothing taken: the device's own table back");
      check(cw(0x1F) == 1 && !kbf_down(0x1F), "mod_chain wraps the device itself (as an SDK before API 8 did): S up");
      typedef int (__cdecl *KeyFn2)(int); KeyFn2 mk1 = (KeyFn2)(void *)GetProcAddress(m1, "mod_take_key");
      int rr = mk1 ? mk1(0x11) : -1;
      { FILE *lg = fopen("xikit.log", "r"); char l[600]; int said = 0; if (lg) { while (fgets(l, sizeof l, lg)) said |= strstr(l, "take_keys: the keyboard device's GetDeviceState is in another module") != NULL; fclose(lg); }
        snprintf(line, sizeof line, "the kit does not wrap over a mod's own wrap: take_keys returned %d (0), W still down (%d), logged (%d)", rr, kbf_down(0x11), said);
        check(rr == 0 && kbf_down(0x11) && said, line); }
      cu(); if (mk1) mk1(-1);
      check(kbf_own_table() && kbf_down(0x1F), "the mod's own wrap taken off: the device's own table, S down");
      kbf_remove();
    }
    memcpy(&d, get + 1, 4); to = (uintptr_t)get + 5 + d;
    { typedef void *(__cdecl *HtFn)(void *); HtFn ht = (HtFn)GetProcAddress(GetModuleHandleA("xikit.dll"), "xikit_hook_target"); if (ht) to = (uintptr_t)ht((void *)to); }   /* (10 Dec, 0.7: past the guard) */
    IMAGE_NT_HEADERS *n1 = m1 ? (IMAGE_NT_HEADERS *)((char *)m1 + ((IMAGE_DOS_HEADER *)m1)->e_lfanew) : NULL;
    check(n1 && get[0] == 0xE9 && to >= (uintptr_t)m1 && to < (uintptr_t)m1 + n1->OptionalHeader.SizeOfImage, "the entry now jumps into the reloaded mod (outermost)");
    FILE *t = fopen("xikit_reload_now.txt", "w"); if (t) fclose(t);
    present(40);
    check(GetModuleHandleA("mod_test.2.dll") && GetModuleHandleA("mod_chain.1.dll") && ((GetColorFn)get)(actor) == 0x11223344u + 102,
          "xikit_reload_now.txt: both loaded again, both hooks run");
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (modrun) {
    /* sdk/: mod_test.dll (mod_test.cpp) hooks CXiSkeletonActor::GetColor with "the game's value + 1", its previous
       being a trampoline to the game's own code; SetColor is swapped to the reconstruction as usual */
    char line[256];
    HMODULE m = GetModuleHandleA(reloadrun ? "mod_test.0.dll" : "mod_test.dll");
    check(m != NULL, reloadrun ? "mods=mod_test.dll, mod_reload=1: the kit loaded a copy (xikit_mods_loaded\\mod_test.0.dll)" : "mods=mod_test.dll: the kit loaded the mod");
    if (!m) { printf("FAILED\n"); ExitProcess(1); }
    volatile long *frames = (volatile long *)GetProcAddress(m, "mod_frames"), *unk = (volatile long *)GetProcAddress(m, "mod_unknown_result"),
                  *irel = (volatile long *)GetProcAddress(m, "mod_init_rel");
    void **prev = (void **)GetProcAddress(m, "mod_prev");
    check(*irel == (long)rel, "the mod's xi_rel was the game's load delta when its init ran");
    uint8_t *get = (uint8_t *)(uintptr_t)ga(GETCOLOR);
    int32_t d; memcpy(&d, get + 1, 4); uintptr_t to = (uintptr_t)get + 5 + d;
    IMAGE_NT_HEADERS *mnt = (IMAGE_NT_HEADERS *)((char *)m + ((IMAGE_DOS_HEADER *)m)->e_lfanew);
    { typedef void *(__cdecl *HtFn)(void *); HtFn ht = (HtFn)GetProcAddress(GetModuleHandleA("xikit.dll"), "xikit_hook_target"); if (ht) to = (uintptr_t)ht((void *)to); }   /* (11 Dec, 0.7: past the guard) */
    check(get[0] == 0xE9 && to >= (uintptr_t)m && to < (uintptr_t)m + mnt->OptionalHeader.SizeOfImage, "GetColor's entry jumps into the mod (not the reconstruction)");
    ((SetColorFn)set)(actor, 0x11223344u);
    check(((GetColorFn)get)(actor) == 0x11223345u, "the hook ran: the game's GetColor value + 1");
    check(*prev && ((GetColorFn)*prev)(actor) == 0x11223344u, "the hook's previous (a trampoline) runs the game's own GetColor");
    check(*prev < (void *)m || *prev >= (void *)((char *)m + mnt->OptionalHeader.SizeOfImage), "previous is outside the mod (the kit's trampoline)");
    check(*unk == -1, "hook() of a name not in the manifest returned XIKIT_E_UNKNOWN");
    /* CDx::EndClearBegin's trampoline (T=9:5): 9 bytes copied, the rel32 call at +4 re-aimed, then jmp entry+9 */
    uint8_t *ecb = (uint8_t *)(uintptr_t)ga(0x100096B0u), *tr = *(uint8_t **)GetProcAddress(m, "mod_prev_ecb");
    int ok = tr != NULL;
    if (ok) {
      int32_t dg, dt, dj; memcpy(&dt, tr + 5, 4); memcpy(&dj, tr + 10, 4);
      memcpy(&dg, (uint8_t *)(uintptr_t)(ga(0x100096B0u) + 5), 4);    /* (entry+5..8: after the kit's jmp, still the game's) */
      ok = tr[4] == 0xE8 && (uintptr_t)tr + 9 + dt == (uintptr_t)ecb + 9 + dg && tr[9] == 0xE9 && (uintptr_t)tr + 14 + dj == (uintptr_t)ecb + 9
           && !memcmp(tr, orig_ecb, 4) && ecb[0] == 0xE9;    /* the 4 bytes before the call as the game had them; the entry now the kit's jmp */
    }
    check(ok, "CDx::EndClearBegin's trampoline: its copied call reaches the game's own target, then it jumps back to entry+9");
    check(*frames >= 2, "xikit_mod_frame ran each frame");
    if (!reloadrun) {
      /* declared settings (version 4): xikit_mods.ini (written before the kit started) gave 5; a change to the file is
         read and told within 70 frames; the mod's own set_int (as an in-game command) too; out of range refused */
      volatile long *v0 = (volatile long *)GetProcAddress(m, "mod_set_v0"), *bad = (volatile long *)GetProcAddress(m, "mod_set_bad"),
                    *told = (volatile long *)GetProcAddress(m, "mod_set_told"), *val = (volatile long *)GetProcAddress(m, "mod_set_val");
      check(v0 && *v0 == 5 && bad && *bad == 0, "settings: declare_int read 5 from xikit_mods.ini ([mod_test] mt_level); set_int(12), out of 0..9, refused");
      Sleep(20); WritePrivateProfileStringA("mod_test", "mt_level", "7", ".\\xikit_mods.ini"); present(70);
      check(told && *told >= 1 && *val == 7, "settings: the file changed to 7: the kit read it and called xikit_mod_settings");
      typedef int (__cdecl *SetFn)(int); SetFn ds = (SetFn)GetProcAddress(m, "mod_do_set");
      long t0 = *told; Sleep(20); int w = ds ? ds(8) : 0; present(70);
      check(w == 1 && *told == t0 + 1 && *val == 8, "settings: the mod's set_int(8) set it; the mod told once (not again when the file was read back)");
      { char fv[16]; GetPrivateProfileStringA("mod_test", "mt_level", "", fv, sizeof fv, ".\\xikit_mods.ini");
        check(!strcmp(fv, "8"), "settings: set_int's value reached xikit_mods.ini within 70 frames (API 7: written later, not at once)"); }
      { typedef int (__cdecl *SetO)(int); typedef int (__cdecl *GetO)(void);   /* (18 Dec, API 7) */
        SetO so = (SetO)GetProcAddress(m, "mod_do_set_other"); GetO go = (GetO)GetProcAddress(m, "mod_get_other");
        long t1 = *told; int r6 = so ? so(6) : 0, g6 = go ? go() : 0, r99 = so ? so(99) : 0; present(1);
        check(r6 == 1 && g6 == 6 && r99 == 0 && *told == t1 + 1 && *val == 6,
              "settings: set_mod_int by section name (any case) set it in memory (mod_setting_int read 6 at once), out of range refused, the mod told on the next frame");
        present(70); char fv[16]; GetPrivateProfileStringA("mod_test", "mt_level", "", fv, sizeof fv, ".\\xikit_mods.ini");
        check(!strcmp(fv, "6") && *told == t1 + 1, "settings: set_mod_int's value written to the file, the mod not told again");
        if (so) so(8); present(70); }                 /* (8 again, for the list check below) */
      FILE *sl = fopen("xikit_settings.txt", "r"); int listed = 0;
      if (sl) { while (fgets(line, sizeof line, sl)) if (strstr(line, "[mod_test] mt_level = 8 (default 3, 0..9): a test setting")) listed = 1; fclose(sl); }
      check(listed, "settings: xikit_settings.txt lists the declared setting with its value, default, range and help");
      char ov[16]; GetPrivateProfileStringA("mod_test", "mt_other", "", ov, sizeof ov, ".\\xikit_mods.ini");
      check(!strcmp(ov, "4"), "settings: a declared key the file lacked was written with its default (mt_other=4)");
      { /* (14 Dec, API 6, Prishe build plan 5.5) float and text settings: declared (defaults written), read, changed in
           the file and through the mod, out of range and bad text refused, a key of another type refused */
        volatile double *f0 = (volatile double *)GetProcAddress(m, "mod_set_f0"), *fbad = (volatile double *)GetProcAddress(m, "mod_set_fbad_def");
        volatile long *sok = (volatile long *)GetProcAddress(m, "mod_set_s_ok"), *sbad = (volatile long *)GetProcAddress(m, "mod_set_s_bad");
        typedef double (__cdecl *GF)(void); typedef int (__cdecl *GS)(char *, int); typedef int (__cdecl *SF)(double); typedef int (__cdecl *SS)(const char *);
        GF gf = (GF)GetProcAddress(m, "mod_get_f"); GS gs = (GS)GetProcAddress(m, "mod_get_s"); SF sf = (SF)GetProcAddress(m, "mod_do_set_f"); SS ss = (SS)GetProcAddress(m, "mod_do_set_s");
        char sv[64] = ""; GetPrivateProfileStringA("mod_test", "mt_scale", "", ov, sizeof ov, ".\\xikit_mods.ini");
        check(f0 && *f0 == 1.5 && !strcmp(ov, "1.5") && fbad && *fbad == 2.0 && gf && gf() == 1.5, "settings (6): declare_float gave 1.5 and wrote it; the int's key declared as a float refused (its default back)");
        check(sok && *sok == 1 && sbad && *sbad == 0 && gs && gs(sv, sizeof sv) == 6 && !strcmp(sv, "Prishe"), "settings (6): declare_string gave \"Prishe\"; a default past its length refused");
        long t1 = *told; Sleep(20); WritePrivateProfileStringA("mod_test", "mt_scale", "2.25", ".\\xikit_mods.ini"); WritePrivateProfileStringA("mod_test", "mt_name", "Tarutaru the Great", ".\\xikit_mods.ini"); present(70);
        gs(sv, sizeof sv);
        check(*told > t1 && gf() == 2.25 && !strcmp(sv, "Tarutaru the"), "settings (6): the file changed: 2.25 read, the text cut at its 12 bytes, the mod told");
        int a = sf(9.0), b = ss("two\nlines"), c = ss("Mithra"), d = sf(3.0); Sleep(20); present(70); gs(sv, sizeof sv);
        check(a == 0 && b == 0 && c == 1 && d == 1 && gf() == 3.0 && !strcmp(sv, "Mithra"), "settings (6): set_float(9) out of range and a text with a line break refused; set_string and set_float written, read back");
        FILE *sl2 = fopen("xikit_settings.txt", "r"); int lf = 0, ls = 0;
        if (sl2) { while (fgets(line, sizeof line, sl2)) { if (strstr(line, "[mod_test] mt_scale = 3 (default 1.5, 0.5..4)")) lf = 1; if (strstr(line, "[mod_test] mt_name = \"Mithra\" (default \"Prishe\", text up to 12 bytes)")) ls = 1; } fclose(sl2); }
        check(lf && ls, "settings (6): xikit_settings.txt lists the float and the text setting");
      }
    }
    FILE *lg = fopen("xikit.log", "r"); int hooked = 0, refused = 0;
    if (lg) { while (fgets(line, sizeof line, lg)) {
                if (strstr(line, "mod mod_test.dll: hooked CXiSkeletonActor::GetColor") && strstr(line, "previous = the game's code (trampoline)")) hooked = 1;
                if (strstr(line, "hook(No::SuchFunction): not a function of the manifest")) refused = 1; } fclose(lg); }
    check(hooked && refused, "xikit.log has the hook and the refusal");
    /* device hooks: BeginScene passes on (the mod counts, the device's own method runs), TestCooperativeLevel
       answers 7 by itself; a hook whose slot does not match its name is refused */
    typedef HRESULT (__stdcall *Dev0Fn)(void *);
    volatile long *begins = (volatile long *)GetProcAddress(m, "mod_begins");
    long b0 = *begins; int bs0 = bs_calls, tc0 = tcl_calls;
    HRESULT h1 = ((Dev0Fn)g_dev.vt[34])(&g_dev), h2 = ((Dev0Fn)g_dev.vt[3])(&g_dev);
    check(*(volatile long *)GetProcAddress(m, "mod_dev_result") == 0, "device_hook of BeginScene and TestCooperativeLevel returned XIKIT_OK");
    check(*begins == b0 + 1 && bs_calls == bs0 + 1 && h1 == 0, "the BeginScene device hook ran, and its previous reached the device's own BeginScene");
    check(h2 == 7 && tcl_calls == tc0, "the TestCooperativeLevel device hook answered by itself (the device's method not called)");
    check(*(volatile long *)GetProcAddress(m, "mod_bad_slot_result") == -1, "device_hook(\"BeginScene\", slot 35) refused: the slot is EndScene's");
    { void *fc = *(void **)GetProcAddress(m, "mod_fork_code"); int32_t ds; memcpy(&ds, set + 1, 4);
      uintptr_t fto = (uintptr_t)set + 5 + ds;   /* (11 Dec, 0.7: past the guard) */
      { typedef void *(__cdecl *HtFn)(void *); HtFn ht = (HtFn)GetProcAddress(GetModuleHandleA("xikit.dll"), "xikit_hook_target"); if (ht) fto = (uintptr_t)ht((void *)fto); }
      check(*(volatile long *)GetProcAddress(m, "mod_fork_result") == 0 && fc && set[0] == 0xE9 && fto == (uintptr_t)fc,
            "XI_FORK: SetColor's entry jumps to the mod's own SetColor (the fork)");
      ((SetColorFn)set)(actor, 0x0BADF00Du);
      check(*(uint32_t *)(actor + 0x660) == 0x0BADF00Du, "the fork ran: SetColor wrote this+0x660");
      ((SetColorFn)set)(actor, 0x11223344u); }
    if (reloadrun) {
      /* mod_reload=1: a rebuilt mod (mod_test2.dll: GetColor adds 2) written over mod_test.dll is loaded again, as
         xikit_mods_loaded\mod_test.1.dll: the old build's hooks off, its xikit_mod_unload called, the new ones on */
      check(CopyFileA("mod_test2.dll", "mod_test.dll", FALSE), "the rebuilt mod written over mod_test.dll (the loaded copy does not lock it)");
      present(100);
      HMODULE m1 = GetModuleHandleA("mod_test.1.dll");
      check(m1 != NULL, "the kit loaded the new build (mod_test.1.dll) within 100 frames");
      if (!m1) { printf("FAILED\n"); ExitProcess(1); }
      check(*(volatile long *)GetProcAddress(m, "mod_unloaded") == 1, "the old build's xikit_mod_unload ran");
      memcpy(&d, get + 1, 4); to = (uintptr_t)get + 5 + d;
      { typedef void *(__cdecl *HtFn)(void *); HtFn ht = (HtFn)GetProcAddress(GetModuleHandleA("xikit.dll"), "xikit_hook_target"); if (ht) to = (uintptr_t)ht((void *)to); }   /* (11 Dec, 0.7: past the guard) */
      IMAGE_NT_HEADERS *n1 = (IMAGE_NT_HEADERS *)((char *)m1 + ((IMAGE_DOS_HEADER *)m1)->e_lfanew);
      check(get[0] == 0xE9 && to >= (uintptr_t)m1 && to < (uintptr_t)m1 + n1->OptionalHeader.SizeOfImage, "GetColor's entry now jumps into the new build");
      check(((GetColorFn)get)(actor) == 0x11223346u, "the new build's hook runs: the game's GetColor value + 2");
      check(*(void **)GetProcAddress(m1, "mod_prev") == *prev, "the new build's previous is the same trampoline (built once, from the untouched entry)");
      volatile long *b1 = (volatile long *)GetProcAddress(m1, "mod_begins"); long ob = *begins, nb = *b1; bs0 = bs_calls;
      ((Dev0Fn)g_dev.vt[34])(&g_dev);
      check(*b1 == nb + 2 && *begins == ob && bs_calls == bs0 + 1, "BeginScene now runs the new build's device hook only, then the device's own method");
      FILE *t = fopen("xikit_reload_now.txt", "w"); if (t) fclose(t);
      present(40);
      check(GetModuleHandleA("mod_test.2.dll") != NULL && ((GetColorFn)get)(actor) == 0x11223346u, "xikit_reload_now.txt: loaded again (mod_test.2.dll), hooks on");
      printf("%s\n", fails ? "FAILED" : "ALL OK");
      ExitProcess(fails ? 1 : 0);
    }
    touch_ini(ini, "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nprofile=1\nmods=mod_test.dll\n");
    present(130);
    check(!memcmp(gam, orig_gam, 5), "swap=0: FontGlyphCache_GetDevice has its original bytes again");
    check(get[0] == 0xE9 && ((GetColorFn)get)(actor) == 0x11223345u && set[0] == 0xE9, "swap=0: the mod's hook and its fork stay");
    /* the profiler sits behind the device hooks: the BeginScene above reached it through the mod's previous, and is
       reported at the host's call site (the call the hook was handling), not at an address inside the mod */
    present(600);
    { char nm[64]; snprintf(nm, sizeof nm, "d3dprof_%lu.csv", GetCurrentProcessId()); FILE *pc = fopen(nm, "r");
      HMODULE hx = GetModuleHandleA(NULL); IMAGE_NT_HEADERS *hn = (IMAGE_NT_HEADERS *)((char *)hx + ((IMAGE_DOS_HEADER *)hx)->e_lfanew);
      int in_host = 0, in_mod = 0;
      if (pc) { while (fgets(line, sizeof line, pc)) if (!strncmp(line, "BeginScene,0x", 13)) {
                  uintptr_t a = (uintptr_t)strtoul(line + 11, NULL, 16);
                  if (a >= (uintptr_t)hx && a < (uintptr_t)hx + hn->OptionalHeader.SizeOfImage) in_host = 1;
                  if (a >= (uintptr_t)m && a < (uintptr_t)m + mnt->OptionalHeader.SizeOfImage) in_mod = 1; } fclose(pc); }
      check(in_host && !in_mod, "d3dprof reports the hooked BeginScene at the host's call site, none inside the mod");
      /* a creation through the mod's CreateTexture hook: the resource log names the host's call site too */
      void *tex = NULL; ((HRESULT (__stdcall *)(void *, UINT, UINT, UINT, DWORD, DWORD, DWORD, void **))g_dev.vt[20])(&g_dev, 64, 32, 1, 0, 21, 1, &tex);
      snprintf(nm, sizeof nm, "xikit_resources_%lu.csv", GetCurrentProcessId()); FILE *rf = fopen(nm, "r"); int r_host = 0, r_mod = 0;
      if (rf) { while (fgets(line, sizeof line, rf)) { char *q = strstr(line, "\"CreateTexture(");
                  if (!q || !(q = strstr(q, "\",0x"))) continue;
                  uintptr_t a = (uintptr_t)strtoul(q + 2, NULL, 16);
                  if (a >= (uintptr_t)hx && a < (uintptr_t)hx + hn->OptionalHeader.SizeOfImage) r_host = 1;
                  if (a >= (uintptr_t)m && a < (uintptr_t)m + mnt->OptionalHeader.SizeOfImage) r_mod = 1; } fclose(rf); }
      check(tex == g_faketex && r_host && !r_mod, "a CreateTexture through the mod's device hook: xikit_resources_<pid>.csv names the host's call site, not the mod"); }
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  if (g_no_swap && nativerun) {   /* a no_swap build: the sampler over the game's own GetColor (nothing is swapped in to check) */
    DWORD t = GetTickCount(); volatile uint32_t sink = 0;
    /* (20 Nov) GetColor for 50 ms between frames, not 10000 calls: under a WoW64 Wine a frame's syscalls (the message
       pump, the kit's writes) outweighed 10000 calls, and the loop sampled mostly the frame */
    GetColorFn gc_ = (GetColorFn)(uintptr_t)ga(GETCOLOR);   /* (once: on a translated build ga() searches the moved ranges, which outweighed GetColor) */
    while (GetTickCount() - t < 2500) { DWORD t2 = GetTickCount(); while (GetTickCount() - t2 < 50) for (int k = 0; k < 1000; k++) sink += gc_(actor); present(1); }
    Sleep(2500);
    printf("%s\n", fails ? "FAILED" : "ALL OK");
    ExitProcess(fails ? 1 : 0);
  }
  ((SetColorFn)set)(actor, 0x11223344u);
  check(*(uint32_t *)(actor + 0x660) == 0x11223344u, "reconstructed SetColor wrote this+0x660");
  check(((GetColorFn)(uintptr_t)ga(GETCOLOR))(actor) == 0x11223344u, "GetColor (swapped too) reads it back");
  check(((GammaFn)gam)() == (void *)&g_dev, "reconstructed FontGlyphCache_GetDevice read g_pCDx at the rebased address");
  present(60);
  FILE *csv; char name[64]; snprintf(name, sizeof name, "xikit_calls_%lu.csv", GetCurrentProcessId());
  csv = fopen(name, "r"); int seen = 0; char line[256];
  if (csv) { while (fgets(line, sizeof line, csv)) if (strstr(line, "0x100A4830,") && strstr(line, ",1,1,1")) seen = 1; fclose(csv); }
  check(seen, "the call count of SetColor is in the report (1 call)");
  if (nativerun) {         /* sample=2: the game's GetColor for 2.5 s, then time for the sampler's windows (test_xikit.py reads them) */
    DWORD t = GetTickCount(); volatile uint32_t sink = 0;
    /* (20 Nov) GetColor for 50 ms between frames, not 10000 calls: under a WoW64 Wine a frame's syscalls (the message
       pump, the kit's writes) outweighed 10000 calls, and the loop sampled mostly the frame */
    GetColorFn gc_ = (GetColorFn)(uintptr_t)ga(GETCOLOR);   /* (once: on a translated build ga() searches the moved ranges, which outweighed GetColor) */
    while (GetTickCount() - t < 2500) { DWORD t2 = GetTickCount(); while (GetTickCount() - t2 < 50) for (int k = 0; k < 1000; k++) sink += gc_(actor); present(1); }
    Sleep(2500);
  }
  touch_ini(ini, "[xikit]\nlog_folder=0\nswap=0\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\n");
  present(130);
  check(!memcmp(set, orig_set, 5) && !memcmp(gam, orig_gam, 5), "swap=0 (ini re-read): the original bytes are back");
  /* the default: a function the gate's compared trials did not fully cover (manifest flag 4) is left out.
     Frame_Render's trials ran 53 of its 1424 instructions */
  uint8_t *frame = (uint8_t *)(uintptr_t)ga(FRAME_RENDER);
  touch_ini(ini, "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\n");
  present(130);
  check(frame[0] == 0xE9, "include_untested=1: Frame_Render (flag 4) is swapped");
  touch_ini(ini, "[xikit]\nlog_folder=0\nswap=1\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\n");
  present(130);
  check(!memcmp(frame, orig_frame, 5), "the default (include_untested=0): Frame_Render, flag 4, has its original bytes");
  touch_ini(ini, "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\nexclude=FontGlyphCache_GetDevice,CDx::PushRenderTargetTexture\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\n");
  present(130);
  check(set[0] == 0xE9 && !memcmp(gam, orig_gam, 5), "swap=1 with an exclude: SetColor swapped, FontGlyphCache_GetDevice not");
  /* bisect: SetColor is the "culprit" (the screen is wrong while it is swapped); the host answers as a person would */
  if (!profile) {          /* (its extra frames would shift the profiler's per-window counts) */
  touch_ini(ini, "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\nbisect=1\n");
    present(130);
    ((SetColorFn)set)(actor, 1); ((GetColorFn)(uintptr_t)ga(GETCOLOR))(actor); ((GammaFn)gam)();
    present(2);
    { void (__cdecl *answer)(int) = (void (__cdecl *)(int))GetProcAddress(GetModuleHandleA("xikit.dll"), "xikit_bisect_answer");
      check(answer != NULL, "bisect: xikit_bisect_answer is exported");
      answer(1);                                   /* the screen is wrong: start */
      for (int step = 0; step < 40; step++) {
        present(2);
        int bad = set[0] == 0xE9;                  /* wrong exactly while SetColor is swapped */
        FILE *lg = fopen("xikit.log", "r"); int done = 0;
        if (lg) { while (fgets(line, sizeof line, lg)) if (strstr(line, "CULPRIT")) done = 1; fclose(lg); }
        if (done) break;
        answer(bad);
      }
      present(2);
      FILE *lg = fopen("xikit.log", "r"); int cul = 0;
      if (lg) { while (fgets(line, sizeof line, lg)) if (strstr(line, "CULPRIT: CXiSkeletonActor::SetColor")) cul = 1; fclose(lg); }
      check(cul, "bisect: narrowed to CXiSkeletonActor::SetColor and logged it");
      present(2);
      check(set[0] != 0xE9 && !memcmp(set, orig_set, 5), "bisect: the culprit stays on the original code after it is found");
      answer(2); present(2);
      check(set[0] == 0xE9, "bisect: F12 (stop) swaps everything again, the culprit included");
      /* two functions that break the screen only together (SetColor and GetColor swapped at once): no single culprit */
      uint8_t *gc = (uint8_t *)(uintptr_t)ga(GETCOLOR);
      answer(1);
      for (int step = 0; step < 60; step++) {
        present(2);
        int bad = set[0] == 0xE9 && gc[0] == 0xE9;
        FILE *lg = fopen("xikit.log", "r"); int done = 0;
        if (lg) { while (fgets(line, sizeof line, lg)) if (strstr(line, "CULPRITS TOGETHER")) done = 1; fclose(lg); }
        if (done) break;
        answer(bad);
      }
      present(2);
      lg = fopen("xikit.log", "r"); int pair = 0, both = 0;
      if (lg) { while (fgets(line, sizeof line, lg)) {
                  if (strstr(line, "CULPRITS TOGETHER: these 2 functions")) pair = 1;
                  if (strstr(line, "culprits (2):") && strstr(line, "CXiSkeletonActor::SetColor") && strstr(line, "CXiSkeletonActor::GetColor")) both = 1; }
                fclose(lg); }
      check(pair && both, "bisect: two functions that break the screen only together are found as that pair");
      check(set[0] != 0xE9 && gc[0] != 0xE9, "bisect: both stay on the original code after they are found");
      answer(2); present(2); }
    touch_ini(ini, "[xikit]\nlog_folder=0\nswap=1\ninclude_untested=1\nexclude=FontGlyphCache_GetDevice,CDx::PushRenderTargetTexture\ncount_calls=1\nreport_every=60\nhotkey=0\nlog_each=1\n");
    present(130);
  }
  /* a crash inside reconstructed code: SetColor on a null this */
  AddVectoredExceptionHandler(0, host_veh);
  volatile char room[1024]; landing_sp = ((uintptr_t)(room + 512)) & ~15u; (void)room;
  if (!setjmp(jb)) { armed = 1; ((SetColorFn)set)(NULL, 1); printf("FAIL: no exception\n"); fails++; }
  else printf("ok: the access violation inside the reconstruction was raised and passed on to the game's handlers\n");
  present(2);
  check(!memcmp(set, orig_set, 5), "the quarantined function was restored at the next frame");
  FILE *q = fopen("xikit_quarantine.txt", "r"); int quar = 0;
  if (q) { while (fgets(line, sizeof line, q)) if (strstr(line, "0x100A4830")) quar = 1; fclose(q); }
  check(quar, "it is in xikit_quarantine.txt");
  /* a fault in the game's own code, called from a reconstruction: CDx::PushRenderTargetRet1 on a null CDx calls
     CDx_PushRenderTarget (0x10009E20, swapped too), whose reconstruction calls the original
     CDx_PushRenderTargetTexture (excluded from the swap above: it is in the tree too), which faults reading the null CDx. The kit finds the reconstructions' return
     addresses on the stack and quarantines the innermost, CDx_PushRenderTarget, as suspected. */
  uint8_t *prt = (uint8_t *)(uintptr_t)ga(PUSHRT1);
  check(prt[0] == 0xE9, "CDx::PushRenderTargetRet1 is swapped");
  if (!setjmp(jb)) { armed = 1; ((PushRt1Fn)prt)(NULL, 0, 0, 0); printf("FAIL: no exception\n"); fails++; }
  else printf("ok: the access violation in the game's code it called was raised and passed on\n");
  present(2);
  uint8_t *pr = (uint8_t *)(uintptr_t)ga(0x10009E20u);
  check(pr[0] != 0xE9 && prt[0] == 0xE9, "the innermost reconstructed caller (CDx_PushRenderTarget) was restored at the next frame, its caller not");
  q = fopen("xikit_quarantine.txt", "r"); quar = 0;
  if (q) { while (fgets(line, sizeof line, q)) if (strstr(line, "0x10009E20") && strstr(line, "suspected")) quar = 1; fclose(q); }
  check(quar, "it is in xikit_quarantine.txt as suspected");
  if (profile) {
    /* d3dprof sits in front of the kit's copy: Present goes thunk -> kit_present -> the device's own method.
       Its report is rewritten every 600 frames; the host's own Present calls come from outside FFXiMain.dll */
    int before = presents; present(600);
    check(presents == before + 600, "profile=1: Present still reaches the device's own method through both hooks");
    snprintf(name, sizeof name, "d3dprof_%lu.csv", GetCurrentProcessId());
    csv = fopen(name, "r"); int head = 0, row = 0, ctime = 0, crow = 0, khook = 0, kpeek = 0, kcol = 0;
    if (csv) {
      while (fgets(line, sizeof line, csv)) {
        if (!strncmp(line, "# d3dprof v2: 600 frames", 24)) head = 1;
        if (!strncmp(line, "# call time: QueryPerformanceCounter", 36)) ctime++;
        if (strstr(line, ",primitives_per_frame,us_per_call,us_per_frame")) ctime++;
        if (strstr(line, ",us_per_frame,k_Lock2,k_Unlock2,k_WaitForSyncFromCpu,k_Render")) kcol = 1;
        if (!khook && !strncmp(line, "# kernel", 8)) printf("%s", line);   /* (the first window's: what was hooked and refused) */
        if (!strncmp(line, "# kernel calls: hooked ", 23) && !strstr(line, "hooked 0 ")) khook = 1;
        if (!kpeek && !strncmp(line, "# stub NtUserPeekMessage per frame: render thread ", 50)) { printf("%s", line); kpeek = !strncmp(line + 50, "3.00,", 5); }
        /* call_time=1: the Present row carries the time per call and per frame (two numbers after the primitives) */
        if (!strncmp(line, "Present,", 8)) { double a, b, c, d, e; char *p = strstr(line, ",host.exe+0x"); if (p) p = strchr(p + 1, ',');   /* the caller: its module */
          if (p && sscanf(p + 1, "%lf,%lf,%lf,%lf,%lf", &a, &b, &c, &d, &e) == 5 && d >= 0 && e >= 0) crow = 1; }
        /* the first window: a frame is Present to Present, so 601 Present calls over 600 frames = 1.002 */
        if (!strncmp(line, "Present,", 8) && strstr(line, ",host.exe+0x") && strstr(line, ",1.002,")) row = 1;
      }
      fclose(csv);
    }
    check(head, "profile=1: d3dprof wrote its report after 600 frames");
    check(ctime == 2 && crow, "call_time=1: the report has the timer line, the two time columns, and Present's time per call and per frame");
    check(khook && kcol, "kernel_calls=2: win32u's system-call stubs were hooked and the report has the k_ columns");
    check(kpeek, "kernel_calls=2: the three PeekMessage calls a frame inside Present are counted on the render thread");
    /* the sampler should find the render thread in game or reconstructed code when it is there: GetColor (swapped)
       called for about half a second, then a window of frames so the samples are written */
    { DWORD t = GetTickCount(); volatile uint32_t sink = 0;
      GetColorFn gc_ = (GetColorFn)(uintptr_t)ga(GETCOLOR);   /* (once, as in the native mode) */
      while (GetTickCount() - t < 500) for (int k = 0; k < 10000; k++) sink += gc_(actor);
      present(60); }
    /* resources: a texture and a vertex shader created through the device (as the game would), logged by d3dprof's
       wrappers; the shader saved as the game passed it: stream 0, v0 <- FLOAT3, v5 <- D3DCOLOR; m4x4 oPos, v0, c0; mov oD0, v5 */
    { void *tex = NULL; DWORD vsh = 0;
      static const DWORD decl[] = { 0x20000000u, 0x40020000u, 0x40040005u, 0xFFFFFFFFu };
      static const DWORD fn[] = { 0xFFFE0101u, 0x00000014u, 0xC00F0000u, 0x90E40000u, 0xA0E40000u, 0x00000001u, 0xD00F0000u, 0x90E40005u, 0x0000FFFFu };
      ((HRESULT (__stdcall *)(void *, UINT, UINT, UINT, DWORD, DWORD, DWORD, void **))g_dev.vt[20])(&g_dev, 256, 128, 1, 0, 21, 1, &tex);
      ((HRESULT (__stdcall *)(void *, const DWORD *, const DWORD *, DWORD *, DWORD))g_dev.vt[75])(&g_dev, decl, fn, &vsh, 0);
      check(tex == g_faketex && vsh == 0x1234, "CreateTexture and CreateVertexShader through the hooked device still return the device's results");
      snprintf(name, sizeof name, "xikit_resources_%lu.csv", GetCurrentProcessId());
      FILE *rf = fopen(name, "r"); int t1 = 0, v1 = 0;
      if (rf) { while (fgets(line, sizeof line, rf)) { if (strstr(line, ",\"CreateTexture(") && strstr(line, ",100,80,1,0,15,1")) t1 = 1;
                                                       if (strstr(line, ",\"CreateVertexShader(") && strstr(line, ",00001234,4,9,0")) v1 = 1; } fclose(rf); }
      check(t1 && v1, "xikit_resources_<pid>.csv logs both, with their parameters and the objects created");
      snprintf(name, sizeof name, "xikit_vtables_%lu.csv", GetCurrentProcessId());
      FILE *vf = fopen(name, "r"); int vrows = 0, vok = 0; static char vl[2048];
      if (vf) { while (fgets(vl, sizeof vl, vf)) if (!strncmp(vl, "IDirect3DTexture8,", 18)) {
                  int commas = 0; for (char *q = vl; *q; q++) commas += *q == ',';
                  vrows++; vok = commas == 20 && strstr(vl, ".exe+0x") != NULL; } fclose(vf); }
      check(vrows == 1 && vok, "xikit_vtables_<pid>.csv: the created texture's vtable once, as IDirect3DTexture8 with its 19 entries"); }
    /* timing (always) and the sampling profiler (sample=1): written every report_every (60) frames */
    snprintf(name, sizeof name, "xikit_timing_%lu.csv", GetCurrentProcessId());
    FILE *tm = fopen(name, "r"); int trows = 0;
    if (tm) { while (fgets(line, sizeof line, tm)) if (line[0] >= '0' && line[0] <= '9') trows++; fclose(tm); }
    check(trows >= 5, "xikit_timing_<pid>.csv has a line per window (frame, Present and kit times)");
    snprintf(name, sizeof name, "xikit_samples_%lu.csv", GetCurrentProcessId());
    FILE *sm = fopen(name, "r"); int shead = 0, srows = 0;
    if (sm) { while (fgets(line, sizeof line, sm)) { if (!strncmp(line, "# xikit samples:", 16)) shead = 1; if (!strncmp(line, "self,", 5)) srows++; } fclose(sm); }
    check(shead && srows > 0, "sample=1: xikit_samples_<pid>.csv holds samples of the render thread");
    sm = fopen(name, "r"); int ingame = 0;
    if (sm) { while (fgets(line, sizeof line, sm)) if (!strncmp(line, "self,recon,", 11) && strstr(line, "GetColor")) ingame = 1; fclose(sm); }
    check(ingame, "sample=1: samples taken while the thread ran the reconstructed GetColor name it");
    check(row, "profile=1: the report has Present (601 calls in 600 frames) from outside FFXiMain.dll");
  }
  if (profile) {
    /* trace_after=4 starts the trace four seconds after the first frame; trace_alternate defaults to 1: 17 frames with the
       swaps flipped at every Present (frame 0 off, 1 on, ..., 15 on, 16 off); the host's Present is the only call */
    Sleep(4500); present(100);
    snprintf(name, sizeof name, "xikit_trace_%lu_1.txt", GetCurrentProcessId());
    FILE *tr = fopen(name, "r"); int hdr = 0, l0 = 0, l1 = 0, l15 = 0, l16 = 0, bad = 0;
    if (tr) { while (fgets(line, sizeof line, tr)) { if (!strncmp(line, "# d3d trace v1: alternating", 27)) hdr = 1;
                unsigned lab, fr; if (line[0] != '#' && sscanf(line, "%u %u 15", &lab, &fr) == 2 && lab != (fr & 1)) bad = 1;
                if (!strncmp(line, "0 0 15 Present", 14)) l0 = 1;
                if (!strncmp(line, "1 1 15 Present", 14)) l1 = 1;
                if (!strncmp(line, "1 15 15 Present", 15)) l15 = 1;
                if (!strncmp(line, "0 16 15 Present", 15)) l16 = 1; } fclose(tr); }
    check(hdr && l0 && l1 && l15 && l16 && !bad, "trace: xikit_trace_<pid>_1.txt has 17 frames, the swaps off in the even ones (label 0) and on in the odd ones (label 1)");
    /* the file trigger: creating xikit_trace_now.txt starts another, and the kit deletes the file */
    FILE *tn = fopen("xikit_trace_now.txt", "w"); if (tn) fclose(tn);
    present(100);
    snprintf(name, sizeof name, "xikit_trace_%lu_2.txt", GetCurrentProcessId());
    tr = fopen(name, "r"); int two = tr != NULL; if (tr) fclose(tr);
    check(two && GetFileAttributesA("xikit_trace_now.txt") == INVALID_FILE_ATTRIBUTES, "trace: xikit_trace_now.txt started a second trace and was deleted");
  }
  printf("%s\n", fails ? "FAILED" : "ALL OK");
  ExitProcess(fails ? 1 : 0);
}
