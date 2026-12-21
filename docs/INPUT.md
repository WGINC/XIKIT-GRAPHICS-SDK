> Paths in this document are the development repository's: tree/src/ is sdk/tree_src/ here, kit/xikit/ and kit/d3d8on11/ are src/xikit/ and src/d3d8on11/, sdk/examples/ is sdk/examples/; docs/HISTORY.md and kit/sessions/ are not published.

# FFXI's input: keyboard, mouse, pad, chat line, macros

How FFXiMain.dll takes input, read from its code. Addresses are the analysed build's (6A995428); the kit translates
functions to the build in use (6AE818B4) through its manifest; data addresses (tables, globals) are given as read in
6A995428 and must be translated the same way before a mod uses them. Sources: the tree's C (`tree/src/...`, generated
from the game's code and gated against it) and, where the tree has no source, the disassembly of the unpacked
6A995428 DLL (WGINC/ffxi-game-builds; capstone, through `get_memory_mapped_image()`). Each section says which.
**Not known** marks what has not been read; nothing here is inferred from behaviour or from other projects.

Why this document exists (24 Nov run): chat commands never reached any mod, the hotbar's number keys could not be kept
from the game, and the Ctrl macro palette behaved as the owner did not expect. Each of those follows from the parts
below (section 9).

## 1. The parts, in the order a frame runs them

| Part | Where | What it does | Source |
|---|---|---|---|
| Input state object | `g_pAppInputState` (0x10455C20), made by `Input_InitState` (0x10005660) | holds the DirectInput devices and every per-frame buffer below | tree/src/InputDevices.cpp, AppMainLoop.cpp:65 |
| The poll | 0x10005A40 (no name yet; called from FrameRender.cpp:562 every frame, before `Input_DispatchButtons`) | reads the keyboard, the mouse and the pad; fills the key table | disassembly |
| The key table | 0x104E1C40: one byte per DirectInput key code (DIK), byte +0x100 "something changed" | the only keyboard state the rest of the game reads | disassembly (section 3) |
| The action query | 0x10123A70 (tree: `NetCellFont_TestCommand36CF60`) | "is action N's key pressed/held/released?", through the key bindings table | disassembly (section 4) |
| The window procedure | 0x100016C0 | typed characters (WM_CHAR) to the chat line; IME; the mouse in a window | disassembly (section 6) |
| The chat line and `Command_RunLine` | `Input_HandleChar` (0x10007860), `Command_RunLine` (0x10080DC0) | Enter runs the line | tree/src/InputDevices.cpp:217-387 |
| The macro palettes | `TextInputFiles_UpdateMenuState` (0x101A2E80) | Ctrl/Alt palettes and their 20 macros | tree/src/TextInputFiles.cpp:5514 (section 5) |

## 2. DirectInput: the devices

`g_pAppInputState` holds (Input_InitState, the Install functions; tree/src/InputDevices.cpp):

| Offset | What |
|---|---|
| +0x84 | the IDirectInput8 interface |
| +0x88 | the keyboard device (`DirectInput_InstallKeyboard`, 0x10007E20) |
| +0x8C | the mouse device (`DirectInput_InstallMouse`, 0x10007EF0) |
| +0x90 | the joystick device (`DirectInput_InstallJoystick`, 0x100083D0); XInput beside it (`XInput_ProbeDll`, `XInput_LoadFunctions`: XInputGetState, XInputSetState, XInputEnable) |
| +0x98 | 256 bytes: the keyboard's state this frame (GetDeviceState) |
| +0x198 | 256 bytes: the same, remapped for the keyboard layout (see 3) |
| +0x298 | 256 bytes: Windows' `GetKeyboardState` (the import at 0x10329388) |
| +0x398 | 256 dwords: each key's auto-repeat counter |
| +0x79C | 16 buffered keyboard events (DIDEVICEOBJECTDATA, 20 bytes each); +0x8DC their count |
| +0x8F0 | 16 buffered mouse events; +0xA30 their count |
| +0x94 | the auto-repeat threshold: 16 (Input_InitState) |
| +0xA34..+0xA40 | the last absolute mouse state |
| +0xDA8 | the keyboard layout kind, from the IME's name (`InputDevices_JmpGetKeyboardLayout`, 0x10008020: the Japanese IMEs by name, else 0xE) |

The keyboard (InstallKeyboard): `CreateDevice(GUID_SysKeyboard)`, buffer size 0x140 (320 events),
`SetDataFormat(c_dfDIKeyboard)`, `SetCooperativeLevel(window, 0x16)` in full screen and `0x06` in a window:
non-exclusive and foreground always, `DISCL_NOWINKEY` in full screen only. **Non-exclusive: other programs and other
hooks still see every key; the game reads the keyboard's state, it does not take keys away from anyone.**

The mouse (InstallMouse): in a window (`g_windowMode` != 0) or with the hardware mouse option, no DirectInput mouse
(`g_mouseAcquired` = 0, the byte at 0x1034F92C); otherwise `GUID_SysMouse`, `c_dfDIMouse`, relative axes, buffer 320,
cooperative level 6 (non-exclusive, foreground). `Input_SetActive` (0x100087D0) acquires or unacquires on WM_ACTIVATE.

Lost devices: the poll and `DirectInput_PollMouse` (0x100089D0) treat DIERR_INPUTLOST/NOTACQUIRED/OTHERAPPHASPRIO as
"reinstall once (flag 0x10456548 / 0x10456549), else re-acquire", and zero that frame's buffers.

## 3. The poll (0x10005A40) and the key table (0x104E1C40)

Read from the disassembly, in order:

1. The frame's step: `Camera_GetFrameScale` (0x10014CF0, the camera's +0x28), rounded to a whole number of ticks. It is
   the getter speedfix's frame_step forks: under frame_step the auto-repeat below advances by the fork's answer.
2. `GetDeviceState(256, +0x98)` then `GetDeviceData(+0x79C, count +0x8DC = 16)`.
3. For keyboard layouts 2 and 3 (`[0x10456A28]+8`), each key code is remapped through `InputDevices_FindMapValue`
   (tables 0x1034F9D4, 0x1034F9B4) into +0x198; otherwise +0x198 is +0x98.
4. Every key code 0..255: "down" = the remapped state's high bit **or** a buffered press this frame. Then:
   - **down, was not held**: bits 0x04 (held, and +0x100 = 1), 0x02 (pressed), 0x01 (trigger); counter = 0; two
     objects are told (`[0x10662770]` and `[0x10662774]`, slot +0x4C (0, key, 0, 0)): the keyboard configuration's two
     key-binding sets (made by `TextInputFiles_CreateConfigObjects` 0x101A8D60 with 0x1019D150 and 0x1019CE00, vtables
     0x10337090 and 0x10337028); slot +0x4C is 0x1019C800, which stores the key at +0x28 while the object's +8 is set
     (the "press a key to bind it" screen), else 0. While one is set, the movement mask (4) answers nothing;
   - **down, held**: bits 0x01, 0x02, 0x08 cleared; counter += the step; past +0x94 (16): bit 0x01 again (a repeat)
     and counter = 16 - 2.0;
   - **up**: the byte cleared; bit 0x08 (released) if it was held.
5. Enter (0x1C), keypad Enter (0x9C) and Esc (0x01) pressed: `TextInputFiles_HandleKeyDownWithIme(0x0D or 0x1B)`
   (the chat line's editing); on a yes, their edges are cleared.
6. `GetKeyboardState(+0x298)`; for NumLock, LAlt, RAlt, LShift, RShift, LCtrl, RCtrl (VK 0x90, 0xA4, 0xA5, 0xA0,
   0xA1, 0xA2, 0xA3) **bit 0 (Windows' toggle bit, not the down bit)** sets bit 0x10 on DIK 0x45, 0x38, 0xB8, 0x2A,
   0x36, 0x1D, 0x9D. Only NumLock's 0x10 is read anywhere (the plain key query, 4 below: the keypad with NumLock).
7. The mouse (when `g_mouseAcquired`): GetDeviceState, the change since the last state to `Cursor_HandleMouseMove`;
   then `DirectInput_PollMouse` (buffered buttons, dispatched by `Input_DispatchButtons` 0x100088F0 to the cursor's
   modes: buttons 0xC/0xD swapped by the "swap buttons" byte 0x10455C3A, 0xE the third).
8. The pad: the joystick (`Poll`, then `GetDeviceState(0x110, +0xA44)`: DIJOYSTATE2, the DirectInput SDK's layout:
   axes +0xA44..+0xA58, sliders +0xA5C/+0xA60, the POV +0xA64, buttons from +0xA74) or XInput
   (`InputDevices_CallPtr10456550IfEnabled` = XInputGetState, ...58 = XInputEnable), each mapped through the option
   bytes 0x10455C34..0x10455C3E (`Input_MapAxisLow/High` for the dead zones) into the virtual pad (3b).
   **The buttons** (0x1000624C..): for each of the 32 buttons pressed (rgbButtons[i] & 0x80), the 64-bit mask of
   table 0x10455C48 + 8*i is ORed into the pad's +0x220. If a pressed button's mask is exactly 0x4_00000000 (bit 34),
   every button uses the second table, 0x10456048, instead: a layer button. Both tables are uninitialised data,
   filled at start by 0x10005130 and 0x10005320 from the registry values **`padsin000`** and **`padexsin000`**
   (0x10002840; the value names at 0x1034F424 and 0x1034F3D0; beside them `padmode000` and `padguid000`). Each value is
   a list of button numbers separated by spaces or commas; the n-th number is the button for pad bit
   ORDER[n] = 8, 9, 14, 13, 10, 3, 1, 0, 2, 16, 25, 26, 15, 23, 24, 22, 21, 19, 20, 18, 17, 6, 7, 5, 4, 12, 31, 32, 33, 34,
   35, 36 (the table at 0x1034F930), a negative number giving the mask -1 << ... (0x10005209: the bits from it up).
   **The axes and the POV** (0x1000641B..0x10006630): the eight axes and sliders and the POV read, the option bytes
   0x10455C35 (POV), 0x10455C36 (sliders), 0x10455C3B, 0x10455C3C, 0x10455C3E (a word) deciding which; the result into
   the stick bytes +0x250..+0x253 and bits of +0x220. Read line by line in 3c. What each pad bit does in play is
   the action that answers to it (docs/INPUT_ACTIONS.md, its "Pad / mouse" column, from each handler's code); the
   names the game's pad configuration screen shows for them are its data files, not in FFXiMain.dll.
9. The keyboard's movement and camera keys: the second table (4, 0x10123700) ORs their bits into the virtual pad's
   +0x220 and sets its stick bytes (+0x250..+0x253: 0x00 or 0xFF, 0x80 centred) for the four held directions.

### 3b. The virtual pad (`[0x104E1D44]`)

The game drives play from a pad state, as on the PS2: every frame the poll clears it, the joystick or XInput fills it,
and the keyboard's movement keys are added to it as buttons and stick deflections. Fields (every reader and writer
found by scanning the game's code for loads of 0x104E1D44 and these offsets):

| Offset | What | Read by |
|---|---|---|
| +0x220 (64 bits) | buttons held | kind 4 of the handlers below |
| +0x228 (64 bits), +0x22C | pressed this frame | kind 1; kinds 2 and 3 set +0x228 to +0x228 AND the button's bit and +0x22C to 0 |
| +0x230 (64 bits) | released this frame | kind 5 |
| +0x238 (64 bits), +0x23C | trigger (press and repeat) | kind 0 |
| +0x248 | the buttons' auto-repeat timer (3c) | the poll |
| +0x250, +0x251, +0x252, +0x253 | the two sticks' axes, 0x80 centred | 0x10120C70, 0x10120CA0, 0x10120C10, `Cell_GetByte253Scaled`, `StAvatar_UpdateInput` |

The readers are the action handlers of the bindings table (4: 0x1036DB18), one per action: each answers the action's
kind from one bit of these words (e.g. 0x10121000: bit 0x2; its jump table 0x101210D4: kind 0 +0x238, 1 +0x228,
2 and 3 as above, 4 +0x220, 5 +0x230). So an action is "its keys (the key table) or its pad button (the handler)".

The key table's bits (the methods at 0x10123F40-0x10124130, each a one-line read or write of `[0x104E1C40 + key]`):

| Bit | Meaning | Read by |
|---|---|---|
| 0x01 | trigger: the press, and each auto-repeat | 0x101240D0 (test), 0x101240F0 (test and clear) |
| 0x02 | pressed this frame | 0x10124070 (test), 0x10124090 (test and clear) |
| 0x04 | held | 0x10124130 (test; the tree calls it `Cursor_GetFlagBit2`) |
| 0x08 | released this frame | 0x101240B0 |
| 0x10 | the modifier's toggle (6 above) | 0x10124110 |

Only 66 places read the table directly; everything else goes through the queries below.


### 3c. The pad poll, line by line (0x10005A40, 0x1000624C..0x10007787; disassembly)

1. **Buttons.** For each of the 32 DirectInput buttons pressed (`rgbButtons` at +0xA74 of the device's state, bit
   0x80): its 64-bit mask from the table 0x10455C48 (8 bytes a button), or from the layer table 0x10456048 when a
   pressed button's mask is bit 34 (the layer button). The mask is ORed into the held word +0x220. A mask that is
   one of these single bits also drives an axis at full deflection (-127 or +127): bits 4 and 5 (0x10, 0x20) the
   d-pad pair's x (+, -), bits 6 and 7 its y (-, +); bits 17-20 the second stick (x +, x -, y -, y +), bits 21-24
   the first stick (x +, x -, y -, y +).
2. **Axes.** For each entry of the axis table 0x10456448 (8 bytes an entry, to 0x104564A8; uninitialised data,
   filled from the pad configuration), a source -10..10: 1..6 the six axes of DirectInput's DIJOYSTATE (lX, lY, lZ,
   lRx, lRy, lRz: +0xA44..+0xA58, the layout of dinput.h), 7 and 8 the two sliders (+0xA5C, +0xA60) when the byte
   0x10455C36 is set, 9 and 10 the POV (+0xA64) through `Input_MapAxisLow` / `Input_MapAxisHigh` when 0x10455C35 is
   set (a POV angle in 1/100 degree, -1 centred: Low gives +127 for 22.5..157.5, -127 for 202.5..337.5, else 0;
   High gives -127 below 67.5 or above 292.5, +127 for 112.5..247.5, else 0; both 0 when centred or the byte is
   off); a negative source is the same axis negated; 0 none.
   The option byte 0x10455C3B clears the d-pad pair and 0x10455C3C the second stick before the next step.
3. **Stick modes.** If pad bit 25 is held, or the mode word 0x10455C3E is 1, the first stick's values move to the
   d-pad pair (the stick reads 0); if bit 26 is held, or the mode is 2, they move to the second stick. Pad bit 31
   pressed steps the mode 0 -> 1 -> 2 -> 0, skipping mode 1 unless 0x10455C3B is set and mode 2 unless 0x10455C3C is.
4. **Dead zone and shape.** Every value under 42 in magnitude becomes 0. For the first stick, when x^2 + y^2 is over
   9677 (98.4^2), both are multiplied by r^2 / (the larger of x^2, y^2) (a circle pushed out toward the square's
   corners), then each is clamped to +-127 (`v / |v| * 127`).
5. **Stick bytes.** +0x252 = first stick x + 0x80, +0x253 = its y + 0x80, +0x250 = second stick x + 0x80, +0x251 =
   its y + 0x80.
6. **The d-pad pair as buttons.** Its x over 63 sets bit 4 (0x10) held, and pressed and trigger when it was not
   held; under -63 bit 5; its y the same for bits 7 and 6.
7. **Auto-repeat** (+0x248): while some button is held and none released, the timer adds the frame step
   (`Camera_GetFrameScale`); the first frame only arms it (device +0xDAC); once it reaches the device's +0x94 the
   trigger word gets every held button (a repeat) and the timer goes back to that value minus 2.0 (0x10329990), so
   repeats come every 2.0 frame steps; a release resets it to 0.

The range the device's axes are set to: no `DIPROP_RANGE` call was found in the input unit; the code's own
thresholds are 42 (dead zone) and 127 (clamp).

**The mouse** as actions: actions 139, 140 and 150 are the left, right and middle buttons (their handlers read the
cursor object `[0x104E1D4C]` +0x58 held, +0x5C trigger, +0x60 pressed, +0x64 released, bits 0, 1, 2; the window
procedure sets those bits on WM_LBUTTONDOWN, WM_RBUTTONDOWN and WM_MBUTTONDOWN (message - 0x200 = 1, 4, 7) through
`Cursor_EnterMode1/2/4`, and clears the held bit on the button's up message).

### 3e. The right button and the wheel: where the game takes them (read 18 Dec, disassembly of 6A995428; Prishe TODO 4.43)

Two paths, chosen by `g_mouseAcquired` (the byte at 0x1034F92C, section 2), meet in three functions.
- **No DirectInput mouse** (a window, or the hardware-mouse option): the window procedure 0x100016C0 takes messages
  0x200..0x20A only while the byte is 0 (0x1000185B..0x10001862). It dispatches through the jump table at 0x10001B20,
  read from the file:
  - WM_RBUTTONDOWN goes to 0x10001ABB, which calls `Cursor_EnterMode2` (0x10124A00; ECX = the cursor
    `[0x104E1D4C]`).
  - WM_RBUTTONUP goes to 0x10001ACE, which calls `Cursor_ToggleFlag2` (0x10124AB0). The middle button goes to
    0x10001AE1/0x10001AF4, and double clicks to 0x10001AFF.
  - WM_MOUSEWHEEL goes to 0x1000187E. When 0x1025E050 returns true (`[0x1066276C]` set and its +0x44 == 2), the high
    word of wParam goes to 0x10001D90. Otherwise the message takes the WM_MOUSEMOVE case (0x1000189B, not read further).
  - 0x10001D90 asks 0x1015EDB0 (thiscall on 0x10621838). When that is true, the delta ÷ 120 (multiply by 0x88888889,
    shift right 6) goes to `CTkMouse_OnMouseMove` (0x10124640, pops 8) as its wheel. Otherwise it goes to 0x1025E210.
- **DirectInput mouse** (the byte is not 0): the window procedure leaves those messages alone.
  - The poll (0x10005A40) gives the change of lZ (state +0xA3C), ÷ 60 (shift right 5), to 0x101245D0 (thiscall on
    the cursor, pops 12). That passes it to 0x1025E210 at 0x10124608.
  - `Input_DispatchButtons` (0x100088F0) calls the same `Cursor_EnterMode2` (at 0x10008959) and `Cursor_ToggleFlag2`
    (at 0x100089A9).
- **The wheel's accumulator `[0x1067A298]`:**
  - 0x1025E210 (cdecl, pops 0: purges.json) adds twice its argument. Its only direct callers are 0x10001DEC and
    0x10124608, so the kit's name for it, `FontGlyphCache_AddToCounter`, does not fit what it does.
  - 0x1025E200 reads it, for the camera at 0x1001F8C3 and 0x1001F90B. 0x1025E230 clears it. 0x1025E240 has no caller
    (LAGBGONE.md).
- **For a mod that keeps them from the game** (over its own windows): with no DirectInput mouse, not passing
  WM_RBUTTON*/WM_MOUSEWHEEL to the game's window procedure is enough. With the DirectInput mouse, the messages do not
  matter. The points both paths share are `Cursor_EnterMode2`/`Cursor_ToggleFlag2` (pop 0; hook slots in
  xikit_game.hpp) and 0x1025E210 (pop 0). What else reads the right button's bits (section 3c, actions 140) is the
  cursor's +0x58..+0x64, set through those functions.

### 3d. The XInput call (read 6 Dec, disassembly of 6A995428 and 6AE818B4)

- **The wrapper.** `InputDevices_CallPtr10456550IfEnabled` (0x10008EA0, the same address in both builds; in the kit's
  manifest) is stdcall (user, state), `ret 8` (purges.json: 8). It does the following:
  - returns 1 unless both the enable word 0x1045654C (6AE818B4 0x104576FC) and the pointer 0x10456550
    (6AE818B4 0x10457700) are set;
  - otherwise calls the pointer with (user, state) as **cdecl** (`add esp, 8` after `call eax`, 0x10008EBE) and
    returns its result.
- **The pointer** is the game's own `xinputdll.dll` export `XInputGetState_` (section 2).
- **Its one caller** is the poll, at 0x10006CF7, with `[ebx+0xC9C]` as the user and a 16-byte local state zeroed
  first (0x10006CD7..0x10006CF3). After a 0 return, the poll reads the state as the Windows SDK's XInput.h
  `XINPUT_STATE` lays it out:
  - the buttons word at +4 (`and edx, 0xFFFF` on [esp+0x58], 0x10006D35);
  - the left trigger byte at +6 ([esp+0x5A]);
  - the right trigger byte at +7 ([esp+0x5B]).
- **How the buttons are matched.** The poll compares them with the record table 0x10329810 (16-byte records from
  0x1032981C):
  - a record's mask 0x10000 is the left trigger, 0x20000 the right;
  - any other mask is a buttons bit.
- **What a mod can do.** A mod that hooks the wrapper sees the state before the game and may change it (the hotbar's
  controller does: sdk/examples/hotbar.cpp, my_Pad).

## 4. Keys to actions: the bindings

**The plain key query**, 0x10123380 (key, kind); kind 0 trigger, 1 pressed, 2 take trigger, 3 take pressed, 4 held,
5 released (its jump table at 0x10123434). With the chat line in mode 4 or 5 (`TextInputFiles_IsModeFourOrFive`) and
NumLock on, the keypad keys (0x47-0x52) are answered by another table. 0x10123160 is the same behind "Ctrl held"
(LCtrl or RCtrl), 0x10123220 behind "Alt held"; 0x10123120 is "Alt, else Ctrl".

**The action query**, 0x10123A70 (unused, action, kind, binding): 188 table entries (0..0xBB; the query does not bound the action: the size is the
binding table's, which at 3 words per action ends where the handler table starts, 0x1036D6B0 + 6*188 = 0x1036DB18; no
call in the game's code pushes an action above 0xBA; entry 187 (0xBB) has no contexts, no keys and a handler word,
0x00040011, that is not code: the last action in use is 186). Per action:
- a word of contexts at 0x1036CF60 + 2*action, ANDed with the context mask at 0x1036E3A0 (0xFFFF in the file); flags
  0x41 in it mean "not while the chat line is in mode 4 or 5";
- an optional handler pair at 0x1036DB18 + 8*action (pad or mouse equivalents: called first, a yes counts);
- **three key bindings** at 0x1036D6B0 + 2*(3*action + i): low byte the DIK key, high byte its conditions:
  0x01 Shift held, 0x02 Ctrl held, 0x04 Alt held, 0x08 Ctrl and Alt held, 0x10 Ctrl or Alt held and the byte
  0x1036CF5C set, 0x20 Shift not held, 0x40 not while typing (mode 4/5), 0x80 neither Ctrl nor Alt held. "Typing" is
  the text input's mode word ([0x10662D40]+0xF108) being 4 or 5 (`TextInputFiles_IsModeFourOrFive` 0x101B5C90).
  The mode word's values (25 Nov, tree/src/TextInputFiles.cpp:10616-10856): 1 when `FsTextInput_init` could not
  load the word-completion data (then `TextInputFiles_BeginInput` and `FsTextInput_copyDecidedString` refuse);
  2 after a good init, and from `TextInputFiles_BeginInput` with its first argument 2 (the line cleared, cursor
  reset); 3 from argument 3, and from `TextInputFiles_EndMode4Or5` when the mode was 4; 4 from argument 4 unless
  `TargetMenu_GetByteAE(menuMng, 2)` is set (also sets byte +0x10D of `[0x1066268C]`); 5 from argument 5 (the line
  cleared, the 0x58 slot called, +0x8C80 set). `TextInputFiles_BeginInput` is called only by
  `TextInputFiles_BeginInputWithIme` (0x101B4360), slot +0x28 of the object's own vtable 0x10337A98 (its
  constructor 0x101B8E70, from `App_InitScene`, replaces the base vtable 0x10337A40, where it is slot +0x80). Every
  call through that slot (a scan of the game's functions for 8-argument calls through +0x28): mode 3 from the
  constructor (the start) and from the ByteTable panels' close (0x1019D090, 0x1019D450); mode 2 from their open
  (0x1019CFF0, 0x1019D3B0) and from 0x1023FE20 and 0x102450C0; **mode 4, typing**, from the text input's own key
  handling: `TextInputFiles_HandleKeyDownWithIme` (twice), `TextInputFiles_OnChar`, 0x101B13F0, 0x101B20E0,
  0x101B5760 (twice), each with (4, 0, 5, 0x78, 0, 0, 0, 0xA); mode 5 from 0x101C69C0 (called by 0x101C6870, a method of the
  object at `[0x10662DA0]`: below, "Chat mode 5", 26 Nov). So 3 is the line at rest, 2 the line held while a config panel takes the
  keys, 4 the player typing. `TextInputFiles_EndMode4Or5` returns 4 to 3. Mode 1 is also set by 0x101B5300 (from
  0x101B0040).
  A binding of a modifier key itself (LCtrl, LShift, LAlt) with kind 4 is answered by "either side held".
- the byte 0x104E1C3C = 1 allows only kind 4 (held) for every action: set (`Cell_SetFlag104E1C3C` 0x10123EA0) by the
  menu and target code when one of their steps takes the input (`Target_CycleMenuStep`, `Target_RunActiveCommand`,
  `MenuMng_UpdateForSceneState`, 0x10138230, 0x1015E530, 0x1015E6E0), cleared once a frame by `Frame_Render`;
- the option byte 0x1036CF5C (the 0x10 condition) is 1 in the file and written only by 0x10123EF0 (read only by
  `Cell_GetByte1036CF5C`). It is cleared by 0x1019CFF0 and 0x1019D3B0 and set again by 0x1019D090 and 0x1019D450
  (25 Nov, disassembly): slots of the vtables 0x10337028 and 0x10337090 of the config panels
  `TextInputFiles_ByteTableDefaultCtor` and `TextInputFiles_ByteTableAltCtor` (both made by
  `TextInputFiles_CreateConfigObjects`). The clearing slot opens the panel (cursor, help, a 0x1D/0x1E state); the
  setting slot first stores the panel's 32 bytes as settings 0x6A..0x89 (`SetConfig`). So the 0x10 bindings work
  except while one of those panels is open. Which screen of the game the panels are: **not read**. What settings 0x6A..0x89 hold (read 26 Nov): see "The
  key-config settings" below.

**The analog query**, 0x10123970 (unused, action): a float. Per action, a pair of analog handlers at
0x1036D0D8 + 8*action (the table runs from the context table's end to the binding table's start: 187 entries).
With one handler its value; with two, the one of larger magnitude. The forms (each read; per action in
docs/INPUT_ACTIONS.md, "Analog"): a stick byte (0x10120C10 first stick x = (+0x252 - 0x80) / 128, 0x10120C40 its y
+0x253, 0x10120C70 and 0x10120CA0 the second stick +0x250, +0x251); 1.0 while a pad bit is held; +1 / -1 from two
pad bits (0x10120CD0: bit 6 / bit 7; 0x10120D20: bit 4 / bit 5); +1 / -1 from two actions held (0x101230B0: 164 /
165); and the keyboard's or mouse's axis n, 0x10122E30(n): with the cursor in its mode 4 or 5 (cursor +0x4D) the
mouse's movement (`Cursor_GetNormalizedDeltaY` and its siblings), otherwise the key table's value for axis n
(0x10124150), with actions 160 and 161 held giving -1 and +1 for axis 2. Actions 4, 5 are the first stick (movement)
and 6, 7 the second (camera), each with the keyboard/mouse axis as its second handler; 121-124 and 157, 158 the same
sticks in other contexts.

These tables are in `.data`: the game's key configuration rewrites them at run time; the values below are the file's
defaults (6A995428). **The full list of the actions** (contexts, default keys, handler, and every function that
asks for each, with the kind): docs/INPUT_ACTIONS.md, made by `pipeline/input_actions.py`.

| Actions | Default keys | Meaning, where known from the code that asks |
|---|---|---|
| 0-3 | Up, Down, Right, Left | pad bits 6, 7, 4, 5 (the d-pad: the poll's d-pad pair, 3c); as analog, 1.0 while held; asked held (kind 4) by 0x1013A5B0 and `MenuPanels_SetMode`, as trigger (kind 0) by 0x101E5280 |
| 14, 143, 145, 147 | Enter, keypad Enter | pad bit 0, the same action in four contexts (docs/INPUT_ACTIONS.md lists each one's askers) |
| 15, 144, 146, 148, 149 | Esc | pad bit 3; asked by `Acter_UpdateFrame`, `MenuMng_UpdateForSceneState`, `Target_CycleMenuStep`, `StAvatar_UpdateSteer` (held) and others (INPUT_ACTIONS) |
| 70-78, 82 | F1-F10 | targeting: `Target_RunActiveCommand` (0x101585F0) walks the table 0x10371EE0 ({context word, action, kind, command}, 16 bytes each, ended by action -1) with `TargetMenu_FindActiveCommand` and acts on the first action that fires: F1-F6 (70-75, kind 1) commands 6-11, F7 (76) 6, F8 (77) 28, F9 (78) 21, F10 (82) 18; the same table maps actions 176-179 (24-27), 145 (1), 39-42 (2, 2, 3, 4), 83, 84, 132, 151, 146 (13-17), 171, 172 (19, 20), 139 and 140 released (22, 23), 184 (28). What each command number does: below, "The targeting commands" (26 Nov) |
| 88-97 | 0-9 with Shift and the 0x10 condition | `TextInputFiles_HandleReadPosKeys` (0x101A3550): each sets `TextInputFiles_SetReadPos([self + 4], 0, 2, 4, ... 18)`; that position is the macro set (26 Nov): below, "The macro set position" |
| 98-107 | Alt+0..Alt+9 | the Alt macro palette's slots (5) |
| 108-117 | Ctrl+0..Ctrl+9 | the Ctrl macro palette's slots (5) |
| 118 | LCtrl, with Ctrl | "Ctrl held": opens the Ctrl palette (5) |
| 119 | LAlt, with Alt | "Alt held": opens the Alt palette (5) |
| 169, 170 | Q, E | an axis: 0x1025E1E0 returns E - Q (0x1025E170 and 0x1025E100: 1.0 while held, only when the option byte 0x1036CF5C is 1 and analog actions 6 and 7, the second stick, both read 0), used by the camera update 0x1001EE60 (`Camera_SetPosition`) and the player-control code 0x100A6240 |

A second, older table walked by 0x10123700 (from the poll; 16-byte records at 0x1036E0F0, 42 in the file: key,
condition 0 none / 1 Ctrl / 2 Alt / 4 Shift / 8 no Shift / 7 any, focus class 4 always / 6 no menu focused / 5 a menu
focused, then a 64-bit action mask) gives the movement and camera keys held this frame as a bit mask (W 0x800000,
S 0x1000000, A 0x400000, D 0x200000, I/J/K/L by Shift, ...); it also sets the camera bytes `[0x104E1D44]+0x250..+0x253`
for four of the bits. Which bit is which movement (25 Nov, 0x10123870..0x10123939): for a single-bit mask it writes
the stick bytes itself, bit 21 +0x252 = 0xFF, 22 +0x252 = 0, 23 +0x253 = 0, 24 +0x253 = 0xFF, and bits 17-20 the
second stick's +0x250 (0xFF, 0) and +0x251 (0, 0xFF) the same way: the directions the joystick poll gives the same
bits (3c, step 1). So W (0x800000, bit 23) puts the first stick's y at its minimum, S (bit 24) at its maximum, A
(bit 22) x at its minimum, D (bit 21) at its maximum; the first stick is analog actions 4 and 5 (4, the analog
query).

## 5. Macros and the palettes

`TextInputFiles_UpdateMenuState` (0x101A2E80; tree/src/TextInputFiles.cpp:5514) runs each frame:
- Action 137 or 138 pressed (no default keys; pad buttons through their handlers): open or close palette 1 or 2
  (`menu    mcr1pall`, `menu    mcr2pall`).
- **Action 118 (LCtrl) or 119 (LAlt) held**: the first frame stores `ntGameTimeGet()` in +0x10 and sets +0xD to 1
  (Ctrl) or 2 (Alt); **the palette opens only on a later frame whose game time differs** (+0xC = 1 or 2,
  `MenuMng_OpenByName_v2`). A short tap ends before that and no palette is shown. Released: +0xC, +0xD cleared and
  the palettes closed.
- While +0xC or +0xD is 1, `TextInputFiles_ApplyKeyAction` asks actions 108-117 (Ctrl+0..9, kind 1 pressed), and
  while 2, actions 98-107: a press runs `TextInputFiles_SetSlot(1 or 2, slot)` → `TextInputFiles_QueueEntry(slot)`
  with slots 0-9 for Ctrl and 10-19 for Alt (key 0 is slot 9). **A macro runs on the press whether or not the
  palette has opened yet.**
- `TextInputFiles_CanOpenMenuShortcut` (0x101A33E0) must say yes: scene state 0x60 (in the field), no blocking menu,
  no event, the player not in states 2 or 3, ...
- The queued macro's lines run one per step through `TextInputFiles_StepScript`, with `/wait`, calling
  `Command_RunLine` with mode 2 (docs/HOTBAR_CURSOR.md).

## 6. The window procedure (0x100016C0) and the chat line

Messages it handles (disassembly):

| Message | What it does |
|---|---|
| WM_ACTIVATE (6) | `Input_SetActive(6, ...)`: acquire or unacquire the keyboard and the pad |
| WM_KEYDOWN (0x100) | IME bookkeeping (VK_PROCESSKEY 0xE5); then, except Enter, Esc and VK_SEPARATOR, `TextInputFiles_HandleKeyDownWithIme(vk, lparam)`: the chat line's editing keys (cursor, delete, history) |
| WM_CHAR (0x102) | `Input_HandleChar`: a character into the chat line (+0x14 text, +0x114 caret, in the object `[0x10578490]`, only while both `[0x10578490]` and `[0x1062193C]` (a chat log window object, T12.md R20) are not 0 (0x1000787C..0x10007890); not a test of typing, which is section 4's mode word (18 Dec); **Enter: `Command_RunLine(text, 0)`**; Esc: the line cleared; Backspace with double-byte handling |
| WM_SYSKEYDOWN (0x105) | F10 to the text input (when 0x100164B0 says so) |
| 0x10D, 0x10F, 0x281-0x286 | IME composition and notifications to the text input |
| 0x200-0x20A (mouse) | only while `g_mouseAcquired` is 0 (a window, or the hardware mouse): client pixels to the interface's units, to `Cursor_HandleMouseMove`, and the buttons to the cursor's modes (docs/HOTBAR_CURSOR.md) |

So: **keys reach the game twice.** Their state comes from DirectInput (the poll), which drives every game action and
the macros; their characters come from WM_CHAR, which drives only the chat line. Holding Shift, Ctrl, Alt is read
from DirectInput too.

## 7. Command_RunLine (0x10080DC0) and other tools

`Command_RunLine(char *line, int mode)` (tree/src/TextCommand.cpp): the game's command line. Callers
(docs/HOTBAR_CURSOR.md): the chat line on Enter (mode 0), the macro runner (mode 2), `TextInputFiles_DefaultRunLine`
(mode 1), the game's own menus. What the mode changes, from its source:
- while a target or menu selection is active (target manager +0x59 or +0xC4): mode 1 refuses a command word without
  flag 2 (+0x16) with message 0xA4 in the chat log; mode 2 refuses it without a message; mode 0 is not restricted;
- mode 2 sets the byte 0x1047D497 (on only for mode 2; read only by `preprocessArg` 0x10076AB0, which copies it to
  0x1047D496 when a line's argument opens the sub-target window (`YkWindows_SetModeFwd` with the callback 0x10077A20,
  which, with 0x10077A00, is that byte's only reader)); modes 1 and 2 clear 0x1047D3FE;
- modes 3-7 turn the line into one of the game's sub-target tokens: `<st>`, `<stpc>`, `<stnpc>`, `<stpt>`, `<stal>`
  (the strings at 0x10357F88 down to 0x10357F68).
- **The commands** (25 Nov): it looks the line's first word up (`Arg_LookupWord`) in the word table 0x10355408
  (24-byte records: the word; +0x14 its command number; +0x16, +0x17 flags, +0x16 bit 0x2 the test above) and runs the
  command's handler from the table 0x10356E30 ({command, handler, a third word}, 12 bytes each). All 277 words and
  215 commands: docs/COMMANDS.md (made by `pipeline/commands.py`; handlers of the security set left out).

Its first instruction in the game is `sub esp, 0x404` (81 EC 04 04 00 00: 6 bytes; the kit's manifest has T=6, the
trampoline's length). **Windower's Hook.dll replaces that start with a jump into Hook.dll** (prishe_probe under
Windower, 24 Nov: "Command_RunLine 16AF0DC0 starts with a jump to 676D5B50 in Hook.dll"). What its handler does with a
line before calling the game's code: **not known** (Hook.dll is closed). What bytes it leaves after its jump (a 5-byte
jmp leaves the instruction's sixth byte, 00, or Windower may pad it): **not known**; the kit now logs them (section 9).

Ashita: not run with the kit yet beyond prishe_probe (P1); how it hooks input is in its closed core.

## 8. What a mod can use

- **To run a line**: `Command_RunLine(line, 0)` (as Enter does). Under Windower, call the entry (Windower's jump),
  so its own commands still work.
- **To read a key**: the key table at 0x104E1C40 (bits in 3) after the poll, or the action query for "what the
  player bound" (an action, not a key: the player's key configuration then applies).
- **To take a key from the game** (a hotbar key that must not also do its game action): the game never asks Windows
  for key messages, so swallowing WM_KEYDOWN changes nothing but the chat line. The places that work, from the code:
  (a) after the poll, clear the key's byte in the table (the game's actions and macros read only the table; the two
  listeners told inside the poll, 4 above, have already heard the press); (b) wrap the keyboard device's
  GetDeviceState/GetDeviceData (the device at `[g_pAppInputState]+0x88`, its slots +0x24 and +0x28) and remove the key
  before the poll sees it: then nothing in the game sees it. (b) is the complete one.
- **The macro palettes**: their opening is `TextInputFiles_UpdateMenuState`; their macros start at
  `TextInputFiles_QueueEntry` (slots 0-19).

## 9. What this explains in the 24 Nov run

- **No chat command worked** (status_text, hotbar, prishe, photo_mode, xitest U9: "Command_RunLine not hooked"): every
  start had Windower's jump at the entry. The kit's code for hooking in front of another tool's jump
  (`foreign_jmp`, kit/xikit/xikit.c) refuses (a) whenever the manifest has only fingerprints (gobbiefix's public
  manifests: the "+99 (a jmp: another tool's hook ...)" lines) and (b) when any byte after the 5-byte jump differs from
  the game's: with the test kit's byte manifest it refused at +0 with no other information. Which byte it was is not
  known (the live bytes were not logged). Fixed: section 10.
- **"The macro book shows after holding Ctrl, not on a tap"**: that is the game's own rule (5): the palette opens once
  Ctrl has been held into a later game-time tick; the macros run on Ctrl+digit either way. The hotbar's "hotbar mode"
  takes the Ctrl/Alt digits at `TextInputFiles_QueueEntry` (the macro runs bar 2 or 3 instead), but the palette window
  is the game's and still opened on a hold. The owner (25 Nov): in hotbar mode it stays hidden. Done (10).
- **Number keys** pressed for the hotbar also reach the game's own bindings (the table is read from DirectInput); the
  default binds nothing to plain 0-9 (88-97 need Shift), so with the default configuration nothing else happens.

## 10. Changes made from this document

- 19 Dec, keys taken from the game by the kit (kit/xikit/xikit.c `host_take_keys`, kit API 8; Prishe TODO 4.42): 8 (b)
  done once for every mod. Each mod's xiui::take_keys had given the device at [0x10455C20]+0x88 a method table of its
  own: with two mods taking keys, the later wrap's previous was the earlier one's wrapper, and when the earlier mod
  wrapped again its previous became the later one's wrapper (each calling the other without end). Now the kit wraps the
  device once (GetDeviceState +0x24, GetDeviceData +0x28 as before), keeps a mask per mod (the mod told apart by the
  module the call comes from, as host->log does) and takes the union; a mod's keys go back when it is reloaded or turned
  off; with no key taken the device's own table is put back; a table whose GetDeviceState is inside a loaded mod (an
  older SDK's own wrap) is not wrapped over (logged once). xiui::take_keys goes to the kit after xiui::keys_init(host)
  on a kit with API 8, and combines up to 4 users inside one mod (photo_mode's free camera, user 0, and xiimgui's text
  fields, user 3, are both in photo_mode.dll). On an older kit it wraps the device itself as before.
- 19 Dec, keys kept from the game while an ImGui text field has the keyboard (sdk/xiimgui/xiimgui_game.cpp, Prishe TODO
  4.41): ImGui's WantTextInput as of the frame's windows takes every key (take_keys, user 3); given back when the field
  lets go, when the windows are not drawn (hidden, the interface hidden) and at unload. Window messages alone (what
  xiimgui swallowed until now) do not keep a key from the game, which reads DirectInput (8 above).
  Tested offline (kit/xikit/test: chain, two mods' union, a reload giving keys back, a mod's own wrap not wrapped over;
  igmod, a text field taking every key and giving them back, on a stand-in device). Not run in the game.
- 18 Dec, xiui::chat_line_open (sdk/include/xikit_ui.hpp): now the game's own typing test, section 4's
  `TextInputFiles_IsModeFourOrFive` (0x101B5C90; thiscall, `ret 0` in data/purges.json; its callers load
  `ecx = [0x10662D40]` and test it for null first, e.g. 0x10123387): the mode word `+0xF108` is 4 or 5. The 14 Dec form,
  `[0x1062193C] != 0`, read section 6's condition of `Input_HandleChar` as "the line is open", but `[0x1062193C]` is
  one of the two chat log window objects (gearswap_research/T12.md R20, a5; created by 0x10165070, cleared by
  0x10166810, its methods called from about 30 functions), set while that window exists. So it was true all game long
  and photo_mode's free camera never took WASD (the owner, 18 Dec: "the camera freecam doesn't move with wasd").
  Section 6's "only while it is open" is corrected to "only while the two objects exist". Built; not run in the game.
- 14 Dec, xiui::take_keys (sdk/include/xikit_ui.hpp): 8 (b) built: the keyboard device at [0x10455C20]+0x88 gets its own
  copy of its method table with GetDeviceState (+0x24) and GetDeviceData (+0x28) wrapped, a taken key reading as up and
  its buffered events dropped; xiui::untake_keys puts the game's table back. photo_mode takes WASD, E/Q, Space, C and the
  arrows while its free camera flies (the owner: the keys reached the character, not the camera). xiui::chat_line_open
  is section 6's `[0x1062193C]` != 0. Not run in the game.
- 25 Nov, the hotbar (sdk/examples/hotbar.cpp): in hotbar mode the game's macro palettes are never shown. The only
  code that opens them is `TextInputFiles_UpdateMenuState` (5), through `MenuMng_OpenByName` (0x1015E350) with the
  requested names `menu    mcr1pall` and `menu    mcr2pall` (every reference to the two strings in the code: that
  function, `TextInputFiles_SetSlot`'s close, the name builder 0x10160760 that maps them to `mcr1long`/`mcr2long`, and
  a test at 0x101AE010 that allows its case while a palette, or no window, has the focus). The mod refuses those two
  opens (returning 0, what the function returns when it opens nothing) and closes any open palette when hotbar mode
  starts. `UpdateMenuState` sets its Ctrl/Alt state (+0xC, +0xD) whether or not the window opens, and the macro keys
  read that state, so they still reach `TextInputFiles_QueueEntry` and the hotbar. Tested offline (hbmod): the
  game's entry with the two names returns 0, counted by the mod.
- 25 Nov, the kit (kit/xikit/xikit.c `foreign_jmp`): another tool's jump at an entry is taken in its three forms
  (E9 rel32, FF 25 [abs], 68 imm32 C3); the entry's first whole instructions (the manifest's T=) are left out of the
  comparison, the rest compared one by one with a byte manifest or through the public manifest's J= fingerprint
  (kit/install/public_manifest.py); a refusal logs why and the live bytes entry-4..+15. Tested offline
  (kit/xikit/test, modes toolhook_*: each form in front of a stand-in tool at Command_RunLine, byte and fingerprint
  manifests, a changed byte refused). Whether Windower's real patch is one of these forms is not known until the
  owner's next run: the log then names its bytes either way.
- The hotbar: unchanged. Taking a hotbar key from the game (section 8 (b)) is not built yet.

## Tools

`pipeline/input_actions.py` makes docs/INPUT_ACTIONS.md. The other readings were made with capstone over
`get_memory_mapped_image()` of the unpacked 6A995428 DLL (a disassembly, a scan of the calls into the key table, the
callers of a function with their pushed arguments, the references to an address, the loads of 0x104E1D44 and the
fields used after them); each line above names the address it was read at.

## Read 26 Nov (disassembly of 6A995428; the tree's names)

**The key-config settings 0x6A..0x86.** Every setting is an entry of 0x2C bytes defined by `TextInputFiles_DefineEntry`
(0x10195460: +4 the number, +8 the value, +0xC its kind, +0x18 minimum, +0x1C maximum (-1: none), +0x20 the value
used when a new one is out of range, +0x28 flags), all defined in `FsConfig_Constructor` (0x10193BF0, 224 calls);
`TextInputFiles_SetConfigEntryValue` keeps a value inside +0x18..+0x1C. Settings 0x6A..0x89 are defined with range
0..255 and defaults that are DirectInput key codes (0x6A: 0x1E, DIK_A in dinput.h); for the language numbers 2 and 3
(`[eax+8]`, 0x10194B1C) some are defined again with other keys (0x70 and 0x76 swap 0x15 and 0x2C, DIK_Y and DIK_Z).
They are applied by 0x1019CFA0: for each of the 29 records of 5 action numbers at 0x1037A290 (0xFFFF ends a record),
setting 0x6A + record is written as the **first key binding** of each of those actions (`Cell_SetWord1036D6B0`
0x10123680: binding 0 of the action, the key with condition 0x10, or 0 when the key is 0). 0x1019D540 takes only
0x6A..0x86, so 0x87..0x89 are defined but nothing applies them. Each setting, the actions it binds and their keys
(INPUT_ACTIONS.md):

```
0x6A 59 A[Ctrl-or-Alt+opt5C]
0x6B 57 I[Ctrl-or-Alt+opt5C]
0x6C 65 M[Ctrl-or-Alt+opt5C]
0x6D 127 J[Ctrl-or-Alt+opt5C]
0x6E 128 W[Ctrl-or-Alt+opt5C]
0x6F 159 B[Ctrl-or-Alt+opt5C]
0x70 14 Y[Ctrl-or-Alt+opt5C] Enter NumEnter; 66 Y[Ctrl-or-Alt+opt5C] Enter[Ctrl-or-Alt+opt5C] NumEnter[Ctrl-or-Alt+opt5C]; 143 Y[Ctrl-or-Alt+opt5C] Enter[no-Ctrl/Alt] NumEnter[no-Ctrl/Alt]; 145 Y[Ctrl-or-Alt+opt5C] Enter[no-Ctrl/Alt] NumEnter[no-Ctrl/Alt]; 147 Y[Ctrl-or-Alt+opt5C] Enter NumEnter
0x71 15 N[Ctrl-or-Alt+opt5C] Esc[no-Ctrl/Alt]; 144 N[Ctrl-or-Alt+opt5C] Esc[no-Ctrl/Alt]; 146 N[Ctrl-or-Alt+opt5C] Esc[no-Ctrl/Alt]; 148 N[Ctrl-or-Alt+opt5C] Esc; 149 N[Ctrl-or-Alt+opt5C] Esc
0x72 24 -[Ctrl-or-Alt+opt5C] Num-[no-Ctrl/Alt]
0x73 120 F[Ctrl-or-Alt+opt5C] Num+[no-Ctrl/Alt]; 17 F[Ctrl-or-Alt+opt5C] Num+[no-Ctrl/Alt]
0x74 86 ][Ctrl-or-Alt+opt5C] Scroll[no-Ctrl/Alt]
0x75 85 [[Ctrl-or-Alt+opt5C] SysRq[no-Ctrl/Alt] SysRq[no-Ctrl/Alt]
0x76 69 Z[Ctrl-or-Alt+opt5C] Num/[not-typing,no-Ctrl/Alt]
0x77 79 .[Ctrl-or-Alt+opt5C] PgUp[not-typing,no-Ctrl/Alt] Num9[not-typing,no-Ctrl/Alt]; 164 .[Ctrl-or-Alt+opt5C] PgUp[not-typing,no-Ctrl/Alt] Num9[not-typing,no-Ctrl/Alt]
0x78 80 ,[Ctrl-or-Alt+opt5C] PgDn[not-typing,no-Ctrl/Alt] Num3[not-typing,no-Ctrl/Alt]; 165 ,[Ctrl-or-Alt+opt5C] PgDn[not-typing,no-Ctrl/Alt] Num3[not-typing,no-Ctrl/Alt]
0x79 129 -
0x7A 130 -
0x7B 54 E[Ctrl-or-Alt+opt5C]
0x7C 64 V[Ctrl-or-Alt+opt5C]; 16 V[Ctrl-or-Alt+opt5C] Num5[not-typing,no-Ctrl/Alt]
0x7D 61 H[Ctrl-or-Alt+opt5C]
0x7E 63 C[Ctrl-or-Alt+opt5C]
0x7F 60 S[Ctrl-or-Alt+opt5C]
0x80 58 P[Ctrl-or-Alt+opt5C]
0x81 56 T[Ctrl-or-Alt+opt5C]
0x82 62 L[Ctrl-or-Alt+opt5C]
0x83 55 R[Ctrl-or-Alt+opt5C]
0x84 173 U[Ctrl-or-Alt+opt5C]
0x85 174 X[Ctrl-or-Alt+opt5C]
0x86 180 Q[Ctrl-or-Alt+opt5C]
```

**The window-style setting 0x12** is defined with range 0..7, default 0 (0x10193E27); it selects files 14..21
(docs/DATA_FILES.md section 3), the eight files that hold window frames.

**The targeting commands** (the table 0x10371EE0 above; `Target_ActOrTrySubSelect` passes a non-zero command to
0x101587F0, its jump table 0x10158A2C for commands 1..28). Each case finds an actor and the common end selects it
(`Target_Select` 0x10157B40, then 0x10037DD0 when the selection took):

| Command | What the case calls (0x101587F0) |
|---|---|
| 1 | `Target_FindNearestOnLocalPositiveX` (+0x60, +0x64) |
| 2 | `Target_CycleEntryTarget` |
| 3, 4 | `Target_CycleInView` (0, 1) |
| 5, 6, 12 | 0x10081550 on 0x1047D600, when +0x60 has 0x200 |
| 7..11 | `Yk_GetActerPtrA0(command - 6)` on `[0x106643A8]`, when +0x60 has 4 |
| 13, 14 | `Yk_GetActerPtrA0(6)`, `(12)`, when +0x60 has 8 |
| 15, 16 | `Target_CycleInViewOrFirst` (1, 0) |
| 17, 23 | when a target is held (`Target_GetCachedIfValid`): `Target_ClearAll` |
| 18, 20 | `CXiActor::FindNearestToTarget_Mode1(0x12, 0)`, else the same with the target manager's own filter words (+0x60, +0x64) (read 28 Nov) |
| 19 | `CXiActor::FindNearestToTarget_Mode2(0x10, 0)` |
| 21 | `CXiActor::FindNearestToTarget_Mode0` (+0x60, +0x64) |
| 22 | `Target_PickNearestToPoint`, unless +0x22 is set |
| 24..27 | direction 0..3 to `TargetMenu_MoveByDirectionIf58` (when +0x58 is set and +0x59 or +0xC4) |
| 28 | `CXiActor::FindNearestToTarget_Mode1(0x10, 0)`, else the same with +0x60, +0x64 (read 28 Nov) |

So F1..F6 (commands 6..11) take, besides 6, the actors 1..5 of the list at `[0x106643A8]`; F7 is 6 again.
**Read 28 Nov:** `Yk_GetActerPtrA0(n)` (0x102034A0) is `Yk_GetActerIfValid(n)` and the record's actor (+0xA0):
the slot n of the alliance's 18 (RECORD.md section 7: three parties of six, slot = party x 6 + member). So commands
7..11 (F2..F6) are party slots 1..5, 13 and 14 the first slots of the other two parties (6 and 12). Command 6 (F1)
resolves the actor handle at 0x1047D600, which the camera code also reads (0x10014390, 0x10021280); that it is your
own actor is what its use with F1 shows, not read further.

**The macro set position** (`TextInputFiles_SetReadPos` 0x101A2890): the argument (0..19, wrapped) is a position in
the current page of 20 (+0x1DC0; +0x1DBC = page x 20 + position); when it changes, the game passes the old file
(+0x1DBC / 2) to `TextInputFiles_LoadNumberedDatIntoBuffer` and loads the new one with `TextInputFiles_LoadMacroDat`;
the file is `mcr<index / 2>.dat` (`mcr.dat` for 0: `TextInputFiles_FormatNumberedDatName`, the strings at
0x10360244, 0x1037AA64..0x1037AA74). Shift + 0..9 (actions 88..97) pass 0, 2, .. 18: a macro set, two positions per file.

**Chat mode 5**: 0x101C6870 is called 48 times, every time on the object `[0x10662DA0]` (each call site loads ecx
from it). With 0 the line goes back to mode 3 (0x101C6B9D); with a field object it calls the line's slot +0x28 with
mode 5, the field's text (+4), its length (+0x398) and two values (+0x698, +0x69C), one of 11 set-ups chosen by the
field's kind (+8, 1..11; table 0x101C6BC8), and keeps the field at `[+0x10]` +0x2218. So mode 5 is typing into a
window's own text field (the callers are the windows' functions); mode 4 is the chat line.

**The pad's repeat delay**: device +0x94 (the auto-repeat threshold the poll compares with, 0x10007686) is written,
among the input code (0x10001000..0x10009000 scanned), only by `Input_InitState` (16, 0x10005698): the first repeat
after 16 frame steps, then every 2.

**Analog handler 0x10123100**: -1 times 0x101230B0, which is 1.0 while action 164 is held (kind 4), else -1.0 while
action 165 is held, else 0 (constants 0x1032961C, 0x1032A3F0, 0x103295D8). So action 124's analog value is the second
stick's y or this axis of actions 164 and 165 (PgUp / PgDn, Num9 / Num3, pad bits 27 / 28).
