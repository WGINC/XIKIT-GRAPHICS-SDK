// vanadiel_core_test.cpp -- vanadiel_core on Linux: g++ -std=c++17 -o t vanadiel_core_test.cpp vanadiel_core.cpp && ./t
#include "vanadiel_core.h"
#include <stdio.h>
#include <string.h>
static int fails;
static void check(bool c, const char *w) { printf("%s: %s\n", c ? "ok" : "FAIL", w); if (!c) fails++; }
int main() {
  // every field in range over three years, and the moon: 0 % on day 4 of 84 and 100 % on day 46, as 0x10103BA0
  bool ranges = true; for (uint32_t t = 0; t < 3u * 1244160u; t += 97) { VdDate d = vd_date(t);
    ranges &= d.month < 12 && d.day < 30 && d.weekday < 8 && d.hour < 24 && d.minute < 60 && d.moon_phase < 12 && d.moon_pct >= 0 && d.moon_pct <= 100; }
  check(ranges, "1. every field in range over three Vana'diel years");
  check(vd_date(4 * 3456).moon_pct == 0 && vd_date(46 * 3456).moon_pct == 100 && vd_date(0).moon_pct == 10 && vd_date(83 * 3456).moon_pct == 12, "2. moon: day 4 0 %, day 46 100 %, day 0 10 %, day 83 12 %");
  check(!strcmp(vd_moon_name(vd_date(4 * 3456).moon_phase), "New Moon") && !strcmp(vd_moon_name(vd_date(46 * 3456).moon_phase), "Full Moon"), "3. the 0 % day is in phase New Moon, the 100 % day in Full Moon");
  VdDate d = vd_date(3456u * 5u + 144u * 13u + 72u);
  check(d.weekday == 5 && d.hour == 13 && d.minute == 30 && !strcmp(vd_weekday_name(5), "Lightningday"), "4. day 5 13:30 is Lightningday");
  check(vd_secs_to_next_day(3456u * 2u + 10u) == 3446 && vd_secs_to_hour(144u * 5u, 6) == 144 && vd_secs_to_hour(144u * 6u, 6) == 3456, "5. countdowns");
  VdAlarm a; char e[80];
  check(vd_parse_alarm("6:00 firesday -- market", &a, e, 80) && a.at_hour == 6 && a.weekday == 0 && !strcmp(a.label, "market"), "6. parse 6:00 firesday -- market");
  VdDate f = vd_date(144u * 6u); check(vd_alarm_holds(a, f, 0, 0) && !vd_alarm_holds(a, vd_date(144u * 7u), 0, 0), "7. it holds at 6:00 on Firesday, not at 7:00");
  check(vd_parse_alarm("20-4 moon 90+ weather rain zone 100", &a, e, 80) && a.h_from == 20 && a.h_to == 4 && a.moon_min == 90 && a.weather == 6 && a.zone == 100, "8. parse a range, moon, weather and zone");
  VdDate n = vd_date(46u * 3456u + 144u * 22u); check(vd_alarm_holds(a, n, 6, 100) && !vd_alarm_holds(a, n, 6, 101) && !vd_alarm_holds(a, vd_date(46u * 3456u + 144u * 12u), 6, 100), "9. the range wraps past midnight; zone and hour checked");
  check(vd_parse_alarm("full new weather dust", &a, e, 80) && a.moon_min == 90 && a.moon_max == 10 && a.weather == 8, "10. full, new, a weather by its first word");
  check(!vd_parse_alarm("6:00 sometimesday", &a, e, 80) && strstr(e, "sometimesday"), "11. an unknown word is refused and named");
  char txt[200]; vd_parse_alarm("6 -- wake", &a, e, 80); vd_alarm_text(a, txt, sizeof txt); check(!strcmp(txt, "6:00 -- wake"), "12. an alarm read back");
  VdSeen s = { 1765000000u, 123456u, 100, 6 }, r; char l[64]; vd_seen_line(s, l, 64);
  check(vd_seen_parse(l, &r) && r.zone == 100 && r.weather == 6 && r.vt == 123456u && !vd_seen_parse("x,1,2,3", &r) && !vd_seen_parse("1,2,3,25", &r), "13. the weather log's line, and bad lines refused");
  VdStats st = {}; VdSeen a1 = { 1, 1, 100, 6 }, a2 = { 2, 2, 100, 1 }, a3 = { 3, 3, 101, 6 }; vd_stats_add(&st, a1, 100); vd_stats_add(&st, a2, 100); vd_stats_add(&st, a3, 100);
  check(st.total == 2 && st.counts[6] == 1 && st.counts[1] == 1, "14. the statistics count only the zone asked for");
  check(vd_weather_color(6) == vd_weekday_color(2) && vd_weather_color(1) == 0x80808080u, "15. rain takes water's colour; sunshine none");
  { char c[64]; vd_clock_line(c, 64, 11, 41, 16, 41, 1, 1, 0); check(!strcmp(c, "LT 11:41   JST 1:41"), "16. clocks: 16:41 UTC is 1:41 in Japan (UTC+9, past midnight)");
    vd_clock_line(c, 64, 0, 5, 15, 5, 1, 0, 1); check(!strcmp(c, "LT 12:05 a.m."), "17. a 12-hour local clock, midnight as 12 a.m.");
    vd_clock_line(c, 64, 13, 0, 3, 0, 0, 1, 1); check(!strcmp(c, "JST 12:00 p.m."), "18. Japan alone, noon as 12 p.m."); }
  { // (7 Dec, V2) the round minimap's geometry
    VdRing g = { 100, 100, 50, 96, 0 }; float x, y, u, v;
    check(vd_ring_place(g, 200, 200, 200, 152, 4, &x, &y) && vd_abs(x - 100) < 1e-3f && vd_abs(y - 75) < 1e-3f, "19. north up: 48 map units north is half the radius up");
    check(!vd_ring_place(g, 200, 200, 500, 200, 4, &x, &y) && vd_abs(x - 146) < 1e-2f && vd_abs(y - 100) < 1e-3f, "20. a far point is pinned to the rim less the margin, on its bearing");
    VdRing r = g; r.rot = -1.5707963f;           // facing east (heading 90 degrees): east turned to the top
    check(vd_ring_place(r, 200, 200, 248, 200, 4, &x, &y) && vd_abs(x - 100) < 1e-3f && vd_abs(y - 75) < 1e-3f, "21. turned with the facing: what is ahead is up");
    vd_ring_uv(r, 200, 200, 100, 75, &u, &v); check(vd_abs(u - 248 / 512.0f) < 1e-5f && vd_abs(v - 200 / 512.0f) < 1e-5f, "22. the texture under a screen point is the map point placed there");
    float ox, oy; vd_ring_dir(r, 0, -1, &ox, &oy); check(vd_abs(ox + 1) < 1e-4f && vd_abs(oy) < 1e-4f, "23. north on the turned ring is to the left when facing east");
    vd_sun_dir(12, 0, &ox, &oy); float ax, ay; vd_sun_dir(6, 0, &ax, &ay);
    check(vd_abs(ox) < 1e-4f && vd_abs(oy + 1) < 1e-4f && vd_abs(ax - 1) < 1e-4f && vd_abs(ay) < 1e-4f, "24. the sun: noon at the top, 6:00 on the right");
    check(vd_zoom_span(0) == 256 && vd_zoom_span(3) == 96 && vd_zoom_span(9) == 40, "25. zoom steps clamped to 1-5");
  }
  { // (8 Dec) the clock bar's times, the daylight marker, the compass letters, the moon glyph
    char c[32];
    vd_hms(c, 32, 17, 59, 12, 1); check(!strcmp(c, "05:59:12PM"), "26. 12 hours: 17:59:12 is 05:59:12PM");
    vd_hms(c, 32, 0, 5, 9, 1); bool mid = !strcmp(c, "12:05:09AM"); vd_hms(c, 32, 12, 0, 0, 1); bool noon = !strcmp(c, "12:00:00PM");
    vd_hms(c, 32, 11, 59, 59, 1); bool am = !strcmp(c, "11:59:59AM"); check(mid && noon && am, "27. midnight 12:..AM, noon 12:..PM, 11:59:59AM");
    vd_hms(c, 32, 7, 3, 4, 0); check(!strcmp(c, "07:03:04"), "28. 24 hours: 07:03:04");
    check(vd_vt_second(0) == 0 && vd_vt_second(1) == 25 && vd_vt_second(12) == 0 && vd_vt_second(143) == 35 && vd_date(143).minute == 59,
          "29. Vana'diel seconds: 25 a real second; 143 s into the hour is 59:35");
    float ox, oy; bool dl = true;
    vd_daylight_dir(0, 0, &ox, &oy); dl &= vd_abs(ox) < 1e-4f && vd_abs(oy - 1) < 1e-4f;
    vd_daylight_dir(12, 0, &ox, &oy); dl &= vd_abs(ox + 1) < 1e-4f && vd_abs(oy) < 1e-4f;
    vd_daylight_dir(6, 0, &ox, &oy); dl &= vd_abs(ox + 0.70710678f) < 1e-4f && vd_abs(oy - 0.70710678f) < 1e-4f;
    vd_daylight_dir(18, 0, &ox, &oy); dl &= vd_abs(ox + 0.70710678f) < 1e-4f && vd_abs(oy + 0.70710678f) < 1e-4f;
    bool left = true; for (int h = 0; h < 24; h++) for (int m = 0; m < 60; m += 7) { vd_daylight_dir(h, m, &ox, &oy); left &= ox <= 1e-5f; }
    check(dl && left, "30. the daylight marker: 0:00 bottom, 6:00 lower left, 12:00 left, 18:00 upper left; always on the left half");
    VdRing g = { 100, 100, 50, 96, 0 }; float x, y;
    vd_compass_place(g, 0, 40, 10, 16, &x, &y); bool n = vd_abs(x - 95) < 1e-3f && vd_abs(y - 52) < 1e-3f;
    vd_compass_place(g, 1, 40, 10, 16, &x, &y); bool e2 = vd_abs(x - 135) < 1e-3f && vd_abs(y - 92) < 1e-3f;
    check(n && e2, "31. compass letters north up: N's box centred 40 above the centre, E's 40 to the right (the box's middle, not its top, on the axis)");
    VdRing r = g; r.rot = -1.5707963f;              // facing east: north turns to the left, east to the top
    vd_compass_place(r, 0, 40, 10, 16, &x, &y); bool tn = vd_abs(x + 5 - 60) < 1e-3f && vd_abs(y + 8 - 100) < 1e-3f;
    vd_compass_place(r, 1, 40, 10, 16, &x, &y); bool te = vd_abs(x + 5 - 100) < 1e-3f && vd_abs(y + 8 - 60) < 1e-3f;
    check(tn && te, "32. compass letters turned with the map: facing east, N on the left axis, E on the top axis");
    float a0, a1; bool full = vd_moon_span(100, 1, 0, &a0, &a1) && vd_abs(a0 + 1) < 1e-4f && vd_abs(a1 - 1) < 1e-4f;
    bool nw = !vd_moon_span(0, 1, 0, &a0, &a1) && !vd_moon_span(0, 0, 0.5f, &a0, &a1);
    bool half_wax = vd_moon_span(50, 1, 0, &a0, &a1) && vd_abs(a0) < 1e-4f && vd_abs(a1 - 1) < 1e-4f;
    bool half_wan = vd_moon_span(50, 0, 0, &a0, &a1) && vd_abs(a0 + 1) < 1e-4f && vd_abs(a1) < 1e-4f;
    bool cres = vd_moon_span(25, 1, 0, &a0, &a1) && vd_abs(a0 - 0.5f) < 1e-4f && vd_abs(a1 - 1) < 1e-4f;
    check(full && nw && half_wax && half_wan && cres, "33. the moon glyph: full lit across, new dark, half lit on the right waxing and on the left waning, 25 % a crescent");
  }
  { // (8 Dec) the lookup: once on entering a zone, then each 60 frames; a zone with no map is not looked up every frame
    int z = -1, n = 0; for (int f = 1; f <= 180; f++) n += vd_lookup_due(&z, 100, f, 60);       // frames 1 (entry), 60, 120, 180
    int n2 = 0; for (int f = 181; f <= 239; f++) n2 += vd_lookup_due(&z, 100, f, 60);           // none: 60 not reached
    check(n == 4 && n2 == 0 && z == 100, "34. map lookup: 4 in 180 frames (entry, 60, 120, 180), none in the next 59");
    check(vd_lookup_due(&z, 101, 241, 60) && !vd_lookup_due(&z, 101, 242, 60), "35. a zone change looks up at once, and not again the next frame");
  }
  printf(fails ?"FAILED (%d)\n" : "ALL OK\n", fails); return fails != 0;
}
