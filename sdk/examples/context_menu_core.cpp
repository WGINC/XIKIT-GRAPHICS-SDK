// context_menu_core.cpp -- context_menu.cpp's entries file (its head says what the mod does); windows.h and stdio here,
// apart from the tree's headers. context_menu.txt beside xikit.dll, a line per entry:
//   label|command line|help text
// e.g. `Check|/check <t>|Check the target`. The command line goes through the game's own command line, as typed (so
// <t>, <me>, /ws and the rest are the game's). Lines starting with # are notes. At most 9 entries are read (the menu
// holds at most 10 with at least one of the game's; context_menu.cpp keeps the total at 10).
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "xikit_mod.h"

static const XikitHost *g_host;
struct Entry { char label[32]; char line[200]; char help[96]; };
static Entry g_e[9]; static int g_n; static unsigned long long g_stamp;

static unsigned long long file_stamp(const char *path) {
  WIN32_FILE_ATTRIBUTE_DATA d; if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d)) return 0;
  return ((unsigned long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
static void path(char *p, size_t n) { snprintf(p, n, "%s\\context_menu.txt", g_host && g_host->dir ? g_host->dir : "."); }
static void load(void) {
  char p[MAX_PATH]; path(p, sizeof p);
  g_n = 0; FILE *f = fopen(p, "r"); if (!f) return;
  char line[512]; int bad = 0;
  while (fgets(line, sizeof line, f)) {
    size_t l = strlen(line); while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
    if (!l || line[0] == '#') continue;
    if (g_n == 9) { bad++; continue; }
    char *a = strchr(line, '|'), *b = a ? strchr(a + 1, '|') : nullptr;
    if (!a || a == line || a - line >= 32 || !a[1] || (b ? (size_t)(b - a - 1) : strlen(a + 1)) >= 200) { bad++; continue; }
    Entry &e = g_e[g_n]; memset(&e, 0, sizeof e);
    memcpy(e.label, line, (size_t)(a - line));
    if (b) { *b = 0; snprintf(e.help, sizeof e.help, "%s", b + 1); }
    snprintf(e.line, sizeof e.line, "%s", a + 1);
    g_n++;
  }
  fclose(f);
  if (g_host) g_host->log("context_menu.txt: %d entries%s", g_n, bad ? " (some lines not read: \"label|command|help\", at most 9)" : "");
}
extern "C" void cm_core_init(const XikitHost *host) { g_host = host; char p[MAX_PATH]; path(p, sizeof p); g_stamp = file_stamp(p); load(); }
extern "C" void cm_core_frame(void) {   // every 60 frames: the file read again when it changed
  static unsigned frame; if (++frame % 60) return;
  char p[MAX_PATH]; path(p, sizeof p); unsigned long long s = file_stamp(p);
  if (s != g_stamp) { g_stamp = s; load(); }
}
extern "C" int cm_core_count(void) { return g_n; }
extern "C" const char *cm_core_label(int i) { return i >= 0 && i < g_n ? g_e[i].label : ""; }
extern "C" const char *cm_core_line(int i) { return i >= 0 && i < g_n ? g_e[i].line : ""; }
extern "C" const char *cm_core_help(int i) { return i >= 0 && i < g_n ? g_e[i].help : ""; }
