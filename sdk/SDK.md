# XIKIT SDK: writing mods (the public kit)

A mod is a 32-bit DLL that xikit loads into the game. It can:

- **replace** any of the functions in the kit's manifest (4,602, the same on build 6AC37846; 4,532 on 6AE818B4) and
  **call the game's own version** of the function it replaced;
- **intercept the Direct3D 8 device's methods**;
- read and write the game's objects through the class layouts in `tree_include/`;
- **draw every frame** with the game's device;
- with d3d8on11, **run its own HLSL pixel shaders and read depth**;
- **declare settings** that apply while the game runs.

With `mod_reload=1`, a rebuilt mod is loaded again while the game runs.

This kit holds the game's code except its network, its encryption and its packets (`README.md`, "What this kit
covers"). What it says about a function comes from the reconstruction checked against the game's code: its
declaration (`tree_include/`) and its body (`tree_src/`, 4,635 functions). Read the body before you change a function.
`seams.json` gives each function's depth: the fewest direct calls from it to one with a Direct3D call site proven in
the game (0: it has one). The graphics system is the functions with a depth.

The kit does not swap reconstructed code into the game. Every hook's `previous` is the game's own code.

How to read the tree's code (its names, types and helpers): `TREE.md`. A first mod, step by step: `TUTORIAL.md`. Every declaration of the headers with its comment: `API.md` (made by the
analysis repository's `sdk/api_reference.py`). What stays the same between kit versions: `COMPATIBILITY.md`.

## What you need

- **MinGW-w64, 32-bit (i686) g++.** On Windows, use MSYS2's `mingw32` shell (`pacman -S mingw-w64-i686-gcc`) or a
  WinLibs i686 build. On Linux, use `i686-w64-mingw32-g++`. MSVC cannot compile the headers, because they use GCC
  attributes. clang can, with its `i686-w64-mingw32` target (llvm-mingw on Windows): `XIKIT_PDB=1 build_mod.sh ...`
  builds with it and writes the mod's `.pdb` for Visual Studio's debugger and WinDbg.
- **The kit** (`kit/`: `xikit.dll`, the manifests, `xikit.ini`) in the PlayOnlineViewer folder. Add **d3d8on11**
  (`d3d8on11/`) for shader passes and depth.
- **This SDK** (`sdk/`):

| Folder | What |
|---|---|
| `include/xikit_sdk.hpp` | The one header a mod includes: `XI_HOOK`, `XI_DEVICE_HOOK`, `xikit::fn`, `xikit::game`, `XIKIT_MOD_GLOBALS` |
| `include/xikit_mod.h` | The kit–mod interface in C: `XikitHost`, the exports a mod has, the result codes |
| `include/xikit_render.h` | Shader passes and depth reads through d3d8on11 |
| `include/xikit_ui.hpp` | The game's window, interface units, cursor, command line and font (below, "Game services") |
| `include/xikit_state.hpp` | What a mod may read of the game's state (actors, the player, party, target, zone, time), and watchers that report when it changes |
| `include/xikit_anim.hpp` | An actor's motions (each one's frame, speed and weight, read and set); an actor frozen and let go |
| `include/xikit_effects.hpp` | The effects playing now, the effects attached to one actor, holding them and ending one kind |
| `include/xikit_files.hpp` | The game's file numbers: number to path, numbers of a mod's own, the cache of loaded files |
| `include/xikit_map.hpp` | The game's maps, zone names, the common icon sets, the player's heading |
| `include/xikit_cmd.hpp` | Chat commands of a mod's own (`/mymod on`), typed in the chat line or run by `xiui::run_line` |
| `include/xikit_sdk_types.hpp` | The function-pointer type a hook, its `previous` and a call through a game entry have (included by `xikit_sdk.hpp`) |
| `include/xikit_game.hpp` | Includes the headers below, and adds two things: `xigame::Name()`, a typed pointer to each function's game entry; and `xihook::Name`, the manifest flags of each hookable function |
| `tree_include/` | The headers of the functions and their classes, whose field offsets are checked by `static_assert`. Also `orig::` (game code by address), the globals the source uses, and Direct3D 8 |
| `tree_src/` | The reconstructed source, one place to read what each function does (files named for what they hold) |
| `template/` | A starting point, with Visual Studio / VS Code projects |
| `examples/` | `overlay.cpp` (a pass-through hook plus a box drawn every frame), `scene_tint.cpp`, `scene_shader.cpp`, `depth_view.cpp` |
| `build_mod.sh`, `build_mod.bat` | Build a mod |
| `symbols/` | `FFXiMain.pdb` and its symbol list for each build (the same as `../pdb/`) |
| `seams.json` | Each function's depth (its distance from the Direct3D device by direct calls) and unit |

## A mod in five steps

1. **Pick the function.** `xihook::` in `include/xikit_game.hpp` lists the ones a mod may hook, with their manifest
   flags. Find its declaration in `tree_include/`. Find its body in `tree_src/` by its name or its address: every
   body starts with `// FUNCTION: FFXIMAIN 0x...`.
2. **Write the replacement** with the same signature. A member function becomes a `__thiscall` function that takes
   the object first:

   ```cpp
   #include "xikit_sdk.hpp"
   XIKIT_MOD_GLOBALS                                   // once per mod

   static xikit::fn<decltype(&CDx::DrawFadeQuad)> prev_DrawFadeQuad;   // the game's own function
   static int __thiscall my_DrawFadeQuad(CDx *self, int a1, int a2) {
     /* before */
     int r = prev_DrawFadeQuad(self, a1, a2);         // leave this out to replace the function outright
     /* after */
     return r;
   }
   ```
3. **Hook it** in `xikit_mod_init`. Hooks can only be made there:

   ```cpp
   extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
     return XI_HOOK(host, CDx::DrawFadeQuad, my_DrawFadeQuad, prev_DrawFadeQuad);   // 0 = hooked
   }
   ```
   `XI_HOOK` fails to compile when the replacement's type differs from the declaration's. That includes the calling
   convention, `this`, the parameters and the return type.
4. **Build** with `build_mod.sh my_mod.dll my_mod.cpp` (or `build_mod.bat`).
5. **Install.** Put the DLL next to `xikit.dll` and add it to `xikit.ini` as `mods=my_mod.dll` (comma-separated for
   several). Start the game. `xikit.log` shows each mod's load, every hook it made, and why any hook was refused.

## The interface (`xikit_mod.h`)

A mod exports:

| Export | |
|---|---|
| `int xikit_mod_init(const XikitHost *host)` | Required. Called once, after the game has made its Direct3D device and before the kit's first frame. Return 0. |
| `void xikit_mod_frame(void *device)` | Optional. Called every frame on the render thread, just before Present. The game has already ended its scene by then, so wrap any drawing in `BeginScene`/`EndScene` (see the overlay example). |
| `void xikit_mod_settings(void)` | Optional. Called on the render thread after the kit has read a change to `xikit_mods.ini` |
| `void xikit_mod_unload(void)` | Optional. Called before a reload replaces this build (`mod_reload=1`): release what the mod created (textures, threads). Its hooks are already off. |
| `XikitModInfo xikit_mod_info` | Optional, version 5: `XIKIT_MOD_INFO("name", "version", api, "about")`. The kit logs it and does not start a mod whose `api` is newer than its own |
| `uintptr_t xi_rel` | Defined by `XIKIT_MOD_GLOBALS`. The kit sets it to the game's load delta before init. The headers' `XI_GAME`, `orig::` and globals rebase through it. |

`XikitHost` gives the mod:

| Field | |
|---|---|
| `version`, `size` | `XIKIT_API_VERSION` (5). Fields are only ever added at the end; a field exists when `size` reaches past it (`XI_DEVICE_HOOK` checks). |
| `game_base`, `rel` | Where `FFXiMain.dll` is loaded; `rel` is `game_base - 0x10000000` |
| `device` | The game's `IDirect3DDevice8` when the mod was loaded. If the game ever makes a new device, the kit hooks that one too, so use the argument of `xikit_mod_frame`, which is always the current one |
| `recon`, `dir` | `recon` is NULL in this kit (there is no reconstruction DLL); `dir` is the kit's folder |
| `log(fmt, ...)` | A line in `xikit.log`, prefixed with the mod's name |
| `hook(name, replacement, &previous)` | What `XI_HOOK` calls. The name is as the manifest gives it (`CDx::DrawFadeQuad`), its export symbol, or `"0x1000A820"`. |
| `reconstruction(name)` | NULL in this kit |
| `device_hook(method, slot, replacement, &previous)` | Version 2. What `XI_DEVICE_HOOK` calls (below) |
| `hook_keeping_registers(name, replacement, &previous)` | Version 3. `hook`, also for a function with manifest flag 8, which `hook` refuses. The mod states that its replacement leaves every register as the game's code would, typically by calling `previous` and keeping what it leaves |
| `declare_int(key, default, lo, hi, help)`, `setting_int(key, default)`, `set_int(key, value)` | Version 4. Settings (below) |

`hook` results:

| Result | Meaning |
|---|---|
| `XIKIT_OK` | Hooked |
| `XIKIT_E_UNKNOWN` | Not in the manifest |
| `XIKIT_E_TAKEN` | This mod hooks it already, or 8 mods do. Before version 5: any other mod hooks it |
| `XIKIT_E_REFUSED` | Its live entry differs from the analysed build, `speedfix_hook` patches it, or it has a register input (flag 8, below) |
| `XIKIT_E_LATE` | Called outside init |
| `XIKIT_E_NOPREV` | No way to reach its previous code |
| `XIKIT_E_OLDKIT` | The kit predates the call (`device_hook` on a version 1 kit, `hook_keeping_registers` before version 3) |

## What `previous` is

**A trampoline to the game's own code, for every function in these manifests.** The kit copies the first whole
instructions of the function out of the live entry, after checking them against the analysed build. It copies at
least the 5 bytes its `jmp` overwrites and at most 16. It re-aims any `call`/`jmp rel32` among them, and appends a
jump back to the rest of the function.

The manifest's `T=` says, per function, that this is safe. It is decided from the game's code, and it is "no" when:

- one of the first instructions branches relatively or returns;
- the copied bytes pass the end of the function;
- any code in the game jumps into them.

`xihook::Name_TRAMP` says it at compile time.

## Several mods on one function (version 5)

Two mods may hook the same function. The one that hooked it last runs first. Its `previous` runs the hook of the
mod before it, and the first mod's `previous` is the game's own code (the trampoline). So every hook that calls
`previous` runs, in reverse order of hooking, and a hook that does not call it keeps the call from the mods before it
and from the game.

- The first hook's `previous` is the trampoline itself. A later hook's `previous` is a small jump (`jmp [slot]`) the
  kit owns, which leaves every register and flag as it found them. That includes `hook_keeping_registers`.
- When one mod is reloaded, its hooks come off and the kit re-aims the jumps around them. The other mods'
  `previous` stay valid. The reloaded mod's new hooks go in front of the others.
- The order between mods follows `mods=` in `xikit.ini` (mods are started in that order), and a reload moves a mod to
  the front.
- Up to 8 mods per function. The log says which mod's hook a new one is chained to.

A kit older than version 5 answers a second mod `XIKIT_E_TAKEN`. Check `host->version >= 5` if a mod depends on
sharing a function.

## Game services (`xikit_ui.hpp`)

The things mods kept reading from the game for themselves, in one header (include it after `xikit_sdk.hpp`). Each is
read from the game's code, and the header names the function each comes from.

| Call | What |
|---|---|
| `xiui::window()` | The game's main window, or NULL |
| `xiui::unit_x()`, `unit_y()` | The interface's scale: the game lays out its menus in 640x480 units |
| `xiui::render_target_size(&w, &h)` | The size of the render target being drawn, in pixels |
| `xiui::interface_hidden()` | The menu manager's +0xB4 is 1, while which the game draws only windows with flag 0x40. That this is the player's hide-interface key is not proven: in the owner's game (24 Nov) it did not change when the interface was hidden; in-game test U5 logs which byte does |
| `xiui::chat_line_text()`, `chat_line_stamp()` | The chat line's text (where typed characters go), and a fingerprint of it that changes when a key types into it. Whether the chat line is open is not known (the earlier `chat_takes_keys()` was always true and was removed) |
| `xiui::cursor(&x, &y)` | The game's cursor, in interface pixels |
| `xiui::run_line("/ma Cure <t>")` | One line through the game's command line, as typed and Enter pressed |
| `xiui::text(x, y, "text", colour, scale)` | Text in the game's font (colours as the game's menus: `0x80808080`) |
| `xiui::text_width("text")` | Its width in pixels |

Call them on the render thread: in `xikit_mod_frame`, or in a hook of the game's drawing. `sdk/examples/hotbar.cpp`
and `click_target.cpp` use them.

## Dear ImGui in the game (`xiimgui/`)

Dear ImGui (v1.91.5, `sdk/imgui`, MIT) draws on the game's Direct3D 8 device through `xiimgui/`. The easy way:
`xiimgui_game_install(host, draw, 1)` in `xikit_mod_init`, with `draw` a function of yours that makes the ImGui
calls. It draws over the interface after `Menu_DrawLayers`, keeps left clicks on an ImGui window from the game (hooks
that chain with other mods' at version 5), and stays hidden while the interface is. Put the ImGui calls in a file that
includes `imgui.h` and not the game's headers (`sdk/examples/imgui_panel.cpp` and `imgui_panel_ui.cpp`).

- Build it with the mod: `xiimgui/xiimgui_game.cpp`, `xiimgui/xiimgui_d3d8.cpp` and `imgui/imgui.cpp`,
  `imgui_draw.cpp`, `imgui_tables.cpp`, `imgui_widgets.cpp`.
- Known: in the kit's test host under Wine, the process is killed at exit once xiimgui has drawn
  (`xiimgui_d3d8.cpp`, at `xiimgui_render`, says what was ruled out). Whether that happens in the game is not known.

## Input

There is no input callback: a mod reads input where the game does, and with version 5 several mods can do so at
once.

- **Clicks.** The window procedure turns the left button into `Cursor_EnterMode1` (down) and `Cursor_ToggleFlag1`
  (up), and DirectInput's left button goes to the same two (`Input_DispatchButtons`). A mod hooks both. To keep a
  click from the game it does not call `previous`, and it keeps the release of the same press too.
  `sdk/examples/hotbar.cpp` does this over its bars.
- **Chat commands, not hotkeys.** The SDK's mods take their switches as chat commands (`/stext`, `/photo shot`,
  `/htb run 1.3`, `/prishe panel`), with `xikit_cmd.hpp`: `xicmd::add("word", handler)`, then `xicmd::install(host)`
  in `xikit_mod_init`. A command also works from the game's macros, and it cannot clash with another mod's key or
  the game's. Choose a word the game does not have: its own commands are `/word` strings in FFXiMain.dll
  (`strings FFXiMain.dll | grep '^/'`). A handler runs inside the game's Command_RunLine; to run a line of the game's
  in answer, do it at the next frame, not inside the handler.
- **Keys** (a hotbar's slots, which the player binds). Take them from the game window's messages, not by polling:
  subclass `xiui::window()` once and queue each fresh `WM_KEYDOWN` / `WM_SYSKEYDOWN` (lParam bit 30 set means an
  auto-repeat; bit 29 in `WM_SYSKEYDOWN` means Alt), as `hotbar_core.cpp` does. To tell a slot key from a character
  typed into the chat line, take `xiui::chat_line_stamp()` in the window procedure at the key's message (before the
  `WM_CHAR` the game types from it) and act a few frames later only if it is unchanged.
- **Running a line.** `xiui::run_line` runs a line as the player typing it would.

## The frame budget

The game's own code is most of every frame, and on an ARM Mac it runs under x86 emulation, where every call into
Windows is a switch out of the emulator. Small per-frame calls have shown up in the owner's profiles as whole percents
of the game thread (XIKit's docs/HISTORY.md, 22 Nov: `GetCurrentThreadId` once per hooked device call, `getenv` per
textured stage, `GetModuleHandleExA` per draw; all removed since). So, for every mod:

- **No system call per frame per item.** Not per key, per slot, per actor, per draw. A handful per frame in all, or one
  per second for a file check, is the limit. Keys come from window messages (Input, above), times from one call per
  frame if any, files from a check every 30 or more frames.
- **Per-frame work is in memory.** Compare pointers, not names; look a thing up once and keep it; copy, do not
  allocate.
- **Heavy work leaves the frame.** File reads and resolving go to a worker thread (as Prishe's resolve does); large work
  goes to another process (a sidecar, XIKit docs/CLIENT_LIBRARY.md section 6).
- **Measure it.** d3dprof's `kernel_calls=1` counts the system calls a frame makes; its sampler (`sample=1`) shows a
  mod's share of the game thread. A mod that adds to the frame says by how much, from a profile, not an estimate.

## Calling other game code

| Call | What it runs |
|---|---|
| `xigame::CDx__SetTexture()(cdx, stage, tex)` | Whatever is at the game's entry: the game's code, or another mod's hook. The type comes from the declaration. |
| `orig::Name(...)` (`tree_include/gfx_orig.hpp`) | The same, for the game functions the source calls. A function of the left-out code is `orig::XI_<CATEGORY>_<address>` (`XI_NETWORK_...`, `XI_PACKET_...`, `XI_CRYPT_...`): its category, address and call signature, nothing else |
| Game globals (`tree_include/gfx_globals.hpp`) and objects | Use the class layouts; `xikit::game<T>(0x1045666C)` turns any analysed address into a pointer |

A member function of a tree class called directly (`cdx->SetTexture(...)`) would run the reconstruction's code, which
this kit does not have: the mod would not link. Call it through `xigame::` instead.

## Device hooks (`XI_DEVICE_HOOK`)

A mod can intercept any method of the game's `IDirect3DDevice8`, without touching the game's functions. Uses include
filtering or batching state, timing calls, and changing what a draw asks for.

```cpp
static XI_DEVICE_FN(SetRenderState) prev_SetRenderState;
static int __stdcall my_SetRenderState(IDirect3DDevice8 *dev, D3DRENDERSTATETYPE s, unsigned v) {
  /* ... */
  return prev_SetRenderState(dev, s, v);           // leave this out to keep the call from the device
}
// in xikit_mod_init:
XI_DEVICE_HOOK(host, SetRenderState, my_SetRenderState, prev_SetRenderState);
```

- **The type comes from `xi_d3d8.hpp`**, a copy of d3d8.h's method order. `XI_DEVICE_FN(method)` is the vtable
  entry's type: `__stdcall`, with the device first. `XI_DEVICE_HOOK` fails to compile when the replacement's type
  differs.
- **The slot is checked twice.** The macro computes it from the entry's place in `IDirect3DDevice8Vtbl`. The kit
  then refuses the hook if that slot is not the method it names in its own table (from d3d8.h).
- **Several mods may hook one method.** The one hooked last runs first. Each one's `previous` goes on to the next,
  then to the kit's profiler, then to Direct3D.
- **Calls from every thread run the hook.** A hook that keeps state must allow for calls from more than one thread.
- **A method no mod hooks costs nothing.** Its entry in the front vtable is the layer below's.

## Between the world and the interface (`CDx::CompositeSceneToBackBuffer`)

`Frame_Render` (0x10011A00) draws the world into the game's own scene texture and runs the post effects on it. It then
calls `CDx::CompositeSceneToBackBuffer` (0x1000C0B0) to copy it to the bound target, before the menus, the cursor and
the text are drawn. Its source (`tree_src/CDx.cpp`) shows what its first argument holds:

- **outside stereo mode,** the texture at `a1 + 4` is drawn as a screen quad;
- **in stereo mode,** the same value goes to the device's vtable +244 (slot 61, `SetTexture`).

So a mod that hooks it sees the finished world picture before it calls `previous`, with nothing of the interface in
it. It can draw into that picture with the Direct3D 8 device (`CDx` +0x0C).

`examples/scene_tint.cpp` does that: one full-screen quad into the texture's level 0, which multiplies the world by a
warm colour. At run time it checks that the value is a texture (`GetType() == D3DRTYPE_TEXTURE`), and it skips stereo
mode using the game's own test. It then puts back the render target, the depth surface and the viewport. Setting a
render target resets the viewport in Direct3D 8, and the game set its own viewport just before the call.

## Shader passes (`xikit_render.h`)

With d3d8on11 as the game's d3d8.dll, a mod can run its own HLSL pixel shader over a texture into a surface.
`xikit_render_load(&r)` finds d3d8on11's exports (`D8ON11_PassShader`, `D8ON11_Pass`, `D8ON11_PassDepth`). Any other
d3d8.dll has none, and it returns 0.

The header states the shader's entry and bindings:

- the entry is `float4 ps(float4 pos : SV_Position, float2 uv : TEXCOORD0)`;
- t0 is the source, as a copy, so the source may also be the destination;
- s0 is LINEAR / CLAMP;
- b0 holds 64 float4 constants;
- with `PassDepth`, t1 is the depth.

Write for ps_4_0: Direct3D 11 compiles ps_4_0 and Direct3D 12 compiles ps_5_0. A pass runs in order with the mod's
other device calls.

- `examples/scene_shader.cpp`: a grade and a vignette over the world picture at `CDx::CompositeSceneToBackBuffer`,
  with two settings.
- `examples/depth_view.cpp`: needs `depth_reads=1` in d3d8on11.ini, which is off by default; with it, every depth
  surface is made readable. The mod records the depth surface the game binds together with the world's target (the
  scene texture's level 0), using a device hook on SetRenderTarget, and shows it in the top-left quarter. In the
  owner's game (build 6AE818B4) that was one depth surface for the whole run, D24S8, the size of the scene.

## Settings (version 4)

A mod declares its integer settings in `xikit_mod_init`:

```cpp
int lvl = host->declare_int("level", 3, 0, 9, "how strong");
```

- **Where the values live:** `xikit_mods.ini` next to xikit.dll, in a section named after the mod's file without
  `.dll` (`[my_mod]`). A key the file lacks is written with its default.
- **The list:** `xikit_settings.txt` has every declared setting, with its value, default, range and help.
- **Changes while the game runs:** the kit reads the file again when it changes (it checks every 30 frames). It then
  calls the mod's `xikit_mod_settings()` export, if the mod has one, on the render thread. The mod reads the new value
  with `setting_int`.
- **Writing a value:** `set_int` writes one, and refuses a value out of range. It is what an in-game command would
  call.

## Reloading (`mod_reload=1`)

With `mod_reload=1` in `xikit.ini` (read at the start), the kit loads each mod from a copy in `xikit_mods_loaded\`.
The build can then write `my_mod.dll` while the game runs.

- **When:** within 60 frames of the build. The kit looks every 30 frames, and loads a changed file only once it is
  unchanged at the next look. Creating `xikit_reload_now.txt` reloads every mod.
- **What happens:** the old build's `xikit_mod_unload` runs and all its function and device hooks are taken off. Then
  the new build's `xikit_mod_init` runs and hooks again. If the new build cannot be loaded, the old one stays.
- **The new build starts with fresh statics.** Nothing carries over except what the mod keeps outside itself.
- **Old builds stay loaded but are never called again.** A thread may still be returning through one. Each reload
  costs one copy of the DLL in memory.
- **Trampolines are built once,** from the untouched entry, so a reloaded hook's `previous` is the same code.

## A mod that faults

**Callbacks.** Each of a mod's callbacks (`xikit_mod_init`, `xikit_mod_frame`, `xikit_mod_settings`,
`xikit_mod_unload`) runs under a guard. A fault (an access violation, an illegal instruction, a division by zero and
their kind) whose address is inside the mod's own DLL, during that callback, does not reach the game: the kit unwinds
back to itself, turns the mod off (its function and device hooks taken off as a reload takes them off, no more
callbacks), and says so in xikit.log: `mod NAME turned off: exception ... in its frame callback ...`. The game and the
other mods go on. The mod starts again at the next game start, or at once when `mod_reload=1` sees a rebuilt file. A
mod's own `__try` around code in its callbacks does not see faults inside its DLL (the kit's guard is first); a mod
built with MinGW has no `__try`.

**Hooks the game calls** (`guard_hooks=1` in xikit.ini, the default). The entry, and each link of a hook chain, goes
to a small guard stub of the kit's, which notes where the game's call came in (its stack pointer, return address and
registers) and jumps on to the mod's replacement; the return address is not touched, so a hook that checks its caller
sees the game's call site. A fault inside the mod's DLL during such a call sends the thread back to that entry, with
the registers and stack the game's call had, and on to what the hook would have called next (the next mod's hook, or
the game's code): the game's call is done as if the hook were not there. The mod's hooks are all bypassed from then on
and the mod is turned off at the next frame (`turned off ... in its hook of X, called by the game`). Not undone: what
the hook had written before it faulted, or a lock it held. Not caught: a fault in game code a hook called (the crash
report names the hook), C++ exceptions (code 0xE06D7363, which the game throws on purpose), a stack overflow.

**Crash report.** An unhandled exception writes `crash\xikit_crash_<time>.txt` (the exception and its place in the
game; the registers; bytes at EIP and at the registers; the mod hooks live on the faulting thread; the mod callback
running; return addresses on the stack; the mods) and a minidump beside it (`crash_dump=1` small, `2` with data
sections, `0` none; `crash_report=0` turns both off), then the filter that was there before runs as it would have. A
mod may add lines through an optional export `xikit_mod_crash_note(char *buf, int len)`. The next start logs the
report's path; `xikit_last_crash()` (an export of xikit.dll) gives it to mods.

**Safe mode.** `safe_mode=1` in xikit.ini, a file `xikit_safe_mode.txt` (until deleted) or `xikit_safe_mode_once.txt`
(one start) next to xikit.dll: no mod is loaded.

**Each mod's cost.** `int xikit_mod_costs(XikitModCost *out, int max)` (an export of xikit.dll; `XikitModCost` is
`{ char name[64]; float avg_us, peak_us; int off; }`) gives each mod's frame callback time in microseconds, the
average and peak of the last 60 frames, and whether the mod is off; it returns how many it wrote. Time inside a mod's
hooks is not measured. xikit.log has it too, with each report.

## Testing a mod outside the game (`test/mod_host.c`)

`test/mod_host.exe MOD.dll [FRAMES]` runs the kit and one mod against a copy of your own `FFXiMain.dll` and a real
Direct3D 8 device, on Windows or under Wine, without starting the game (`test/build_host.sh` builds it; with Visual
Studio, `cl /O2 mod_host.c user32.lib`). Put in one folder: `mod_host.exe`, `FFXiMain.dll` (copied from your game; it
is mapped, never run), `xikit.dll` with its `xikit_manifest*.txt`, and your mod. It writes `xikit.ini` with your mod
alone and `swap=0`, loads the kit, presents the frames (your `xikit_mod_frame` runs in each), calls your mod's
optional export

```cpp
extern "C" __declspec(dllexport) int xikit_mod_selftest(void *device);   // 0: passed
```

and prints the kit's log, with a line for each hook that was refused. The game's code does not run, so a hooked
function is reached only when your self test calls it; what the host shows is that the mod loads, declares its
settings, hooks what it asks for, draws, and passes its own checks. It knows builds 6A995428 and 6AE818B4.

## Limits

- **Only manifest functions can be hooked:** the functions the kit has verified are safe to patch at the entry. The
  network, encryption and packet code is not among them. Other game code can be called (`orig::`, `xigame::`) but
  not replaced.
- **No reconstruction:** with `swap=1` the kit finds no `gfx_recon_ingame.dll` and does nothing at all, mods
  included. Keep `swap=0`.
- **No forks.** `XI_FORK` and `fork.py gate` need the reconstruction DLL, so neither works in this kit. `fork.py new`
  and `fork.py diff` still copy a function's source and compare an edit against it.
- **How much a declaration is worth depends on the gate.** Flag 4 marks incomplete gate coverage, which means less
  evidence behind the declaration: 4,055 functions in the manifest of 6A995428, 3,926 in that of 6AC37846 and 4,018
  in that of 6AE818B4.
- **Register inputs (flag 8).** Flag 8 marks a function whose game code reads a register its declaration does not
  carry. `hook` refuses these, because the replacement could neither see the register nor pass it on.
  `hook_keeping_registers` accepts them. 321 functions in the manifest of 6A995428 have the flag (`xihook::` shows
  each function's flags).
- **A mod's faults are caught only inside its own DLL** (below, "A mod that faults"). A fault in game code the mod
  called, a C++ exception and a stack overflow are still a crash of the game; the crash report names the mod.
- **What is tested.** The public kit was tested under Wine (the analysis repository's `kit/xikit/test/test_public.py`)
  on builds 6A995428 and 6AE818B4. A mod built with this SDK was loaded, and the test checked:
  - its function hook, with a trampoline to the game's own code as `previous`;
  - its device hook, passing on to the device;
  - a setting, read and then read again after a change;
  - that nothing else in the game is patched.

  The examples and the template compile against these headers; their drawing has not been run in this
  configuration.
