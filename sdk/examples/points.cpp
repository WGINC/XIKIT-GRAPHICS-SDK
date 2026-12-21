// points.cpp -- a points bar at the top centre of the screen, after the idea of Windower's PointWatch addon (the idea
// only; no code from it): experience, or limit points and merits at the top level, and capacity and job points of the
// main job, each with a rate per hour that this mod measures from the values changing. Build:
//   sdk/build_mod.sh points.dll sdk/examples/points.cpp sdk/examples/points_core.cpp
//
// Where the numbers come from (docs/RECORD.md 14; each from the game's own window code, both builds checked):
//   EXP now / needed   xistate::exp_points      0x10485644 / 0x10485646 (6AE818B4 0x104867F4 / 0x104867F6)
//   limit points, merits held and maximum   xistate::limit_points   block 0x10485826 (6AE818B4 0x104869D6), the game's
//                      getter 0x100991D0
//   capacity points, job points held and spent   xistate::job_points   table 0x10485830 (6AE818B4 0x104869E0), the
//                      game's getter 0x100991F0
//   the main job and its level   xistate::job(0, &level): the FIRST job pair of the player block. That the first pair
//                      is the main job is Ashita's lead, not read in the game's code (xikit_state.hpp).
// "Not known yet" is shown while the game's own getter says there is no data (the message that carries it has not come).
// The values arrive with the server's messages; whether they change between those messages (so whether a gain shows at
// once or at the next one) is not read. The rates are this mod's: gains seen over the window, per hour, shown labelled.
// (15 Dec, RECORD.md 14) The game has no level or flag that decides when limit points are shown: its limit/merit window
// needs only the block (the getter non-null). Bit 14 of the merit word only changes the colour of the game's EXP
// numbers (0x802060A0); pw_mode 3 follows it and pw_highlight draws the first line in that colour, named as the
// game's highlight, its meaning in play not known.
// What is a choice and not a game fact: the level at which the bar shows limit points instead of experience
// (pw_lp_level, 99) and capacity points (pw_cp_level, 99); the rate's minimum span (30 s); the outline.
// Hidden on the title and login (no player record: xistate::self_record()), with the interface hidden
// (xiui::interface_hidden) and during an event (a cutscene: the game's own flag xistate::in_event, as hotbar.cpp does).
// (10 Dec) EXP chains: the 0x02D handler (0x1009EB10, released from the security set 10 Dec) stores the message's two
// parameters at 0x10487020 / 0x10487024 and then calls the classifier 0x1009E700 from 0x1009EBD5 (docs/build_research/
// B13.md); this mod hooks the classifier and, on that call, for message pw_chain_msg (253) takes parameter pw_chain_param
// (2) as the chain number. Message 253 = "EXP chain #<number2>!" is Windower's resources' (a lead), so both are settings
// until the game run confirms them; the chain is shown for pw_chain_secs after it came (a choice).
// Settings in xikit_mods.ini: pw_* below. Compiled; not run in the game.
#include "xikit_sdk.hpp"
#include "xikit_ui.hpp"
#include "xikit_state.hpp"
#include "points_core.h"
extern "C" __declspec(dllimport) unsigned long __stdcall GetTickCount(void);   // kernel32 (windows.h clashes with the tree's types)
XIKIT_MOD_GLOBALS
XIKIT_MOD_INFO("points", "1", 4, "experience, limit, merit, capacity and job points with measured rates")

static const XikitHost *g_host;
static PwRate g_exp, g_lp, g_cp;
static int g_window_min;

static int S(const char *k, int d) { return g_host->setting_int(k, d); }

// the same dark outline as hotbar.cpp's text: black one pixel off in four directions, then the colour
static void otext(float x, float y, const char *s, unsigned color, float sc) {
  if (S("pw_outline", 1)) { const float o[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    for (auto &d : o) xiui::text(x + d[0], y + d[1], s, 0x80000000u, sc); }
  xiui::text(x, y, s, color, sc);
}

static void reset_all() { g_exp.reset(); g_lp.reset(); g_cp.reset(); }

// the rate's suffix for a tracker, labelled as this mod's own measurement
static void with_rate(char *line, size_t n, const PwRate &r, uint32_t now) {
  if (!S("pw_rate", 1)) return;
  int ph = 0; bool ok = r.per_hour(now, 30, &ph);
  pw_rate_append(line, n, ok, ph, g_window_min);
}

typedef uint32_t (__cdecl *ClassifyFn)(uint32_t, uint32_t, uint32_t);   // 0x1009E700: cdecl (actor, target, message), the class in al
static ClassifyFn prev_classify; static int g_chain = -1; static uint32_t g_chain_at;
static uint32_t __cdecl my_classify(uint32_t actor, uint32_t target, uint32_t msg) {
  uint32_t r = prev_classify(actor, target, msg);
  if ((uintptr_t)__builtin_return_address(0) == XI_GAME(0x1009EBDAu) && (msg & 0xFFFF) == (uint32_t)S("pw_chain_msg", 253)) {
    g_chain = *xikit::game<int32_t>(S("pw_chain_param", 2) == 1 ? 0x10487020u : 0x10487024u); g_chain_at = GetTickCount();
  }
  return r;
}

static xikit::fn<decltype(&Menu_DrawLayers)> prev_DrawLayers;
static void __thiscall my_DrawLayers(void *menus) {
  prev_DrawLayers(menus);
  if (!S("pw_show", 1)) return;
  if (!xistate::self_record()) { reset_all(); return; }                    // the title, login: no player
  int wmin = S("pw_window", 10); if (wmin != g_window_min) { g_window_min = wmin; g_exp.window_s = g_lp.window_s = g_cp.window_s = wmin * 60u; }
  uint32_t now = GetTickCount();
  int level = 0, job = xistate::job(0, &level);
  int en = 0, ed = 0, lp = 0, mh = 0, mm = 0, cp = 0, jp = 0, sp = 0;
  bool k_exp = xistate::exp_points(&en, &ed), k_lp = xistate::limit_points(&lp, &mh, &mm), k_cp = xistate::job_points(job, &cp, &jp, &sp);
  // the trackers watch whatever the game has delivered, shown or not: a gain in a cutscene counts
  if (k_exp) g_exp.update(now, en, ed, level); else g_exp.reset();
  if (k_lp) g_lp.update(now, lp, 10000, mh); else g_lp.reset();
  if (k_cp) g_cp.update(now, cp, 30000, jp + sp); else g_cp.reset();
  if (xiui::interface_hidden() || (S("pw_hide_event", 1) && xistate::in_event())) return;

  char l1[128] = "", l2[128] = "";
  int mode = S("pw_mode", 0);                                // 0 by level, 1 experience, 2 limit points, 3 by the game's highlight
  bool hl = xistate::merit_highlight();                      // (15 Dec) bit 14 of the merit word: the game's EXP numbers in another colour
  bool lpmode = mode == 2 || (mode == 0 && level >= S("pw_lp_level", 99)) || (mode == 3 && hl);
  if (S("pw_show_exp", 1)) {
    if (lpmode) { if (k_lp) pw_line_lp(l1, sizeof l1, lp, mh, mm); else pw_line_unknown(l1, sizeof l1, "LP"); if (k_lp) with_rate(l1, sizeof l1, g_lp, now); }
    else { if (k_exp) pw_line_exp(l1, sizeof l1, en, ed); else pw_line_unknown(l1, sizeof l1, "EXP"); if (k_exp) with_rate(l1, sizeof l1, g_exp, now); }
    if (g_chain >= 0 && now - g_chain_at < (uint32_t)S("pw_chain_secs", 60) * 1000u) {   // (10 Dec) the last chain
      size_t k = 0; while (l1[k]) k++;
      char t[24]; int v = g_chain, d = 0; char rev[12]; do { rev[d++] = (char)('0' + v % 10); v /= 10; } while (v && d < 11);
      const char *pre = "  chain #"; size_t j = 0; for (; pre[j]; j++) t[j] = pre[j]; while (d) t[j++] = rev[--d]; t[j] = 0;
      for (size_t q = 0; t[q] && k + 1 < sizeof l1; q++) l1[k++] = t[q]; l1[k] = 0;
    }
  }
  if (S("pw_show_cp", 1) && level >= S("pw_cp_level", 99)) {
    if (k_cp) { pw_line_cp(l2, sizeof l2, cp, jp, sp); with_rate(l2, sizeof l2, g_cp, now); } else pw_line_unknown(l2, sizeof l2, "CP");
  }
  float sc = S("pw_scale", 100) / 100.0f, ux = xiui::unit_x(), uy = xiui::unit_y();
  float cx = 320 * ux + S("pw_x", 0) * ux, y = S("pw_y", 4) * uy, row = 18 * sc;
  const char *ls[2] = { l1, l2 };
  for (const char *s : ls) {
    if (!s[0]) continue;
    // (15 Dec) the first line in the game's own highlight colour while the game uses it (pw_highlight, RECORD.md 14)
    uint32_t col = (s == l1 && hl && S("pw_highlight", 1)) ? xistate::kMeritHighlightColour : 0x80808080u;
    otext(cx - xiui::text_width(s) * sc / 2, y, s, col, sc);
    y += row;
  }
}

extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host;
  g_window_min = 10; g_exp.window_s = g_lp.window_s = g_cp.window_s = 600; reset_all();
  host->declare_int("pw_show", 1, 0, 1, "1: show the points bar");
  host->declare_int("pw_show_exp", 1, 0, 1, "1: the experience line (limit points and merits at the top level)");
  host->declare_int("pw_show_cp", 1, 0, 1, "1: the capacity and job points line (main job at pw_cp_level or more)");
  host->declare_int("pw_rate", 1, 0, 1, "1: a per-hour rate, measured by this mod from the values changing");
  host->declare_int("pw_window", 10, 1, 60, "the rate's rolling window, minutes");
  host->declare_int("pw_mode", 0, 0, 3, "0: limit points at pw_lp_level or more, else experience; 1: always experience; 2: always limit points; 3: limit points while the game highlights its EXP numbers (merit word bit 14; its meaning in play not known)");
  host->declare_int("pw_highlight", 1, 0, 1, "1: the first line in the game's own highlight colour (0x802060A0) while the game uses it for its EXP numbers");
  host->declare_int("pw_lp_level", 99, 1, 99, "a choice: the main level from which the bar shows limit points (mode 0)");
  host->declare_int("pw_cp_level", 99, 1, 99, "a choice: the main level from which the capacity and job points line shows");
  host->declare_int("pw_x", 0, -320, 320, "across: offset from the centre, in 640-wide interface units");
  host->declare_int("pw_y", 4, 0, 480, "down: from the top, in 480-high interface units");
  host->declare_int("pw_scale", 100, 50, 300, "text scale, percent");
  host->declare_int("pw_outline", 1, 0, 1, "1: a dark outline round the text");
  host->declare_int("pw_hide_event", 1, 0, 1, "1: hidden while an event (a cutscene) runs (the game's own event flag)");
  host->declare_int("pw_chain_secs", 60, 0, 600, "seconds the last EXP chain number shows after it came; 0 off");
  host->declare_int("pw_chain_msg", 253, 0, 4095, "the 0x02D message id of an EXP chain (Windower's 253: a lead until the game run)");
  host->declare_int("pw_chain_param", 2, 1, 2, "which of the message's two parameters is the chain number (a lead: 2)");
  if (host->hook("0x1009E700", (void *)my_classify, (void **)&prev_classify) != XIKIT_OK) host->log("points: the message classifier not hooked: no chain numbers");
  return XI_HOOK(host, Menu_DrawLayers, my_DrawLayers, prev_DrawLayers);
}
