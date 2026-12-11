// points_core.h -- the points mod's logic without the game: the bar's lines and the rates measured from the values'
// changes. Tested on Linux (points_core_test.cpp). Nothing here reads the game: points.cpp passes the numbers in.
#pragma once
#include <stdint.h>
#include <stddef.h>

// The bar's lines. A value the game has not delivered yet is not shown as a number: the line says "not known yet".
void pw_line_exp(char *out, size_t n, int now, int needed);                    // "EXP 12345/44000 (TNL 31655)"
void pw_line_lp(char *out, size_t n, int lp, int merits, int merit_max);       // "LP 4500/10000  Merits 12/30"
void pw_line_cp(char *out, size_t n, int cp, int jp, int spent);               // "CP 12000/30000  JP 150/500 (spent 2100)"
void pw_line_unknown(char *out, size_t n, const char *what);                   // "EXP not known yet"

// A rate measured by this mod: the gains seen in the last `window_s` seconds, per hour. It sees only the values the game
// shows, at the times the mod looks, so it is the mod's measurement, not a figure the game gives.
// update(t_ms, value, cap, key): value is the point count shown; cap the number the game draws it against (EXP: the
// level's total; limit points 10000; capacity points 30000); key a counter that rises when the count rolls over (EXP:
// the level; limit points: the merits held; capacity points: job points held plus spent). A rise of value is a gain.
// A fall with the key risen is a roll-over: the gain is (the previous cap - the previous value) + value. A fall with
// the key not risen (EXP lost, or points spent) is not a gain: the baseline moves, nothing is added.
// reset() forgets everything (no player, the data not there). Set window_s before update.
struct PwRate {
  enum { kMax = 256 };
  struct Ev { uint32_t t_ms; int gain; };
  Ev ev[kMax]; int n;                   // gains, oldest first
  bool have; int last_v, last_cap, last_key;
  uint32_t start_ms;                    // when the baseline was taken
  uint32_t window_s;
  void reset();
  void update(uint32_t t_ms, int value, int cap, int key);
  // Per hour over min(window, time since the baseline); false until `min_span_s` seconds have passed since the baseline
  // (a choice: a rate from a few seconds is not shown).
  bool per_hour(uint32_t t_ms, uint32_t min_span_s, int *out) const;
};
// "1234/h", or "--/h" when not measurable yet
void pw_rate_text(char *out, size_t n, bool ok, int per_hour);
// appends "  1234/h (measured, 10 min)" (or "--/h") to line: the label says the rate is this mod's own measurement
void pw_rate_append(char *line, size_t n, bool ok, int per_hour, int window_min);
