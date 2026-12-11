// vanadiel_core.h -- the vanadiel mod's logic without the game: the Vana'diel date from the game's seconds, the moon,
// countdowns, alarms and the weather log (docs/WORLD_TIME_MAP.md, docs/VANADIEL_PLAN.md). Tested on Linux
// (kit/xikit/test/host.c, vdmod; and examples/vanadiel_core_test.cpp).
#pragma once
#include <stdint.h>

struct VdDate { int month, day, weekday, hour, minute, moon_phase, moon_pct, moon_waxing; };
// t: ntGameTimeGet's seconds. Each field as the game's own function computes it (WORLD_TIME_MAP.md 1); moon_pct as
// 0x10103BA0 (its float 2.3809524, rounded half away from zero), moon_waxing the days it climbs (d 4..45 of 84).
VdDate vd_date(uint32_t t);
// Real seconds until the next Vana'diel day, and until the start of Vana'diel hour h (a day is 3456 s, an hour 144 s).
int vd_secs_to_next_day(uint32_t t);
int vd_secs_to_hour(uint32_t t, int h);

// Names. The weekdays, their elements and the weather's names are the community's (Windower's resources, BG-Wiki:
// docs/WORLD_TIME_MAP.md 4), not the game's code, which maps a weekday only to its icon.
const char *vd_weekday_name(int w);
const char *vd_weekday_element(int w);
unsigned vd_weekday_color(int w);                 // the game's text colours, 0x80 full (MODULATE2X)
const char *vd_weather_name(int id);
unsigned vd_weather_color(int id);
const char *vd_moon_name(int phase);              // the game's phase index 0..11, Windower's names

// Alarms, one a line of the alarm file: words, any order, all must hold; "--" starts its label.
//   6:00 | 6 (the start of that hour)   20-4 (an hour range, wrapping)   firesday | day 0..7   moon 90+ | moon -10 | full | new
//   weather rain | weather 6   zone 100
// It rings when the line starts to hold (not while it keeps holding).
struct VdAlarm { int at_hour, at_minute, h_from, h_to, weekday, moon_min, moon_max, weather, zone; char label[64]; };
bool vd_parse_alarm(const char *line, VdAlarm *a, char *err, int n);
bool vd_alarm_holds(const VdAlarm &a, const VdDate &d, int weather, int zone);
void vd_alarm_text(const VdAlarm &a, char *out, int n);   // a line read back, for the list

// The weather log: one line each time a zone's weather is seen to change, "real_unix,vana_seconds,zone,weather".
struct VdSeen { uint32_t real, vt; int zone, weather; };
void vd_seen_line(const VdSeen &s, char *out, int n);
bool vd_seen_parse(const char *line, VdSeen *s);
// Per zone: how often each weather was seen (counts[20]), from the log's lines in order; each sighting counts once.
struct VdStats { int counts[20]; int total; };
void vd_stats_add(VdStats *st, const VdSeen &s, int zone);

// ---- what the mod's file cannot include itself (the game's headers and the standard library's do not mix):
// formatting, numbers, the clock, and the two files kept beside the mod
int vd_fmt(char *dst, int n, const char *fmt, ...);
// (7 Dec, the owner: "a timezone settable IRL clock ... (yours/square's/server's)", server's being Vana'diel's, as
// FFXIV's LT and ET) the real clocks' line: local time and Japan's (UTC+9 all year: Japan keeps no daylight saving),
// each shown or not, 24 or 12 hours. vd_now: the computer's local and UTC hour and minute (0 0 0 0 off Windows).
void vd_clock_line(char *out, int n, int lh, int lm, int uh, int um, int show_lt, int show_jst, int h12);
void vd_now(int *lh, int *lm, int *uh, int *um);
int vd_atoi(const char *s);
float vd_sin(float r); float vd_cos(float r); float vd_atan2(float y, float x); float vd_abs(float v); float vd_max(float a, float b);
// ---- (7 Dec, V2) the round minimap, as FFXIV's (VANADIEL_PLAN.md V2): pure geometry, so it is tested off the game.
// Screen coordinates (y down); map units 0..512 across the map image, y down (ximap::to_map). The view: the circle's
// centre (cx, cy) and radius r on screen; span the map units from the centre to the rim; rot the turn applied to map
// vectors (radians, clockwise on screen): 0 north up, -heading to put the player's facing up.
struct VdRing { float cx, cy, r, span, rot; };
// the zoom steps' spans (map units from the centre to the rim), step 1 (widest) to 5: 256, 160, 96, 64, 40 (choices)
float vd_zoom_span(int step);
// a map point seen from the player at (pmx, pmy): its screen place; returns 1 inside the circle less margin, else 0 with
// the place pinned to that inner edge (FFXIV keeps far markers on the rim)
int vd_ring_place(const VdRing &g, float pmx, float pmy, float mx, float my, float margin, float *sx, float *sy);
// the map image's texture coordinates (0..1) under a screen point of the circle
void vd_ring_uv(const VdRing &g, float pmx, float pmy, float sx, float sy, float *u, float *v);
// a map direction (dx, dy) turned to the screen: unit vector
void vd_ring_dir(const VdRing &g, float dx, float dy, float *ox, float *oy);
// the sun or moon's place on the rim for a Vana'diel time: 0:00 at the bottom, 6:00 right, 12:00 top, 18:00 left
// (a choice: the day's arc across the top); returns the unit vector
void vd_sun_dir(int hour, int minute, float *ox, float *oy);
int vd_round(float v);
uint32_t vd_now();

// ---- (8 Dec, the owner's requests) the clock bar, the daylight marker, the compass letters, the moon glyph
// A time as the owner asked: 12 hours "05:59:12PM" (midnight 12:..AM, noon 12:..PM), or 24 hours "17:59:12".
void vd_hms(char *out, int n, int h, int m, int s, int h12);
// The Vana'diel seconds within the minute: the game's counter runs 25 Vana'diel seconds a real second (an hour is 144
// real seconds, WORLD_TIME_MAP.md 1), so (t % 144) x 25 is the second of the hour; the minute is the game's own
// (0x10103B30). The game shows no seconds: these are derived, and step by 25 as the counter steps by one.
int vd_vt_second(uint32_t t);
// The computer's local and UTC time with seconds (all 0 off Windows).
void vd_now_hms(int *lh, int *lm, int *ls, int *uh, int *um, int *us);
// The daylight marker's place on the ring's left half (a choice of drawing): 0:00 at the bottom, 6:00 lower left,
// 12:00 at the left, 18:00 upper left, 24:00 at the top; the unit vector from the centre (screen, y down).
void vd_daylight_dir(int hour, int minute, float *ox, float *oy);
// The compass letter i (0 N, 1 E, 2 S, 3 W) on a ring turned as g: the top-left corner to draw a text box of
// tw x th pixels at so that its centre is on the letter's axis at radius rad from the centre.
void vd_compass_place(const VdRing &g, int i, float rad, float tw, float th, float *x, float *y);
// The moon glyph: on a row at height yf (-1 top .. 1 bottom) of a disc of radius 1, the lit span [x0, x1] for the
// moon's percent (vd_date's moon_pct, the game's 0x10103BA0) and whether it is waxing (lit on the right, as seen from
// the northern hemisphere: a choice of drawing) or waning (lit on the left). Returns false when nothing is lit there.
bool vd_moon_span(int pct, int waxing, float yf, float *x0, float *x1);                                  // real Unix seconds

// The alarms: kept in memory, saved to their file on each change. vd_alarms_check returns the index of an alarm that
// started to hold in this call (one a call; -1 none); at load each alarm counts as already holding, so none rings at start.
bool vd_alarms_load(const char *path);
bool vd_alarms_save(const char *path);
int vd_alarm_count();
const VdAlarm *vd_alarm_at(int i);
void vd_alarm_add(const VdAlarm &a);
bool vd_alarm_del(int i);
void vd_alarms_clear();
int vd_alarms_check(const VdDate &d, int weather, int zone);

// The weather log: read at start, one line added per sighting. A sighting is (zone, weather) once both have held for
// `quiet` calls in a row and differ from the last one logged. vd_log_frame returns true when it logged one.
int vd_log_load(const char *path);
bool vd_log_frame(const char *path, uint32_t vt, int zone, int weather, int quiet);
VdStats vd_log_stats(int zone);
// (8 Dec, the audit) when the widget looks its map up (the sub-map and the entry): on the first frame in a zone, then once each
// `every` frames (60, the old choice), whether a map was found or not. *looked_zone is the zone of the last lookup (start
// at -1); it is set here when true is returned.
bool vd_lookup_due(int *looked_zone, int zone, int frame, int every);
