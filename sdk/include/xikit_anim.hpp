// xikit_anim.hpp -- (27 Nov, CLIENT_LIBRARY L21) an actor's motions: each one's frame, speed and weight, read and set;
// an actor frozen (its motions held) and let go. Header only; include it after xikit_sdk.hpp. Render thread only.
//
// From the game's code, as speedfix's limbs read it (kit/speedfix/sf_main.cpp, "Liminality, the limbs"; docs/RENDERER.md
// 3d): OnMove calls CYyModel_ForEachPart130 (0x1002C2A0) on the actor's model at +0x674; its parts are the list at
// model +0x44 (0x1002B5A0), linked at +4; each part's motion lists at +0x24 go to MotionQueList_ProcessAll (0x1001A3E0):
// 7 queues at +0x78, +0x64 ... +0x00, each a list at queue +4 linked at element +4. For an element whose vtable is
// CYyMotionQue's (0x1032A1C0), CYyMotionQue_ComputeFrameAdvance (0x1001A8E0) adds to the frame +0x24 each OnMove
// step * res[+0x36] * 0.5 * speed (+0x28), unless the loop count +0x2C is negative; the weight is +0x10. The drawing
// only samples the pose at that frame. So a motion with speed 0 holds its frame, and a frame written is the frame drawn.
//
// What the Freezer does not do: stop the game from starting a new motion on a frozen actor (a motion that starts while
// frozen is frozen at the next freeze_frame() call, which a mod makes once a frame).
//
// (2 Dec) Also here: the motions an actor can play, listed by name, and one played (L22, section "Playing"); a pose
// edited per bone after the motions and before the skinning, mirrored, and written as text (L23, section "Posing").
#pragma once
#include <string.h>
#include "xikit_sdk.hpp"

namespace xianim {

struct Motion { void *el; float frame, speed, weight; int queue; };
// Whether an actor is a CXiSkeletonActor, the only kind with the model at +0x674 walked below. The game asks the same
// before it touches a record's actor's motions: Acter_ResetMotionCounters (0x10087E40) and Acter_AdvanceMotionTimer
// (0x10087E80) call CYyObject_IsKindOf (0x1002C8F0, thiscall) on the record's +0xA0 with CXiSkeletonActor_classdesc
// (0x10330EBC) first. (27 Nov: the owner's crash at prishe.dll+0x10F20 was this walk on a door's actor, which is not
// one: actor +0x6B8 held no part list.)
inline bool is_skeleton_actor(void *actor) {
  if (!actor) return false;
  typedef char (__thiscall *Fn)(void *, void *);
  return reinterpret_cast<Fn>(XI_GAME(0x1002C8F0u))(actor, XI_GAME(0x10330EBCu)) != 0;
}
// The motions of an actor (at most max): CYyMotionQue elements of every part's 7 queues. 0 for an actor that is not a
// CXiSkeletonActor.
inline int motions(void *actor, Motion *out, int max) {
  if (!is_skeleton_actor(actor)) return 0;
  uintptr_t vt = reinterpret_cast<uintptr_t>(xikit::game<void>(0x1032A1C0u));
  uint8_t *model = static_cast<uint8_t *>(actor) + 0x674;
  uint8_t *part = *reinterpret_cast<uint8_t **>(model + 0x44); int n = 0, parts = 0;
  while (part && parts++ < 32) {
    uint8_t *list = part + 0x24;
    for (int q = 0; q < 7; q++) {
      uint8_t *el = *reinterpret_cast<uint8_t **>(list + 0x78 - 0x14 * q + 4); int k = 0;
      while (el && k++ < 64) {
        if (*reinterpret_cast<uintptr_t *>(el) == vt && n < max) {
          Motion &m = out[n++]; m.el = el; m.queue = q;
          m.frame = *reinterpret_cast<float *>(el + 0x24); m.speed = *reinterpret_cast<float *>(el + 0x28); m.weight = *reinterpret_cast<float *>(el + 0x10);
        }
        el = *reinterpret_cast<uint8_t **>(el + 4);
      }
    }
    part = *reinterpret_cast<uint8_t **>(part + 4);
  }
  return n;
}
inline void set_frame(void *el, float f) { if (el) *reinterpret_cast<float *>(static_cast<uint8_t *>(el) + 0x24) = f; }
inline void set_speed(void *el, float s) { if (el) *reinterpret_cast<float *>(static_cast<uint8_t *>(el) + 0x28) = s; }

// Freezing: each motion's speed kept and set to 0; let go puts back the speed of each motion still there (one whose
// speed the game changed meanwhile is left as the game set it). 64 motions each.
// (1 Dec) Up to kActors actors, one for each slot of the game's record array: xikit_state.hpp's kRecords (0x900, the
// pointers in ActerBuffPtr that ActerBuff_FindByField78 0x10086FE0 loops over), each record holding one actor at +0xA0.
// The cap was 16 before, a number nothing in the game's code gave: "everyone held" stopped silently at the 16th. The
// storage is the Freezer itself (520 bytes an actor, 1.2 MB in all): keep one as a static or a global, not on a stack.
struct Freezer {
  static const int kActors = 0x900;
  struct Held { void *el; float speed; };
  struct Entry { void *actor; Held held[64]; int n; };
  Entry e[kActors] = {}; int count = 0;
  Entry *find(void *a) { for (int i = 0; i < count; i++) if (e[i].actor == a) return &e[i]; return nullptr; }
  bool frozen(void *a) { return find(a) != nullptr; }
  // freeze an actor, or (called again, once a frame) also hold motions that started since. false: no actor, or
  // kActors held already
  bool freeze(void *a) {
    if (!a) return false;
    Entry *x = find(a);
    if (!x) { if (count == kActors) return false; x = &e[count++]; x->actor = a; x->n = 0; }
    hold(x);
    return true;
  }
  void hold(Entry *x) {
    Motion m[64]; int n = motions(x->actor, m, 64);
    for (int i = 0; i < n; i++) {
      bool have = false; for (int k = 0; k < x->n; k++) have |= x->held[k].el == m[i].el;
      if (!have && x->n < 64) { x->held[x->n].el = m[i].el; x->held[x->n].speed = m[i].speed; x->n++; }
      set_speed(m[i].el, 0.0f);
    }
  }
  void freeze_frame() { for (int i = 0; i < count; i++) hold(&e[i]); }   // (each entry directly: no search, with many held)
  void thaw(void *a) {
    Entry *x = find(a); if (!x) return;
    Motion m[64]; int n = motions(a, m, 64);
    for (int k = 0; k < x->n; k++) for (int i = 0; i < n; i++) if (m[i].el == x->held[k].el && m[i].speed == 0.0f) set_speed(m[i].el, x->held[k].speed);
    *x = e[--count];
  }
  void thaw_all() { while (count) thaw(e[count - 1].actor); }
  // step a frozen actor by df frames (each held motion's frame += df)
  void step(void *a, float df) { Motion m[64]; int n = motions(a, m, 64); for (int i = 0; i < n; i++) set_frame(m[i].el, m[i].frame + df); }
};


// ======== Playing (2 Dec, CLIENT_LIBRARY L22): the motions an actor can play, and one played ========
//
// From the game's code (docs/MOTIONS.md; read again 2 Dec on build 6A995428 with capstone):
// - A motion is a chunk of type 0x2B in a loaded resource, named by four bytes. CXiSkeletonActor::SetMotion (0x100CD540)
//   finds the chunks whose name matches the asked name in its first three bytes (ResourceIter_FindFirst(it, resource,
//   0x2B, name & 0xFFFFFF, 0xFFFFFF), then ResourceIter_FindNext), in the resource and then each parent
//   (CMoResource::GetParent 0x10072270, the parent's own handle at +0x14). Each chunk's fourth byte, read as a digit
//   (the CRT's atoi through 0x10312872), is the queue it starts on when the caller's queue argument is below 5.
// - The iterator (0x100742B0, 0x100743D0, 0x100745C0): the current chunk is at iterator +0x14; a chunk's name is the
//   dword at +0x20 and its type the low 7 bits of +0x24 (ResourceIter_MatchCurrent 0x10074380 compares both).
// - CXiSkeletonActor::SetMotionFromSources (0x100CD920, __thiscall, `ret 0x2C`: data/purges.json, 11 dwords) runs
//   SetMotion on the actor's resources: the list at actor +0x7E4 (List_GetTail 0x1002C7C0, then each element's +8,
//   the element's handle at +0x1C), and the handles its virtuals +0x400 and +0x1DC hand back (__thiscall (actor,
//   &out), `ret 4`; for CXiSkeletonActor's vtable 0x10330F40 they are 0x100A47F0 and 0x10082200, which copy actor
//   +0x864 and +0xB4). Which of these it searches for a given actor depends on actor +0x88, +0x70 and the model
//   kind (0x100CD920's branches); motion_chunks() lists all three. A handle is used only when
//   ResourceHandle_IsResident (0x10071060, __fastcall: ECX = the address of the handle) says so, as the game does.
// - Its arguments are SetMotion's, passed on unchanged: the PS2 build's debug data names and types SetMotion's
//   (data/ps2_dwarf_funcs.json 0x100CD540, SetMotion__15XiSkeletonActorFP14YmResourceFileUiffiffiiff): resid (the
//   name), wt, sp, lp, in, out (float, float, int, float, float), layno, sync (int, int), sframe, eframe (float,
//   float); the twelfth, the resource to search (YmResourceFile*), is SetMotionFromSources' last (0 = its own choice).
// - The game's own call for idle, walk and run (sub_100C83C0 at 0x100C86A7, 0x100C8821, 0x100C8866; pushes read):
//   (name, wt 1.0, sp the rate, lp 0, in [esp+0x24] (16.0 at 0x100C8613, else 0x100D4B20's result), out 1.0, layno
//   0, sync (0 when the actor's virtual +0x200 is true, else 1, and 0 for `jmp`), sframe 0, eframe 0, resource 0).
//   It returns 0 when a motion started: the game stores the name at actor +0x7D8 only then (0x100C86AC, 0x100C8826).
// - The chunk's frame count is the short at +0x34 and its rate the float at +0x36 (what CYyMotionQue::AppendSync
//   0x1001AD00 reads of the new motion, 0x1001AE6A and 0x1001AE76; docs/FORMATS.md 4: d+0x04, one less than the
//   file's after the setup).
// - What the game does on the next frames (docs/MOTIONS.md 3): it starts its own choice again only when that choice
//   changes (the actor moves, stops, changes kind); while it does not, a motion played here stays, but a change of
//   the game's rate is set on every queue's current motion.
// - Thread: the render thread. The game's own call is in OnMove, a task of the same task pass (CMoTaskMng 0x10074C30)
//   that issues the drawing (docs/RENDERER.md 3d).
struct MotionChunk { uint32_t name; int frames; float rate; };
// four characters as the game holds a name (the first character in the low byte): "idl " is 0x206C6469
inline uint32_t motion_name(const char *s) {
  uint32_t n = 0; for (int i = 0; i < 4; i++) { uint8_t c = s && s[i] ? static_cast<uint8_t>(s[i]) : ' '; n |= uint32_t(c) << (8 * i); if (!s || !s[i]) s = nullptr; }
  return n;
}
inline void motion_name_text(uint32_t n, char out[5]) {
  for (int i = 0; i < 4; i++) { char c = static_cast<char>(n >> (8 * i)); out[i] = c >= 32 && c < 127 ? c : '?'; }
  out[4] = 0;
}
namespace motion_detail {
inline bool resident(void **handle) {
  typedef uint8_t (__fastcall *Fn)(void **);
  return handle && *handle && reinterpret_cast<Fn>(XI_GAME(0x10071060u))(handle) != 0;
}
inline void *get_handle(void *actor, unsigned slot) {   // the actor's virtual slot (+0x400 or +0x1DC): (actor, &out)
  typedef void **(__thiscall *Fn)(void *, void **);
  void *out = nullptr;
  void **p = reinterpret_cast<Fn>((*reinterpret_cast<void ***>(actor))[slot / 4])(actor, &out);
  return p && resident(p) ? *p : nullptr;
}
}  // namespace motion_detail
// the resources (handles) SetMotionFromSources searches for this actor, resident ones only, each once
inline int motion_sources(void *actor, void **out, int max) {
  if (!is_skeleton_actor(actor)) return 0;
  int n = 0;
  auto add = [&](void *h) { if (!h) return; for (int i = 0; i < n; i++) if (out[i] == h) return; if (n < max) out[n++] = h; };
  typedef void *(__thiscall *Tail)(void *);
  void *el = reinterpret_cast<Tail>(XI_GAME(0x1002C7C0u))(*reinterpret_cast<void **>(static_cast<uint8_t *>(actor) + 0x7E4));
  for (int k = 0; el && k < 64; k++) {
    void *h = *reinterpret_cast<void **>(static_cast<uint8_t *>(el) + 0x1C);
    if (motion_detail::resident(&h)) add(h);
    el = *reinterpret_cast<void **>(static_cast<uint8_t *>(el) + 8);
  }
  add(motion_detail::get_handle(actor, 0x400));
  add(motion_detail::get_handle(actor, 0x1DC));
  return n;
}
// The motion chunks (type 0x2B) of those resources and their parents, the first of each name, in the order SetMotion
// searches (the actor's own resource before its parents). A browser plays one by its first three characters.
inline int motion_chunks(void *actor, MotionChunk *out, int max) {
  void *src[8]; int ns = motion_sources(actor, src, 8), n = 0;
  typedef void (__thiscall *First)(void *, void *, int, uint32_t, uint32_t);
  typedef void *(__thiscall *Next)(void *, int);
  typedef void *(__thiscall *Parent)(void *);
  int &depth = *reinterpret_cast<int *>(XI_GAME(0x1047D130u));     // g_resourceFindDepth: SetMotion takes 1 off a parent step
  for (int s = 0; s < ns; s++) {
    void *rf = src[s];
    for (int up = 0; rf && up < 16; up++) {
      void *res = *reinterpret_cast<void **>(rf); if (!res) break;
      alignas(4) uint8_t it[0x20] = {};
      reinterpret_cast<First>(XI_GAME(0x100742B0u))(it, res, 0x2B, 0, 0);
      for (int k = 0; k < 4096; k++) {
        uint8_t *c = *reinterpret_cast<uint8_t **>(it + 0x14); if (!c) break;
        uint32_t nm = *reinterpret_cast<uint32_t *>(c + 0x20); bool have = false;
        for (int i = 0; i < n; i++) have |= out[i].name == nm;
        if (!have && n < max) { out[n].name = nm; out[n].frames = *reinterpret_cast<int16_t *>(c + 0x34); out[n].rate = *reinterpret_cast<float *>(c + 0x36); n++; }
        reinterpret_cast<Next>(XI_GAME(0x100745C0u))(it, 0);
      }
      void *par = reinterpret_cast<Parent>(XI_GAME(0x10072270u))(res);
      if (!par || par == res) break;
      rf = *reinterpret_cast<void **>(static_cast<uint8_t *>(par) + 0x14);
      depth--;
    }
  }
  return n;
}
// Play the motion named by name's first three characters (motion_name("idl")), as the game plays its idle: each chunk
// of that name starts on the queue its fourth character names. speed: the rate (sp; the game passes its own rate);
// loop: lp (the game passes 0); blend_in: in (the game passes 16.0 in one branch); sync: 0 SetSlotMotion (start now),
// 1 MotionQueList_QueueMotion (after the current one, in step: docs/MOTIONS.md 2). Returns the game's result: 0 when
// a motion started; 1 when none did (no chunk of that name, or a resource not resident); -1 not a skeleton actor.
inline int play(void *actor, uint32_t name, float speed, int loop, float blend_in, int sync) {
  if (!is_skeleton_actor(actor)) return -1;
  typedef int (__thiscall *Fn)(void *, uint32_t, float, float, int, float, float, int, int, float, float, void *);
  uint32_t nm = (name & 0xFFFFFFu) | 0x20000000u;      // the fourth byte as the game's own names have it ("idl ")
  return reinterpret_cast<Fn>(XI_GAME(0x100CD920u))(actor, nm, 1.0f, speed, loop, blend_in, 1.0f, 0, sync, 0.0f, 0.0f, nullptr);
}

// ======== Posing (2 Dec, CLIENT_LIBRARY L23): a bone's rotation set or turned after the motions, before skinning ========
//
// From the game's code (build 6A995428, capstone; tree/src/Skeleton.cpp, SkelBind.cpp):
// - Model_AnimateAndPose (0x1002A140, __thiscall (part, actor, ...), `ret 0x14`) runs for each part of the actor's
//   model (Model_AnimateEntry 0x1002C2D0 walks model +0x44, linked at +4, the same walk as motions() above). In order:
//   Skel_BindShared (0x10034330, ECX = part +8) points 0x1045EC24 at the part's skeleton; MotionQueue_UpdateAllChannels
//   (0x1001A420, ECX = part +0x24, at 0x1002A27B) samples the motions into the pose scratch 0x1045F030 (0x34 bytes a
//   bone: quaternion x, y, z, w at +0, translation +0x10, scale +0x1C; docs/FORMATS.md 4); Skel_LoadBoneRotTrans
//   (0x10034620, ECX = part +8, at 0x1002A2F0, its only caller) multiplies each bone's quaternion by the skeleton's bind
//   rotation (Quat_Multiply 0x10032B50 with this = the scratch, the record's quaternion second), normalises it and adds
//   the bind translation; then Skel_ComposeMode (0x100347D0, at 0x1002A310, 0x1002A353, 0x1002A361) builds each bone's
//   matrix from the scratch into the table at [0x1045EC20], which the skinning reads ([0x10457550], FORMATS.md 2.4).
// - So a rotation written into the scratch when Skel_LoadBoneRotTrans returns is the bone's local rotation the matrix
//   is built from. The hook here is on Skel_LoadBoneRotTrans (in the kit's manifest): the game's own function first,
//   then, when the part (ECX - 8) belongs to an actor with a pose here, each posed bone: turn: q = q x r (Quat_Multiply,
//   the game's own, in the order it applies the bind rotation), set: q = r; then Quat_NormalizeInPlace (0x10032DA0),
//   as the game does. Bones from 0 to the skeleton's count (the u16 at [0x1045EC24] +0x32, what the function loops to).
// - Quaternions are x, y, z, w (Quat_SetIdentityChained 0x10032A40 writes 1.0 at +0xC); Quat_Multiply's instructions
//   compute the Hamilton product a x b with a = this (vector part a.w b + b.w a + a cross b, w = a.w b.w - a.b).
// - Thread: the drawing's (PerActor_FourBucketStaggeredUpdate 0x100CBDE0 reaches Model_AnimateAndPose; RENDERER.md 3d).
// What is not known: whether the actors' composed matrices are used for anything other than the drawing (collision,
// attachment points through GetElem): a probe step (docs/CLIENT_LIBRARY.md L23).
struct Quat { float x, y, z, w; };
inline Quat quat_identity() { return Quat{ 0, 0, 0, 1 }; }
// Quat_Multiply (0x10032B50) as its instructions compute it: a x b, a the `this`
inline Quat quat_mul(const Quat &a, const Quat &b) {
  return Quat{ b.w * a.x + b.x * a.w + (a.y * b.z - b.y * a.z), b.y * a.w + b.w * a.y + (b.x * a.z - a.x * b.z),
               b.w * a.z + b.z * a.w + (b.y * a.x - a.y * b.x), b.w * a.w - (b.x * a.x + b.y * a.y + b.z * a.z) };
}
// a turn of rad radians about axis 0 x, 1 y, 2 z of the bone (the unit quaternion of that rotation: mathematics, not a
// fact of the game; which way is positive on screen is a probe step)
inline Quat quat_axis(int axis, float rad) {
  float h = rad * 0.5f, s = __builtin_sinf(h), c = __builtin_cosf(h);
  Quat q{ 0, 0, 0, c }; (axis == 0 ? q.x : axis == 1 ? q.y : q.z) = s; return q;
}
inline Quat quat_normalized(Quat q) {
  float l = __builtin_sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (l > 0) { q.x /= l; q.y /= l; q.z /= l; q.w /= l; } else q = quat_identity();
  return q;
}
// A rotation reflected through the plane the game's mirrored meshes flip: axis 1 x, 2 y, 3 z, the rows of the table at
// 0x103515E8 ((1,1,1) (-1,1,1) (1,-1,1) (1,1,-1)) that 0x1002D340 multiplies a mirrored vertex by. Reflecting a rotation
// through the plane normal to axis k keeps that component of the quaternion's vector part and negates the other two
// (F R F for the reflection F: mathematics). Axis 0 (the identity row) gives q unchanged.
inline Quat quat_mirror(const Quat &q, int axis) {
  if (axis == 1) return Quat{ q.x, -q.y, -q.z, q.w };
  if (axis == 2) return Quat{ -q.x, q.y, -q.z, q.w };
  if (axis == 3) return Quat{ -q.x, -q.y, q.z, q.w };
  return q;
}

// one actor's pose: per bone, nothing, a turn after the motion, or a rotation set
struct BonePose { uint8_t mode; Quat q; };            // mode: 0 none, 1 turn (q_motion x q), 2 set (q)
struct Pose {
  static const int kBones = 256;                      // the pose scratch holds 256 (0x1045F030 + 0x34 x 256 = 0x10462430, the
                                                      // next global; docs/PIONEER.md "Bones per skeleton")
  BonePose bone[kBones];
  void clear() { for (int i = 0; i < kBones; i++) { bone[i].mode = 0; bone[i].q = quat_identity(); } }
  int count() const { int n = 0; for (int i = 0; i < kBones; i++) n += bone[i].mode != 0; return n; }
};

// the skeleton of an actor's first part that has one (what Skel_BindShared 0x10034330 needs: part +8 +4, +8, +0x14
// not 0): its bone count (u16 at +0x32) and a bone's parent (the byte at +0x34 + 0x1E x bone; docs/FORMATS.md 3). The
// skeleton is reached through the handle at part +8 +4 (ResourceHandle_Deref 0x10072FB0: the handle's dword)
inline uint8_t *skeleton(void *actor) {
  if (!is_skeleton_actor(actor)) return nullptr;
  uint8_t *part = *reinterpret_cast<uint8_t **>(static_cast<uint8_t *>(actor) + 0x674 + 0x44);
  for (int k = 0; part && k < 32; k++, part = *reinterpret_cast<uint8_t **>(part + 4)) {
    uint8_t *b = part + 8;
    void **h = *reinterpret_cast<void ***>(b + 4);
    if (h && *reinterpret_cast<void **>(b + 8) && *reinterpret_cast<void **>(b + 0x14) && *h) return static_cast<uint8_t *>(*h);
  }
  return nullptr;
}
inline int bone_count(void *actor) { uint8_t *s = skeleton(actor); return s ? *reinterpret_cast<uint16_t *>(s + 0x32) : 0; }
inline int bone_parent(void *actor, int bone) {
  uint8_t *s = skeleton(actor); if (!s || bone < 0 || bone >= *reinterpret_cast<uint16_t *>(s + 0x32)) return -1;
  return s[0x34 + 0x1E * bone];
}

// (7 Dec, for Prishe's bone overlay; docs/POSE_OVERLAY.md) a bone in the pose as drawn, as the game's own pick test reads
// it (CXiSkeletonActor 0x100CFF40, its bone loop 0x100D0048..0x100D008F):
// - bone_matrix: 0x1002C600, thiscall on actor + 0x674 (bone, part), pops 8 (data/purges.json): the part'th part (the
//   list at +0x44, linked at +4) asked for its bone's matrix (0x1002A9E0): 16 floats, row form, in world space (the pick
//   test multiplies it by view x projection: 0x1002C680 = this matrix x its matrix argument, 0x10027E90). Null when the
//   actor has no parts. Read it on the render thread after the actor is posed (the frame's drawing).
// - view_projection: the camera [0x104568FC]: +0x94 the view (0x10015220), +0x154 the projection (0x10015270), their
//   product as the pick test builds it (0x100CFFAC..0x100CFFD7: a copy of the view, times the projection).
// - to_screen: a world point times view x projection, divided by w, mapped as 0x100278E0 maps it: x' = (x + 1) w / 2,
//   y' = (1 - y) h / 2, w and h the screen's size (the game reads its back buffer's; a mod gives its own drawing size,
//   which matches when the two are the same size: an assumption the caller states). false behind the camera (w <= 0).
inline const float *bone_matrix(void *actor, int bone, int part = 0) {
  if (!is_skeleton_actor(actor) || bone < 0 || bone >= bone_count(actor)) return nullptr;
  typedef const float *(__thiscall *F)(void *, int, int);
  return reinterpret_cast<F>(XI_GAME(0x1002C600u))(static_cast<uint8_t *>(actor) + 0x674, bone, part);
}
inline bool view_projection(float out[16]) {
  uint8_t *cam = *xikit::game<uint8_t *>(0x104568FCu); if (!cam) return false;
  const float *V = reinterpret_cast<const float *>(cam + 0x94), *P = reinterpret_cast<const float *>(cam + 0x154);
  for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { float s = 0; for (int k = 0; k < 4; k++) s += V[4 * i + k] * P[4 * k + j]; out[4 * i + j] = s; }
  return true;
}
inline bool to_screen(const float VP[16], const float p[3], float w, float h, float *sx, float *sy, float *depth = nullptr) {
  float c[4]; for (int j = 0; j < 4; j++) c[j] = p[0] * VP[j] + p[1] * VP[4 + j] + p[2] * VP[8 + j] + VP[12 + j];
  if (c[3] <= 1e-6f) return false;
  *sx = (c[0] / c[3] + 1.0f) * w * 0.5f; *sy = (1.0f - c[1] / c[3]) * h * 0.5f; if (depth) *depth = c[2] / c[3];
  return true;
}

// The bones the game's own mirrored meshes pair (2 Dec): for each part's mesh pieces (part +0x20, linked at +4; a piece
// whose virtual +0x28 is CYyModelDt::MarkReferencedBones 0x100251A0 reads its Os2 resource through the handle at +8),
// an Os2 chunk (type 0x2A) that is set up (d+0x01 = 1), of kind 0 (d+0x02 bits 0-6; its setup 0x1002D8F0 turns the
// offsets d+0x0C, d+0x12, d+0x18 into pointers) and mirrored (d+0x04 bit 0): each vertex's bone word (one for a
// one-bone vertex, two for a two-bone one) names the bone (bits 0-6), the bone its mirrored copy is drawn with (bits
// 7-13) and the axis flipped (bits 14-15), through the bone list when d+0x02 bit 7 is set (Model_SkinVerticesCpu
// 0x1002F2EA..0x1002F363, 0x1002D3FC..0x1002D42C; docs/FORMATS.md 2.1, 2.4). Each (bone, mirror, axis) once, with the
// number of vertex words that name it. What this does not show: that a pair's bind frames are mirror images, which a
// mirrored pose needs to look mirrored (a probe step); a pair seen with two axes is listed twice.
struct MirrorPair { int bone, mirror, axis, words; };
inline int mirror_pairs(void *actor, MirrorPair *out, int max) {
  if (!is_skeleton_actor(actor)) return 0;
  int n = 0;
  uintptr_t mark = static_cast<uintptr_t>(XI_GAME(0x100251A0u));
  uint8_t *part = *reinterpret_cast<uint8_t **>(static_cast<uint8_t *>(actor) + 0x674 + 0x44);
  for (int k = 0; part && k < 32; k++, part = *reinterpret_cast<uint8_t **>(part + 4)) {
    uint8_t *pc = *reinterpret_cast<uint8_t **>(part + 0x20);
    for (int j = 0; pc && j < 64; j++, pc = *reinterpret_cast<uint8_t **>(pc + 4)) {
      void **vt = *reinterpret_cast<void ***>(pc);
      if (!vt || reinterpret_cast<uintptr_t>(vt[0x28 / 4]) != mark) continue;
      void **h = *reinterpret_cast<void ***>(pc + 8); if (!h || !*h) continue;
      uint8_t *o = static_cast<uint8_t *>(*h), *d = o + 0x30;
      if ((*reinterpret_cast<uint32_t *>(o + 0x24) & 0x7F) != 0x2A || d[1] != 1 || (d[2] & 0x7F) != 0 || !(d[4] & 1)) continue;
      const uint16_t *list = *reinterpret_cast<uint16_t **>(o + 0x3C), *counts = *reinterpret_cast<uint16_t **>(o + 0x42);
      const uint16_t *words = *reinterpret_cast<uint16_t **>(o + 0x48);
      if (!counts || !words || ((d[2] & 0x80) && !list)) continue;
      int c1 = counts[0], c2 = counts[1];
      for (int v = 0; v < c1 + c2; v++)
        for (int w2 = 0; w2 < (v < c1 ? 1 : 2); w2++) {
          unsigned w = words[2 * v + w2];
          int b = w & 0x7F, m = (w >> 7) & 0x7F, ax = (w >> 14) & 3;
          if (d[2] & 0x80) { b = list[b]; m = list[m]; }
          int i = 0; for (; i < n; i++) if (out[i].bone == b && out[i].mirror == m && out[i].axis == ax) break;
          if (i < n) out[i].words++;
          else if (n < max) out[n++] = MirrorPair{ b, m, ax, 1 };
        }
    }
  }
  return n;
}
// Mirror a pose: each pair's bone's entry, reflected (quat_mirror with the pair's axis), written to its mirror bone.
// Pairs whose bone and mirror are the same bone are left. Returns the bones written.
inline int mirror_pose(Pose &p, const MirrorPair *pairs, int n) {
  Pose src = p; int w = 0;
  for (int i = 0; i < n; i++) {
    const MirrorPair &m = pairs[i];
    if (m.bone == m.mirror || m.bone < 0 || m.mirror < 0 || m.bone >= Pose::kBones || m.mirror >= Pose::kBones) continue;
    p.bone[m.mirror].mode = src.bone[m.bone].mode;
    p.bone[m.mirror].q = quat_mirror(src.bone[m.bone].q, m.axis); w++;
  }
  return w;
}

// The poses applied: one Pose for each actor posed (at most kActors, a cap of this header's, not the game's: posing
// is done by hand, one actor at a time). Keep it static (kActors x 5 KB). install_pose_hook in xikit_mod_init.
// The hook matches the part it is called for against the parts each entry noted (model +0x44, linked at +4), not by
// walking the actor then: an actor whose record left may already be freed when the drawing runs. So call refresh()
// once a frame (xikit_mod_frame, where the actors are the game's current ones), after dropping (drop()) each actor
// whose record left: it notes each entry's parts again, as they change when the game rebuilds a character's parts.
struct Poser {
  static const int kActors = 64, kParts = 16;
  struct Entry { void *actor; void *parts[kParts]; int nparts; Pose pose; };
  Entry e[kActors]; int count = 0;
  long applied = 0;                                   // bones written by the hook (for tests and a status line)
  // (18 Dec, Prishe 4.40) every bone's local rotation as drawn, taken once by the hook: set capture_actor (an actor
  // with an entry: get() it first) and ncaptured = -1; after the next drawing of its first part, ncaptured is the
  // skeleton's bone count (at most Pose::kBones) and captured[] holds each bone's rotation after the motion and the
  // pose, the same scratch quaternions apply() writes (0x1045F030 + 0x34 x bone), so a pose of "set" lines from them
  // gives that frame's look whatever motion is under it
  void *capture_actor = nullptr; int ncaptured = 0; Quat captured[Pose::kBones];
  static int parts_of(void *a, void **out) {
    int n = 0; uint8_t *p = *reinterpret_cast<uint8_t **>(static_cast<uint8_t *>(a) + 0x674 + 0x44);
    for (int k = 0; p && k < 32 && n < kParts; k++, p = *reinterpret_cast<uint8_t **>(p + 4)) out[n++] = p;
    return n;
  }
  Pose *find(void *a) { for (int i = 0; i < count; i++) if (e[i].actor == a) return &e[i].pose; return nullptr; }
  Pose *get(void *a) {                                // the actor's pose, made empty when it had none; null when full
    if (!is_skeleton_actor(a)) return nullptr; if (Pose *p = find(a)) return p;
    if (count == kActors) return nullptr;
    Entry &x = e[count++]; x.actor = a; x.pose.clear(); x.nparts = parts_of(a, x.parts); return &x.pose;
  }
  void drop(void *a) { for (int i = 0; i < count; i++) if (e[i].actor == a) { e[i] = e[--count]; return; } }
  void drop_all() { count = 0; }
  void refresh() { for (int i = 0; i < count; i++) e[i].nparts = parts_of(e[i].actor, e[i].parts); }
  // the hook's work: the posed bones of the entry that noted this part written into the scratch (bones below the
  // bound skeleton's count)
  void apply(void *part) {
    for (int i = 0; i < count; i++) {
      bool mine = false; for (int k = 0; k < e[i].nparts && !mine; k++) mine = e[i].parts[k] == part;
      if (!mine) continue;
      uint8_t *skel = *reinterpret_cast<uint8_t **>(XI_GAME(0x1045EC24u));
      int n = skel ? *reinterpret_cast<uint16_t *>(skel + 0x32) : 0; if (n > Pose::kBones) n = Pose::kBones;
      typedef void *(__thiscall *Mul)(void *, void *, const void *);
      typedef void (__thiscall *Norm)(void *);
      for (int b = 0; b < n; b++) {
        const BonePose &bp = e[i].pose.bone[b]; if (!bp.mode) continue;
        Quat *q = reinterpret_cast<Quat *>(XI_GAME(0x1045F030u) + 0x34u * b);
        if (bp.mode == 1) { Quat r; reinterpret_cast<Mul>(XI_GAME(0x10032B50u))(q, &r, &bp.q); *q = r; }
        else *q = bp.q;
        reinterpret_cast<Norm>(XI_GAME(0x10032DA0u))(q);
        applied++;
      }
      if (capture_actor && capture_actor == e[i].actor && ncaptured < 0) {
        for (int b = 0; b < n; b++) captured[b] = *reinterpret_cast<Quat *>(XI_GAME(0x1045F030u) + 0x34u * b);
        ncaptured = n; capture_actor = nullptr;
      }
      return;
    }
  }
};
namespace pose_detail {
inline Poser *&poser() { static Poser *p = nullptr; return p; }
inline xikit::fn<decltype(&::Skel_LoadBoneRotTrans)> &prev() { static xikit::fn<decltype(&::Skel_LoadBoneRotTrans)> p; return p; }
struct Hook {
  static void __thiscall load_rot_trans(void *self) {
    prev()(self);
    if (Poser *p = poser()) if (p->count && *reinterpret_cast<void **>(static_cast<uint8_t *>(self) + 4)) p->apply(static_cast<uint8_t *>(self) - 8);
  }
};
}
// XIKIT_OK when hooked; the poses in p are applied from then on
inline int install_pose_hook(const XikitHost *host, Poser *p) {
  pose_detail::poser() = p;
  return XI_HOOK(host, Skel_LoadBoneRotTrans, &pose_detail::Hook::load_rot_trans, pose_detail::prev());
}

// A pose as text (our own format, L23): the first line "xipose 1", then one line a posed bone:
//   <bone> turn|set <x> <y> <z> <w>
// numbers in decimal with up to 6 digits after the point. Blank lines and lines from '#' are skipped on reading.
namespace pose_text_detail {
inline int put(char *b, int size, int at, const char *s) { while (*s) { if (at + 1 < size) b[at] = *s; at++; s++; } return at; }
inline int put_float(char *b, int size, int at, float f) {
  char t[32]; int k = 0;
  if (f < 0) { t[k++] = '-'; f = -f; }
  long long v = static_cast<long long>(f * 1000000.0f + 0.5f);
  long long ip = v / 1000000, fp = v % 1000000; char d[24]; int nd = 0;
  do { d[nd++] = static_cast<char>('0' + ip % 10); ip /= 10; } while (ip && nd < 20);
  while (nd) t[k++] = d[--nd];
  t[k++] = '.'; for (int i = 5; i >= 0; i--) { t[k + i] = static_cast<char>('0' + fp % 10); fp /= 10; } k += 6; t[k] = 0;
  return put(b, size, at, t);
}
inline const char *skip(const char *s) { while (*s == ' ' || *s == '\t' || *s == '\r') s++; return s; }
inline bool get_float(const char *&s, float &out) {
  s = skip(s); bool neg = false; if (*s == '-' || *s == '+') neg = *s++ == '-';
  if ((*s < '0' || *s > '9') && *s != '.') return false;
  double v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
  if (*s == '.') { s++; double sc = 0.1; while (*s >= '0' && *s <= '9') { v += (*s++ - '0') * sc; sc *= 0.1; } }
  out = static_cast<float>(neg ? -v : v); return true;
}
}  // namespace pose_text_detail
// the text's length (without the 0); the text is cut at size - 1 when longer (compare the result with size)
inline int pose_write(const Pose &p, char *buf, int size) {
  using namespace pose_text_detail;
  int at = put(buf, size, 0, "xipose 1\n");
  for (int i = 0; i < Pose::kBones; i++) {
    const BonePose &b = p.bone[i]; if (!b.mode) continue;
    char num[8]; int k = 0, v = i; char d[4]; int nd = 0; do { d[nd++] = static_cast<char>('0' + v % 10); v /= 10; } while (v);
    while (nd) num[k++] = d[--nd]; num[k] = 0;
    at = put(buf, size, at, num); at = put(buf, size, at, b.mode == 1 ? " turn" : " set");
    const float f[4] = { b.q.x, b.q.y, b.q.z, b.q.w };
    for (int c = 0; c < 4; c++) { at = put(buf, size, at, " "); at = put_float(buf, size, at, f[c]); }
    at = put(buf, size, at, "\n");
  }
  if (size > 0) buf[at < size ? at : size - 1] = 0;
  return at;
}
// the posed bones read into p (cleared first), or -1 with the 1-based line number in *bad_line when a line is not of
// the format (p then holds the lines before it)
inline int pose_read(const char *text, Pose &p, int *bad_line = nullptr) {
  using namespace pose_text_detail;
  p.clear(); int n = 0, line = 0; const char *s = text; bool head = false;
  while (s && *s) {
    line++; const char *e = s; while (*e && *e != '\n') e++;
    const char *t = skip(s);
    if (t < e && *t != '#' && *t != '\n') {
      if (!head) { if (strncmp(t, "xipose 1", 8) != 0) { if (bad_line) *bad_line = line; return -1; } head = true; }
      else {
        int bone = 0, nd = 0; while (*t >= '0' && *t <= '9' && nd < 4) { bone = bone * 10 + (*t++ - '0'); nd++; }
        t = skip(t); int mode = !strncmp(t, "turn", 4) ? 1 : !strncmp(t, "set", 3) ? 2 : 0; t += mode == 1 ? 4 : mode == 2 ? 3 : 0;
        float f[4]; bool ok = nd > 0 && bone < Pose::kBones && mode;
        for (int c = 0; c < 4 && ok; c++) ok = get_float(t, f[c]);
        if (ok) { t = skip(t); ok = t >= e || *t == '\n'; }
        if (!ok) { if (bad_line) *bad_line = line; return -1; }
        p.bone[bone].mode = static_cast<uint8_t>(mode); p.bone[bone].q = Quat{ f[0], f[1], f[2], f[3] }; n++;   // (as written: the hook normalises)
      }
    }
    s = *e ? e + 1 : e;
  }
  if (!head) { if (bad_line) *bad_line = 1; return -1; }
  return n;
}

}  // namespace xianim
