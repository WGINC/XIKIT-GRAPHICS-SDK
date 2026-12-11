// points_core_test.cpp -- points_core on Linux: g++ -std=c++17 -o t points_core_test.cpp points_core.cpp && ./t
#include "points_core.h"
#include <stdio.h>
#include <string.h>
static int fails;
static void check(bool c, const char *w) { printf("%s: %s\n", c ? "ok" : "FAIL", w); if (!c) fails++; }
int main() {
  char s[96];
  pw_line_exp(s, sizeof s, 12345, 44000); check(!strcmp(s, "EXP 12345/44000 (TNL 31655)"), "1. EXP line");
  pw_line_exp(s, sizeof s, 5, 3); check(!strcmp(s, "EXP 5/3 (TNL 0)"), "2. TNL never negative");
  pw_line_lp(s, sizeof s, 4500, 12, 30); check(!strcmp(s, "LP 4500/10000  Merits 12/30"), "3. LP line");
  pw_line_cp(s, sizeof s, 12000, 150, 2100); check(!strcmp(s, "CP 12000/30000  JP 150/500 (spent 2100)"), "4. CP line");
  pw_line_unknown(s, sizeof s, "EXP"); check(!strcmp(s, "EXP not known yet"), "5. unknown");
  PwRate r; r.window_s = 600; r.reset(); int ph = -1;
  r.update(0, 1000, 44000, 50); check(!r.per_hour(10000, 30, &ph), "6. no rate before the minimum span");
  r.update(60000, 1600, 44000, 50);                        // +600 in 60 s -> 36000/h
  check(r.per_hour(60000, 30, &ph) && ph == 36000, "7. +600 in 60 s is 36000/h");
  r.update(120000, 1500, 44000, 50);                       // EXP lost: not a gain
  check(r.per_hour(120000, 30, &ph) && ph == 18000, "8. a loss adds nothing (600 in 120 s)");
  r.update(180000, 500, 44000, 51);                        // level up: (44000 - 1500) + 500 = 43000
  check(r.per_hour(180000, 30, &ph) && ph == (int)((600 + 43000) * 3600.0 / 180 + 0.5), "9. a level-up counts the part to the cap and the new value");
  r.update(900000, 500, 45000, 51);                        // 12 min later: the old gains left the 10 min window
  check(r.per_hour(900000, 30, &ph) && ph == 0, "10. gains older than the window are forgotten; the span is the window");
  r.reset(); check(!r.per_hour(5000, 0, &ph) && r.n == 0, "11. reset forgets");
  r.update(0, 100, 10000, 3); r.update(1000, 50, 10000, 2); r.update(2000, 80, 10000, 2);
  check(r.per_hour(2000, 1, &ph) && ph == 54000, "12. a fall with the key lower (points spent) moves the baseline: +30 in 2 s");
  pw_rate_text(s, sizeof s, false, 0); check(!strcmp(s, "--/h"), "13. no rate text");
  pw_rate_text(s, sizeof s, true, 1234); check(!strcmp(s, "1234/h"), "14. rate text");
  strcpy(s, "EXP 1/2 (TNL 1)"); pw_rate_append(s, sizeof s, true, 900, 10); check(!strcmp(s, "EXP 1/2 (TNL 1)  900/h (measured, 10 min)"), "15. the rate is labelled as measured");
  printf("%s\n", fails ? "FAILED" : "all passed"); return fails ? 1 : 0;
}
