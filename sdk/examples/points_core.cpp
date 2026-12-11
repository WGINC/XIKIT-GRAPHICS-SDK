// points_core.cpp -- see points_core.h
#include "points_core.h"
#include <stdio.h>
#include <string.h>

void pw_line_exp(char *o, size_t n, int now, int needed) {
  snprintf(o, n, "EXP %d/%d (TNL %d)", now, needed, needed > now ? needed - now : 0);
}
void pw_line_lp(char *o, size_t n, int lp, int merits, int merit_max) {
  snprintf(o, n, "LP %d/10000  Merits %d/%d", lp, merits, merit_max);
}
void pw_line_cp(char *o, size_t n, int cp, int jp, int spent) {
  snprintf(o, n, "CP %d/30000  JP %d/500 (spent %d)", cp, jp, spent);
}
void pw_line_unknown(char *o, size_t n, const char *what) { snprintf(o, n, "%s not known yet", what); }

void PwRate::reset() { n = 0; have = false; last_v = last_cap = last_key = 0; start_ms = 0; }
void PwRate::update(uint32_t t, int v, int cap, int key) {
  if (!have) { have = true; start_ms = t; last_v = v; last_cap = cap; last_key = key; n = 0; return; }
  int gain = 0;
  if (v > last_v) gain = v - last_v;
  else if (v < last_v && key > last_key) gain = (last_cap - last_v) + v;
  last_v = v; last_cap = cap; last_key = key;
  if (gain > 0) {
    if (n == kMax) { memmove(ev, ev + 1, sizeof(Ev) * (kMax - 1)); n--; }
    ev[n].t_ms = t; ev[n].gain = gain; n++;
  }
  uint32_t w = window_s * 1000u;                       // forget what left the window
  int k = 0; while (k < n && t - ev[k].t_ms > w) k++;
  if (k) { memmove(ev, ev + k, sizeof(Ev) * (n - k)); n -= k; }
}
bool PwRate::per_hour(uint32_t t, uint32_t min_span_s, int *out) const {
  if (!have) return false;
  uint32_t span = t - start_ms, w = window_s * 1000u;
  if (span < min_span_s * 1000u || !span) return false;
  if (span > w) span = w;
  double sum = 0; for (int i = 0; i < n; i++) if (t - ev[i].t_ms <= w) sum += ev[i].gain;
  if (out) *out = (int)(sum * 3600000.0 / span + 0.5);
  return true;
}
void pw_rate_text(char *o, size_t n, bool ok, int ph) {
  if (ok) snprintf(o, n, "%d/h", ph); else snprintf(o, n, "--/h");
}
void pw_rate_append(char *line, size_t n, bool ok, int ph, int window_min) {
  char rt[24]; pw_rate_text(rt, sizeof rt, ok, ph);
  size_t l = strlen(line); if (l < n) snprintf(line + l, n - l, "  %s (measured, %d min)", rt, window_min);
}
