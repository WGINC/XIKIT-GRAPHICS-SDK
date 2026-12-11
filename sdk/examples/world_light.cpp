// world_light.cpp -- an example mod: the zone's fog (distance, colour, off) and its ambient light.
// Build:  sdk/build_mod.sh world_light.dll sdk/examples/world_light.cpp
//
// Where (gate-verified source in tree/src/EnvLight.cpp):
// - Env_ComputeFog (0x10189120): (env, &colour, &end, &start, kind) -> the fog colour (0xRRGGBB, from the zone's
//   floats * 255), its end and start distances (the zone's values times a factor of the time of day, 0x101892B0),
//   end kept above start; without a zone record (env -0x1C != 1) white, 400 and 0; with no data (env +0x18 == 0)
//   0x808080, 400 and 300. Callers: XiZone_DrawElement, ZoneMap_DrawMeshById, XiZone::GetFog, 0x1017DE20.
// - Env_ComputeAmbient (0x10188E00): (env, &colour, kind) -> 0x00RRGGBB with 128 = 1.0 (the PS2's colour scale), from
//   the floats at env +0x104 (kind 0, Env_GetAmbientColorPtr) or env +0x84 (kind 1, Env_GetColorPtr84); 0xFFFFFFFF
//   without a zone record. Env_ComputeAmbientFloat4 (0x10188FA0) gives kind 0 as floats. Callers: the zone's draw
//   (XiZone_Draw, XiZone_DrawElement, ZoneMap_DrawMeshById) and XiZone::GetAmbient.
// What colour +0x84 lights is not read here: it is called the light colour below only as a label.
//
// Settings (percent, 100 the game's): fog_distance (both distances), fog_r, fog_g, fog_b (the fog colour's channels),
// fog_off (1: start and end pushed to 100000), ambient (kind 0 and the float version), light (kind 1). The values
// the game hands back as "no zone record" (white fog, ambient 0xFFFFFFFF) keep their colour; distances still scale.
//
// (2 Dec, Prishe PHOTO_MODE.md G6; CLIENT_LIBRARY L25) time_of_day and weather, for drawing only: nothing the server
// sent is changed, and the game's own weather number (0x10485FE0) and clock (0x1065CB18) are not written.
// - The time the light is blended for. Zone_GetClock (0x10189C60, disassembly; tree/src/EnvKeys.cpp, gate PASS) hands
//   out [g_pXiZone 0x1065CB04] + 0x1C8 when [g_pCamera 0x104568FC] + 9 is set and that value is 0 or more (`jl`:
//   signed), otherwise the game's clock [0x1065CB18]; ret 4. Its seven callers are all the environment's key code
//   (0x10189CB2 .. 0x1018A4B6: Env_FindPrevKey, WeatherRes_FindAtOrBefore, 0x10189F20, 0x1018A0F0,
//   Env_BlendTimeOfDay). ZoneMap_UpdateOrbit (0x10187720) takes the same clock as its argument (0x10187714 pushes
//   [0x1065CB18]), prefers +0x1C8 the same way (without the +9 test), and turns it into the angle
//   clock x (1/5184000) x 6.283 (the floats at 0x103367D0 and 0x10329D2C) for the zone's two light positions. Units
//   (the code): 3600 a minute and 216000 an hour (Time_GetModulo216000Div3600, and 0x1018BF50 multiplies hours by
//   216000), a day 5184000 (Env_BlendTimeOfDay wraps by 0x4F1A00); WeatherRes_GetTimeKey reads a record's name HHMM
//   in those units. +0x1C8 is -1 from XiZone's constructor (0x1018B195) and the zone reset (0x1018B641); no writer of
//   another value was found by the scan of [g_pXiZone] + 0x1C8 (so who uses the game's own override is not known).
//   time_of_day (minutes after midnight; -1 the game's): the mod hooks both readers and, when the game's own
//   override is not in effect, gives them the game's clock with its time of day replaced (its whole days kept):
//   Zone_GetClock's result, ZoneMap_UpdateOrbit's argument. The game's override, when set, still wins in both.
// - The weather drawn. Each frame Acter_UpdateFrame (0x10096640) calls 0x1009F2F0 (at 0x10096BBE), which, when the
//   weather message's flag 0x104807F6 is set, takes the weather number (0x104807F0), finds its four-character name
//   in the zone's table, [XiZone + 0x1D8] + 4 x number (0x1018BB10, ret 4; 20 entries, the bound of 0x1018BB20), and
//   hands it to the zone's SetWeather (0x101874F0: thiscall (name, time, fade), ret 0xC; it does the same to the
//   next map at +4; with fade 0 and a different current name ([[map + 0x10] + 0x10], 0x101880B0) it releases the
//   current blends at once; then makes a YmCombineWeather (0x1018A7A0) of the name, which looks the name up in the
//   zone's "weat" resource and, when it is missing, logs it and takes "suny", 0x1018A849..0x1018A866). weather
//   (0..19; -1 the game's): the mod hooks Acter_UpdateFrame and after the game's own frame calls that same pair
//   with fade 0 whenever the zone's current name is not the chosen one (once per change: a name the zone cannot
//   take is not asked for again every frame). So a weather message from the server is applied by the game and
//   replaced in the same frame. Back at -1 it puts on the game's weather number at 0x10485FE0 (which the frame code
//   writes from the message, 0x1009F33A) the same way. Whether the weather's rain or snow effects follow the blend
//   (they may be scheduled elsewhere) is for a run to show.
//
// Tested offline (kit/xikit/test, mode envmod): the game's own Env_ComputeFog and Env_ComputeAmbient on an
// environment object, their outputs read back; (2 Dec) the game's own Zone_GetClock with and without the game's
// override, and its weather calls on a zone object built for the test. Not yet run in the game.
#include "xikit_sdk.hpp"
XIKIT_MOD_GLOBALS

static const XikitHost *g_host;
static int pc(const char *k) { return g_host->setting_int(k, 100); }
static unsigned scale_ch(unsigned v, int p, unsigned cap) { unsigned long long x = (unsigned long long)v * (unsigned)p / 100; return (unsigned)(x > cap ? cap : x); }

static xikit::fn<decltype(&Env_ComputeFog)> prev_Fog;
static void __thiscall my_Fog(void *env, uint32_t *colour, float *end, float *start, int kind) {
  prev_Fog(env, colour, end, start, kind);
  if (g_host->setting_int("fog_off", 0)) { if (start) *start = 100000.0f; if (end) *end = 100001.0f; return; }
  int d = pc("fog_distance");
  if (d != 100) { if (start) *start = *start * d / 100.0f; if (end) *end = *end * d / 100.0f; if (start && end && *end <= *start) *end = *start + 1.0f; }
  if (colour && *colour != 0xFFFFFFFFu) {
    unsigned c = *colour;
    *colour = (c & 0xFF000000u) | scale_ch((c >> 16) & 0xFF, pc("fog_r"), 255) << 16 | scale_ch((c >> 8) & 0xFF, pc("fog_g"), 255) << 8 | scale_ch(c & 0xFF, pc("fog_b"), 255);
  }
}
static xikit::fn<decltype(&Env_ComputeAmbient)> prev_Amb;
static uint32_t *__thiscall my_Amb(char *env, uint32_t *out, int kind) {
  uint32_t *r = prev_Amb(env, out, kind);
  int p = kind == 1 ? pc("light") : pc("ambient");
  if (out && *out != 0xFFFFFFFFu && p != 100) {
    unsigned c = *out;
    *out = (c & 0xFF000000u) | scale_ch((c >> 16) & 0xFF, p, 255) << 16 | scale_ch((c >> 8) & 0xFF, p, 255) << 8 | scale_ch(c & 0xFF, p, 255);
  }
  return r;
}
static xikit::fn<decltype(&Env_ComputeAmbientFloat4)> prev_Amb4;
static float *__thiscall my_Amb4(char *env, float *out) {
  float *r = prev_Amb4(env, out);
  int p = pc("ambient");
  if (out && p != 100) for (int i = 0; i < 3; i++) out[i] = out[i] * p / 100.0f;
  return r;
}

// ---- time of day (see the top)
static const int kDay = 5184000, kMinute = 3600;
static bool game_override(void) {                            // Zone_GetClock's own condition for XiZone + 0x1C8
  uint8_t *cam = *reinterpret_cast<uint8_t *volatile *>(XI_GAME(0x104568FCu)), *zone = *reinterpret_cast<uint8_t *volatile *>(XI_GAME(0x1065CB04u));
  return cam && zone && cam[9] && *reinterpret_cast<int32_t *>(zone + 0x1C8) >= 0;
}
static int32_t held_clock(int32_t clock, int tod) {          // the clock's whole days, then tod minutes
  int32_t m = clock % kDay; if (m < 0) m += kDay;
  return clock - m + tod * kMinute;
}
static xikit::fn<decltype(&Zone_GetClock)> prev_Clock;
static void __stdcall my_Clock(int *out) {
  prev_Clock(out);
  int tod = g_host->setting_int("time_of_day", -1);
  if (out && tod >= 0 && !game_override()) *out = held_clock(*out, tod);
}
static xikit::fn<decltype(&ZoneMap_UpdateOrbit)> prev_Orbit;
static void __thiscall my_Orbit(void *map, int clock) {
  int tod = g_host->setting_int("time_of_day", -1);
  uint8_t *zone = *reinterpret_cast<uint8_t *volatile *>(XI_GAME(0x1065CB04u));
  if (tod >= 0 && !(zone && *reinterpret_cast<int32_t *>(zone + 0x1C8) >= 0)) clock = held_clock(clock, tod);
  prev_Orbit(map, clock);
}
// ---- weather (see the top)
typedef uint32_t (__thiscall *WxName)(void *, int);
typedef uint32_t (__thiscall *WxCur)(void *);
typedef uint8_t (__thiscall *WxSet)(void *, uint32_t, int, int);
static void *g_wx_zone; static int g_wx_w = -1; static uint32_t g_wx_cur; static bool g_wx_ours;
static void weather_apply(void) {
  uint8_t *zone = *reinterpret_cast<uint8_t *volatile *>(XI_GAME(0x1065CB04u));
  int w = g_host->setting_int("weather", -1);
  if (w < 0 && !g_wx_ours) return;
  if (!zone || !*reinterpret_cast<void **>(zone + 0x1D8)) return;
  int pick = w;
  if (w < 0) { pick = *reinterpret_cast<uint16_t *>(XI_GAME(0x10485FE0u)); g_wx_ours = false; if (pick >= 20) return; }
  else g_wx_ours = true;
  WxName name_of = reinterpret_cast<WxName>(XI_GAME(0x1018BB10u)); WxCur cur_of = reinterpret_cast<WxCur>(XI_GAME(0x101880B0u));
  uint32_t name = name_of(zone, pick), cur = cur_of(zone);
  if (cur == name) { g_wx_zone = zone; g_wx_w = w; g_wx_cur = cur; return; }
  if (zone == g_wx_zone && w == g_wx_w && cur == g_wx_cur) return;            // asked already; the zone kept another
  reinterpret_cast<WxSet>(XI_GAME(0x101874F0u))(zone, name, 0, 0);
  g_wx_zone = zone; g_wx_w = w; g_wx_cur = cur_of(zone);
  char a[5], b[5]; memcpy(a, &name, 4); a[4] = 0; memcpy(b, &g_wx_cur, 4); b[4] = 0;
  g_host->log("world_light: weather %d (%s) asked of the zone%s; its current name now %s", pick, a, w < 0 ? " (the game's own again)" : "", g_wx_cur ? b : "(none)");
}
static xikit::fn<decltype(&Acter_UpdateFrame)> prev_Upd;
static undefined4 __cdecl my_Upd(void) { undefined4 r = prev_Upd(); weather_apply(); return r; }

extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host;
  host->declare_int("fog_distance", 100, 10, 1000, "percent of the game's fog start and end distances");
  host->declare_int("fog_r", 100, 0, 200, "percent of the fog colour's red");
  host->declare_int("fog_g", 100, 0, 200, "percent of the fog colour's green");
  host->declare_int("fog_b", 100, 0, 200, "percent of the fog colour's blue");
  host->declare_int("fog_off", 0, 0, 1, "1: no fog (start and end at 100000)");
  host->declare_int("ambient", 100, 0, 300, "percent of the zone's ambient light");
  host->declare_int("light", 100, 0, 300, "percent of the zone's second light colour (Env_ComputeAmbient kind 1)");
  int r = XI_HOOK(host, Env_ComputeFog, my_Fog, prev_Fog);
  r |= XI_HOOK(host, Env_ComputeAmbient, my_Amb, prev_Amb);
  r |= XI_HOOK(host, Env_ComputeAmbientFloat4, my_Amb4, prev_Amb4);
  host->declare_int("time_of_day", -1, -1, 1439, "-1: the game's; else the time of day the light is drawn for, minutes after midnight");
  host->declare_int("weather", -1, -1, 19, "-1: the game's; else the weather drawn (0 fine 1 suny 2 clod 3 mist 4 dryw 5 heat 6 rain 7 squl 8 dust 9 sand 10 wind 11 stom 12 snow 13 bliz 14 thdr 15 bolt 16 aura 17 ligt 18 fogd 19 dark)");
  if (XI_HOOK(host, Zone_GetClock, my_Clock, prev_Clock) != XIKIT_OK || XI_HOOK(host, ZoneMap_UpdateOrbit, my_Orbit, prev_Orbit) != XIKIT_OK)
    host->log("world_light: Zone_GetClock or ZoneMap_UpdateOrbit not hooked: time_of_day may do nothing");
  if (XI_HOOK(host, Acter_UpdateFrame, my_Upd, prev_Upd) != XIKIT_OK) host->log("world_light: Acter_UpdateFrame not hooked: weather does nothing");
  return r;
}
