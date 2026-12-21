// hotbar_core.h -- shared between hotbar.cpp (the tree's headers) and hotbar_core.cpp (Windows' headers)
#pragma once
#define HB_BARS 10
#define HB_SLOTS 24   // (6 Dec, the owner) 24 slots a bar (was 12); the default keys cover the first 12
#define HB_LINES 8
#define HB_SETS 8
struct HbKey { int vk, ctrl, alt, shift; char name[16]; int dflt; };   // dflt: one of the default keys (hb_read)
// one slot's action, resolved to command lines
struct HbAct {
  int used;
  char label[48];
  char kind[12];                        // ma ja ws pet item input macro ct line hb
  char icon[260];                       // an image file, "" for none
  int nlines; char line[HB_LINES][200]; int wait_ms[HB_LINES];    // line i runs wait_ms[i] after line i-1
  int mp, tp;                           // costs from XIVhotbar2's resource tables (0: none)
  int id, recast_id;                    // (28 Nov) its id and recast_id in XIVhotbar2's resource tables (Windower's), 0: none
  char rtype[24];                       // (6 Dec) the resource's type (WhiteMagic, BlackMagic, BloodPactRage, Samba...), "" for none
  char tip[200];                        // the tooltip's second line
  char source[24];                      // where it came from: hotbar.txt, Root, Base, a job or set name
  char spec[320];                       // (29 Nov) what makes it again (hb_make_spec): "xiv|type|action|target|alias|icon"
                                        // or "line|label|command|icon"; layout mode and /htb set write these
};
// cols: slots in a row (29 Nov; FFXIV's hotbar shapes: 12x1, 6x2, 4x3, 3x4, 2x6, 1x12); vertical is cols == 1 (the old "v").
// shared: the bar's slots are kept for every job (hotbar_slots.txt), not the job's (FFXIV's "shared" hotbars)
// cross (15 Dec, build plan 6.16 / HOTBAR_PLAN C3): an 8-slot bar drawn as FFXIV's cross hotbar, two diamonds (slots
// 1-4 the d-pad's up, right, down, left; 5-8 Y, B, A, X: the order hb_pad runs them). Drawing only: the slots, their
// keys, the pad, compact mode and every command work as for any bar; with another slot count it draws by cols.
struct HbBar { int used, slots, x, y, vertical, cols, shared; HbKey key[HB_SLOTS]; int cross; };
struct HbConfig {
  int nbars; HbBar bar[HB_BARS];
  char job[16], sub[16];
  char sets[HB_SETS][32]; int nsets;
  int env;                              // 0 field, 1 battle (the starting one: hotbar.txt's env line)
  char xiv[260];                        // XIVhotbar2's folder (with data/, images/, priv_res/), "" for none
  char custombg[260];                   // (6 Dec) hotbar.txt's "background <file>": the "Custom" background, "" none
  char windower[260];                   // (29 Nov) Windower's folder (res\monster_abilities.lua), "": the one holding xiv
  int xiv_keys;                         // 1: keys from <xiv>/data/default_keybinds.lua
  HbKey env_key;                        // toggles field/battle
  HbKey cprev, cnext;                   // (6 Dec) compact mode: the previous and next page ("compactkeys <prev> <next>")
};
// the slots as shown: [env][bar][slot]
struct HbLayout { HbAct a[2][HB_BARS][HB_SLOTS]; };
extern "C" {
// hotbar.txt (and the XIVhotbar2 files it names) into cfg and the layout; err gets the first problem; 0: no hotbar.txt.
// ovr (or NULL): the job, subjob and sets to read instead of hotbar.txt's own ("htb job", "htb set", the game's job).
// Then hotbar_layout.txt (the bars as layout mode left them) and hotbar_slots_<job>.txt (the slots layout mode, the
// picker and /htb set, clear, rename changed, for that job; hotbar_slots.txt with no job), each later file winning.
int hb_read(const char *dir, HbConfig *cfg, HbLayout *lay, char *err, int errlen, char *note, int notelen, const HbConfig *ovr);
// (29 Nov) a slot from its spec (HbAct.spec); 0 if the spec makes nothing runnable
int hb_make_spec(HbAct *a, const char *spec);
// the bars of cfg into hotbar_layout.txt (every bar: "bar ..." or "off N"); 1 written
int hb_save_bars(const char *dir, const HbConfig *cfg);
int hb_migrate_defaults(const char *dir);   // (7 Dec) the earlier default vertical bars brought to two across, six down
// one slot of one environment (0 field, 1 battle) for a job ("" none) into its hotbar_slots file: spec, or NULL/""
// to empty the slot; 1 written
int hb_save_slot(const char *dir, const char *job, int env, int bar, int slot, const char *spec);
// The picker's lists (29 Nov), from XIVhotbar2's resource tables (priv_res): tab 0 magic (not trusts), 1 trusts,
// 2 job abilities, 3 weapon skills. Spells and abilities whose tables give levels are listed when the main job
// (number by the game, its short name ens matched in priv_res/jobs.lua) or the subjob has the level; with no job
// known, all. learned (or NULL): the game's learned-spell list (xistate::spell_learned: 1, 0, -1 not come); while it
// has come, spells and trusts are listed as Petit Trois lists them: learned, and (not trusts) a job of the two has the
// spell at some level (action_picker.lua build_actions); before, by the levels as above.
struct HbPick { char name[48], type[8], target[8], group[24], sub[24], scope[8], icon[260]; int id; };   // (6 Dec) scope: Single, AoE, Self
// (29 Nov) learned(tab, id): the game's lists (xistate: spells by id; job abilities as record id + 0x200; weapon skills
// as record id); 1, 0, -1 not come. Abilities and weapon skills the game lists are listed as they are (no level filter).
// (7 Dec) the main job's and subjob's levels the job files' rows are checked against (Petit Trois's action_req_check);
// 0 not known (no level check). hb_rejected: rows the check left out at the last hb_read, and the first of them.
void hb_set_levels(int main_lv, int sub_lv);
// (7 Dec) the pet's name: its job-file table is read after the subjob's (Petit Trois's petname tables), "" none; and
// the combat skills by Windower's skill number (1 Hand-to-Hand .. 12 Staff, 25 Archery, 26 Marksmanship), -1 not known
void hb_set_pet(const char *name);
void hb_set_skills(int (*skill)(int));
int hb_rejected(char *first, int n);
int hb_pick_list(int tab, const char *main_job, int main_lv, const char *sub_job, int sub_lv, int (*learned)(int, int), HbPick *out, int max);
// (29 Nov) what XIVhotbar2's tables say of an action, for the tooltip (Petit Trois's text_formatter: name, target,
// description, skillchains, range, MP cost; and cast time and recast from spells.lua). kind ma, ja, pet, ws. 0: not found
struct HbInfo { char name[48], type[24], sc[64], desc[480]; int mp, tp; float range, cast, recast; int id, recast_id; };
int hb_action_info(const char *kind, const char *action, HbInfo *out);
// (29 Nov) skillchains, ported from Petit Trois's lib/skillchains.lua (its rules: hotbar_core.cpp). Times in ms (hb_now_ms).
// hb_sc_action: one 0x028 action (the actor's id, the message's param, the first target's id, its first action's message);
// 1 when a target's properties changed. hb_sc_attempt: properties applied to a target as a weapon skill's would be.
// hb_sc_chain: 1 when the slot's action would make a skillchain on the target now (out: the property and its level).
// hb_sc_burst: 1 when a spell would magic burst (element: the spell's). hb_sc_state: the target's properties, the ms
// left of the chain window and of the burst window.
struct HbChain { char property[16]; int level; };
int hb_sc_action(unsigned actor, unsigned param, unsigned target, int message, unsigned now);
void hb_sc_attempt(unsigned target, const char inc[][16], int ninc, unsigned now);
int hb_sc_chain(unsigned target, const char *kind, const char *action, int chain_affinity, int immanence, unsigned now, HbChain *out);
int hb_sc_burst(unsigned target, const char *kind, const char *action, int burst_affinity, unsigned now, int *element);
int hb_sc_state(unsigned target, unsigned now, char *props, int n, int *window_ms, int *burst_ms);
void hb_sc_reset(void);
// (29 Nov) items. hb_set_inventory: the inventory hotbar.cpp reads from the game (xistate::item), the temporary items then
// the inventory (Petit Trois's order), before hb_read (autoitem slots are made from it). hb_item_id: an item's id by name
// in Windower's res/items.lua. hb_weapon_set: Petit Trois's weapon set name for an item's skill ("Sword"...), "" none.
// hb_set_horizon: Petit Trois's PlayingHorizonXI (priv_res/horizon_spells.lua for the spells). hb_set_learned: the game's
// learned lists (as hb_pick_list's learned), which bstpet slots are made from.
const char *hb_dat_note(void);                                       // what the game's item files gave last (for the log)
void hb_set_horizon(int on);
void hb_set_learned(int (*learned)(int, int));
struct HbInvItem { int id, count; };
void hb_set_inventory(const HbInvItem *items, int n);
int hb_item_id(const char *name);
const char *hb_weapon_set(int item_id);
int hb_create_file(const char *dir, const char *name, const char *text);   // (8 Dec) only when no such file is there (CREATE_NEW)
long long hb_mtime(const char *dir);                                  // hotbar.txt's time and size, 0 without one
int hb_key_down(const HbKey *k);                                      // the key with exactly its modifiers held (polling)
// Key presses from the game window's messages (no system call per frame): the window is subclassed once; each fresh
// WM_KEYDOWN / WM_SYSKEYDOWN (not auto-repeat, not a modifier key) is queued with its modifiers and the stamp() taken
// at that moment (the chat line's text before the WM_CHAR that may follow). hb_msg_next pops one press.
struct HbPress { HbKey key; unsigned stamp; };
int hb_msg_install(void *hwnd, unsigned (*stamp)(void));             // 1: subclassed (or already)
void hb_msg_uninstall(void);
int hb_msg_next(HbPress *out);
long hb_msg_seen(void);                                               // key messages seen since install
int hb_is_foreground(void *hwnd);                                     // the game's window (or a window it owns) has focus
unsigned hb_now_ms(void);
void hb_clock_add(int ms);                                            // (tests) the clock hb_now_ms gives moved on
void hb_copy(char *dst, int n, const char *src);
int hb_write_file(const char *dir, const char *name, const char *text);
int hb_fmt(char *dst, int n, const char *fmt, ...);
int hb_ieq(const char *a, const char *b);                             // equal, ignoring case
// an image file as 32-bit BGRA (straight alpha), w x h, caller frees with hb_image_free; 0 on failure
int hb_image_load(const char *path, int *w, int *h, unsigned **pixels);
int hb_res_path(const char *rel, char *out, int n);
// (6 Dec) the wallpapers: every image under XIVhotbar2's images\ but its own art folders (icons, other, cor, sch,
// cooldown, themes), sorted by path; name: the file's name without its extension and its " [wp_...]" tag
int hb_wallpapers(char (*path)[260], char (*name)[40], int max);   // (6 Dec) a file of XIVhotbar2's folder, 0 when it is not there
void hb_image_free(unsigned *pixels);
// ---- (8 Dec) layout the drawing code asks of the core (pure functions, tested in kit/xikit/test/hotbar_core_test.py)
// A slot's label and its bottom-right number (the charges) share one row of the slot and must not overlap (the owner,
// 8 Dec). Widths in the same unit (pixels); w the slot's width, nw the number's width (0: no number), gap the space kept
// between them. The number is drawn flush right, 1 unit in from the slot's edge, so it covers [w-1-nw, w-1].
float hb_label_room(float w, float nw, float gap);                    // the width the label may take (never below 0)
float hb_label_x(float w, float lw, float nw, float gap);             // the label's left edge from the slot's: centred in the
                                                                      // slot if that clears the number, else centred in the room left of it, never left of 1
// A grip strip above a rectangle r (left, top, right, bottom): the same width, h high, gap above r's top (Petit Trois's
// utility_panel.lua: GRIP_H 10 and GRIP_GAP 2); out is the strip.
void hb_grip_strip(const float r[4], float h, float gap, float out[4]);
// the rectangle holding both a and b
void hb_rect_union(const float a[4], const float b[4], float out[4]);
// a press and its release closer than slop (both axes) is a click, not a drag
int hb_is_click(float x0, float y0, float x1, float y1, float slop);
}
