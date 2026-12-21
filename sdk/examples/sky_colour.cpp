// sky_colour.cpp -- (15 Dec, Prishe TODO 4.9; XIKit docs/SKY.md) the sky dome's colours: each of its 8 keys set or
// left to the game, and one tint over all of them.
// Build: sdk/build_mod.sh sky_colour.dll sdk/examples/sky_colour.cpp
//
// What the game does (SKY.md, read 15 Dec by disassembly of 6A995428 and the gate-passed tree/src/SkyDome.cpp):
//   - the two sky draws, Sky_DrawDome 0x1003D9A0 and Sky_DrawDomeViewCentered 0x1003DB60 (cdecl, no arguments; both in
//     the manifests of every build the kit knows), read the record S = [[g_pXiZone 0x1065CB04] + 0x18] + 0x4C and skip
//     the sky when [zone+0x18] is null; the dome is drawn when the byte S+0x12 (its segments) is above 2;
//   - S+0x20..+0x3F are the 8 keys' colours, bottom to top, each a dword of bytes R, G, B, A in that order: the draws
//     copy each through Color_CopySwapRB 0x1003E2A0 (dst[2] = src[0], dst[1] = src[1], dst[0] = src[2], dst[3] = src[3],
//     read 15 Dec) and then set the clear colour from the copy of key 0 as (dst[2], dst[1], dst[0]) = (R, G, B); so the
//     colour behind everything is key 0's whenever the dome is drawn.
// Who writes S is not read (SKY.md "Not known"): the mod does not keep its own values in S. It changes the 8 colours
// just before each draw and puts the game's back right after, so whatever writes S later finds its own values.
// Tested offline (kit/xikit/test, mode envmod): the game's own Sky_DrawDome run through the hook (with too few segments
// for a dome, so the changed colours are not drawn there), the game's values back after it, and the colour sum.
// Not run in the game.
#include "xikit_sdk.hpp"
XIKIT_MOD_GLOBALS
XIKIT_MOD_INFO("sky_colour", "1", 4, "the sky dome's 8 colours, each set or the game's, and a tint over them")

static const XikitHost *g_host;
static int S(const char *k, int d) { return g_host->setting_int(k, d); }
static const char *kKeys[8] = { "sk_key0", "sk_key1", "sk_key2", "sk_key3", "sk_key4", "sk_key5", "sk_key6", "sk_key7" };

// the record S, or null (no zone, or the zone has no sky)
static uint8_t *sky_record() {
  uint8_t *zone = *xikit::game<uint8_t *>(0x1065CB04u);                  // g_pXiZone
  if (!zone) return nullptr;
  uint8_t *p = *reinterpret_cast<uint8_t **>(zone + 0x18);
  return p ? p + 0x4C : nullptr;
}
// a setting's 0xRRGGBB as S stores it (bytes R, G, B, then the game's alpha byte)
static uint32_t stored(uint32_t rgb, uint32_t game) {
  return (game & 0xFF000000u) | ((rgb >> 16) & 0xFF) | (((rgb >> 8) & 0xFF) << 8) | ((rgb & 0xFF) << 16);
}
// the 8 colours the mod wants, from the game's (exported for the test)
extern "C" __declspec(dllexport) void sk_compute(const uint32_t game[8], uint32_t out[8], const int set[8], int tint) {
  for (int i = 0; i < 8; i++) {
    uint32_t c = set[i] >= 0 ? stored((uint32_t)set[i], game[i]) : game[i];
    if (tint != 0xFFFFFF) {
      uint32_t t = stored((uint32_t)tint, 0), o = c & 0xFF000000u;
      for (int sh = 0; sh < 24; sh += 8) o |= (((c >> sh) & 0xFF) * ((t >> sh) & 0xFF) / 255u) << sh;
      c = o;
    }
    out[i] = c;
  }
}
extern "C" { __declspec(dllexport) volatile long sk_applied; }    // draws the mod changed (for the test)

struct Swap {
  uint32_t *keys = nullptr; uint32_t keep[8];
  Swap() {
    if (!S("sk_on", 1)) return;
    int set[8], any = 0, tint = S("sk_tint", 0xFFFFFF);
    for (int i = 0; i < 8; i++) { set[i] = S(kKeys[i], -1); any |= set[i] >= 0; }
    if (!any && tint == 0xFFFFFF) return;
    uint8_t *s = sky_record(); if (!s) return;
    keys = reinterpret_cast<uint32_t *>(s + 0x20);
    for (int i = 0; i < 8; i++) keep[i] = keys[i];
    uint32_t want[8]; sk_compute(keep, want, set, tint);
    for (int i = 0; i < 8; i++) keys[i] = want[i];
    sk_applied++;
  }
  ~Swap() { if (keys) for (int i = 0; i < 8; i++) keys[i] = keep[i]; }
};
static xikit::fn<decltype(&Sky_DrawDome)> prev_Dome;
static xikit::fn<decltype(&Sky_DrawDomeViewCentered)> prev_Centered;
static int __cdecl my_Dome(void) { Swap s; return prev_Dome(); }
static int __cdecl my_Centered(void) { Swap s; return prev_Centered(); }

extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host;
  host->declare_int("sk_on", 1, 0, 1, "1: the colours below are drawn");
  static const char *help[8] = {
    "the sky's lowest key colour, 0xRRGGBB, or -1 for the game's; also the colour behind everything while the dome is drawn",
    "key 1's colour (-1: the game's)", "key 2's colour (-1: the game's)", "key 3's colour (-1: the game's)",
    "key 4's colour (-1: the game's)", "key 5's colour (-1: the game's)", "key 6's colour (-1: the game's)",
    "the highest key's colour (-1: the game's)" };
  for (int i = 0; i < 8; i++) host->declare_int(kKeys[i], -1, -1, 0xFFFFFF, help[i]);
  host->declare_int("sk_tint", 0xFFFFFF, 0, 0xFFFFFF, "0xRRGGBB multiplied into all 8 colours after the above (0xFFFFFF leaves them)");
  int r = XI_HOOK(host, Sky_DrawDome, my_Dome, prev_Dome);
  r |= XI_HOOK(host, Sky_DrawDomeViewCentered, my_Centered, prev_Centered);
  if (r) host->log("sky_colour: a sky draw not hooked on this build: that draw keeps the game's colours");
  return 0;
}
