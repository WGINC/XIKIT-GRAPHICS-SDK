/* xikit_mod.h -- the interface between xikit.dll and a mod DLL (docs/SDK.md). C, so a mod may be C or C++.

   A mod is a 32-bit DLL in xikit.dll's folder, listed in xikit.ini (mods=name.dll,...). The kit loads it once the
   game has made its Direct3D device and before the kit's first frame, and calls its xikit_mod_init with an
   XikitHost. In xikit_mod_init (only there) the mod may hook functions of the kit's manifest (the 774 whose entries
   the kit has checked): the game's entry then jumps to the mod's replacement, which must have the original's
   calling convention and parameters (C++: sdk/include/xikit_sdk.hpp checks that at compile time). It may also hook
   methods of the game's Direct3D 8 device (device_hook, version 2). With mod_reload=1 in xikit.ini the kit loads a
   rebuilt mod again while the game runs: its hooks are taken off, xikit_mod_unload (if exported) is called, and the
   new build's xikit_mod_init runs (docs/SDK.md, "Reloading"). */
#ifndef XIKIT_MOD_H
#define XIKIT_MOD_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define XIKIT_API_VERSION 8      /* 2: device_hook; 3: hook_keeping_registers; 4: declared settings; 5: hook chains; 6: float and text settings; 7: another mod's int settings, set in memory; 8: keys taken from the game, one owner */

/* hook() results */
#define XIKIT_OK              0
#define XIKIT_E_UNKNOWN      -1   /* no function of that name / address in the manifest */
#define XIKIT_E_TAKEN        -2   /* this mod hooks it already, or 8 mods do (API 5: other mods chain; before 5, any other mod) */
#define XIKIT_E_REFUSED      -3   /* the live entry is not the analysed build's, or speedfix_hook patches it */
#define XIKIT_E_LATE         -4   /* hook() called outside xikit_mod_init */
#define XIKIT_E_NOPREV       -5   /* no way to reach the previous code (no trampoline and no reconstruction export) */
#define XIKIT_E_OLDKIT       -6   /* the kit is older than the call (host->size does not reach the field) */

typedef struct XikitHost {
  uint32_t version;        /* XIKIT_API_VERSION of the kit */
  uint32_t size;           /* sizeof(XikitHost) as the kit knows it; fields are only ever added at the end */
  uintptr_t game_base;     /* where FFXiMain.dll is loaded */
  intptr_t rel;            /* game_base - 0x10000000: add it to an analysed address (the tree's XI_GAME does) */
  void *device;            /* the game's IDirect3DDevice8 */
  void *recon;             /* gfx_recon_ingame.dll (HMODULE) */
  const char *dir;         /* the folder of xikit.dll and the mods, no trailing backslash */
  /* a line in xikit.log, prefixed with the mod's name */
  void (__cdecl *log)(const char *fmt, ...);
  /* Replace a manifest function (its name as xikit_manifest.txt gives it, e.g. "CDx::DrawFadeQuad", its export
     symbol, or its analysed address as "0x1000A820"). *previous (may be NULL) receives code that runs the game's
     own function: a trampoline of its first instructions where the manifest has one (T=), else the reconstruction's
     export of it. Returns XIKIT_OK or an XIKIT_E_ code (also logged). */
  int (__cdecl *hook)(const char *function, void *replacement, void **previous);
  /* the reconstruction's export of a manifest function (gate-verified C++ of the same function), or NULL */
  void *(__cdecl *reconstruction)(const char *function);
  /* --- version 2 --- */
  /* Intercept a method of the game's IDirect3DDevice8: `method` is its name in the DirectX 8 SDK's d3d8.h and `slot`
     its index in the vtable (the order of d3d8.h; xikit_sdk.hpp's XI_DEVICE_HOOK computes both from the tree's
     xi_d3d8.hpp). The kit refuses the hook when the two disagree with its own table. The replacement is __stdcall
     with the device first, as the vtable entry; *previous receives code that goes on to the next layer (another
     mod's hook of the same method, then the kit's profiler, then Direct3D). Several mods may hook one method; the
     one hooked last runs first. Only in xikit_mod_init. Calls the game makes from other threads run the hook too. */
  int (__cdecl *device_hook)(const char *method, int slot, void *replacement, void **previous);
  /* --- version 3 --- */
  /* hook(), also for a function of manifest flag 8 (the game's code reads or hands back a register its declaration
     does not carry, e.g. bytes of its entry EAX that callers read), which hook() refuses. The mod states that its
     replacement leaves every register as the game's code would, typically by calling *previous and keeping what
     it leaves. So *previous is always the game's own code here: without a trampoline the call is refused
     (XIKIT_E_NOPREV), never answered with the reconstruction. Only in xikit_mod_init. */
  int (__cdecl *hook_keeping_registers)(const char *function, void *replacement, void **previous);
  /* --- version 4: settings (docs/SDK.md, "Settings") --- */
  /* Declare an integer setting of this mod (only in xikit_mod_init): `key` in the section named after the mod's file
     without .dll in xikit_mods.ini (next to xikit.dll); its value now (def when the file has none, else clamped to
     lo..hi; a key the file lacks is written there with def, to be edited). help goes into xikit_settings.txt, the kit's list of every declared setting. When the file changes the
     kit reads it again (every 30 frames) and calls the mod's xikit_mod_settings export, if it has one. */
  int (__cdecl *declare_int)(const char *key, int def, int lo, int hi, const char *help);
  /* a declared setting's current value (def for a key this mod did not declare); any thread */
  int (__cdecl *setting_int)(const char *key, int def);
  /* set a declared setting's value (what an in-game command would do): 1 set, 0 not declared or out of range. Since
     version 7 (18 Dec) the value is set in the kit's memory at once (setting_int returns it), xikit_mod_settings is
     called on the next frame, and xikit_mods.ini is written within 30 frames (a value set in the last 30 frames before
     the game closes may not reach the file). Before version 7: written to the file, read back at the kit's next
     check (every 30 frames). */
  int (__cdecl *set_int)(const char *key, int value);
  /* --- version 6: float and text settings (14 Dec, Prishe build plan 5.5), as declare_int and its two --- */
  /* a decimal setting: def clamped to lo..hi as declare_int; written to the file with %g; only in xikit_mod_init */
  double (__cdecl *declare_float)(const char *key, double def, double lo, double hi, const char *help);
  double (__cdecl *setting_float)(const char *key, double def);
  int (__cdecl *set_float)(const char *key, double value);
  /* a text setting of at most max_len bytes (1..255; longer values in the file are cut there); one line, no ';' or
     line breaks written (set_string refuses them). declare_string returns 1 when declared; setting_string copies the
     value (or def for a key not declared) into out (n bytes with its 0) and returns its length; any thread */
  int (__cdecl *declare_string)(const char *key, const char *def, int max_len, const char *help);
  int (__cdecl *setting_string)(const char *key, const char *def, char *out, int n);
  int (__cdecl *set_string)(const char *key, const char *value);
  /* --- version 7 (18 Dec): another mod's declared int setting, by its section in xikit_mods.ini (its file name without
     .dll, e.g. "photo_mode"): read from the kit's memory (no file read), and set as set_int sets one's own (at once; that
     mod's xikit_mod_settings on the next frame; the file within 30 frames). mod_setting_int returns def and set_mod_int
     0 for a key that mod did not declare (or a mod not loaded) and for a value out of its range. Check
     host->size > offsetof(XikitHost, set_mod_int) before calling: an older kit has neither. Render thread or any. --- */
  int (__cdecl *mod_setting_int)(const char *section, const char *key, int def);
  int (__cdecl *set_mod_int)(const char *section, const char *key, int value);
  /* --- version 8 (19 Dec): keys taken from the game. dik_mask is 256 bytes, one per DirectInput key code (dinput.h:
     DIK_W 0x11, ...); a key whose byte is not 0 reads as up to the game and its buffered presses are dropped, for as long
     as any mod's mask has it. Each call replaces the calling mod's mask (the kit tells mods apart by the module the
     call comes from); NULL takes none. The kit wraps the game's keyboard device once for all mods and gives a mod's keys
     back when it is reloaded or turned off. Returns 1 when done (or nothing to take), 0 when the game has no keyboard
     device yet or its device is wrapped by something else (logged). Render thread. Use xiui::take_keys (xikit_ui.hpp),
     which calls this on a kit with it and combines a mod's own users of it. Check host->size > offsetof(XikitHost,
     take_keys). --- */
  int (__cdecl *take_keys)(const unsigned char *dik_mask);
} XikitHost;

/* what a mod exports (C names, cdecl; with MinGW link with -Wl,--kill-at or none is needed for cdecl):
     int  xikit_mod_init(const XikitHost *host);     required: 0 = ok; anything else unloads nothing but is logged
     void xikit_mod_frame(void *device);             optional: each frame, on the render thread, before Present
                                                     (after the game's EndScene: wrap draws in BeginScene/EndScene)
     void xikit_mod_unload(void);                    optional: before a reload replaces this build (mod_reload=1):
                                                     release what the mod created (textures, threads); its hooks are
                                                     already off. The old build stays loaded (code on a stack may
                                                     still return into it) but is never called again
     void xikit_mod_settings(void);                  optional (version 4): a declared setting changed in xikit_mods.ini;
                                                     render thread; read the new values with setting_int
     void xikit_mod_crash_note(char *buf, int len);  optional (10 Dec, kit/xikit/safety.c): lines for the kit's crash
                                                     report (what the mod was doing, e.g. Prishe's last files); called
                                                     from the crashing thread, other threads still running: copy what
                                                     you have, take no lock, allocate nothing
     uintptr_t xi_rel;                               optional data export: set to host->rel before init (the tree
                                                     headers' XI_GAME / orig:: / globals use it)
     int32_t xi_shift[], xi_shift_cap;               data exports: the build's moved code ranges, set before init.
                                                     On a game build whose code moved, the kit does not use a mod
                                                     without xi_shift (the mark of an SDK from before build
                                                     translation, whose game addresses would be wrong there)
   XIKIT_MOD_GLOBALS, once per mod at file scope, defines and exports all three. A mod that holds no game address of
   its own (it uses only the host's functions) still needs it, to be used on such a build. */
#ifdef __cplusplus
#define XIKIT_EXTERN_C_ extern "C"
#else
#define XIKIT_EXTERN_C_
#endif
#ifdef __clang__
/* (clang refuses dllexport on a definition whose earlier declaration, the tree's `extern "C" uintptr_t xi_rel;`, had
   none: the three are exported by a linker directive instead) */
#define XIKIT_MOD_GLOBALS XIKIT_EXTERN_C_ uintptr_t xi_rel = 0; XIKIT_EXTERN_C_ int32_t xi_shift[1 + 3 * 64] = {0}; \
  XIKIT_EXTERN_C_ int32_t xi_shift_cap = 64; \
  __asm__(".section .drectve\n\t.ascii \" -export:xi_rel,data -export:xi_shift,data -export:xi_shift_cap,data\"\n\t.text\n");
#else
#define XIKIT_MOD_GLOBALS XIKIT_EXTERN_C_ __declspec(dllexport) uintptr_t xi_rel = 0; \
  XIKIT_EXTERN_C_ __declspec(dllexport) int32_t xi_shift[1 + 3 * 64] = {0}; XIKIT_EXTERN_C_ __declspec(dllexport) int32_t xi_shift_cap = 64;
#endif
/* The interface is frozen as released (devkit release 1: version 4): fields are only ever added after the last, and
   no field moves or changes type. Every build of a mod and of the kit checks the layout here (32-bit). */
#if defined(__cplusplus) && __cplusplus >= 201103L
#define XIKIT_ABI_ASSERT(c, m) static_assert(c, m)
#elif (defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L) || defined(__GNUC__)
#define XIKIT_ABI_ASSERT(c, m) _Static_assert(c, m)
#endif
#if defined(XIKIT_ABI_ASSERT) && (defined(__i386__) || defined(_M_IX86))
#include <stddef.h>
XIKIT_ABI_ASSERT(offsetof(XikitHost, version) == 0 && offsetof(XikitHost, size) == 4 && offsetof(XikitHost, game_base) == 8 &&
                 offsetof(XikitHost, rel) == 12 && offsetof(XikitHost, device) == 16 && offsetof(XikitHost, recon) == 20 &&
                 offsetof(XikitHost, dir) == 24 && offsetof(XikitHost, log) == 28 && offsetof(XikitHost, hook) == 32 &&
                 offsetof(XikitHost, reconstruction) == 36 && offsetof(XikitHost, device_hook) == 40 &&
                 offsetof(XikitHost, hook_keeping_registers) == 44 && offsetof(XikitHost, declare_int) == 48 &&
                 offsetof(XikitHost, setting_int) == 52 && offsetof(XikitHost, set_int) == 56 && offsetof(XikitHost, declare_float) == 60 &&
                 offsetof(XikitHost, set_string) == 80 && offsetof(XikitHost, mod_setting_int) == 84 &&
                 offsetof(XikitHost, set_mod_int) == 88 && offsetof(XikitHost, take_keys) == 92 && sizeof(XikitHost) == 96,
                 "XikitHost's layout as released (devkit release 1, version 4): fields are only added at the end");
#endif

typedef int (__cdecl *xikit_mod_init_fn)(const XikitHost *host);
typedef void (__cdecl *xikit_mod_frame_fn)(void *device);
typedef void (__cdecl *xikit_mod_unload_fn)(void);
typedef void (__cdecl *xikit_mod_settings_fn)(void);

/* Optional (kit API 5): what the mod is and the kit API it needs. XIKIT_MOD_INFO("name", "1.2", 5, "what it does"),
   once at file scope. The kit logs it, and does not start a mod that needs a newer API than its own: the mod would
   otherwise find a field missing or a call answered XIKIT_E_OLDKIT later. A mod without it is started as before. */
typedef struct XikitModInfo {
  uint32_t size;           /* sizeof(XikitModInfo); fields are only ever added at the end */
  uint32_t api;            /* the lowest XIKIT_API_VERSION the mod works with */
  const char *name, *version, *about;
} XikitModInfo;
#ifdef __clang__
#define XIKIT_MOD_INFO(name_, version_, api_, about_) XIKIT_EXTERN_C_ const XikitModInfo xikit_mod_info = { sizeof(XikitModInfo), (api_), (name_), (version_), (about_) }; \
  __asm__(".section .drectve\n\t.ascii \" -export:xikit_mod_info,data\"\n\t.text\n");
#else
#define XIKIT_MOD_INFO(name_, version_, api_, about_) XIKIT_EXTERN_C_ __declspec(dllexport) const XikitModInfo xikit_mod_info = { sizeof(XikitModInfo), (api_), (name_), (version_), (about_) };
#endif

#ifdef __cplusplus
}
#endif
#endif
