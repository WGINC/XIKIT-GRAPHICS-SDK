// vanadiel.cpp -- Vana'diel at a glance, in the game's own look: a clock window (the game's window frame, font, weekday
// and weather icons) with the day, the moon and the weather; alarms; a log of the weather seen in each zone; a minimap
// drawn with the game's own map; a compass. docs/VANADIEL_PLAN.md (VT2-VT6), docs/WORLD_TIME_MAP.md. Build:
//   sdk/build_mod.sh vanadiel.dll sdk/examples/vanadiel.cpp sdk/examples/vanadiel_core.cpp
//
// Sources: the time, the calendar and the weather are the game's own (xikit_state.hpp vana_seconds, weather); the
// weekdays' names and elements and the weather's names are the community's (Windower's resources; the game's icon tables
// agree: WORLD_TIME_MAP.md 4); the map, its image, the grid and the icons are the game's (xikit_map.hpp). Choices, each
// a setting: where things are drawn, their colours, and the weather log's 3 s of quiet before a sighting counts.
// The heading's zero is not known from the code: /vana calibrate, facing a target, fixes it (vd_turn).
// Not yet run in the game.
//
// /vana            show or hide the clock          /vana log       the weather seen here
// /vana clocks     the clock bar on or off         /vana side      the clock bar left or right
// /vana map        the minimap                     /vana compass   the compass
// /vana alarm add 6:00 firesday -- market   /vana alarm list   /vana alarm del 2   /vana alarm clear
// /vana calibrate  (facing your target)            /vana flip      (if the compass turns the wrong way)
// /vana now        the date in the chat log        /vana weather   this zone's weather so far, in the chat log
// /vana zoom in|out|1-5   the widget's zoom        /vana north   the widget turned with you, or north up
// /vana style      the one round widget (2, the default) or the separate clock, minimap and compass (1)
// (8 Dec, the audit: the last two lines were in the command and not in this list; the list is the command's own, below)
// vd_show (bare /vana) shows or hides the clock in both styles: in style 2 the clock bar and the widget, in style 1 the clock.
#include "xikit_sdk.hpp"
#include "xikit_state.hpp"
#include "xikit_ui.hpp"
#include "xikit_cmd.hpp"
#include "xikit_map.hpp"
#include "vanadiel_core.h"
XIKIT_MOD_GLOBALS
XIKIT_MOD_INFO("vanadiel", "1", 4, "the Vana'diel clock, alarms, a weather log, a minimap and a compass, in the game's own look")

enum : unsigned { FVF_XYZRHW = 0x004, FVF_DIFFUSE = 0x040, TOP_SELECTARG1 = 2, TA_DIFFUSE = 0, BLEND_SRCALPHA = 5, BLEND_INVSRCALPHA = 6, CULL_NONE = 1, TEXF_LINEAR = 2 };   // d3d8.h
static const XikitHost *g_host;
static int S(const char *k, int d) { return g_host->setting_int(k, d); }
static char g_alarm_path[300], g_log_path[300];

// ------------------------------------------------------------------------------------------- echo to the chat log
// (tests) what was said last, and how many lines; vd_dry=1 logs a line instead of running it
static char g_last_say[200]; static int g_says;
static void say(const char *text) {
  char line[200]; vd_fmt(line, sizeof line, "/echo %s", text); vd_fmt(g_last_say, sizeof g_last_say, "%s", text); g_says++;
  if (S("vd_dry", 0)) g_host->log("vanadiel: %s", line); else xiui::run_line(line);
}
#define SAY(...) do { char sb_[180]; vd_fmt(sb_, sizeof sb_, __VA_ARGS__); say(sb_); } while (0)

// ------------------------------------------------------------------------------------------- alarms
static char g_ringing[80]; static int g_ring_frames;
static void alarms_check(const VdDate &d, int wx, int zone) {
  if (!S("vd_alarms", 1)) return;
  int k = vd_alarms_check(d, wx, zone); if (k < 0) return;
  const VdAlarm *a = vd_alarm_at(k); char t[200]; vd_alarm_text(*a, t, sizeof t);
  vd_fmt(g_ringing, sizeof g_ringing, "%s", a->label[0] ? a->label : t); g_ring_frames = 600;
  SAY("[Vana'diel] %s (%s %d:%02d)", g_ringing, vd_weekday_name(d.weekday), d.hour, d.minute);
}

// ------------------------------------------------------------------------------------------- the weather log
// a sighting counts once the zone and the weather have held for vd_log_quiet frames (a choice: 180, about 3 s), so the
// values a zone change passes through are not logged (vanadiel_core: vd_log_frame)
static void log_frame(uint32_t vt, int zone, int wx) { vd_log_frame(g_log_path, vt, zone, wx, S("vd_log_quiet", 180)); }
static VdStats stats_for(int zone) { return vd_log_stats(zone); }

// ------------------------------------------------------------------------------------------- drawing
// (8 Dec, the owner: "some minimap graphics occasionally disappear and reappear") Two causes in this code, both fixed:
// 1. The buffer of our marks held 3000 vertices and tri() dropped every triangle past that, silently. The widget queued
//    its three rim rings (3 x 64 x 2 triangles = 1152 vertices), then a 24-triangle disc (72 vertices) for each record
//    inside the circle (players, NPCs and monsters: xistate::record), then the cone (24), your arrow (6) and the three
//    buttons (432), all before one flush. From 20 records inside the circle the buttons were cut (1152 + 20 x 72 + 30
//    > 2568), from 26 your arrow and the cone too; as records walked in and out of the circle, or the zoom changed how
//    many were inside, those parts came and went. Now a full buffer is drawn and emptied (flush)
//    instead of dropped, and the small marks take fewer triangles.
// 2. The device states the marks are drawn with were set only in part: texture stage 1, the stencil test, the colour
//    write mask and stage 0's texture-coordinate transform were left as the game had them. The game's model draw sets
//    stage 1 to MODULATE2X / MODULATE4X with the texture factor, and the effects write their colour and alpha into the
//    factor before each draw (docs/EFFECTS_DRAW.md 2; the default stage 1, docs/FORMATS.md 2.2). Whether stage 1 is still
//    set so when Menu_DrawLayers runs is not read; if it is, our marks were scaled by whatever factor the last effect
//    left, which changes from frame to frame. Now every state the draw depends on is set, and all of them put back.
static IDirect3DDevice8 *g_dev;                       // this frame's device (my_Draw), for a flush when the buffer fills
struct Vtx { float x, y, z, rhw; unsigned color; };
static const int kVtx = 3000;
static Vtx g_v[kVtx]; static int g_nv;
static void flush(IDirect3DDevice8 *dev);
static void tri3(float ax, float ay, unsigned ca, float bx, float by, unsigned cb, float cx, float cy, unsigned cc) {
  if (g_nv + 3 > kVtx) { if (g_dev) flush(g_dev); else return; }
  g_v[g_nv++] = { ax, ay, 0, 1, ca }; g_v[g_nv++] = { bx, by, 0, 1, cb }; g_v[g_nv++] = { cx, cy, 0, 1, cc };
}
static void tri(float ax, float ay, float bx, float by, float cx, float cy, unsigned c) { tri3(ax, ay, c, bx, by, c, cx, cy, c); }
static void quad(float x0, float y0, float x1, float y1, unsigned c) { tri(x0, y0, x1, y0, x0, y1, c); tri(x1, y0, x1, y1, x0, y1, c); }
static void quad_v(float x0, float y0, float x1, float y1, unsigned top, unsigned bot) {   // a vertical gradient
  tri3(x0, y0, top, x1, y0, top, x0, y1, bot); tri3(x1, y0, top, x1, y1, bot, x0, y1, bot);
}
static void dot(float x, float y, float r, unsigned c) { quad(x - r, y - r, x + r, y + r, c); }
// every state our draws depend on (d3d8.h numbers), saved, set, and put back after
static const D3DRENDERSTATETYPE k_rs[] = { D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_LIGHTING, D3DRS_FOGENABLE, D3DRS_CULLMODE,
                                           D3DRS_ALPHATESTENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND,
                                           D3DRS_STENCILENABLE, D3DRS_COLORWRITEENABLE };
static const unsigned k_rs_ours[] = { 0, 0, 0, 0, CULL_NONE, 0, 1, BLEND_SRCALPHA, BLEND_INVSRCALPHA, 0, 0xF };
enum { NRS = sizeof k_rs / sizeof k_rs[0] };
static const D3DTEXTURESTAGESTATETYPE k_ts[] = { D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2,
                                                 D3DTSS_TEXCOORDINDEX, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTSS_MAGFILTER, D3DTSS_MINFILTER,
                                                 D3DTSS_ADDRESSU, D3DTSS_ADDRESSV };
enum { NTS = sizeof k_ts / sizeof k_ts[0] };
struct Saved { unsigned rs[NRS], ts[NTS], c1, a1, vs; IDirect3DBaseTexture8 *tex; };
static void save_states(IDirect3DDevice8 *dev, Saved &s) {
  for (int i = 0; i < NRS; i++) dev->GetRenderState(k_rs[i], &s.rs[i]);
  for (int i = 0; i < NTS; i++) dev->GetTextureStageState(0, k_ts[i], &s.ts[i]);
  dev->GetTextureStageState(1, D3DTSS_COLOROP, &s.c1); dev->GetTextureStageState(1, D3DTSS_ALPHAOP, &s.a1);
  s.vs = 0; dev->GetVertexShader(&s.vs); s.tex = nullptr; dev->GetTexture(0, &s.tex);
  for (int i = 0; i < NRS; i++) dev->SetRenderState(k_rs[i], k_rs_ours[i]);
  dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0); dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, 0 /* D3DTTFF_DISABLE */);
  dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE); dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
}
static void restore_states(IDirect3DDevice8 *dev, Saved &s) {
  for (int i = 0; i < NRS; i++) dev->SetRenderState(k_rs[i], s.rs[i]);
  for (int i = 0; i < NTS; i++) dev->SetTextureStageState(0, k_ts[i], s.ts[i]);
  dev->SetTextureStageState(1, D3DTSS_COLOROP, s.c1); dev->SetTextureStageState(1, D3DTSS_ALPHAOP, s.a1);
  dev->SetVertexShader(s.vs); dev->SetTexture(0, s.tex); if (s.tex) s.tex->Release();
}
static void flush(IDirect3DDevice8 *dev) {             // our own marks, with the device's states put back after (hotbar.cpp's way)
  if (!g_nv || !dev) return;
  Saved sv; save_states(dev, sv);
  dev->SetTextureStageState(0, D3DTSS_COLOROP, TOP_SELECTARG1); dev->SetTextureStageState(0, D3DTSS_COLORARG1, TA_DIFFUSE);
  dev->SetTextureStageState(0, D3DTSS_ALPHAOP, TOP_SELECTARG1); dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, TA_DIFFUSE);
  dev->SetTexture(0, nullptr); dev->SetVertexShader(FVF_XYZRHW | FVF_DIFFUSE);
  dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, g_nv / 3, g_v, sizeof(Vtx)); g_nv = 0;
  restore_states(dev, sv);
}
// the game's own window frame (hotbar.cpp game_frame: 0x10234A90, thiscall {W, H, blue}, ret 0x1C), else a plain one
struct GameFrame { uint32_t w, h; uint8_t blue, pad[3]; };
static void window(IDirect3DDevice8 *dev, float x0, float y0, float x1, float y1) {
  if (*xikit::game<void *>(0x106218F4u)) {
    GameFrame f = { (uint32_t)(x1 - x0), (uint32_t)(y1 - y0), 1, { 0, 0, 0 } };
    typedef void(__thiscall *DrawFrame)(GameFrame *, int, int, float, float, uint32_t, uint32_t, uint32_t);
    reinterpret_cast<DrawFrame>(XI_GAME(0x10234A90u))(&f, (int)x0, (int)y0, 1.0f, 1.0f, 0x80808080u, 0, 0);
  } else { quad(x0, y0, x1, y1, 0xC0101830u); flush(dev); }
}
static float px_x(int v) { return v < 0 ? (640 + v) * xiui::unit_x() : v * xiui::unit_x(); }
static float px_y(int v) { return v < 0 ? (480 + v) * xiui::unit_y() : v * xiui::unit_y(); }

// ------------------------------------------------------------------------------------------- the clock window
static void draw_clock(IDirect3DDevice8 *dev, const VdDate &d, uint32_t t, int wx, int zone) {
  const float row = 18 * xiui::unit_y(), pad = 10 * xiui::unit_x(), ic = 20 * xiui::unit_x();
  char l0[64], l0r[16], l1[80], l2[80], l2r[64], l3[64];
  vd_fmt(l0, sizeof l0, "%s", vd_weekday_name(d.weekday));
  vd_fmt(l0r, sizeof l0r, "%d:%02d", d.hour, d.minute);
  vd_fmt(l1, sizeof l1, "%d/%d  %s %d%%", d.month + 1, d.day + 1, vd_moon_name(d.moon_phase), d.moon_pct);
  vd_fmt(l2, sizeof l2, "%s", wx >= 0 && wx < 20 ? vd_weather_name(wx) : "");
  const char *zn = ximap::zone_name(zone, false); vd_fmt(l2r, sizeof l2r, "%s", zn ? zn : "");
  int nd = vd_secs_to_next_day(t); vd_fmt(l3, sizeof l3, "%s in %d:%02d", vd_weekday_name((d.weekday + 1) % 8), nd / 60, nd % 60);
  // (7 Dec) the real clocks, as FFXIV's LT beside its ET: local and Japan's, settings vd_lt, vd_jst, vd_12h
  char l4[64]; { int lh, lm, uh, um; vd_now(&lh, &lm, &uh, &um); vd_clock_line(l4, sizeof l4, lh, lm, uh, um, S("vd_lt", 1), S("vd_jst", 1), S("vd_12h", 0)); }
  // the weather log's lines, when asked
  char lg[8][80]; int nlg = 0;
  if (S("vd_log", 0) && zone > 0) {
    VdStats st = stats_for(zone);
    if (!st.total) vd_fmt(lg[nlg++], 80, "No weather logged here yet");
    else {
      vd_fmt(lg[nlg++], 80, "Seen here (%d):", st.total);
      for (int k = 0; k < 4; k++) {                    // the four seen most
        int best = -1; for (int w = 0; w < 20; w++) { bool used = false; for (int j = 1; j < nlg; j++) used |= strstr(lg[j], vd_weather_name(w)) == lg[j] + 1;
          if (!used && st.counts[w] && (best < 0 || st.counts[w] > st.counts[best])) best = w; }
        if (best < 0) break;
        vd_fmt(lg[nlg++], 80, " %s %d%%", vd_weather_name(best), st.counts[best] * 100 / st.total);
      }
    }
  }
  float w = 0; const char *all[] = { l1, l3, l4, g_ring_frames ? g_ringing : "" };
  for (auto s : all) w = vd_max(w, xiui::text_width(s));
  w = vd_max(w, ic + xiui::text_width(l0) + 16 + xiui::text_width(l0r));
  w = vd_max(w, ic + xiui::text_width(l2) + 16 + xiui::text_width(l2r));
  for (int i = 0; i < nlg; i++) w = vd_max(w, xiui::text_width(lg[i]));
  int rows = 4 + (l4[0] ? 1 : 0) + (g_ring_frames ? 1 : 0) + nlg;
  float W = w + 2 * pad, H = rows * row + 2 * pad - 2;
  float x1 = px_x(S("vd_x", -6)), y0 = px_y(S("vd_y", 52)), x0 = S("vd_x", -6) < 0 ? x1 - W : x1; if (S("vd_x", -6) >= 0) x1 = x0 + W;
  window(dev, x0, y0, x1, y0 + H);
  float y = y0 + pad, x = x0 + pad;
  if (S("vd_icons", 1)) ximap::icon(ximap::weekday_icon(d.weekday), (int)x, (int)y);
  xiui::text(x + ic, y, l0, vd_weekday_color(d.weekday)); xiui::text(x1 - pad - xiui::text_width(l0r), y, l0r); y += row;
  xiui::text(x, y, l1, 0x80707070u); y += row;
  if (S("vd_icons", 1)) ximap::icon(ximap::weather_icon(wx), (int)x, (int)y);
  xiui::text(x + ic, y, l2, vd_weather_color(wx)); xiui::text(x1 - pad - xiui::text_width(l2r), y, l2r, 0x80707070u); y += row;
  xiui::text(x, y, l3, 0x80606060u); y += row;
  if (l4[0]) { xiui::text(x, y, l4, 0x80707070u); y += row; }
  if (g_ring_frames) { xiui::text(x, y, g_ringing, (g_ring_frames / 20) % 2 ? 0x80805020u : 0x80808080u); y += row; }
  for (int i = 0; i < nlg; i++) { xiui::text(x, y, lg[i], i ? 0x80707070u : 0x80808080u); y += row; }
}

// ------------------------------------------------------------------------------------------- heading, bearings
// (7 Dec, the owner's run: the pin 90 degrees to the left) The facing is the record's heading (xistate::record_angles().y,
// +0x18), not the actor's +0x620 the game's map window turns its marker by. Its zero and direction from the owner's walk
// (probe.log, 16:00-16:05: 8 of 12 two-second walks within 0.11 rad, the rest curving): the move (dx, dz) is along
// (cos a, -sin a), a the heading. So the map's screen direction (+x right, -z down: ximap::to_map) is (cos a, sin a), and
// as a compass bearing (0 north = +z, turning to +x east) it is a + pi/2, which this returns. vd_turn and vd_turn_sign
// stay as a correction on top (0 and 1 unless /vana calibrate is used).
static float facing(void *rec) {                    // radians, 0 = the map's up (+z), turning to +x
  float h = xistate::record_angles(rec).y * (S("vd_turn_sign", 1) < 0 ? -1.0f : 1.0f) + 1.5707963f;
  return h + S("vd_turn", 0) * 0.1f * 3.14159265f / 180.0f;
}
static float bearing(xistate::Vec3 a, xistate::Vec3 b) { return vd_atan2(b.x - a.x, b.z - a.z); }
static float wrap(float r) { while (r > 3.14159265f) r -= 6.2831853f; while (r < -3.14159265f) r += 6.2831853f; return r; }

// ------------------------------------------------------------------------------------------- the minimap
static ximap::Image g_map; static int g_entry = -1, g_sub, g_look_zone = -1, g_lookups, g_widget_calls;   // (tests) the lookups and widget draws done
static void draw_map(IDirect3DDevice8 *dev, int zone, int frame) {
  void *me = xistate::self_record(); if (!me) return;
  xistate::Vec3 p = xistate::record_position(me);
  if (frame % 60 == 0) {                              // the floor and the map: once a second (the floor is a collision query)
    g_sub = ximap::sub_map(p.x, p.y, p.z);
    int e = ximap::find(zone, g_sub); if (e < 0) e = ximap::find(zone, 0);
    int want = e >= 0 && ximap::owned(e) ? ximap::file(e) : -1;
    if (want != g_map.file) { ximap::release(g_map); if (want >= 0) ximap::load(g_map, want); }
    g_entry = e;
  }
  float size = S("vd_map_size", 160) * xiui::unit_x(), pad = 8 * xiui::unit_x(), row = 18 * xiui::unit_y();
  int mx_ = S("vd_map_x", -6), my_ = S("vd_map_y", 150);
  float x0 = mx_ < 0 ? px_x(mx_) - size - 2 * pad : px_x(mx_), y0 = my_ < 0 ? px_y(my_) - size - 2 * pad - row : px_y(my_);
  window(dev, x0, y0, x0 + size + 2 * pad, y0 + size + 2 * pad + row);
  float ix = x0 + pad, iy = y0 + pad + row;
  const char *zn = ximap::zone_name(zone, true); char g[16] = "";
  if (g_entry < 0 || !g_map.set) {
    xiui::text(ix, y0 + pad, zn ? zn : "", 0x80808080u);
    xiui::text(ix, iy + size / 2 - 8, g_entry < 0 ? "No map of this area" : "You have no map of this area", 0x80606060u);
    return;
  }
  void *img = ximap::element(g_map.set, 0); int ex0, ey0, ex1, ey1; ximap::element_rect(img, &ex0, &ey0, &ex1, &ey1);
  float ew = (float)(ex1 - ex0 > 0 ? ex1 - ex0 : 512), sc = size / ew;
  ximap::draw(img, (int)(ix - ex0 * sc), (int)(iy - ey0 * sc), sc, sc);
  float pmx, pmy; ximap::to_map(g_entry, p.x, p.z, &pmx, &pmy); ximap::grid(pmx, pmy, g, sizeof g);
  char title[96]; vd_fmt(title, sizeof title, "%s  (%s)", zn ? zn : "", g); xiui::text(ix, y0 + pad, title, 0x80808080u);
  // (7 Dec, the owner's screenshot: the arrow at 88% across, 82% down in F-5, which is about 190, 160 of 512) The map's
  // units count from the image's own corner (the grid: 'A' + (v - 16) / 32, so 0..512 across the image), not from the
  // element's rectangle: subtracting ex0, ey0 put the dot 256 too far right and down, so the rectangle is likely centred
  // (-256..256): (190 + 256) / 512 = 87%, (160 + 256) / 512 = 81%. Logged once a map so a run confirms it.
  static int logged_file = -1;
  if (logged_file != g_map.file) { logged_file = g_map.file; g_host->log("vanadiel: map file %d: its image's rectangle %d,%d .. %d,%d", g_map.file, ex0, ey0, ex1, ey1); }
  auto at = [&](xistate::Vec3 v, float *sx, float *sy) { float mx, my; ximap::to_map(g_entry, v.x, v.z, &mx, &my);
    *sx = ix + mx * sc; *sy = iy + my * sc; return *sx >= ix && *sx <= ix + size && *sy >= iy && *sy <= iy + size; };
  float sx, sy;
  if (S("vd_map_others", 1)) for (int i = 0; i < xistate::kRecords; i++) {      // the characters around: small grey dots
    void *r = xistate::record(i); if (!r || r == me) continue;
    if (at(xistate::record_position(r), &sx, &sy)) dot(sx, sy, 1.5f, 0xA0A0A0A0u);
  }
  for (int i = 0; i < xistate::kPartySlots; i++) if (xistate::party_in_use(i)) {   // the party: blue
    void *r = xistate::record(xistate::party_record_index(i)); if (!r || r == me) continue;
    if (at(xistate::record_position(r), &sx, &sy)) dot(sx, sy, 2.5f, 0xFF60A0FFu);
  }
  if (void *ta = xistate::target_actor()) { void *r = xistate::actor_record(ta);   // the target: amber
    if (r && r != me && at(xistate::record_position(r), &sx, &sy)) dot(sx, sy, 3.0f, 0xFFFFB040u); }
  if (at(p, &sx, &sy)) {                              // you: an arrow along your facing
    float h = facing(me), dx = vd_sin(h), dy = -vd_cos(h), r = 6 * xiui::unit_x();
    tri(sx + dx * r, sy + dy * r, sx - dx * r * 0.6f + dy * r * 0.6f, sy - dy * r * 0.6f - dx * r * 0.6f,
        sx - dx * r * 0.6f - dy * r * 0.6f, sy - dy * r * 0.6f + dx * r * 0.6f, 0xFFFFFFFFu);
  }
  flush(dev);
}

// ------------------------------------------------------------------------------------------- (7 Dec) V2: the widget
// One compact round widget as FFXIV's minimap (docs/VANADIEL_PLAN.md V2; its parts as FFXIVClientStructs names
// _NaviMap's nodes: a render texture cut round, the player's pin and the camera's cone, zoom in and out, a north lock,
// a sun, a weather icon with a tooltip, a coordinates line; the clocks as _DTR's time line). Layout only: nothing of
// FFXIV's code or art. The map image is the game's own, drawn by the game's own call (ximap::draw) into a texture of
// ours, then drawn as a textured circle (the game's 2D draw cuts only to the screen's rectangle, not to a circle: VT5).
// Choices, each a setting: vd_style 2 this widget (1 the separate windows of V1), vd_r the radius (640-wide units, 40),
// vd_zoom 1-5 (vd_zoom_span), vd_north 1 north up (0 turned with the facing, as FFXIV's default), vd_corner its place;
// the N button locks north up (FFXIV's minimap cog).
// (8 Dec, the owner's requests) One panel in the colours of the game's default window (a choice: the game's own frame
// with vd_frame 1); the clocks out of it, in a bar at the top of the screen (draw_clocks); the weekday, the weather and
// the moon as markers at the circle's corners (the game's own icons where it has them, else glyphs of ours); the
// daylight marker riding the rim's left half; under the circle only the zone with its grid and the coordinates (the
// next day with vd_next_day 1); by default just above the game's chat log (chat_log_place).
static uint32_t cur_t();
struct TVtx { float x, y, z, rhw; unsigned color; float u, v; };
static IDirect3DTexture8 *g_mtex; static unsigned g_mtex_T; static int g_mtex_file = -1, g_mtex_frame = -100000; static float g_mtex_w = 512;
// (8 Dec) The target's side. The game's cell draw (Cell_DrawTexturedQuad 0x1011E980, tree/src/NetCellFont.cpp) cuts
// every cell to the UI rectangle ([0x106218B4]: g_screenRectTopLeft .. BottomRight, less one pixel) and skips a cell
// with under a pixel left; it does so also while it draws into our target. A 1024 target on a 949-high screen lost
// the map image's bottom 75 rows. The side is now the largest power of two inside the rectangle (at most 1024).
static unsigned target_side() {
  float w = 640 * xiui::unit_x() - 1, h = 480 * xiui::unit_y() - 1; unsigned T = 1024;
  while (T > 128 && ((float)T > w || (float)T > h)) T >>= 1;
  return T;
}
static bool map_texture(IDirect3DDevice8 *dev, void *img, int ex0, int ey0, int ex1, int ey1, int frame) {
  unsigned T = target_side();
  if (g_mtex && g_mtex_T != T) { g_mtex->Release(); g_mtex = nullptr; }
  if (!g_mtex) {
    if (dev->CreateTexture(T, T, 1, 1 /* D3DUSAGE_RENDERTARGET */, (D3DFORMAT)21 /* A8R8G8B8 */, (D3DPOOL)0 /* DEFAULT */, &g_mtex) < 0 || !g_mtex) { g_mtex = nullptr; return false; }
    g_mtex_T = T; g_mtex_file = -1;
  }
  if (g_mtex_file == g_map.file && frame - g_mtex_frame < 300) return true;   // drawn again every 300 frames (a lost target heals)
  IDirect3DSurface8 *dst = nullptr, *ort = nullptr, *ods = nullptr;
  if (g_mtex->GetSurfaceLevel(0, &dst) < 0 || !dst) return false;
  D3DVIEWPORT8 ovp; dev->GetViewport(&ovp); dev->GetRenderTarget(&ort); dev->GetDepthStencilSurface(&ods);
  bool ok = dev->SetRenderTarget(dst, nullptr) >= 0;
  if (ok) {
    D3DVIEWPORT8 vp = { 0, 0, T, T, 0.0f, 1.0f }; dev->SetViewport(&vp);
    dev->Clear(0, nullptr, 1 /* D3DCLEAR_TARGET */, 0x00000000u, 1.0f, 0);
    float ew = (float)(ex1 - ex0 > 0 ? ex1 - ex0 : 512), sc = T / ew; g_mtex_w = ew;
    ximap::draw(img, (int)(-ex0 * sc), (int)(-ey0 * sc), sc, sc);
    dev->SetRenderTarget(ort, ods); g_mtex_file = g_map.file; g_mtex_frame = frame;
  }
  dev->SetViewport(&ovp);
  if (ort) ort->Release(); if (ods) ods->Release(); dst->Release();
  return ok;
}
// the widget's parts this frame, for the clicks and the tooltips
struct Wid { bool on; float cx, cy, r, bx[3], by[3], br, wx0, wy0, wx1, wy1, nx, ny, nr, kx[3], ky[3], kr, sx, sy, sr; };
static Wid g_w;
enum { W_NONE, W_ZIN, W_ZOUT, W_GEAR, W_NORTH, W_DAY, W_WEATHER, W_MOON, W_SUN, W_MAP, W_FRAME };
static int w_over(int x, int y) {
  if (!g_w.on) return W_NONE;
  auto in = [&](float cx, float cy, float r) { float dx = x - cx, dy = y - cy; return dx * dx + dy * dy <= r * r; };
  for (int i = 0; i < 3; i++) if (in(g_w.bx[i], g_w.by[i], g_w.br)) return W_ZIN + i;
  if (in(g_w.nx, g_w.ny, g_w.nr)) return W_NORTH;
  for (int i = 0; i < 3; i++) if (vd_abs(x - g_w.kx[i]) <= g_w.kr && vd_abs(y - g_w.ky[i]) <= g_w.kr) return W_DAY + i;
  if (g_w.sr > 0 && in(g_w.sx, g_w.sy, g_w.sr)) return W_SUN;
  if (in(g_w.cx, g_w.cy, g_w.r)) return W_MAP;
  if (x >= g_w.wx0 && x < g_w.wx1 && y >= g_w.wy0 && y < g_w.wy1) return W_FRAME;
  return W_NONE;
}
static void tex_fan(IDirect3DDevice8 *dev, const VdRing &g, float pmx, float pmy) {
  static TVtx v[66]; int n = 0; float k = 512.0f / g_mtex_w;
  auto put = [&](float x, float y) { float u, w; vd_ring_uv(g, pmx, pmy, x, y, &u, &w); v[n++] = { x, y, 0, 1, 0xFFFFFFFFu, u * k, w * k }; };
  put(g.cx, g.cy);
  for (int i = 0; i <= 64; i++) { float a = i * 6.2831853f / 64; put(g.cx + vd_cos(a) * g.r, g.cy + vd_sin(a) * g.r); }
  Saved sv; save_states(dev, sv);
  dev->SetTextureStageState(0, D3DTSS_COLOROP, 4 /* MODULATE */); dev->SetTextureStageState(0, D3DTSS_COLORARG1, 2 /* TEXTURE */); dev->SetTextureStageState(0, D3DTSS_COLORARG2, TA_DIFFUSE);
  dev->SetTextureStageState(0, D3DTSS_ALPHAOP, 4); dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, 2); dev->SetTextureStageState(0, D3DTSS_ALPHAARG2, TA_DIFFUSE);
  dev->SetTextureStageState(0, D3DTSS_MAGFILTER, 2 /* LINEAR */); dev->SetTextureStageState(0, D3DTSS_MINFILTER, 2);
  dev->SetTextureStageState(0, D3DTSS_ADDRESSU, 3 /* CLAMP */); dev->SetTextureStageState(0, D3DTSS_ADDRESSV, 3);
  dev->SetTexture(0, reinterpret_cast<IDirect3DBaseTexture8 *>(g_mtex)); dev->SetVertexShader(FVF_XYZRHW | FVF_DIFFUSE | 0x100 /* TEX1 */);
  dev->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, n - 2, v, sizeof(TVtx));
  restore_states(dev, sv);
}
// shapes; the number of segments follows the size in pixels, so small marks take few triangles
static int segs(float r) { return r < 4 ? 8 : r < 10 ? 16 : r < 30 ? 32 : 64; }
static void ring(float cx, float cy, float r0, float r1, unsigned c) {
  int n = segs(r1);
  for (int i = 0; i < n; i++) { float a = i * 6.2831853f / n, b = (i + 1) * 6.2831853f / n;
    float ax0 = cx + vd_cos(a) * r0, ay0 = cy + vd_sin(a) * r0, ax1 = cx + vd_cos(a) * r1, ay1 = cy + vd_sin(a) * r1;
    float bx0 = cx + vd_cos(b) * r0, by0 = cy + vd_sin(b) * r0, bx1 = cx + vd_cos(b) * r1, by1 = cy + vd_sin(b) * r1;
    tri(ax0, ay0, ax1, ay1, bx1, by1, c); tri(ax0, ay0, bx1, by1, bx0, by0, c); }
}
static void disc(float cx, float cy, float r, unsigned c) {
  int n = segs(r);
  for (int i = 0; i < n; i++) { float a = i * 6.2831853f / n, b = (i + 1) * 6.2831853f / n;
    tri(cx, cy, cx + vd_cos(a) * r, cy + vd_sin(a) * r, cx + vd_cos(b) * r, cy + vd_sin(b) * r, c); }
}
// The colours: the game's default window (dark blue, a light edge) as a choice, the text in the game's scale (0x80 full)
static const unsigned C_EDGE_D = 0xFF06080Eu, C_EDGE_L = 0xFF8E98B4u, C_FILL_T = 0xD02A3454u, C_FILL_B = 0xD0101626u,
  C_RIM = 0xFFA9B2CAu, C_RIM_HI = 0xFFD6DCEAu, C_BTN = 0xFF1E2842u, C_BTN_HOV = 0xFF34436Au, C_BTN_ON = 0xFF6A5622u,
  C_TXT = 0x80808080u, C_DIM = 0x80646A78u, C_LABEL = 0x80786A44u, C_NORTH = 0x80805A28u;
// The game's text: its glyph quad is 16 x 16 pixels times the scale (docs/TEXT_FONTS.md, Font_DrawGlyphQuad), drawn
// from the top left given; text_width measures at scale 1. (7 Dec) The letters were placed with their top 8 x unit_y()
// above the axis, about 16 pixels at 949 high: their middle sat 8 pixels above the axis.
static const float kGlyph = 16.0f;
static float tsc() { return S("vd_text", 100) / 100.0f; }
static void ctext(float cx, float cy, const char *t, unsigned c, float sc) {   // centred on (cx, cy) both ways
  xiui::text(cx - xiui::text_width(t) * sc / 2, cy - kGlyph * sc / 2, t, c, sc);
}
static void line_rect(float x0, float y0, float x1, float y1, unsigned c) {   // a one-pixel outline
  quad(x0, y0, x1, y0 + 1, c); quad(x0, y1 - 1, x1, y1, c); quad(x0, y0 + 1, x0 + 1, y1 - 1, c); quad(x1 - 1, y0 + 1, x1, y1 - 1, c);
}
// one panel: the game's own window frame with vd_frame 1 (hotbar.cpp game_frame), else ours in its colours
static void window(IDirect3DDevice8 *dev, float x0, float y0, float x1, float y1);
static void panel(IDirect3DDevice8 *dev, float x0, float y0, float x1, float y1) {
  if (S("vd_frame", 0) && *xikit::game<void *>(0x106218F4u)) { flush(dev); window(dev, x0, y0, x1, y1); return; }
  quad_v(x0 + 2, y0 + 2, x1 - 2, y1 - 2, C_FILL_T, C_FILL_B);
  line_rect(x0, y0, x1, y1, C_EDGE_D); line_rect(x0 + 1, y0 + 1, x1 - 1, y1 - 1, C_EDGE_L);
  quad(x0 + 2, y0 + 2, x1 - 2, y0 + 3, 0x30FFFFFFu);                      // a faint light along the top
}
static unsigned argb_of_text(unsigned c) {             // a text colour (0x80 full) as a shape's (0xFF full)
  unsigned r = ((c >> 16) & 0xFF) * 2, g = ((c >> 8) & 0xFF) * 2, b = (c & 0xFF) * 2;
  return 0xFF000000u | (r > 255 ? 255 : r) << 16 | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
}
// the game's icon element drawn scaled to `size` pixels, centred (ximap::draw; its rectangle from element_rect)
static bool icon_at(IDirect3DDevice8 *dev, void *e, float cx, float cy, float size) {
  if (!e) return false;
  int x0, y0, x1, y1; ximap::element_rect(e, &x0, &y0, &x1, &y1); float w = (float)(x1 - x0), h = (float)(y1 - y0);
  if (w <= 0 || h <= 0) return false;
  float s = size / vd_max(w, h); flush(dev);
  // (8 Dec, the owner: "just smoother") a linear filter on stage 0 around this draw only, the earlier values put back. Source:
  // a scan of the unpacked 6A995428 .text for every device SetTextureStageState call (vtable +0xFC, 16 sites) finds
  // the filter types (0x10 magnify, 0x11 minify) set at one place only, 0x10003BFB / 0x10003C12 inside Debug_DrawTextTable
  // (0x10003B60, docs/NAMES.md:86, called once from 0x10003737): not in the code Shape_DrawScaled (0x1011FC80) reaches; its
  // texture-state calls set the address modes (13, 14: 0x1011E980) and the colour and alpha stages (0x10037F50). Not known:
  // a state block or another route that could set the filters (none found); the filter the game's device then holds.
  unsigned omag = 0, omin = 0; dev->GetTextureStageState(0, D3DTSS_MAGFILTER, &omag); dev->GetTextureStageState(0, D3DTSS_MINFILTER, &omin);
  dev->SetTextureStageState(0, D3DTSS_MAGFILTER, TEXF_LINEAR); dev->SetTextureStageState(0, D3DTSS_MINFILTER, TEXF_LINEAR);
  ximap::draw(e, (int)(cx - (x0 + x1) * 0.5f * s), (int)(cy - (y0 + y1) * 0.5f * s), s, s);
  dev->SetTextureStageState(0, D3DTSS_MAGFILTER, omag); dev->SetTextureStageState(0, D3DTSS_MINFILTER, omin);
  return true;
}
// glyphs of ours, where the game has no icon
static void sun_glyph(float cx, float cy, float r, unsigned c) {
  for (int i = 0; i < 8; i++) { float a = i * 0.7853982f, s = vd_sin(a), k = vd_cos(a);
    tri(cx + k * r * 1.55f, cy + s * r * 1.55f, cx + k * r * 1.05f - s * r * 0.3f, cy + s * r * 1.05f + k * r * 0.3f,
        cx + k * r * 1.05f + s * r * 0.3f, cy + s * r * 1.05f - k * r * 0.3f, c); }
  disc(cx, cy, r + 1, C_EDGE_D); disc(cx, cy, r, c);
}
static void cloud_glyph(float cx, float cy, float r, unsigned c) {
  const float p[4][3] = { { -0.45f, 0.15f, 0.42f }, { 0.05f, -0.15f, 0.55f }, { 0.5f, 0.15f, 0.4f }, { 0.0f, 0.3f, 0.38f } };
  for (auto &q : p) disc(cx + q[0] * r * 1.4f, cy + q[1] * r * 1.4f, q[2] * r * 1.4f + 1, C_EDGE_D);
  for (auto &q : p) disc(cx + q[0] * r * 1.4f, cy + q[1] * r * 1.4f, q[2] * r * 1.4f, c);
}
static void fog_glyph(float cx, float cy, float r, unsigned c) {
  for (int i = -1; i <= 1; i++) { float y = cy + i * r * 0.6f, w = r * (i ? 0.9f : 1.2f);
    quad(cx - w - 1, y - r * 0.14f - 1, cx + w + 1, y + r * 0.14f + 1, C_EDGE_D); quad(cx - w, y - r * 0.14f, cx + w, y + r * 0.14f, c); }
}
static void diamond(float cx, float cy, float r, unsigned c) {
  tri(cx, cy - r - 1.5f, cx + r + 1.5f, cy, cx - r - 1.5f, cy, C_EDGE_D); tri(cx, cy + r + 1.5f, cx + r + 1.5f, cy, cx - r - 1.5f, cy, C_EDGE_D);
  tri(cx, cy - r, cx + r, cy, cx - r, cy, c); tri(cx, cy + r, cx + r, cy, cx - r, cy, c);
  tri(cx, cy - r, cx + r * 0.45f, cy - r * 0.45f, cx - r * 0.45f, cy - r * 0.45f, 0x60FFFFFFu);
}
// a moon of radius r with its phase (vd_moon_span: lit on the right waxing, on the left waning)
static void moon_glyph(float cx, float cy, float r, int pct, int waxing) {
  disc(cx, cy, r + 1, C_EDGE_D); disc(cx, cy, r, 0xFF2C3450u);
  int rows = (int)(r * 2); if (rows < 6) rows = 6; if (rows > 40) rows = 40;
  for (int i = 0; i < rows; i++) { float y0 = -1 + 2.0f * i / rows, y1 = -1 + 2.0f * (i + 1) / rows, a, b;
    if (vd_moon_span(pct, waxing, (y0 + y1) / 2, &a, &b)) quad(cx + a * r, cy + y0 * r, cx + b * r, cy + y1 * r, 0xFFEEE6C2u); }
}
// (8 Dec, the owner: "above the chat log") The chat log's place, read as the hotbar reads it (hotbar.cpp log_watch): the
// menu manager's list at [0x10621838] (a node: +0 the next, +0x10 its window), a window's name at (window +4) +0x46,
// "menu    logwindo" or "menu    logwin2 ", shown while its byte +0x70 is 0, placed at the shorts +0x8C x, +0x8E y in
// screen pixels (ui_layout.cpp, docs/MENUS.md 4). The highest shown one; false when none is shown.
static bool chat_log_place(float *x, float *top) {
  uint8_t *node = *xikit::game<uint8_t *>(0x10621838u); bool any = false;
  for (int guard = 0; node && guard < 512; node = *reinterpret_cast<uint8_t **>(node), guard++) {
    uint8_t *w = *reinterpret_cast<uint8_t **>(node + 0x10); if (!w) continue;
    uint8_t *rec = *reinterpret_cast<uint8_t **>(w + 4); if (!rec) continue;
    const char *nm = reinterpret_cast<const char *>(rec + 0x46);
    if (memcmp(nm, "menu    logwindo", 16) && memcmp(nm, "menu    logwin2 ", 16)) continue;
    if (w[0x70]) continue;
    float wx = *reinterpret_cast<int16_t *>(w + 0x8C), wy = *reinterpret_cast<int16_t *>(w + 0x8E);
    if (!any || wy < *top) { *x = wx; *top = wy; any = true; }
  }
  return any;
}

// ------------------------------------------------------------------------------------------- (8 Dec) the clock bar
// The owner: the clocks out of the map, at the top of the screen, all on the left or all on the right (vd_clock_side),
// 12 hours as 05:59:12PM (vd_clock_12h). VT is the game's hour and minute (vd_date) with the derived seconds
// (vd_vt_second); LT the computer's local time; JST UTC+9 (Japan keeps no daylight saving).
static void draw_clocks(IDirect3DDevice8 *dev, const VdDate &d, uint32_t t) {
  if (!S("vd_clocks", 1)) return;
  const float ux = xiui::unit_x(), uy = xiui::unit_y(), ts = tsc(), padx = 6 * ux, pady = 3 * uy, gap = 9 * ux;
  int h12 = S("vd_clock_12h", 1), n = 0; const char *lab[3]; char tm[3][24];
  lab[n] = "VT"; vd_hms(tm[n], 24, d.hour, d.minute, vd_vt_second(t), h12); n++;
  int lh, lm, ls, uh, um, us; vd_now_hms(&lh, &lm, &ls, &uh, &um, &us);
  if (S("vd_lt", 1)) { lab[n] = "LT"; vd_hms(tm[n], 24, lh, lm, ls, h12); n++; }
  if (S("vd_jst", 1)) { lab[n] = "JST"; vd_hms(tm[n], 24, (uh + 9) % 24, um, us, h12); n++; }
  float lw[3], tw[3], W = 2 * padx + (n - 1) * gap;
  for (int i = 0; i < n; i++) { lw[i] = xiui::text_width(lab[i]) * ts * 0.85f; tw[i] = xiui::text_width(tm[i]) * ts; W += lw[i] + 4 + tw[i]; }
  float H = kGlyph * ts + 2 * pady, x0 = S("vd_clock_side", 0) ? 640 * ux - 6 * ux - W : 6 * ux, y0 = S("vd_clock_y", 4) * uy;
  panel(dev, x0, y0, x0 + W, y0 + H);
  float x = x0 + padx;
  for (int i = 0; i < n; i++) {                       // a thin divider between the clocks
    if (i) quad(x - gap / 2, y0 + pady, x - gap / 2 + 1, y0 + H - pady, 0x808E98B4u);
    x += lw[i] + 4 + tw[i] + gap;
  }
  flush(dev); x = x0 + padx;
  for (int i = 0; i < n; i++) {
    xiui::text(x, y0 + pady + kGlyph * ts * 0.075f, lab[i], C_LABEL, ts * 0.85f); x += lw[i] + 4;
    xiui::text(x, y0 + pady, tm[i], C_TXT, ts); x += tw[i] + gap;
  }
}

static void draw_widget(IDirect3DDevice8 *dev, const VdDate &d, int wx, int zone, int frame) {
  g_widget_calls++;
  int hover = W_NONE; { int x, y; if (xiui::cursor(&x, &y)) hover = w_over(x, y); }   // on the last frame's parts
  g_w.on = false;
  void *me = xistate::self_record(); if (!me) return;
  xistate::Vec3 p = xistate::record_position(me);
  // (8 Dec, the audit) a zone with no map left g_entry at -1 and was looked up every frame. Now a flag: looked up on the first
  // frame in a zone (g_look_zone differs) and then each 60 frames, map or no map (60: the old choice)
  if (vd_lookup_due(&g_look_zone, zone, frame, 60)) {
    g_lookups++;
    g_sub = ximap::sub_map(p.x, p.y, p.z);
    int e = ximap::find(zone, g_sub); if (e < 0) e = ximap::find(zone, 0);
    int want = e >= 0 && ximap::owned(e) ? ximap::file(e) : -1;
    if (want != g_map.file) { ximap::release(g_map); g_mtex_file = -1; if (want >= 0) ximap::load(g_map, want); }
    g_entry = e;
  }
  // sizes: the circle in 640-wide units (vd_r), the text in the game's pixels (vd_text); the rest a choice
  const float ux = xiui::unit_x(), uy = xiui::unit_y(), ts = tsc(), R = S("vd_r", 40) * ux, rim = 3 * ux, rb = R + rim * 0.5f;
  const float br = 8.5f * ux, ic = 13 * ux, pad = 6 * ux, row = kGlyph * ts + 3;
  const float dc = (R + rim + 6 * ux) * 0.70710678f + ic * 0.5f;     // a corner marker's centre, along each axis
  const float db = R + rim + br + 2 * ux;                             // the buttons' centres from the circle's
  const float ext_l = dc + ic * 0.5f, ext_r = vd_max(db + br, ext_l), ext_v = ext_l;
  // the lines under the circle: the zone and its grid, the coordinates; the next day (vd_next_day), a ringing alarm,
  // the weather log (vd_log)
  char ln[10][96]; unsigned lc[10]; int nl = 0; char gr[16] = ""; const char *zn = ximap::zone_name(zone, false);
  float pmx = 0, pmy = 0; bool have = g_entry >= 0 && g_map.set;
  if (have) { ximap::to_map(g_entry, p.x, p.z, &pmx, &pmy); ximap::grid(pmx, pmy, gr, sizeof gr); }
  vd_fmt(ln[nl], 96, "%s%s%s%s", zn ? zn : "", gr[0] ? " (" : "", gr, gr[0] ? ")" : ""); lc[nl++] = C_TXT;
  vd_fmt(ln[nl], 96, "X: %.1f  Y: %.1f  Z: %.1f", p.x, p.z, p.y); lc[nl++] = C_DIM;
  if (S("vd_next_day", 0)) { int nd = vd_secs_to_next_day(cur_t()); int nw = (d.weekday + 1) % 8;
    vd_fmt(ln[nl], 96, "%s in %d:%02d", vd_weekday_name(nw), nd / 60, nd % 60); lc[nl++] = vd_weekday_color(nw); }
  if (g_ring_frames) { vd_fmt(ln[nl], 96, "%s", g_ringing); lc[nl++] = (g_ring_frames / 20) % 2 ? C_NORTH : C_TXT; }
  if (S("vd_log", 0)) { VdStats st = stats_for(zone); int first = nl;
    if (!st.total) { vd_fmt(ln[nl], 96, "No weather logged here yet"); lc[nl++] = C_DIM; }
    else for (int k = 0; k < 4 && nl < 10; k++) { int best = -1;
      for (int w = 0; w < 20; w++) { bool used = false; for (int j = first; j < nl; j++) used |= strstr(ln[j], vd_weather_name(w)) == ln[j];
        if (!used && st.counts[w] && (best < 0 || st.counts[w] > st.counts[best])) best = w; }
      if (best < 0) break; vd_fmt(ln[nl], 96, "%s %d%%", vd_weather_name(best), st.counts[best] * 100 / st.total); lc[nl++] = C_DIM; } }
  float tw = 0; for (int i = 0; i < nl; i++) tw = vd_max(tw, xiui::text_width(ln[i]) * ts);
  float mapW = ext_l + ext_r + 2 * pad, W = vd_max(mapW, tw + 2 * pad), H = pad + 2 * ext_v + 4 * uy + nl * row + pad;
  // the place: (8 Dec, the owner: "above the chat log") vd_corner 0 just above the chat log's highest shown window,
  // at its left edge (chat_log_place, read each 10 frames; its last place kept while it is not shown; the bottom left,
  // 100 units up, until it is first seen: a choice); 1-4 a corner (bottom right, bottom left, top right, top left; the
  // bottom ones 150 units up: room for the party list), 5 vd_map_x, vd_map_y
  static float log_x = -1, log_top = -1; static int log_at = -1000;
  if (frame - log_at >= 10) { log_at = frame; float x, top; if (chat_log_place(&x, &top)) { log_x = x; log_top = top; } }
  int corner = S("vd_corner", 0); float x0, y0, sw = 640 * ux, sh = 480 * uy, m = 6 * ux;
  if (corner == 0) { x0 = log_x >= 0 ? log_x : m; y0 = (log_top > 0 ? log_top : sh - 100 * uy) - 4 * uy - H; }
  else if (corner == 5) { int mx_ = S("vd_map_x", -6), my_ = S("vd_map_y", 150); x0 = mx_ < 0 ? px_x(mx_) - W : px_x(mx_); y0 = my_ < 0 ? px_y(my_) - H : px_y(my_); }
  else { bool right = corner == 1 || corner == 3, bottom = corner == 1 || corner == 2;
    x0 = right ? sw - m - W : m; y0 = bottom ? sh - 150 * uy - H : 40 * uy; }
  x0 = x0 + W > sw ? sw - W : x0; x0 = x0 < 0 ? 0 : x0; y0 = y0 + H > sh ? sh - H : y0; y0 = y0 < 0 ? 0 : y0;
  float cx = x0 + (W - mapW) / 2 + pad + ext_l, cy = y0 + pad + ext_v, divy = cy + ext_v + 2 * uy;
  g_w = Wid(); g_w.on = true; g_w.cx = cx; g_w.cy = cy; g_w.r = R; g_w.br = br; g_w.wx0 = x0; g_w.wy0 = y0; g_w.wx1 = x0 + W; g_w.wy1 = y0 + H;
  // the panel and the line between the circle and the text
  panel(dev, x0, y0, x0 + W, y0 + H);
  quad(x0 + pad, divy, x0 + W - pad, divy + 1, C_EDGE_D); quad(x0 + pad, divy + 1, x0 + W - pad, divy + 2, 0x608E98B4u);
  int north = S("vd_north", 0); float h = facing(me);
  VdRing g = { cx, cy, R, vd_zoom_span(S("vd_zoom", 3)), north ? 0.0f : -h };
  // the disc under the map, the map, the rim
  disc(cx, cy, R, 0xF0141824u); flush(dev);
  if (have) {
    void *img = ximap::element(g_map.set, 0); int ex0, ey0, ex1, ey1; ximap::element_rect(img, &ex0, &ey0, &ex1, &ey1);
    if (map_texture(dev, img, ex0, ey0, ex1, ey1, frame)) tex_fan(dev, g, pmx, pmy);
  }
  ring(cx, cy, R - 1, R, C_EDGE_D); ring(cx, cy, R, R + rim, C_RIM); ring(cx, cy, R + rim - 1, R + rim, C_RIM_HI); ring(cx, cy, R + rim, R + rim + 1, C_EDGE_D);
  // markers: the records around (grey, inside only), the party (blue), the target (amber); party and target pinned to
  // the rim when out of range
  if (have) {
    auto mark = [&](void *r, float rad, unsigned c, bool pin) {
      xistate::Vec3 v = xistate::record_position(r); float mx, my, sx, sy; ximap::to_map(g_entry, v.x, v.z, &mx, &my);
      int in = vd_ring_place(g, pmx, pmy, mx, my, 3 * ux, &sx, &sy);
      if (in) disc(sx, sy, rad, c);
      else if (pin) { float ox = sx - cx, oy = sy - cy; vd_ring_dir(VdRing{ 0, 0, 1, 1, 0 }, ox, oy, &ox, &oy);
        tri(sx + ox * rad * 1.6f, sy + oy * rad * 1.6f, sx - oy * rad, sy + ox * rad, sx + oy * rad, sy - ox * rad, c); }
    };
    if (S("vd_map_others", 1)) for (int i = 0; i < xistate::kRecords; i++) { void *r = xistate::record(i); if (r && r != me) mark(r, 1.3f * ux, 0xB0B0B0B0u, false); }
    for (int i = 0; i < xistate::kPartySlots; i++) if (xistate::party_in_use(i)) { void *r = xistate::record(xistate::party_record_index(i)); if (r && r != me) mark(r, 2.4f * ux, 0xFF5090FFu, true); }
    if (void *ta = xistate::target_actor()) { void *r = xistate::actor_record(ta); if (r && r != me) mark(r, 2.8f * ux, 0xFFFFB040u, true); }
  }
  // the camera's cone: the view matrix at [0x104568FC] + 0x94 (POSE_OVERLAY.md), its third column (V[2], V[10]) taken
  // backward: (7 Dec) the owner's two screenshots had the cone 180 degrees off with the column itself, so the game's view
  // looks along its -z (a sign from the run, not from the code)
  if (void *cam = *xikit::game<void *>(0x104568FCu)) {
    const float *V = reinterpret_cast<const float *>(static_cast<char *>(cam) + 0x94);
    float fx = -V[2], fz = -V[10], ox, oy; if (fx * fx + fz * fz > 1e-6f) { vd_ring_dir(g, fx, -fz, &ox, &oy);
      float a = vd_atan2(oy, ox), L = R * 0.55f;
      for (int i = 0; i < 8; i++) { float a0 = a - 0.6f + i * 0.15f, a1 = a0 + 0.15f;
        tri3(cx, cy, 0x50FFF0C0u, cx + vd_cos(a0) * L, cy + vd_sin(a0) * L, 0x00FFF0C0u, cx + vd_cos(a1) * L, cy + vd_sin(a1) * L, 0x00FFF0C0u); } }
  }
  { float ox, oy; vd_ring_dir(g, vd_sin(h), -vd_cos(h), &ox, &oy); float a = 7 * ux;
    tri(cx + ox * a, cy + oy * a, cx - ox * a * 0.6f + oy * a * 0.7f, cy - oy * a * 0.6f - ox * a * 0.7f, cx - ox * a * 0.6f - oy * a * 0.7f, cy - oy * a * 0.6f + ox * a * 0.7f, 0xFF101420u);
    a = 5.5f * ux; tri(cx + ox * a, cy + oy * a, cx - ox * a * 0.6f + oy * a * 0.7f, cy - oy * a * 0.6f - ox * a * 0.7f, cx - ox * a * 0.6f - oy * a * 0.7f, cy - oy * a * 0.6f + ox * a * 0.7f, 0xFFFFFFFFu); }
  // the compass letters: (8 Dec, the owner: "the letters are visibly off the ring's axes") each centred on its axis
  // (vd_compass_place, the glyph box 16 pixels high), just inside the rim on a dark backing, turned with the map; N
  // larger and in gold. N is also the north lock (click it).
  static const char *const card[4] = { "N", "E", "S", "W" }; float lx[4], ly[4], lw[4], lsc[4], lr = R - 6.5f * ux;
  for (int i = 0; i < 4; i++) { lsc[i] = ts * (i == 0 ? 1.3f : 0.95f); lw[i] = xiui::text_width(card[i]) * lsc[i];
    vd_compass_place(g, i, lr, lw[i], kGlyph * lsc[i], &lx[i], &ly[i]);
    float mx = lx[i] + lw[i] / 2, my = ly[i] + kGlyph * lsc[i] / 2; disc(mx, my, (i == 0 ? 6.2f : 4.6f) * ux, 0x98080A12u);
    if (i == 0) { g_w.nx = mx; g_w.ny = my; g_w.nr = 6.5f * ux; } }
  // the daylight marker on the rim's left half: 0:00 at the bottom, 12:00 at the left, 24:00 at the top
  // (vd_daylight_dir); the sun from 6:00 to 17:59, a crescent at night (the hours: a choice, the community's day)
  if (S("vd_daylight", 1)) {
    for (int k = 1; k < 4; k++) { float ox, oy; vd_daylight_dir(k * 6, 0, &ox, &oy); disc(cx + ox * rb, cy + oy * rb, 1.1f * ux, C_EDGE_D); }
    float ox, oy; vd_daylight_dir(d.hour, d.minute, &ox, &oy); bool day = d.hour >= 6 && d.hour < 18;
    g_w.sx = cx + ox * rb; g_w.sy = cy + oy * rb; g_w.sr = 5 * ux;
    if (day) sun_glyph(g_w.sx, g_w.sy, 3.2f * ux, 0xFFFFD050u);
    else moon_glyph(g_w.sx, g_w.sy, 3.4f * ux, 40, 0);
  }
  // the corner markers: the weekday (top left), the weather (top right), the moon's phase (bottom left)
  g_w.kr = ic * 0.6f;
  g_w.kx[0] = cx - dc; g_w.ky[0] = cy - dc; g_w.kx[1] = cx + dc; g_w.ky[1] = cy - dc; g_w.kx[2] = cx - dc; g_w.ky[2] = cy + dc;
  for (int i = 0; i < 3; i++) if (hover == W_DAY + i) disc(g_w.kx[i], g_w.ky[i], ic * 0.62f, 0x40FFFFFFu);
  moon_glyph(g_w.kx[2], g_w.ky[2], ic * 0.36f, d.moon_pct, d.moon_waxing);
  if (!(S("vd_icons", 1) && icon_at(dev, ximap::weekday_icon(d.weekday), g_w.kx[0], g_w.ky[0], ic)))
    diamond(g_w.kx[0], g_w.ky[0], ic * 0.42f, argb_of_text(vd_weekday_color(d.weekday)));
  if (!(S("vd_icons", 1) && icon_at(dev, ximap::weather_icon(wx), g_w.kx[1], g_w.ky[1], ic))) {
    float k = ic * 0.36f;
    if (wx == 1) sun_glyph(g_w.kx[1], g_w.ky[1], k * 0.8f, 0xFFFFD050u);
    else if (wx == 0) { sun_glyph(g_w.kx[1] - k * 0.3f, g_w.ky[1] - k * 0.3f, k * 0.6f, 0xFFFFD050u); cloud_glyph(g_w.kx[1] + k * 0.25f, g_w.ky[1] + k * 0.3f, k * 0.6f, 0xFFE6EAF2u); }
    else if (wx == 2) cloud_glyph(g_w.kx[1], g_w.ky[1], k * 0.85f, 0xFFD0D6E2u);
    else if (wx == 3) fog_glyph(g_w.kx[1], g_w.ky[1], k * 0.8f, 0xFFB8C0CCu);
    else if (wx >= 4 && wx < 20) diamond(g_w.kx[1], g_w.ky[1], ic * 0.36f, argb_of_text(vd_weather_color(wx)));
  }
  // the buttons on the right: zoom in, zoom out, and N (locks the turn: north up, as FFXIV's minimap cog)
  for (int i = 0; i < 3; i++) { float a = -0.55f + i * 0.55f; g_w.bx[i] = cx + vd_cos(a) * db; g_w.by[i] = cy + vd_sin(a) * db;
    disc(g_w.bx[i], g_w.by[i], br, C_EDGE_D); disc(g_w.bx[i], g_w.by[i], br - 1, C_EDGE_L);
    disc(g_w.bx[i], g_w.by[i], br - 2, i == 2 && north ? C_BTN_ON : hover == W_ZIN + i ? C_BTN_HOV : C_BTN); }
  flush(dev);
  // the text: the letters, the buttons' labels (8 Dec, the owner: larger), the lines
  for (int i = 0; i < 4; i++) xiui::text(lx[i], ly[i], card[i], i == 0 ? C_NORTH : C_TXT, lsc[i]);
  static const char *const lab[3] = { "+", "-", "N" }; static const float lab_sc[3] = { 1.5f, 1.6f, 1.15f };
  for (int i = 0; i < 3; i++) ctext(g_w.bx[i], g_w.by[i], lab[i], i == 2 && north ? C_NORTH : C_TXT, ts * lab_sc[i]);
  if (!have) ctext(cx, cy, g_entry < 0 ? "No map here" : "No map owned", C_DIM, ts);
  float by = divy + 3 * uy;
  for (int i = 0; i < nl; i++) { ctext(x0 + W / 2, by + kGlyph * ts / 2, ln[i], lc[i], ts); by += row; }
  // tooltips
  int x, y; if (hover != W_NONE && xiui::cursor(&x, &y)) { char t[96] = "";
    if (hover == W_DAY) vd_fmt(t, sizeof t, "%s (%s)", vd_weekday_name(d.weekday), vd_weekday_element(d.weekday));
    else if (hover == W_WEATHER) vd_fmt(t, sizeof t, "%s", wx >= 0 && wx < 20 ? vd_weather_name(wx) : "Weather not known");
    else if (hover == W_MOON) vd_fmt(t, sizeof t, "%s %d%% (%s)", vd_moon_name(d.moon_phase), d.moon_pct, d.moon_waxing ? "waxing" : "waning");
    else if (hover == W_SUN) vd_fmt(t, sizeof t, "Vana'diel %d:%02d (%s)", d.hour, d.minute, d.hour >= 6 && d.hour < 18 ? "day" : "night");
    else if (hover == W_ZIN) vd_fmt(t, sizeof t, "Zoom in"); else if (hover == W_ZOUT) vd_fmt(t, sizeof t, "Zoom out");
    else if (hover == W_GEAR || hover == W_NORTH) vd_fmt(t, sizeof t, north ? "North up (click: turn with you)" : "Turns with you (click: north up)");
    else if (hover == W_MAP) vd_fmt(t, sizeof t, "Open the map");
    if (t[0]) { float w2 = xiui::text_width(t) * ts + 12, h2 = kGlyph * ts + 6, tx = x + 14, ty = y + 18;
      tx = tx + w2 > sw ? x - 6 - w2 : tx; ty = ty + h2 > sh ? y - 6 - h2 : ty;
      panel(dev, tx, ty, tx + w2, ty + h2); flush(dev); xiui::text(tx + 6, ty + 3, t, C_TXT, ts); }
  }
  flush(dev);
}
// clicks on the widget are its own (the game sees none there)
static int g_w_swallow;
static xikit::fn<decltype(&Cursor_EnterMode1)> prev_Down;
static void __thiscall my_Down(void *self) {
  int x, y, o;
  if (S("vd_style", 2) == 2 && xiui::cursor(&x, &y) && (o = w_over(x, y)) != W_NONE) {
    g_w_swallow = 1;
    if (o == W_ZIN) g_host->set_int("vd_zoom", S("vd_zoom", 3) < 5 ? S("vd_zoom", 3) + 1 : 5);
    else if (o == W_ZOUT) g_host->set_int("vd_zoom", S("vd_zoom", 3) > 1 ? S("vd_zoom", 3) - 1 : 1);
    else if (o == W_GEAR || o == W_NORTH) g_host->set_int("vd_north", !S("vd_north", 0));
    else if (o == W_MAP) xiui::run_line("/map");          // as FFXIV's: a click on the minimap opens the full map
    return;
  }
  prev_Down(self);
}
static xikit::fn<decltype(&Cursor_ToggleFlag1)> prev_Up;
static void __thiscall my_Up(void *self) { if (g_w_swallow) { g_w_swallow = 0; return; } prev_Up(self); }
static xikit::fn<decltype(&Target_PickNearestToPoint)> prev_Pick;
static bits32 __thiscall my_Pick(void *self) {
  int x, y; if (S("vd_style", 2) == 2 && xiui::cursor(&x, &y) && w_over(x, y) != W_NONE) { *(reinterpret_cast<uint8_t *>(self) + 0x55) = 0; return 0; }
  return prev_Pick(self);
}

// ------------------------------------------------------------------------------------------- the compass
static void draw_compass(IDirect3DDevice8 *dev) {
  void *me = xistate::self_record(); if (!me) return;
  xistate::Vec3 p = xistate::record_position(me); float h = facing(me);
  float w = 260 * xiui::unit_x(), cx = 320 * xiui::unit_x(), y0 = px_y(S("vd_compass_y", 6)), hh = 22 * xiui::unit_y();
  window(dev, cx - w / 2 - 8, y0, cx + w / 2 + 8, y0 + hh + 8);
  auto xof = [&](float b) { float r = wrap(b - h); return vd_abs(r) <= 1.5708f ? cx + r / 1.5708f * (w / 2) : -1.0f; };   // +-90 degrees shown
  static const char *const k_pts[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
  for (int k = 0; k < 24; k++) {                      // a tick each 15 degrees, a letter each 45
    float b = k * 0.2617994f, x = xof(b); if (x < 0) continue;
    if (k % 3 == 0) { const char *s = k_pts[k / 3]; xiui::text(x - xiui::text_width(s) / 2, y0 + 4, s, k == 0 ? 0x80805020u : 0x80808080u); }
    else quad(x - 0.5f, y0 + hh - 4, x + 0.5f, y0 + hh + 2, 0x90A0A8B0u);
  }
  for (int i = 0; i < xistate::kPartySlots; i++) if (xistate::party_in_use(i)) {
    void *r = xistate::record(xistate::party_record_index(i)); if (!r || r == me) continue;
    float x = xof(bearing(p, xistate::record_position(r))); if (x >= 0) dot(x, y0 + hh + 2, 2.5f, 0xFF60A0FFu);
  }
  if (void *ta = xistate::target_actor()) { void *r = xistate::actor_record(ta);
    if (r && r != me) { float x = xof(bearing(p, xistate::record_position(r))); if (x >= 0) tri(x - 4, y0 + hh + 6, x + 4, y0 + hh + 6, x, y0 + hh - 1, 0xFFFFB040u); } }
  quad(cx - 0.5f, y0 + 2, cx + 0.5f, y0 + 6, 0xFFFFFFFFu);
  flush(dev);
  if (!S("vd_calibrated", 0)) xiui::text(cx - w / 2, y0 + hh + 10, "Face your target and type /vana calibrate", 0x80606060u);
}

// (tests, kit/xikit/test host.c vdmod) the time, weather and zone given instead of read, and the map readers asked
static int g_test_on, g_test_wx, g_test_zone; static uint32_t g_test_t;
static uint32_t cur_t() { return g_test_on ? g_test_t : xistate::vana_seconds(); }
static int cur_wx() { return g_test_on ? g_test_wx : xistate::weather(); }
static int cur_zone() { return g_test_on ? g_test_zone : xistate::zone(); }

// ------------------------------------------------------------------------------------------- the command
static void command(const char *args) {
  char w[16] = ""; const char *rest = xicmd::split(args, w, sizeof w);
  if (!w[0]) g_host->set_int("vd_show", !S("vd_show", 1));
  else if (!strcmp(w, "log")) g_host->set_int("vd_log", !S("vd_log", 0));
  else if (!strcmp(w, "map")) g_host->set_int("vd_map", !S("vd_map", 0));
  else if (!strcmp(w, "zoom")) { int z = vd_atoi(rest); if (!strcmp(rest, "in")) z = S("vd_zoom", 3) + 1; else if (!strcmp(rest, "out")) z = S("vd_zoom", 3) - 1;   // (7 Dec, V2)
    z = z < 1 ? 1 : z > 5 ? 5 : z; g_host->set_int("vd_zoom", z); SAY("Map zoom %d of 5.", z); }
  // (15 Dec) the message from the value written: setting_int reads it back only at the kit's next check (xikit_mod.h set_int)
  else if (!strcmp(w, "north")) { int v = !S("vd_north", 0); g_host->set_int("vd_north", v); say(v ? "The map is north up." : "The map turns with you."); }
  else if (!strcmp(w, "style")) { int v = S("vd_style", 2) == 2 ? 1 : 2; g_host->set_int("vd_style", v); say(v == 1 ? "Separate clock, map and compass." : "One round widget."); }
  else if (!strcmp(w, "compass")) g_host->set_int("vd_compass", !S("vd_compass", 0));
  else if (!strcmp(w, "side")) g_host->set_int("vd_clock_side", !S("vd_clock_side", 0));   // (8 Dec) the clock bar left or right
  else if (!strcmp(w, "clocks")) g_host->set_int("vd_clocks", !S("vd_clocks", 1));
  else if (!strcmp(w, "flip")) g_host->set_int("vd_turn_sign", S("vd_turn_sign", 1) < 0 ? 1 : -1);
  else if (!strcmp(w, "now") && !g_test_on && !xistate::vana_time_ready()) say("The game's clock is not running yet.");
  else if (!strcmp(w, "now")) { VdDate d = vd_date(cur_t());
    SAY("%s, %d/%d, %d:%02d. %s (%d%%). %s.", vd_weekday_name(d.weekday), d.month + 1, d.day + 1, d.hour, d.minute, vd_moon_name(d.moon_phase), d.moon_pct, vd_weather_name(cur_wx())); }
  else if (!strcmp(w, "weather")) { int z = cur_zone(); VdStats st = stats_for(z);
    if (!st.total) say("No weather logged in this zone yet."); else for (int k = 0; k < 20; k++) if (st.counts[k]) SAY("%s: %d of %d (%d%%)", vd_weather_name(k), st.counts[k], st.total, st.counts[k] * 100 / st.total); }
  else if (!strcmp(w, "calibrate")) {
    void *me = xistate::self_record(), *ta = xistate::target_actor(), *tr = xistate::actor_record(ta);
    if (!me || !tr || tr == me) { say("Target someone and face them, then /vana calibrate."); return; }
    float b = bearing(xistate::record_position(me), xistate::record_position(tr));
    float raw = xistate::record_angles(me).y * (S("vd_turn_sign", 1) < 0 ? -1.0f : 1.0f) + 1.5707963f;
    int tenths = vd_round(wrap(b - raw) * 180.0f / 3.14159265f * 10.0f);
    g_host->set_int("vd_turn", tenths); g_host->set_int("vd_calibrated", 1);
    say("Compass set: turn now and see that it follows; if it turns the wrong way, /vana flip and calibrate again.");
  }
  else if (!strcmp(w, "alarm")) {
    char v[16] = ""; const char *text = xicmd::split(rest, v, sizeof v);
    if (!strcmp(v, "add")) { VdAlarm a; char e[80]; if (!vd_parse_alarm(text, &a, e, sizeof e)) { SAY("Alarm not added: %s", e); return; }
      vd_alarm_add(a); vd_alarms_save(g_alarm_path); char t[200]; vd_alarm_text(a, t, sizeof t); SAY("Alarm %d: %s", vd_alarm_count(), t); }
    else if (!strcmp(v, "del")) { int n = vd_atoi(text); if (!vd_alarm_del(n - 1)) { SAY("No alarm %d.", n); return; } vd_alarms_save(g_alarm_path); SAY("Alarm %d removed.", n); }
    else if (!strcmp(v, "clear")) { vd_alarms_clear(); vd_alarms_save(g_alarm_path); say("Alarms cleared."); }
    else { if (!vd_alarm_count()) say("No alarms. /vana alarm add 6:00 firesday -- market");
      for (int i = 0; i < vd_alarm_count(); i++) { char t[200]; vd_alarm_text(*vd_alarm_at(i), t, sizeof t); SAY("%d: %s", i + 1, t); } }
  }
  else say("/vana [log|map|compass|clocks|side|zoom in|out|1-5|north|style|now|weather|calibrate|flip|alarm add|list|del N|clear]");
}

// ------------------------------------------------------------------------------------------- each frame
static xikit::fn<decltype(&Menu_DrawLayers)> prev_Draw;
static int g_frame;
extern "C" __declspec(dllexport) void vd_test_set(uint32_t t, int wx, int zone) { g_test_on = 1; g_test_t = t; g_test_wx = wx; g_test_zone = zone; }
extern "C" __declspec(dllexport) int vd_test_said(char *out, int n) { vd_fmt(out, n, "%s", g_last_say); return g_says; }
extern "C" __declspec(dllexport) int vd_test_frames(void) { return g_frame; }
extern "C" __declspec(dllexport) int vd_test_widget(int *lookups) { *lookups = g_lookups; return g_widget_calls; }   // (8 Dec) draw_widget calls, map lookups
extern "C" __declspec(dllexport) int vd_test_map(int zone, int sub, float x, float z, int *file, int *owned, float *mx, float *my, char *grid, char *name, int n) {
  int e = ximap::find(zone, sub); if (e < 0) return -1;
  *file = ximap::file(e); *owned = ximap::owned(e); ximap::to_map(e, x, z, mx, my); ximap::grid(*mx, *my, grid, 8);
  const char *zn = ximap::zone_name(zone, true); vd_fmt(name, n, "%s", zn ? zn : "");
  return e;
}
static void __thiscall my_Draw(void *mng) {
  prev_Draw(mng);
  g_frame++;
  // (7 Dec, the owner's crash at FFXiMain.dll + 0xDBF30) not before the game's clock exists (the title, login) or after
  // it is gone: xistate::vana_time_ready
  if (!g_test_on && !xistate::vana_time_ready()) return;
  uint32_t t = cur_t(); VdDate d = vd_date(t);
  int wx = cur_wx(), zone = cur_zone();
  log_frame(t, zone, wx);
  alarms_check(d, wx, zone);
  if (g_ring_frames) g_ring_frames--;
  if (xiui::interface_hidden() || xistate::in_event()) return;
  CDx *cdx = *xikit::game<CDx *>(0x1045666Cu); if (!cdx || !cdx->pDevice) return;
  IDirect3DDevice8 *dev = cdx->pDevice;
  g_dev = dev;
  if (S("vd_style", 2) == 2) {                          // (7 Dec) V2: the widget; (8 Dec) the clocks in their own bar
    // (8 Dec, the audit: bare /vana toggles vd_show, README.txt says it shows or hides the clock, and style 2 ignored it)
    // vd_show now gates the clock bar, the widget and the detail window, as it gates the clock in style 1. vd_map and
    // vd_compass are not read here, a choice: they default to 0 (style 1's minimap and compass strip), the widget's map
    // and compass letters are drawn in one pass with its hit areas (the N click, the buttons) and are not separate parts
    if (!S("vd_show", 1)) { g_w.on = false; return; }
    draw_clocks(dev, d, t);
    if (zone > 0) draw_widget(dev, d, wx, zone, g_frame); else g_w.on = false;
    if (S("vd_details", 0)) draw_clock(dev, d, t, wx, zone);
    return;
  }
  g_w.on = false;
  if (S("vd_show", 1)) draw_clock(dev, d, t, wx, zone);
  if (S("vd_map", 0) && zone > 0) draw_map(dev, zone, g_frame);
  if (S("vd_compass", 0)) draw_compass(dev);
}

// (6 Dec, the owner: hide the game's own clock and "minimap") The game's panel at the top of the screen, the clock
// (MenuPanels_DrawGameTime 0x102201F0: time, grid, weekday and weather icons) with a small turning compass and a dot for
// each character around, is drawn by 0x102203B0 on the panel object [0x10666E84]; MenuPanels_CallPanel1021F240And
// 102203B0 (0x1021ED90, cdecl, pops 0) updates the panel (0x1021F240) and jumps there. 0x102203B0 first runs three updates
// (0x1021F410, 0x1021FCE0, 0x1021FE10), then draws only while the panel's byte +0xD is set (0x102203D3..0x102203D8,
// Menu_GetPanelByte0D 0x1021EDE0 reads the same byte). vd_hide_game=1 clears that byte for this one call and puts it
// back: the updates run as always and nothing of the panel is drawn.
// whether my_Draw draws a clock now (its early returns for the title, an event or a hidden interface are not asked: the
// game's panel is not drawn then either, or is not ours to judge; not read). Style 2: the clock bar, or the widget in a
// zone (zone > 0), or the detail window; style 1: the clock window.
static bool mod_draws_clock() {
  if (!S("vd_show", 1)) return false;
  if (!g_test_on && !xistate::vana_time_ready()) return false;
  if (S("vd_style", 2) != 2) return true;
  return S("vd_clocks", 1) || S("vd_details", 0) || cur_zone() > 0;
}
static xikit::fn<decltype(&MenuPanels_CallPanel1021F240And102203B0)> prev_Panel;
static void __cdecl my_Panel() {
  uint8_t *panel = *xikit::game<uint8_t *>(0x10666E84u);
  // (8 Dec, the audit) hidden only while this mod draws a clock or the widget (mod_draws_clock): with vd_show 0 or the clock
  // bar off in style 2, nothing of ours stands in its place and the game's panel stays
  if (!panel || !S("vd_hide_game", 1) || !mod_draws_clock()) { prev_Panel(); return; }
  uint8_t was = panel[0xD]; panel[0xD] = 0; prev_Panel(); panel[0xD] = was;
}

extern "C" __declspec(dllexport) int xikit_mod_init(const XikitHost *host) {
  g_host = host;
  vd_fmt(g_alarm_path, sizeof g_alarm_path, "%s\\vanadiel_alarms.txt", host->dir);
  vd_fmt(g_log_path, sizeof g_log_path, "%s\\vanadiel_weather.csv", host->dir);
  host->declare_int("vd_show", 1, 0, 1, "1: the Vana'diel clock (/vana)");
  host->declare_int("vd_x", -6, -640, 640, "the clock: across, in 640-wide interface units; negative from the right edge");
  host->declare_int("vd_style", 2, 1, 2, "2: one round widget as FFXIV's minimap (clocks, map, weather, buttons); 1: the separate clock, minimap and compass");
  host->declare_int("vd_r", 40, 24, 160, "the widget: the map's radius (640-wide interface units; a choice: 40)");
  host->declare_int("vd_corner", 0, 0, 5, "the widget's place: 0 just above the game's chat log, at its left edge (read from the log's window; bottom left until the log is seen), 1 bottom right, 2 bottom left, 3 top right, 4 top left, 5 at vd_map_x, vd_map_y");
  host->declare_int("vd_daylight", 1, 0, 1, "the widget: 1 the daylight marker on the rim's left half: the sun by day (6:00-17:59), a crescent by night; 0:00 at the bottom, 12:00 at the left, 24:00 at the top");
  host->declare_int("vd_next_day", 0, 0, 1, "the widget: 1 adds the line '<next weekday> in m:ss' (real minutes until the next Vana'diel day) under the map");
  host->declare_int("vd_frame", 0, 0, 1, "the widget and the clock bar: 0 a panel of ours in the game's window colours, 1 the game's own window frame");
  host->declare_int("vd_text", 100, 50, 200, "the widget's and the clock bar's text size, in percent of the game's font (the buttons' labels are larger)");
  host->declare_int("vd_clocks", 1, 0, 1, "1: the clock bar at the top of the screen: VT (Vana'diel), LT (local, vd_lt), JST (Japan, vd_jst)");
  host->declare_int("vd_clock_side", 0, 0, 1, "the clock bar: 0 at the top left of the screen, 1 at the top right (/vana side)");
  host->declare_int("vd_clock_y", 4, 0, 400, "the clock bar: its top, in 480-high units from the top of the screen");
  host->declare_int("vd_clock_12h", 1, 0, 1, "the clock bar: 1 twelve hours as 05:59:12PM, 0 twenty-four hours as 17:59:12");
  host->declare_int("vd_zoom", 3, 1, 5, "the widget: zoom, 1 the widest to 5 the closest (+ and - buttons)");
  host->declare_int("vd_north", 0, 0, 1, "the widget: 1 north up, 0 turned with your facing (the N button or the N on the rim)");
  host->declare_int("vd_details", 0, 0, 1, "the widget: 1 also shows the old detail window (its lines are under the map now)");
  host->declare_int("vd_lt", 1, 0, 1, "the clocks: 1 shows your local time (LT) beside the Vana'diel time");
  host->declare_int("vd_jst", 1, 0, 1, "the clock: 1 shows Japan's time (JST, UTC+9: Square Enix's)");
  host->declare_int("vd_12h", 0, 0, 1, "the old clock window (vd_style 1, vd_details): 1 shows the real clocks in 12 hours (a.m., p.m.)");
  host->declare_int("vd_y", 52, -480, 480, "the clock: down, in 480-high units; negative from the bottom");
  host->declare_int("vd_icons", 1, 0, 1, "1: the game's own weekday and weather icons in the clock");
  host->declare_int("vd_log", 0, 0, 1, "1: the weather seen in this zone, under the clock (/vana log)");
  host->declare_int("vd_log_quiet", 180, 30, 3600, "frames a zone's weather must hold before it is logged (a choice: 180, about 3 s)");
  host->declare_int("vd_alarms", 1, 0, 1, "1: alarms ring in the chat log (/vana alarm)");
  host->declare_int("vd_map", 0, 0, 1, "1: the minimap, from the game's own map when you have it (/vana map)");
  host->declare_int("vd_map_size", 160, 80, 400, "the minimap's size in interface units");
  host->declare_int("vd_map_x", -6, -640, 640, "the minimap: across; negative from the right edge");
  host->declare_int("vd_map_y", 150, -480, 480, "the minimap: down; negative from the bottom");
  host->declare_int("vd_map_others", 1, 0, 1, "1: the characters around as small dots on the minimap");
  host->declare_int("vd_compass", 0, 0, 1, "1: the compass strip at the top (/vana compass)");
  host->declare_int("vd_compass_y", 6, -480, 480, "the compass: down, in 480-high units");
  host->declare_int("vd_turn", 0, -3600, 3600, "the heading's zero, in tenths of a degree (/vana calibrate sets it)");
  host->declare_int("vd_turn_sign", 1, -1, 1, "1 or -1: the heading's direction (/vana flip)");
  host->declare_int("vd_calibrated", 0, 0, 1, "set by /vana calibrate");
  host->declare_int("vd_hide_game", 1, 0, 1, "1: hide the game's own clock panel (its time, grid, icons, compass and dots)");
  host->declare_int("vd_dry", 0, 0, 1, "(tests) 1: a line for the chat log goes to xikit.log instead");
  vd_alarms_load(g_alarm_path); int seen = vd_log_load(g_log_path);
  xicmd::add("vana", command);
  if (xicmd::install(host) != XIKIT_OK) host->log("vanadiel: Command_RunLine not hooked: no /vana (the settings still work)");
  host->log("vanadiel: %d alarms, %d weather sightings read", vd_alarm_count(), seen);
  if (XI_HOOK(host, MenuPanels_CallPanel1021F240And102203B0, my_Panel, prev_Panel) != XIKIT_OK) host->log("vanadiel: the game's clock panel not hooked: it stays");
  // (7 Dec, V2) the widget's buttons take their clicks, and the world under it is not picked (hotbar.cpp's way)
  if (XI_HOOK(host, Cursor_EnterMode1, my_Down, prev_Down) || XI_HOOK(host, Cursor_ToggleFlag1, my_Up, prev_Up) || XI_HOOK(host, Target_PickNearestToPoint, my_Pick, prev_Pick))
    host->log("vanadiel: the clicks not hooked: the widget's buttons do nothing (/vana zoom, /vana north work)");
  return XI_HOOK(host, Menu_DrawLayers, my_Draw, prev_Draw);
}
extern "C" __declspec(dllexport) void xikit_mod_unload(void) { ximap::release(g_map); if (g_mtex) { g_mtex->Release(); g_mtex = nullptr; } }
