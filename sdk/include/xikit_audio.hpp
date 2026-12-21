// xikit_audio.hpp -- (20 Dec) the game's sound requests, and sounds of a mod's own (docs/AUDIO.md section 7).
//
// Every sound and music request the game makes goes through one function, LobbyThread_PushCmd (0x1024C060): it is
// the only code that writes the sound thread's command ring (with 0x1024B990, which makes the ring; the ring's write
// pointer 0x106690C4 has no other writer, checked 20 Dec with capstone on 6A995428). Its 17 callers are the senders of
// docs/AUDIO.md section 4. It is in the kit's manifest (xihook::LobbyThread_PushCmd: gate PASS, no register input,
// a trampoline to the game's own code), so a mod may hook it. This header does that once and hands each request to
// the mod's filter, which may let it through, change it, or drop it; and it plays a WAV file of the mod's own.
//
//   #include "xikit_sdk.hpp"
//   #include "xikit_audio.hpp"
//   static bool my_filter(xiaudio::Request &r) {
//     if (r.cmd == xiaudio::play_stream && strstr(r.file(), "music040")) return r.set_file("C:\\mine\\music040.bgw"), true;
//     return true;                                            // true: the game's request goes on (as changed)
//   }
//   int xikit_mod_init(const XikitHost *host) { return xiaudio::install(host, my_filter); }
//
// What is known of each request (docs/AUDIO.md section 4, the commands' table): arg[0..6] are the 7 words after the
// command, in the order pushed. play_block (1): arg[0] the sound's data block; play_number (2): arg[0] the sound's
// number, arg[1] its track id, arg[2], arg[3] its two levels (which is the pan and which the volume is not read);
// stop (0): arg[0] the track id; pan (3), volume (4): arg[0] the track id; play_stream (7): arg[0] a pointer to the
// file name (the ring copies 256 bytes from it), arg[1], arg[2] its track id and volume as 0x102465E0 pushes them;
// stream_volume (8): arg[0] the track (-1 all), arg[1] the volume 0..127, arg[2] the fade.
// A dropped request returns what LobbyThread_PushCmd returns when the ring is full (0x1024C154), so the game takes
// it as refused: the game's own path for a full ring.
//
// play_wav() plays a .wav file through winmm's PlaySoundA (asynchronous; a new call stops the sound before it, as
// PlaySound does; stop_wav() stops it). It does not go through the game's mixer: the game's volume settings do not
// apply. For several sounds at once a mod uses DirectSound or XAudio2 itself.
// on_dialogue_line() tells the mod the number of each line the game fetches from the zone's event-message file (the
// zone's dialogue, file table 0x6B..0x6E[key], kept at [0x10489908]: docs/TEXT_FONTS.md, CAMERA.md), as it fetches
// it: the event script's message commands 0x1D, 0x2B, 0x48, 0x49 and 0xB0 (data/event_opcodes.txt; 0x100B2100,
// 0x100B1E80, 0x100B2200, 0x100B1DE0, 0x100B1FA0) call 0x100964A0(kind, n) (kind 1 read in 0x1D, 0x48 and 0x49; 0x2B
// and 0xB0 not read), and kind 1's getter (the table
// 0x1032D600), which is 0x100962C0 (n): the line n of [0x10489908] (0x10096220: the file's offset table). The
// commands then hand the text on (0x100AD5E0, 0x100AD660 into 0x103D3C84). So (the zone's file, n) names a line, and a
// voice clip can be keyed on it. Read from the machine code of 6A995428 on 20 Dec (docs/AUDIO.md section 7); not
// known: whether every fetch is a line shown at once (another caller of 0x100964A0 with kind 1 would also report), and
// when the player moves on to the next line.
// NOT RUN IN THE GAME (20 Dec): built offline with MinGW (sdk/build_mod.sh); the hook's types are checked at compile
// time against the tree's declaration.
#pragma once
#include <stdint.h>
#include <string.h>
#include "xikit_sdk.hpp"

// kernel32 itself: the SDK's headers stand in for windows.h, and in them a Win32 name can be the game's import slot
#undef LoadLibraryA
#undef GetProcAddress
extern "C" __declspec(dllimport) void *__stdcall LoadLibraryA(const char *);
extern "C" __declspec(dllimport) void *__stdcall GetProcAddress(void *, const char *);

namespace xiaudio {

enum Command { stop = 0, play_block = 1, play_number = 2, pan = 3, volume = 4, fade_stop = 5, forget_stream = 6,
               play_stream = 7, stream_volume = 8, stream_fade_stop = 9, save_position = 10, clear_position = 11,
               stream_start = 12, read_channels = 13 };

struct Request {
  int cmd;
  int arg[7];
  // play_stream: the file name the game asks for (its own buffer, 256 bytes copied); nullptr for other commands
  const char *file() const { return cmd == play_stream && arg[0] ? reinterpret_cast<const char *>(arg[0]) : nullptr; }
  // play_stream: ask for another file (at most 255 characters); it must be in a format the game's stream code reads
  // (docs/AUDIO.md section 3: "BGMStream", format 0 or 3). The name is kept in a buffer of this header's own.
  bool set_file(const char *name) {
    static char buf[256];
    if (cmd != play_stream || !name || strlen(name) > 255) return false;
    memset(buf, 0, sizeof buf); memcpy(buf, name, strlen(name));
    arg[0] = static_cast<int>(reinterpret_cast<intptr_t>(buf)); return true;
  }
};

typedef bool (*Filter)(Request &r);            // true: pass it on (as changed); false: drop it

namespace detail {
inline Filter &filter() { static Filter f = nullptr; return f; }
inline ::xikit::fn<decltype(&::LobbyThread_PushCmd)> &previous() { static ::xikit::fn<decltype(&::LobbyThread_PushCmd)> p = nullptr; return p; }
// what 0x1024C154 returns when the ring is full: the command in EDX, the write slot's index in EAX
inline uint64_t refused(int cmd) {
  int *wp = *::xikit::game<int *>(0x106690C4u), *base = *::xikit::game<int *>(0x106690E8u);
  return (static_cast<uint64_t>(static_cast<uint32_t>(cmd)) << 32) | static_cast<uint32_t>((wp - base) >> 3);
}
inline undefined8 __stdcall push_hook(int cmd, int *a1, int a2, int a3, int a4, int a5, int a6, int a7) {
  Request r = { cmd, { static_cast<int>(reinterpret_cast<intptr_t>(a1)), a2, a3, a4, a5, a6, a7 } };
  if (filter() && !filter()(r)) return refused(cmd);
  return previous()(r.cmd, reinterpret_cast<int *>(static_cast<intptr_t>(r.arg[0])), r.arg[1], r.arg[2], r.arg[3],
                    r.arg[4], r.arg[5], r.arg[6]);
}
typedef int (__stdcall *PlaySoundFn)(const char *, void *, unsigned long);
inline PlaySoundFn play_sound() {
  static PlaySoundFn f = nullptr; static bool tried = false;
  if (!tried) { tried = true; void *m = LoadLibraryA("winmm.dll"); if (m) f = reinterpret_cast<PlaySoundFn>(GetProcAddress(m, "PlaySoundA")); }
  return f;
}
}  // namespace detail

// hook LobbyThread_PushCmd with the filter; call from xikit_mod_init only. Returns XIKIT_OK or the kit's XIKIT_E_ code.
inline int install(const XikitHost *host, Filter f) {
  detail::filter() = f;
  return XI_HOOK(host, LobbyThread_PushCmd, &detail::push_hook, detail::previous());
}

// Each line the game fetches from the zone's event-message file: fn(n) runs first, then the game's own fetch. The
// manifest's declaration of 0x100962C0 (Acter_LookupTable10489908) has no return value but the game's function returns
// the line's text in EAX, so the hook is a stub that calls fn and then jumps to the game's code with every register
// as it found them (0x100962C0 reads no register at its entry: its first instruction loads [esp+4]).
typedef void (__cdecl *LineFn)(int n);
extern "C" LineFn xiaudio_line_fn;
extern "C" void *xiaudio_line_prev;
extern "C" void xiaudio_line_stub();
__asm__(".section .text$xiaudio_line,\"x\"\n\t.linkonce discard\n\t.globl _xiaudio_line_stub\n_xiaudio_line_stub:\n\t"
        "pushl %eax\n\tpushl %ecx\n\tpushl %edx\n\tpushl 16(%esp)\n\tcall *_xiaudio_line_fn\n\taddl $4, %esp\n\t"
        "popl %edx\n\tpopl %ecx\n\tpopl %eax\n\tjmp *_xiaudio_line_prev\n\t.text\n");
#define XIAUDIO_GLOBALS extern "C" { xiaudio::LineFn xiaudio_line_fn = nullptr; void *xiaudio_line_prev = nullptr; }
// call from xikit_mod_init only; the mod defines XIAUDIO_GLOBALS once at file scope (outside any namespace)
inline int on_dialogue_line(const XikitHost *host, LineFn fn) {
  xiaudio_line_fn = fn;
  return host->hook("Acter_LookupTable10489908", reinterpret_cast<void *>(&xiaudio_line_stub), &xiaudio_line_prev);
}

// a .wav file of the mod's own, now (asynchronous); false when winmm or the file cannot be used
inline bool play_wav(const char *path) {
  detail::PlaySoundFn p = detail::play_sound();
  return p && p(path, nullptr, 0x00020000u /* SND_FILENAME */ | 0x0001u /* SND_ASYNC */ | 0x0002u /* SND_NODEFAULT */);
}
inline void stop_wav() { if (detail::PlaySoundFn p = detail::play_sound()) p(nullptr, nullptr, 0); }

}  // namespace xiaudio
