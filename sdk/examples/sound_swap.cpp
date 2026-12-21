// sound_swap.cpp -- an example mod: list the sounds and music the game asks for, and swap them for your own.
// Build:  sdk/build_mod.sh sound_swap.dll sdk/examples/sound_swap.cpp
//
// Every sound request of the game passes LobbyThread_PushCmd (sdk/include/xikit_audio.hpp, docs/AUDIO.md section 7).
// This mod hooks it once:
// - sound_log = 1 writes each request to xikit.log: the command, its words, the music file's name, and whether an
//   event (a cutscene, a scene with an NPC: xistate::in_event) is running. That is how to find which sound number or
//   music file a scene plays.
// - swap holds rules, separated by commas (a text setting has no ';'):
//     n<number>=<file.wav>   a sound the game plays by number (command 2): dropped, and the .wav played instead
//     m<text>=<file>         a music or stream file whose name contains <text> (command 7): that file asked for instead;
//                            it must be in the game's own stream format (docs/AUDIO.md section 3)
//     l<zone>:<line>=<file.wav>  a line of dialogue: when the game fetches line <line> of zone <zone>'s event-message
//                            file (xiaudio::on_dialogue_line), the .wav plays (the game's text goes on as always)
//   e.g.  swap=n154=C:\voices\hello.wav,m040=C:\music\music040.bgw,l230:12=C:\voices\230_12.wav
// - line_log = 1 writes each dialogue line's zone and number to xikit.log: how to find the key for a voice clip.
// NOT RUN IN THE GAME (20 Dec): built offline only.
#include "xikit_sdk.hpp"
#include "xikit_state.hpp"
#include "xikit_audio.hpp"
#include <stdlib.h>

XIKIT_MOD_GLOBALS
XIAUDIO_GLOBALS
XIKIT_MOD_INFO("sound_swap", "1.0", 6, "lists the game's sound requests and swaps chosen ones for your own files")

static const XikitHost *g_host;
static int g_log;
struct Rule { char kind; int number, zone; char text[64]; char file[192]; };
static int g_line_log;
static Rule g_rules[16];
static int g_nrules;

static void parse(const char *s) {
  g_nrules = 0;
  while (*s && g_nrules < 16) {
    const char *end = strchr(s, ','); size_t n = end ? (size_t)(end - s) : strlen(s);
    const char *eq = (const char *)memchr(s, '=', n);
    if (eq && n > 2 && (s[0] == 'n' || s[0] == 'm' || s[0] == 'l')) {
      Rule &r = g_rules[g_nrules]; memset(&r, 0, sizeof r); r.kind = s[0];
      size_t kl = (size_t)(eq - s - 1), fl = n - (size_t)(eq - s) - 1;
      if (kl < sizeof r.text && fl < sizeof r.file && kl && fl) {
        memcpy(r.text, s + 1, kl); memcpy(r.file, eq + 1, fl);
        r.number = r.kind == 'n' ? atoi(r.text) : -1; r.zone = -1;
        if (r.kind == 'l') { const char *c = strchr(r.text, ':'); r.zone = atoi(r.text); r.number = c ? atoi(c + 1) : -1; }
        g_nrules++;
      }
    }
    s += n; if (*s == ',') s++;
  }
}

static bool filter(xiaudio::Request &r) {
  if (g_log) {
    if (r.cmd == xiaudio::play_stream)
      g_host->log("sound_swap: request 7 file '%s' words %d %d%s", r.file() ? r.file() : "", r.arg[1], r.arg[2], xistate::in_event() ? " (in an event)" : "");
    else
      g_host->log("sound_swap: request %d words %d %d %d %d%s", r.cmd, r.arg[0], r.arg[1], r.arg[2], r.arg[3], xistate::in_event() ? " (in an event)" : "");
  }
  for (int i = 0; i < g_nrules; i++) {
    const Rule &u = g_rules[i];
    if (u.kind == 'n' && r.cmd == xiaudio::play_number && r.arg[0] == u.number) {
      if (!xiaudio::play_wav(u.file)) g_host->log("sound_swap: could not play %s; the game's sound %d plays", u.file, u.number);
      else return false;
    }
    if (u.kind == 'm' && r.cmd == xiaudio::play_stream && r.file() && strstr(r.file(), u.text)) {
      if (g_log) g_host->log("sound_swap: '%s' asked for as %s", r.file(), u.file);
      r.set_file(u.file);
    }
  }
  return true;
}

static void __cdecl on_line(int n) {
  int z = xistate::zone();
  if (g_line_log) g_host->log("sound_swap: dialogue line %d of zone %d", n, z);
  for (int i = 0; i < g_nrules; i++)
    if (g_rules[i].kind == 'l' && g_rules[i].zone == z && g_rules[i].number == n && !xiaudio::play_wav(g_rules[i].file))
      g_host->log("sound_swap: could not play %s", g_rules[i].file);
}

static void read_settings() {
  char buf[256];
  g_log = g_host->setting_int("sound_log", 0);
  g_line_log = g_host->setting_int("line_log", 0);
  g_host->setting_string("swap", "", buf, sizeof buf);
  parse(buf);
  g_host->log("sound_swap: %d rule(s), log %s", g_nrules, g_log ? "on" : "off");
}

extern "C" __declspec(dllexport) void xikit_mod_settings(void) { read_settings(); }

extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host;
  if (host->version < 6) { host->log("sound_swap: needs kit API 6 (text settings); this kit has %u", host->version); return XIKIT_OK; }
  host->declare_int("sound_log", 0, 0, 1, "1: write each sound request of the game to xikit.log");
  host->declare_string("swap", "", 255, "rules, comma-separated: n<number>=<file.wav> replaces a numbered sound, m<text>=<file> a music file");
  host->declare_int("line_log", 0, 0, 1, "1: write each dialogue line's zone and number to xikit.log");
  read_settings();
  return xiaudio::install(host, filter) | xiaudio::on_dialogue_line(host, on_line);
}
