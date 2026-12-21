> Paths in this document are the development repository's: tree/src/ is sdk/tree_src/ here, kit/xikit/ and kit/d3d8on11/ are src/xikit/ and src/d3d8on11/, sdk/examples/ is sdk/examples/; docs/HISTORY.md and kit/sessions/ are not published.

# The game's sound: settings, categories, the music, the sound thread

How FFXiMain.dll sets the volume of each kind of sound and hands it to its sound thread, read from its code
(analysed build 6A995428). Sources: the tree's C (tree/src/SoundElem.cpp, tree/src/MusicFont.cpp,
tree/src/TextInputFiles.cpp) and the disassembly of the unpacked DLL where the tree has no source. **Not known** marks
what is not read.

## 1. The settings and their factors

The game's settings live in a table (`TextInputFiles_CreateConfigObjects` registers a callback per setting with
`TextInputFiles_AddPairChecked`; registering calls the callback at once with the stored value,
`TextInputFiles_AddPairAndCall`; `Settings_GetValue(key)` returns the stored value, entry +8). Three settings set
volumes:

| Setting | Callback | What it writes |
|---|---|---|
| 9 | `TextInputFiles_ApplyConfigSetting` (0x101AA650, tree/src/TextInputFiles.cpp:6821) | `[0x103516F8]` = v/100 (0 when v < 1), `[0x103516FC]` = 1.0 (`SoundElem_SetFactor103516F8/FC`; each then calls the four category setters of 2 with level 1.0) |
| 10 | the same (:6828) | `[0x103517F4]` = v/100 (0 when v < 1) by 0x100372A0, `[0x103517F8]` = 1.0 by 0x100372E0; each sends the music's new volume (3) |
| 0xA8 | 0x1019DF20 -> 0x1019DE50 (disassembly) | both pairs from the one value: `[0x103516FC]` = 1.0, `[0x103517F8]` = 1.0, `[0x103516F8]` and `[0x103517F4]` = v x 0.01 (0x10329A18); 0 for v <= 0 |

0xA8 is registered after 9 and 10 (0x101A9E26, after 0x101A97F0 and 0x101A97FD), so at the table's creation its value
is the last written to both pairs. Which options of the game's menus these keys are, by what they do (28 Nov, from
the table above and the mutes below): **9 is the sound effects' volume** (the factor pair every effect, interface and
ambient sound is scaled by, the one `/mutese` toggles), **10 the music's volume** (the pair the music is scaled by,
the one `/mutebgm` toggles), and **0xA8 sets both at once** (one value for both pairs). Their labels in the menus
(the text) are not traced: that is the menus' text files.

The two factors that settings 9 and 10 reset to 1.0 are the typed mutes (25 Nov): `Command_RunLine` dispatches
through the table 0x10356E30 (216 entries of {command, handler, flag}) after looking the typed word up in the table
0x10355408 (277 entries of {name[20], command, ...}): **`/mutebgm`** is command 0x99, handler 0x1007F680, which
toggles `[0x103517F8]` between 0 (chat message 0x147) and 1.0 (0x148) through 0x100372E0; **`/mutese`** is 0x9A,
0x1007F750, which toggles `[0x103516FC]` the same way (messages 0x149, 0x14A) through `SoundElem_SetFactor103516FC`.

## 2. The categories of the effects' sounds and their setters

| Category | Value | Setter | Who reads it |
|---|---|---|---|
| interface | float at 0x10351700 | `SoundElem_SetScaled10351700` (0x100360A0): factor x factor x level | the menu and target sounds (`MusicTrack_SetVolumeId0009` and its siblings; their callers `Target_Select`, `Target_ApplyAction`, `NetCellFont_MenuMoveSelection`, ...) |
| effects | float at 0x10351704 | `SoundElem_SetScaled10351704` (0x10036050) | `CYySoundElem::UpdateTimerAndPosition`: the effect elements' sounds |
| ambient | float at 0x10351708, and the zone loop's track | `SoundElem_SetScaled10351708` (0x10035FB0): also sends the track's volume through 0x10038470 | the zone's looped sound (`SoundElem_SetCurrent10463914`, from XiZone) |
| scheduled | the track `[0x10463920]` | `Music_ApplyVolume` (0x100360F0) | the sound an effect's scheduler plays: `CMoSchedularTask`'s interpreter (0x10057FB0) writes the track at 0x1005B959 (through 0x1005E610) for its commands 0x60 and 0x8A (docs/EFFECT_COMMANDS.md), after `SoundVolume_SetVolumeScalar` on a resource of type 0x3D; command 0x8B stops it |

The factors are `[0x103516FC]` x `[0x103516F8]` (setting 9, or 0xA8). The level comes from the volume-change tasks:
`CMoVolumeChangeTask`'s end (0x10035B00, disassembly) applies its last level to the setter of its kind (+0x34: 1
interface, 2 effects, 3 ambient, 4 scheduled) and for kind 4 clears `[0x1046391C]` and `[0x10463920]`.

`Music_ApplyVolume(level)`: v = `[0x103516FC]` x `[0x103516F8]` x level x 127.0 (0x1032A34C); with the sound on
(byte 0x104638F5) and level > 0.0 it calls `Music_SetTrackVolume` (0x10038470: returns for a negative track, clamps v
to 0..127, sends command 4 (track, v, 0)); with level 0, command 0 (stop) for `[0x1046391C]`, `[0x10463920]`.

(Until 25 Nov this document called `Music_ApplyVolume`'s track "the music" and 0x10035B00 the function that chooses
it. Both were wrong: the background music is section 3, and 0x10035B00 is the task's end.)

## 3. The background music

The music files are `%s\music%3.3u.bgw` (0x103888DC), the stream kind "BGMStream" (0x103888D0).
`CYyMusicLoadTask::StartTrack` (0x100378B0) starts a track: command 9 to the stream channels if another track
plays, then `Music_LoadTrackIfRunning(track, v)` (0x100382A0 -> `LobbyThread_QueueMusicFile` -> command 7) and
`LobbyThread_SendCmd8(-1, v, 0)`, with v = `[0x103517F8]` x `[0x103517F4]` x 127.0. Every other music volume goes
through `LobbyThread_SendCmd8(-1, v, fade)` too (its callers: 0x100372A0 and 0x100372E0 (the settings), 0x10037400,
0x10037A30 (volume x the two factors), StartTrack, 0x10017690 (volume 0), 0x10250030 (volume 0 over 0x2D)).
`LobbyThread_SendCmd8` keeps the volume & 0x7F (0x10246784).

**A music file** (read 27 Nov from the stream code, 0x1024AFC0 and 0x10246D30, the stream object being the header at
+8). Checked on the 14 `.bgw` files of the PlayOnline viewer the owner sent: every one is format 0, 44,100 Hz,
2 channels, and data offset 48.
- `+0` "BGMStream".
- `+0xC` the format (section 4).
- `+0x10` the file's size, in all 14 files.
- `+0x14` a track id (0x1024B2C4 looks up the saved position by it, below 0x400).
- `+0x18` the length in block rows. A row is one block per channel: ((+0x2F >> 1) + 1) bytes per block, so 9 bytes
  at +0x2F = 16. The end position is +0x18 x row bytes + the data offset (0x10246DFD..0x10246E11). In all 14 files,
  (size - 48) / 18 = +0x18 exactly.
- `+0x1C` the loop start in block rows. While it is 0 or more, the thread reads again from +0x1C x row bytes + the
  data offset at the end (0x10246E89..0x10246EB6). A negative value means no loop.
- `+0x20`, `+0x24` the sample rate as (+0x20 + +0x24) & 0x7FFFFFFF (0x1024B1F3).
- `+0x28` the data offset (object +0x30).
- `+0x2C` the stream's own volume (0x7F in 13 files, 100 in one).
- `+0x2D` bits per sample.
- `+0x2E` channels.
- `+0x2F` the block parameter above (format 3: the frame size).

## 4. The sound thread and its command ring

**The thread.** `0x10245DE0` (called from the sound system's start 0x100355F0) creates DirectSound
(0x1026A890 -> `[0x106690F4]`), sets its cooperative level (`IDirectSound::SetCooperativeLevel`, vtable +0x18, level 2:
DSSCL_PRIORITY in dsound.h) and starts the thread 0x10245C20 at priority 2 (THREAD_PRIORITY_HIGHEST). The thread
loops while its object's +8 is set: 0x1024C020, then `Sleep(16)`. 0x1024C020 runs, in order: 0x102489A0 (the 20
effect channels' tick), 0x10248AE0 (the stream channels' tick), 0x1024C170 (the ring's reader). Commands 3, 4 and 5
take the critical section 0x106690CC, which the ticks share.

**The ring.** `LobbyThread_PushCmd` (0x1024C060) writes 32-byte records {command, 7 arguments} into the 0x2000-byte
ring at `[0x106690E8]` (write pointer 0x106690C4, read pointer 0x106690F0), refusing when full; command 7 also copies 8
more blocks (the file name). It takes no lock: the game's thread is its one writer. The ring and the channel pools are
made by 0x1024B990 (called from 0x10245C60). The reader 0x1024C170 calls `[0x10388C18 + 4 x command]` for each record
below command 14.

**The two pools.** 20 effect channels at `[0x106690C8]`, 0xF4 bytes each (id +0xC0, second id +0xC4, its
DirectSound buffer +4, a playing thread's handle +0x3C, the level: steps +0x6C, value +0x70, step +0x74, stop at the end
+0x78; the pan: steps +0x7C, value +0x80, step +0x84). 3 stream channels at `[0x106690B8]`, 0x1C0 bytes each (buffer
+4, thread +0x38, steps +0x48, level +0x4C, step +0x50, stop at the end +0x54, track id +0x94, position +0x98).

**The tick** (0x102489A0, the effect channels; disassembly): each channel's level and pan step toward their targets;
a level that has finished with "stop at the end" set clears +0x48 (stops it). Then 0x10248900 turns them into
DirectSound units: pan p (0..127, 64 the centre) -> (|p - 64| scaled to 0..10000, negative left of 64); level
(0..4096) x the side's attenuation `[0x103888F0 + 4 x (p or 127 - p)]` / 4096 -> volume = that x 10000 / 4096 -
10000, in hundredths of a dB; `IDirectSoundBuffer::SetVolume` (vtable +0x3C) clamped to -10000..0 and `SetPan`
(+0x40) to -10000..10000 (0x102468E0, 0x10246910). A channel whose thread has ended (`WaitForSingleObject(+0x3C, 0)`)
is closed: `Stop` (+0x48), its buffer released, +0xC0 cleared. 0 is DSBVOLUME_MAX in dsound.h: **at a level of 4096
a channel is at DirectSound's full volume; no volume the game sends makes it louder.**

The level table `[0x103889F0]` (128 entries, read from the file): 0, 2340, 2511, 2633, ... 4092, 4096 (entry 127).

| Command | Sender | Handler | What it does |
|---|---|---|---|
| 0 | `LobbyThread_SendCmd0` (track, id2) | 0x1024A720 | stop the effect channels with that id (all for a negative id; by id2 when id is 0): +0x48 = 0; also clears `[stream pool + 0x434]` |
| 1 | `LobbyThread_QueueSoundCmd` (data not named "SeSep") | 0x1024AB50 | play a sound from a data block: blocks starting "SeWave" (0x10388C8C) go to 0x1024A7A0, others to 0x1024A440; each starts a playing thread 0x102480C0 |
| 2 | `LobbyThread_QueueSoundCmd` ("SeSep" blocks), 0x102460A0, 0x102460E0 | 0x1024AB80 | play a sound by number: looked up (0x10249D10) or loaded (0x10249E00), then 0x1024A7A0. 0x102460E0 picks one of 4 entries of `[0x10669104]`. (15 Dec, the researcher, for L30; 6A995428's machine code) 0x102460A0 is `__stdcall (number, a, b)`, `ret 0xC` (data/purges.json 12): it takes a new track id from 0x10245F30, pushes command 2 with the number, that track id, `a & 0x7F`, `b & 0x7F` and three zeros on the queue `[0x106690B0]` (0x1024C060, `push 2` first), and returns the track id (for command 0 to stop it). 0x102460E0 is `__stdcall`, `ret 0x10`. **Neither has a caller in FFXiMain.dll** (no E8/E9 branch to either, no stored pointer, no export: searched 15 Dec), so no game call gives values for `a` and `b`; the queue's record (0x1024C060, 32 bytes) is kind at +0, then the pushed words in order: +4 the number, +8 the track id, +0xC `a`, +0x10 `b`, +0x14..+0x1C zero; command 2's handler 0x1024AB80 looks the number up (0x10249D10, else loads it, 0x10249E00) and passes its arguments 4-6 to 0x1024A7A0, but how the dispatcher maps the record onto those arguments, and so which of `a`, `b` is the pan or the volume, is not read; whether the stream thread takes command 2 while in a zone is not known |
| 3 | `LobbyThread_SendCmd3` (track, pan & 0x7F, fade), from `LobbyThread_SendCmd3FromFloat` | 0x1024AE50 | **pan** of the effect channels with that id, over fade x 50 / 60 steps (it reaches `SetPan`) |
| 4 | `LobbyThread_SendCmd4` (track, 0, volume & 0x7F, fade) | 0x1024ABD0 | **volume** of the effect channels with that id: level = table[volume] << 12 over fade x 50 / 60 steps |
| 5 | 0x10246350 (track, fade), called from 0x10036BE0 | 0x1024AD00 | fade the effect channels with that id to table[1] and stop them at the end |
| 6 | `LobbyThread_SendCmd6` (track) | 0x1024B820 -> 0x1024AF80 | forget a stream track id: the first two stream channels whose +0x94 is it (or any, for a negative id) get -1 |
| 7 | `LobbyThread_QueueMusicFile` (music%3.3u.bgw), `LobbyThread_QueueStreamFile`, 0x102464A0 ("BGM" names) | 0x1024B830 -> 0x1024AFC0 | play a stream on **stream channel 0** (always the pool's first): read the file's 0x30-byte header ("BGMStream", or parsed by 0x10249AD0); stop what plays there; make a DirectSound buffer (`IDirectSound::CreateSoundBuffer`, +0xC); start at the position saved for its track id (command 10), else at the header's length x command 12's fraction (then cleared); start the stream thread 0x10247940 (priority 1); fade in from table[1] to table[volume] over fade steps |
| 8 | `LobbyThread_SendCmd8` (track, volume & 0x7F, fade) | 0x1024B8B0 -> 0x1024B440 | volume of the first two stream channels whose +0x94 is the track or is negative (both for a negative track): level = table[volume] << 12 at +0x4C, over fade x 50 / 60 steps |
| 9 | `LobbyThread_SendCmd9` (track, fade) | 0x1024B8D0 -> 0x1024B4E0 | fade the stream channels with that track to table[1] and stop them at the end |
| 10 | 0x102467D0 | 0x1024B8F0 | save stream channel 0's position (+0x98) for its track id in the 1024-entry table `[0x106690BC]` (command 7 resumes from it) |
| 11 | `LobbyThread_SendCmd11` (track) | 0x1024B920 | clear a track's saved position (all 1024 for a negative track) |
| 12 | 0x10246820 (float x 4096) | 0x1024B960 | the next stream's start, as a fraction of its length: `[0x106690EC]` = argument / 4096 |
| 13 | 0x102468B0 (a buffer) | 0x1024B980 -> 0x1024B580 | copy each effect channel's `GetVolume`, `GetPan`, `GetFrequency`, `GetStatus` (vtable +0x18..+0x24) into the buffer |

**The stream tick** (0x10248AE0) reads only stream channel 0: its level steps as the effect channels' do; the
volume is the level x the stream's own volume (the header's byte +0x2C, kept at +0xB8; 0x7F when the header has none)
at the centre pan, sent with `SetVolume`; a fade-out with "stop at the end" sets its track id to -1, and once the
stream thread has ended the buffer is stopped and released.

**The playing threads.** The stream thread 0x10247940 (command 7) and the effect sound thread 0x102480C0 (commands
1 and 2) do the same (their calls, disassembly): read the file through the C runtime (0x102CA030..0x102CA1C0),
decode a block (0x10246D30 for streams, 0x10247230 for effect sounds), write it into the DirectSound buffer
(`Lock` +0x2C, `Unlock` +0x4C), `Play` (+0x30), `SetCurrentPosition` (+0x34), poll `GetCurrentPosition` (+0x10), and
`Sleep(1)` between polls; `Stop` (+0x48) at the end.

**The decoders** (read 26 Nov, corrected 27 Nov, disassembly). Each decoder picks the decode by the header's word
+0xC, the format (the stream thread keeps the whole 0x30-byte header at its object + 8, 0x1024B34C, so object
+0x14 is header +0xC):
- **Format 0** decodes through 0x10246AB0 (0x10246F31, 0x10247413) and nothing else.
- **Format 3** decodes frames (0x10246F47..0x1024716B, the same in 0x10247230):
  - Before each frame is decoded, 0x10246A70 combines it with a table of 4-byte words that 0x10246A20 makes when the
    stream starts. 0x10246A20 makes 100 words (0x190 bytes): the seed is the header's +0x24 (stream
    object +0x2C, the second half of the sample-rate pair) rotated left by 11; each word is stored, then the next
    is that word plus itself rotated left by 3. 0x10246A70 XORs the frame's 4-byte words with the table in order,
    from the table's first word on every call (0x10246A73; the length is the caller's object +0x74, 0x10246F4D; that it never passes the table's 0x190 bytes is not checked in the code).
  - Then 0x102CA1F0 decodes the frame. 0x102CA240 copies the frame and calls the frame decoder 0x102CEBF0 (which goes
    on through a function pointer at its context + 0x36D0, not read). It turns the decoder's two float outputs into
    1,024 stereo 16-bit frames: each value is clamped to -32767..32767 and rounded by adding 12,582,912.0
    (1.5 x 2^23), then taking its low 16 bits.
  - The first frame gives no output (0x102CA225).
  - The frame size is set when the stream starts (0x10247A00): 0x130 bytes when header byte +0x2F is 1, 0xC0 when it
    is 2, 0x180 otherwise.
  - Those three sizes and the 1,024 samples per frame are the frame sizes of ATRAC3, a public codec. That is a match
    of numbers, not a name in the code.
**Format 3 is ATRAC3 under the XOR table (26 Nov, the owner's music040, music041 and music138).** Each 0x180-byte frame,
with its words XORed with the table above (pipeline/bgm_format3_to_atrac3_wav.py), is accepted by ffmpeg's ATRAC3
decoder as a stereo frame (not joint stereo: that is refused at the first frame), with its sound-unit sync word in
place in every frame of all three files (11,568 frames). Without the XOR, every frame fails that check. The output is
music: 98, 74 and 95 s of 44.1 kHz stereo, each exactly its frame count x 1,024 samples, smooth (mean step 0.03 of
the mean level, where noise gives about 1.4), its channels correlated 0.92. What this does not show: that ffmpeg's
samples equal the game's (0x102CEBF0 and the function at its context + 0x36D0 are not read or run here); the frame
sizes 0x130 and 0xC0 (header +0x2F = 1 and 2) are not in these files.
**Checked against the game's own decoder (27 Nov).** `pipeline/bgm3_game_decode_check.py` runs the game's codec calls
of build 6A995428 under unicorn, as the stream code makes them: the start (0x10247A00) calls 0x102CA130(&ctx) (a
0x30-byte context and a 0x46E3-byte work area from the CRT's allocator), 0x102CA030(ctx, 1, 0x84) for 0x180-byte
frames ((1, 0x69) for 0x130, (2, 0x42) for 0xC0), and 0x102CA1C0(ctx, &value); each frame (0x10246F66) is XORed and
handed to 0x102CA1F0(ctx, frame, out, &bytes, &count), whose count is in bytes (4,096 per frame: 1,024 stereo 16-bit
frames). Only the CRT's malloc and free are answered by the script. On the owner's three files: the game's output is
ffmpeg's (and Prishe's core/atrac3.cpp) **with the sign inverted**: correlation -1.0000. With the sign inverted
(Prishe since 27 Nov), 91.8% (music040), 98.9% (041) and 99.8% (138) of the samples are equal, and none differs by more
than 4 of 32,767; the rest is the two decoders' floating-point arithmetic. The sample counts are equal (the first frame
gives no output in both).
- **A file without "BGMStream"** has its header made by 0x10249AD0, as format 1 or 2 (0x1024B063). Not read.

**Format 0 is a 4-bit ADPCM** (0x10246AB0): each block starts with a header byte
whose high nibble picks one of the five coefficient pairs at 0x10388BF0 ((0, 0), (60, 0), (115, -52), (98, -55),
(122, -60)) and whose low nibble is a shift; each following byte holds two samples, low nibble first, each
(nibble << 12, as a 16-bit value) >> shift + (c0 x s1 + c1 x s2) >> 6, with s1, s2 the last two samples; no clamp;
16-bit output (0x10246AF1..0x10246B78). With a first argument of 2 or more (0x10246B98..0x10246D1D) the channels come
as separate blocks, left then right, each with its own last two samples (state +0/+4 and +8/+0xC), and the output is
interleaved L, R.
Checked 26 Nov on the viewer's `se000154.spw` (pipeline/spw_decode.py follows this): the data from +0x30 to the end
is exactly 17,600 blocks of 9 bytes (a header byte, 8 bytes = 16 samples), every filter nibble 0..4, header +8 equal
to the file's size, and the decode gives 2.93 s of 48 kHz stereo peaking near +-18,000 with no sample past 16 bits.
Checked again 26 Nov by running the game's own 0x10246AB0 under an emulator (pipeline/bgm_game_decode_check.py in the
analysis repository), called as the stream code calls it (0x10246F31: channels = header byte +0x2E, samples per block
= byte +0x2F, so a block is 1 + +0x2F / 2 bytes), on three of the owner's game music files: music023 and music089
(128 samples per block, 65-byte blocks) and music160 (16 per block): 53.7 million samples, every one equal to
Prishe's decoder (core/spw.cpp). The decoder keeps its state in 32 bits and stores the low 16 bits with no clamp
(0x10246B37, 0x10246B39), so a sample past 16 bits wraps: music023 has about 570 such steps in 170 s, in the game's
own output as in Prishe's.

**A sound block's header** (command 1's "SeWave" blocks, 0x1024A7A0; checked 26 Nov against a real file, the
PlayOnline viewer's `se000154.spw` from the owner's archive). The function fills a WAVEFORMATEX (field order from the
Windows SDK's mmreg.h) from it: PCM, channels = byte +0x2A, bits per sample = byte +0x2B, block align =
channels x bits / 8, sample rate = (+0x1C + +0x20) & 0x7FFFFFFF (that file: 0xDE602B66 + 0x21A0901A = 48000 Hz, 2
channels, 16 bits). Byte +0x29 holds flags: 0x80, the level is table[+0x28] (the level table 0x103889F0); 0x20, a
path through 0x1024A190 first and level 0x4E20 with a pitch slide (+0x6C = 0x96); 0x08, level 0x4E20; otherwise the
command's own volume. +0x10 is passed to 0x1024A190. "SeWave" at +0 (0x10388C8C).

0x102466F0 answers questions about stream channel 0 without the ring: (0, id) whether that id plays, (1, id) its level
(+0x4C >> 12), (3, id) its fade steps left. The music therefore plays on stream channel 0, the only one command 7
fills and the tick drives; channels 1 and 2 are made (0x1024B990) and commands 6 and 8 loop over channel 1, but no
code starts a stream on them.

**The repo's name "LobbyThread" for this unit is from low- and medium-confidence evidence (data/names/
316_unit_10244EA0_LobbyThread.json); everything that writes the ring is sound or music, and none of it is in the
security set (data/security_set.json).** It is the sound thread; the names stay until the unit is renamed with the
naming pipeline.

## 5. What a mod uses

- Scale a category of 2: hook its setter and scale the level (they read registers their declarations do not carry:
  manifest flag 8; sdk/examples/audio_mix.cpp's stubs keep every register). Re-apply: call the setter again with the
  game's last level.
- Scale the music: scale the volume in `LobbyThread_SendCmd8` (track -1) and `Music_LoadTrackIfRunning`, where every
  music volume ends whichever setting wrote the factors (audio_mix.cpp since 25 Nov). Re-apply: send the game's last
  command-8 volume again. Never above 127 (the & 0x7F). Louder than the game's full volume is not possible at all:
  volume 127 is level 4096, which the tick sends as 0, DirectSound's maximum (section 4).

## 6. Not known

- The menu labels of settings 9, 10 and 0xA8 (what they do is in section 1).
- Commands 1 and 2: the header is read (section 4, 26 Nov); the data after the header and the stereo decode are read
  and checked on a file (section 4). 0x102CA1F0 and the table step 0x10246A70 were read 27 Nov: they are format 3
  (section 4). Format 3's frame decoder 0x102CEBF0 is not read line by line; it was run (section 4, 27 Nov). The owner's
  game holds 81 format-3 files; three were sent on 26 Nov (music040, 041, 138), and their frames are ATRAC3 (section 4; the count is Prishe's audio-formats of 26 Nov: 81 of 224 music files, 143 format 0). `[stream pool + 0x434]` (read 26 Nov) is stream channel 2's field +0xB4 (the
  pool is three channels of 0x1C0 bytes): commands 0 and 1 write 0 there (0x1024A72C, 0x1024A7BA) and no instruction
  in the game reads [register + 0x434] on the pool, nor +0xB4 of a stream channel in the sound code (the only reads of
  +0xB4 there are the effect thread's, 0x102480C0, on its own channel). As far as direct reads show, nothing uses it.

## 7. A mod's own sounds, swapped sounds and dialogue lines (20 Dec)

The owner's test (20 Dec): a mod can play its own audio on its own conditions, replace what a cutscene plays, and
replace any sound the game calls; and, for voicing the game later, know which line of dialogue is shown. Read from
6A995428's machine code (`pipeline/audio_paths.py`); built into `sdk/include/xikit_audio.hpp` and the example
`sdk/examples/sound_swap.cpp`, both built offline only (not run in the game).

- **One door for every request.** The sound ring's write pointer [0x106690C4] is written by two functions only:
  `LobbyThread_PushCmd` (0x1024C060) and the ring's maker 0x1024B990. PushCmd's 17 callers are the senders of
  section 4. It is in the kit's manifest (`xihook::LobbyThread_PushCmd`: flag 4 only, a trampoline), so a mod hooks it:
  `xiaudio::install(host, filter)` gives each request (command, 7 words, the stream file's name) to the mod, which lets
  it through, changes it or drops it. A dropped request returns what PushCmd returns for a full ring (0x1024C154).
- **Cutscenes.** The event-script commands 0x5C and 0x5D reach PushCmd within three direct calls; a mod tells an event
  is running from `xistate::in_event()`. Which event, and which of its sounds, is not read.
- **A mod's own sound.** `xiaudio::play_wav(path)` plays a .wav through winmm's PlaySoundA, outside the game's mixer
  (its volume settings do not apply; one sound at a time, as PlaySound).
- **Dialogue lines.** The event-script commands 0x1D, 0x2B, 0x48, 0x49 and 0xB0 call 0x100964A0 (kind, n), which calls
  the getter of text file kind (the table 0x1032D600, 10 kinds). Kind 1, pushed by 0x1D, 0x48 and 0x49 (read; 0x2B and
  0xB0 not), is 0x100962C0 (n): line n of the zone's event-message file [0x10489908] (0x10096220: the file's offset
  table, CAMERA.md and TEXT_FONTS.md for the file). The text then goes to 0x100AD5E0 or 0x100AD660 (into 0x103D3C84).
  0x100962C0 is in the manifest (`Acter_LookupTable10489908`, flag 4, a trampoline), declared without its return
  value, so `xiaudio::on_dialogue_line(host, fn)` hooks it with a stub that calls fn(n) and goes on to the game's code
  with every register kept. (zone, n) is then a key for a voice clip. Not known: whether each fetch is a line shown
  at once (other callers of 0x100964A0 with kind 1 would report too), and when the player moves to the next line.
- **New files in the game's formats** (a swapped music file): the game reads format 0 (ADPCM) and format 3 (ATRAC3 under
  the XOR table), section 4; no encoder exists here. A swapped numbered sound plays as a .wav instead.
