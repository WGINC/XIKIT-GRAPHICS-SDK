// nameplates.cpp -- (14 Dec, Prishe build plan 5.8; XIKit build_research/B9.md 2) a character's nameplate in your own
// colour and words, on your screen only.
//
// What the game does (B9.md 2, 6A995428 and 6AE818B4 at the same addresses): CXiSkeletonActor::DrawNameIfVisible
// (0x100D0880; thiscall, this = the actor, 5 arguments, ret 0x14: the point, the text, the scale, the colour dword, a
// second colour) draws the nameplate through Actor_DrawWorldText; the text is the game's 256-byte copy, of which the draw
// reads at most 36 bytes. The colour dword comes from 0x1008DB40 (the colour table, `menu    ncol`) with the alpha rules
// already folded in; 0x80 a channel is the game's normal (0x80808080 its default), the alpha in the top byte.
//
// nameplates.txt (beside xikit.dll), a line per character: `name|colour|text`
//   name    the character's name as the game holds it (exact, case and all)
//   colour  six hex digits RRGGBB in the game's scale (80 is its normal brightness, FF about twice), or "-" to keep the
//           game's; only the three colour bytes are replaced, the game's alpha is kept
//   text    the words to show instead of the name, or empty to keep the name; cut at 35 bytes
// Lines starting with '#' are notes. The file is read again when it changes (every 60 frames). np_on=0 turns it off.
// Tested offline (kit/xikit/test, mode ctmod): the rules applied to given names, texts and colours. Not run in the game.
#include "xikit_sdk.hpp"
#include "xikit_state.hpp"
XIKIT_MOD_GLOBALS
XIKIT_MOD_INFO("nameplates", "1", 5, "your own colour and words on a character's nameplate (nameplates.txt)")

static const XikitHost *g_host;
// nameplates_core.cpp (windows.h and stdio there: beside the tree's headers they clash)
extern "C" void np_core_init(const XikitHost *host);
extern "C" int np_core_apply(const char *name, const char *text_in, uint32_t colour_in, char *text_out, int n, uint32_t *colour_out);
extern "C" int np_core_count(void);
extern "C" void np_core_frame(void);

static xikit::fn<decltype(&CXiSkeletonActor::DrawNameIfVisible)> prev_Name;
static void __thiscall my_Name(void *self, bits32 *pos, char *text, float scale, uint32_t colour, uint32_t c2) {
  if (!np_core_count() || !g_host->setting_int("np_on", 1)) { prev_Name(self, pos, text, scale, colour, c2); return; }
  char nm[32]; void *rec = xistate::actor_record(self); nm[0] = 0; if (rec) xistate::record_name(rec, nm, sizeof nm);
  char t[256]; uint32_t c;
  if (nm[0] && np_core_apply(nm, text, colour, t, (int)sizeof t, &c)) { prev_Name(self, pos, t, scale, c, c2); return; }
  prev_Name(self, pos, text, scale, colour, c2);
}
extern "C" __declspec(dllexport) void xikit_mod_frame(void *) { np_core_frame(); }
extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host;
  host->declare_int("np_on", 1, 0, 1, "1: nameplates.txt's colours and words on the characters it names (your screen only)");
  np_core_init(host);
  int r = XI_HOOK(host, CXiSkeletonActor::DrawNameIfVisible, my_Name, prev_Name);
  if (r) host->log("DrawNameIfVisible not hooked (%d): nothing changes", r);
  return 0;
}
