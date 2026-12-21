// nameplates_core.cpp -- nameplates.cpp's rules file and the rule (its head says what they are); windows.h and stdio
// here, apart from the tree's headers
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include "xikit_mod.h"

static const XikitHost *g_host;
struct Rule { char name[32]; int has_colour; uint32_t rgb; char text[36]; };
static Rule g_rules[256]; static int g_nrules; static unsigned long long g_stamp_ft;

static unsigned long long file_stamp(const char *path) {
  WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d)) return 0;
  return ((unsigned long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
static void rules_path(char *p, size_t n) { snprintf(p, n, "%s\\nameplates.txt", g_host->dir ? g_host->dir : "."); }
static void load_rules(void) {
  char p[MAX_PATH]; rules_path(p, sizeof p);
  g_nrules = 0; FILE *f = fopen(p, "r"); if (!f) return;
  char line[256]; int bad = 0;
  while (fgets(line, sizeof line, f) && g_nrules < 256) {
    size_t l = strlen(line); while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
    if (!l || line[0] == '#') continue;
    char *a = strchr(line, '|'), *b = a ? strchr(a + 1, '|') : nullptr;
    if (!a || !b || a == line || a - line >= 32) { bad++; continue; }
    Rule &r = g_rules[g_nrules]; memset(&r, 0, sizeof r);
    memcpy(r.name, line, (size_t)(a - line));
    *b = 0; const char *c = a + 1;
    if (strcmp(c, "-")) {
      if (strlen(c) != 6) { bad++; continue; }
      char *end; unsigned long v = strtoul(c, &end, 16); if (*end) { bad++; continue; }
      r.has_colour = 1; r.rgb = (uint32_t)v;
    }
    snprintf(r.text, sizeof r.text, "%s", b + 1);
    g_nrules++;
  }
  fclose(f);
  g_host->log("nameplates.txt: %d rules%s", g_nrules, bad ? " (some lines not read: \"name|RRGGBB or -|text\")" : "");
}
// the rule for a name applied to a text and colour; 1 when one matched
static int apply(const char *name, const char *text_in, uint32_t colour_in, char *text_out, size_t n, uint32_t *colour_out) {
  snprintf(text_out, n, "%s", text_in ? text_in : ""); *colour_out = colour_in;
  for (int i = 0; i < g_nrules; i++) if (!strcmp(g_rules[i].name, name)) {
    if (g_rules[i].text[0]) snprintf(text_out, n < 36 ? n : 36, "%s", g_rules[i].text);
    if (g_rules[i].has_colour) *colour_out = (colour_in & 0xFF000000u) | (g_rules[i].rgb & 0xFFFFFFu);
    return 1;
  }
  return 0;
}
extern "C" __declspec(dllexport) int np_test_apply(const char *name, const char *text, uint32_t colour, char *out, int n, uint32_t *colour_out) {
  load_rules(); return apply(name, text, colour, out, (size_t)n, colour_out);
}
extern "C" void np_core_init(const XikitHost *host) { g_host = host; char p[MAX_PATH]; rules_path(p, sizeof p); g_stamp_ft = file_stamp(p); load_rules(); }
extern "C" int np_core_apply(const char *name, const char *text_in, uint32_t colour_in, char *text_out, int n, uint32_t *colour_out) { return apply(name, text_in, colour_in, text_out, (size_t)n, colour_out); }
extern "C" int np_core_count(void) { return g_nrules; }
extern "C" void np_core_frame(void) {   // every 60 frames: the file read again when it changed
  static unsigned frame; if (++frame % 60) return;
  char p[MAX_PATH]; rules_path(p, sizeof p); unsigned long long s = file_stamp(p);
  if (s != g_stamp_ft) { g_stamp_ft = s; load_rules(); }
}

