// vanadiel_core.cpp -- see vanadiel_core.h
#include "vanadiel_core.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

VdDate vd_date(uint32_t t) {
  VdDate d;
  d.month = (int)((t % 1244160u) / 103680u);      // 0x10103A90
  d.day = (int)((t % 103680u) / 3456u);           // 0x10103AB0
  d.weekday = (int)((t % 27648u) / 3456u);        // 0x10103AE0
  d.hour = (int)((t % 3456u) / 144u);             // 0x10103B10
  d.minute = (int)((t % 144u) * 60u / 144u);      // 0x10103B30
  d.moon_phase = (int)((t / 3456u / 7u) % 12u);   // 0x10103B60
  int day84 = (int)((t / 3456u) % 84u);           // 0x10103BA0: (d - 4) x 2.3809524, +/- 0.5, then truncated
  float x = (float)(day84 - 4) * 2.3809523582458496f; x += x > 0.0f ? 0.5f : -0.5f;
  if (day84 < 4) d.moon_pct = (int)(-x);
  else if (day84 <= 46) d.moon_pct = (int)x;
  else d.moon_pct = 200 - (int)x;
  d.moon_waxing = day84 >= 4 && day84 < 46;
  return d;
}
int vd_secs_to_next_day(uint32_t t) { return (int)(3456u - t % 3456u); }
int vd_secs_to_hour(uint32_t t, int h) {
  int now = (int)(t % 3456u), at = ((h % 24 + 24) % 24) * 144;
  int s = at - now; if (s <= 0) s += 3456; return s;
}

// the weekdays 0..7 and their elements: Windower's days.lua and LandSandBoat's vana_time.h (DAYTYPE) agree on this order
static const char *k_days[8] = { "Firesday", "Earthsday", "Watersday", "Windsday", "Iceday", "Lightningday", "Lightsday", "Darksday" };
static const char *k_elems[8] = { "Fire", "Earth", "Water", "Wind", "Ice", "Lightning", "Light", "Dark" };
// colours in the game's text scale (0x80 = full): fire red, earth yellow, water blue, wind green, ice light blue,
// lightning violet, light white, dark grey-violet. A choice: no source gives the colours the game uses for the days
static const unsigned k_dcol[8] = { 0x80803020u, 0x80786A20u, 0x80284880u, 0x80307830u, 0x80507880u, 0x80703080u, 0x80808080u, 0x80504858u };
const char *vd_weekday_name(int w) { return w >= 0 && w < 8 ? k_days[w] : "?"; }
const char *vd_weekday_element(int w) { return w >= 0 && w < 8 ? k_elems[w] : "?"; }
unsigned vd_weekday_color(int w) { return w >= 0 && w < 8 ? k_dcol[w] : 0x80808080u; }

static const char *k_wx[20] = { "Fine patches", "Sunshine", "Clouds", "Fog", "Hot spells", "Heat waves", "Rain", "Squalls", "Dust storms",
  "Sand storms", "Winds", "Gales", "Snow", "Blizzards", "Thunder", "Thunderstorms", "Auroras", "Stellar glare", "Gloom", "Darkness" };   // Windower weather.lua (the client's English names)
const char *vd_weather_name(int id) { return id >= 0 && id < 20 ? k_wx[id] : "?"; }
// a weather of an element (4..19) takes that element's colour. The ids pair as the icon code does, (id - 4) / 2, in the
// order fire, water, earth, wind, ice, lightning, light, dark (0x102202B8's table 0x10385EF8 gives icons 0,5,3,2,1,4,6,7:
// Windower's element numbers for those): here as weekday indexes
static const int k_wx_day[8] = { 0, 2, 1, 3, 4, 5, 6, 7 };
unsigned vd_weather_color(int id) { return id >= 4 && id < 20 ? k_dcol[k_wx_day[(id - 4) / 2]] : 0x80808080u; }

// the game's phase index (0x10103B60: 12 steps of 7 days; its 0 holds the 0 % day and its 6 the 100 % day of
// 0x10103BA0) named as Windower's moon_phases.lua names ids 0..11
static const char *k_moon[12] = { "New Moon", "Waxing Crescent", "Waxing Crescent", "First Quarter Moon", "Waxing Gibbous", "Waxing Gibbous",
  "Full Moon", "Waning Gibbous", "Waning Gibbous", "Last Quarter Moon", "Waning Crescent", "Waning Crescent" };
const char *vd_moon_name(int phase) { return phase >= 0 && phase < 12 ? k_moon[phase] : "?"; }

static char low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static bool ieq(const char *a, const char *b) { while (*a && *b) if (low(*a++) != low(*b++)) return false; return !*a && !*b; }
static bool num(const char *s, int *v) { if (!*s) return false; int x = 0; for (; *s; s++) { if (*s < '0' || *s > '9') return false; x = x * 10 + (*s - '0'); } *v = x; return true; }

// one word (and what it takes) into z; false: not understood
static bool word(char **tok, int nt, int &i, VdAlarm &z) {
  const char *t = tok[i]; int v, w;
  const char *c = strchr(t, ':'), *dash = strchr(t, '-');
  if (c) {
    char h[8] = { 0 }; int k = (int)(c - t);
    if (k < 1 || k > 2) return false;
    memcpy(h, t, k);
    if (!num(h, &v) || !num(c + 1, &w) || v > 23 || w > 59) return false;
    z.at_hour = v; z.at_minute = w; return true;
  }
  if (dash && dash != t) {
    char h[8] = { 0 }; int k = (int)(dash - t);
    if (k > 2) return false;
    memcpy(h, t, k);
    if (!num(h, &v) || !num(dash + 1, &w) || v > 23 || w > 23) return false;
    z.h_from = v; z.h_to = w; return true;
  }
  if (num(t, &v)) { if (v > 23) return false; z.at_hour = v; z.at_minute = 0; return true; }
  for (int d = 0; d < 8; d++) if (ieq(t, k_days[d])) { z.weekday = d; return true; }
  if (ieq(t, "day")) { if (i + 1 >= nt || !num(tok[i + 1], &v) || v > 7) return false; z.weekday = v; i++; return true; }
  if (ieq(t, "full")) { z.moon_min = 90; return true; }
  if (ieq(t, "new")) { z.moon_max = 10; return true; }
  if (ieq(t, "moon")) {
    if (i + 1 >= nt) return false;
    const char *m = tok[++i]; size_t l = strlen(m); char b[8] = { 0 };
    if (ieq(m, "full")) { z.moon_min = 90; return true; }
    if (ieq(m, "new")) { z.moon_max = 10; return true; }
    if (l >= 2 && l < 6 && m[l - 1] == '+') { memcpy(b, m, l - 1); if (!num(b, &v) || v > 100) return false; z.moon_min = v; return true; }
    if (l >= 2 && l < 6 && m[0] == '-') { if (!num(m + 1, &v) || v > 100) return false; z.moon_max = v; return true; }
    return false;
  }
  if (ieq(t, "weather")) {
    if (i + 1 >= nt) return false;
    const char *m = tok[++i];
    if (num(m, &v)) { if (v >= 20) return false; z.weather = v; return true; }
    for (int x = 0; x < 20; x++) {
      char one[24]; int k = 0;
      for (; k_wx[x][k] && k_wx[x][k] != ' ' && k < 23; k++) one[k] = k_wx[x][k];
      one[k] = 0;                                        // a weather by its first word: "rain", "dust", "hot" ...
      if (ieq(m, one) || ieq(m, k_wx[x])) { z.weather = x; return true; }
    }
    return false;
  }
  if (ieq(t, "zone")) { if (i + 1 >= nt || !num(tok[i + 1], &v)) return false; z.zone = v; i++; return true; }
  return false;
}

bool vd_parse_alarm(const char *line, VdAlarm *a, char *err, int n) {
  VdAlarm z; z.at_hour = z.at_minute = z.h_from = z.h_to = z.weekday = z.moon_min = z.moon_max = z.weather = z.zone = -1; z.label[0] = 0;
  char buf[256]; snprintf(buf, sizeof buf, "%s", line);
  char *lab = strstr(buf, "--");
  if (lab) { *lab = 0; lab += 2; while (*lab == ' ') lab++; snprintf(z.label, sizeof z.label, "%s", lab); }
  char *tok[24]; int nt = 0;
  for (char *p = strtok(buf, " \t\r\n"); p && nt < 24; p = strtok(nullptr, " \t\r\n")) tok[nt++] = p;
  if (!nt) { snprintf(err, n, "empty"); return false; }
  for (int i = 0; i < nt; i++) {
    int at = i;
    if (!word(tok, nt, i, z)) { snprintf(err, n, "not understood: %s", tok[at]); return false; }
  }
  *a = z; return true;
}

bool vd_alarm_holds(const VdAlarm &a, const VdDate &d, int weather, int zone) {
  if (a.at_hour >= 0 && (d.hour != a.at_hour || d.minute < a.at_minute)) return false;
  if (a.h_from >= 0) { bool in = a.h_from <= a.h_to ? d.hour >= a.h_from && d.hour < a.h_to : d.hour >= a.h_from || d.hour < a.h_to; if (!in) return false; }
  if (a.weekday >= 0 && d.weekday != a.weekday) return false;
  if (a.moon_min >= 0 && d.moon_pct < a.moon_min) return false;
  if (a.moon_max >= 0 && d.moon_pct > a.moon_max) return false;
  if (a.weather >= 0 && weather != a.weather) return false;
  if (a.zone >= 0 && zone != a.zone) return false;
  return true;
}

void vd_alarm_text(const VdAlarm &a, char *out, int n) {
  char b[200] = ""; size_t k = 0;
#define ADD(...) k += snprintf(b + k, sizeof b - k, __VA_ARGS__)
  if (a.at_hour >= 0) ADD("%d:%02d ", a.at_hour, a.at_minute);
  if (a.h_from >= 0) ADD("%d-%d ", a.h_from, a.h_to);
  if (a.weekday >= 0) ADD("%s ", k_days[a.weekday]);
  if (a.moon_min >= 0) ADD("moon %d+ ", a.moon_min);
  if (a.moon_max >= 0) ADD("moon -%d ", a.moon_max);
  if (a.weather >= 0) ADD("%s ", k_wx[a.weather]);
  if (a.zone >= 0) ADD("zone %d ", a.zone);
#undef ADD
  if (k && b[k - 1] == ' ') b[--k] = 0;
  snprintf(out, n, a.label[0] ? "%s -- %s" : "%s", b, a.label);
}

void vd_seen_line(const VdSeen &s, char *out, int n) { snprintf(out, n, "%u,%u,%d,%d", s.real, s.vt, s.zone, s.weather); }
bool vd_seen_parse(const char *line, VdSeen *s) {
  unsigned r, v; int z, w;
  if (sscanf(line, "%u,%u,%d,%d", &r, &v, &z, &w) != 4 || w < 0 || w >= 20 || z < 0) return false;
  s->real = r; s->vt = v; s->zone = z; s->weather = w; return true;
}
void vd_stats_add(VdStats *st, const VdSeen &s, int zone) {
  if (s.zone != zone || s.weather < 0 || s.weather >= 20) return;
  st->counts[s.weather]++; st->total++;
}

// ---------------------------------------------------------------------------------------------- the mod's helpers
#include <stdarg.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <vector>
int vd_fmt(char *dst, int n, const char *fmt, ...) { va_list a; va_start(a, fmt); int r = vsnprintf(dst, n, fmt, a); va_end(a); return r; }
int vd_atoi(const char *s) { return atoi(s); }
float vd_sin(float r) { return sinf(r); }
float vd_cos(float r) { return cosf(r); }
float vd_atan2(float y, float x) { return atan2f(y, x); }
float vd_abs(float v) { return fabsf(v); }
float vd_max(float a, float b) { return a > b ? a : b; }
int vd_round(float v) { return (int)lroundf(v); }
uint32_t vd_now() { return (uint32_t)time(nullptr); }

struct AlarmState { VdAlarm a; bool was; };
static std::vector<AlarmState> g_al;
bool vd_alarms_load(const char *path) {
  g_al.clear(); FILE *f = fopen(path, "r"); if (!f) return false;
  char l[256]; while (fgets(l, sizeof l, f)) { VdAlarm a; char e[80]; if (l[0] != '#' && vd_parse_alarm(l, &a, e, sizeof e)) g_al.push_back({ a, true }); }
  fclose(f); return true;
}
bool vd_alarms_save(const char *path) {
  FILE *f = fopen(path, "w"); if (!f) return false;
  fprintf(f, "# the vanadiel mod's alarms, one a line: 6:00 firesday -- market   (words: 6:00, 20-4, a weekday, full, new, moon 90+, weather rain, zone 100)\n");
  for (auto &x : g_al) { char t[200]; vd_alarm_text(x.a, t, sizeof t); fprintf(f, "%s\n", t); }
  fclose(f); return true;
}
int vd_alarm_count() { return (int)g_al.size(); }
const VdAlarm *vd_alarm_at(int i) { return i >= 0 && i < (int)g_al.size() ? &g_al[i].a : nullptr; }
void vd_alarm_add(const VdAlarm &a) { g_al.push_back({ a, true }); }
bool vd_alarm_del(int i) { if (i < 0 || i >= (int)g_al.size()) return false; g_al.erase(g_al.begin() + i); return true; }
void vd_alarms_clear() { g_al.clear(); }
int vd_alarms_check(const VdDate &d, int weather, int zone) {
  int rang = -1;
  for (size_t i = 0; i < g_al.size(); i++) { bool h = vd_alarm_holds(g_al[i].a, d, weather, zone); if (h && !g_al[i].was && rang < 0) rang = (int)i; g_al[i].was = h; }
  return rang;
}

static std::vector<VdSeen> g_seen;
static int g_lz = -1, g_lw = -1, g_cz = -1, g_cw = -1, g_q;
int vd_log_load(const char *path) {
  g_seen.clear(); FILE *f = fopen(path, "r"); if (!f) return 0;
  char l[128]; VdSeen s; while (fgets(l, sizeof l, f)) if (vd_seen_parse(l, &s)) g_seen.push_back(s);
  fclose(f);
  if (!g_seen.empty()) { g_lz = g_seen.back().zone; g_lw = g_seen.back().weather; }
  return (int)g_seen.size();
}
bool vd_log_frame(const char *path, uint32_t vt, int zone, int weather, int quiet) {
  if (zone <= 0 || weather < 0 || weather >= 20) { g_cz = -1; return false; }
  if (zone != g_cz || weather != g_cw) { g_cz = zone; g_cw = weather; g_q = 0; return false; }
  if (++g_q != quiet) return false;
  if (zone == g_lz && weather == g_lw) return false;
  g_lz = zone; g_lw = weather;
  VdSeen s = { vd_now(), vt, zone, weather }; g_seen.push_back(s);
  if (path) { FILE *f = fopen(path, "a"); if (f) { char l[64]; vd_seen_line(s, l, sizeof l); fprintf(f, "%s\n", l); fclose(f); } }
  return true;
}
VdStats vd_log_stats(int zone) { VdStats st = {}; for (auto &s : g_seen) vd_stats_add(&st, s, zone); return st; }

static void hm(char *o, int n, int h, int m, int h12) {
  if (h12) vd_fmt(o, n, "%d:%02d %s", (h + 11) % 12 + 1, m, h < 12 ? "a.m." : "p.m.");
  else vd_fmt(o, n, "%d:%02d", h, m);
}
void vd_clock_line(char *out, int n, int lh, int lm, int uh, int um, int show_lt, int show_jst, int h12) {
  char a[24] = "", b[24] = ""; out[0] = 0;
  if (show_lt) hm(a, sizeof a, lh, lm, h12);
  if (show_jst) hm(b, sizeof b, (uh + 9) % 24, um, h12);
  if (show_lt && show_jst) vd_fmt(out, n, "LT %s   JST %s", a, b);
  else if (show_lt) vd_fmt(out, n, "LT %s", a);
  else if (show_jst) vd_fmt(out, n, "JST %s", b);
}
void vd_now(int *lh, int *lm, int *uh, int *um) {
#ifdef _WIN32
  SYSTEMTIME l, u; GetLocalTime(&l); GetSystemTime(&u); *lh = l.wHour; *lm = l.wMinute; *uh = u.wHour; *um = u.wMinute;
#else
  *lh = *lm = *uh = *um = 0;
#endif
}

float vd_zoom_span(int step) { static const float k[5] = { 256, 160, 96, 64, 40 }; if (step < 1) step = 1; if (step > 5) step = 5; return k[step - 1]; }
static void turn2(float x, float y, float a, float *ox, float *oy) { float c = vd_cos(a), s = vd_sin(a); *ox = x * c - y * s; *oy = x * s + y * c; }
int vd_ring_place(const VdRing &g, float pmx, float pmy, float mx, float my, float margin, float *sx, float *sy) {
  float dx = (mx - pmx) / g.span * g.r, dy = (my - pmy) / g.span * g.r, tx, ty; turn2(dx, dy, g.rot, &tx, &ty);
  float l2 = tx * tx + ty * ty, lim = g.r - margin; int in = 1;
  if (lim > 0 && l2 > lim * lim) { float l = 1.0f; for (int k = 0; k < 20; k++) l = 0.5f * (l + l2 / l); tx *= lim / l; ty *= lim / l; in = 0; }
  *sx = g.cx + tx; *sy = g.cy + ty; return in;
}
void vd_ring_uv(const VdRing &g, float pmx, float pmy, float sx, float sy, float *u, float *v) {
  float mx, my; turn2(sx - g.cx, sy - g.cy, -g.rot, &mx, &my);
  *u = (pmx + mx * g.span / g.r) / 512.0f; *v = (pmy + my * g.span / g.r) / 512.0f;
}
void vd_ring_dir(const VdRing &g, float dx, float dy, float *ox, float *oy) {
  float tx, ty; turn2(dx, dy, g.rot, &tx, &ty); float l2 = tx * tx + ty * ty, l = 1.0f;
  if (l2 <= 0) { *ox = 0; *oy = -1; return; } for (int k = 0; k < 20; k++) l = 0.5f * (l + l2 / l); *ox = tx / l; *oy = ty / l;
}
void vd_sun_dir(int hour, int minute, float *ox, float *oy) {
  float f = (hour + minute / 60.0f) / 24.0f, th = 1.5707963f - f * 6.2831853f; *ox = vd_cos(th); *oy = vd_sin(th);
}

// (8 Dec) the clock bar, the daylight marker, the compass letters, the moon glyph: see vanadiel_core.h
void vd_hms(char *out, int n, int h, int m, int s, int h12) {
  h = ((h % 24) + 24) % 24;
  if (h12) vd_fmt(out, n, "%02d:%02d:%02d%s", (h + 11) % 12 + 1, m, s, h < 12 ? "AM" : "PM");
  else vd_fmt(out, n, "%02d:%02d:%02d", h, m, s);
}
int vd_vt_second(uint32_t t) { return (int)((t % 144u) * 25u % 60u); }
void vd_now_hms(int *lh, int *lm, int *ls, int *uh, int *um, int *us) {
#ifdef _WIN32
  SYSTEMTIME l, u; GetLocalTime(&l); GetSystemTime(&u);
  *lh = l.wHour; *lm = l.wMinute; *ls = l.wSecond; *uh = u.wHour; *um = u.wMinute; *us = u.wSecond;
#else
  *lh = *lm = *ls = *uh = *um = *us = 0;
#endif
}
void vd_daylight_dir(int hour, int minute, float *ox, float *oy) {
  float f = (hour + minute / 60.0f) / 24.0f, a = f * 3.14159265f;   // 0 at the bottom, pi/2 at the left, pi at the top
  *ox = -vd_sin(a); *oy = vd_cos(a);
}
void vd_compass_place(const VdRing &g, int i, float rad, float tw, float th, float *x, float *y) {
  static const float dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
  float ox, oy; vd_ring_dir(g, dx[i & 3], dy[i & 3], &ox, &oy);
  *x = g.cx + ox * rad - tw / 2; *y = g.cy + oy * rad - th / 2;
}
bool vd_moon_span(int pct, int waxing, float yf, float *x0, float *x1) {
  if (yf <= -1 || yf >= 1) return false;
  float w = sqrtf(1 - yf * yf), k = (pct < 0 ? 0 : pct > 100 ? 100 : pct) / 100.0f, t = w * (1 - 2 * k);   // the terminator
  if (waxing) { *x0 = t; *x1 = w; } else { *x0 = -w; *x1 = -t; }
  return *x1 - *x0 > 1e-4f;
}

bool vd_lookup_due(int *looked_zone, int zone, int frame, int every) {
  if (*looked_zone != zone || (every > 0 && frame % every == 0)) { *looked_zone = zone; return true; }
  return false;
}
