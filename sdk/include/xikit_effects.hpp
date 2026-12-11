// xikit_effects.hpp -- (2 Dec, CLIENT_LIBRARY L26; Prishe ROADMAP T4, S8) the effects playing now: each running
// effect sequence (CMoSchedularTask) with the actor it was started for, the other actor, and its kind (the resource it
// runs and the game file that holds it); the effects attached to one actor (sequences and generators); holding them
// (the game's own task suspend) and ending one kind (the game's own Scheduler_RemoveTasksFor); and, for a hook of
// CMoResource::FindOrCreateTask, the actor an action's effect file is being chosen for (S8). Header only; include it
// after xikit_sdk.hpp. Render thread only.
//
// Every read is from the game's code (build 6A995428; the other builds' code at these addresses differs only in the
// absolute addresses it holds, which XI_GAME translates: compared instruction by instruction on 6AE818B4, 2 Dec). The
// analysis repository's docs/EFFECTS.md has each finding with its addresses; the short form:
// - The task list. CMoTaskMng is the object at [0x1047D140]; its pass (CMoTaskMng::DrawAll 0x10074C30) walks the list
//   from +0xD50 through each task's +0xC, and skips a task whose word +0x22 is not 0. The game finds its running
//   sequences the same way: Scheduler_RemoveTasksFor (0x10056EB0) and Scheduler_Kill (0x10056EF0) take a task whose
//   +0x1C is 0x4D730000 and compare its +0x80 with a resource's handle.
// - A sequence. Scheduler_CreateTask (0x10056CE0, from Scheduler_Execute 0x10056C70, a method of the sequence's
//   resource) allocates 0x14A bytes, runs CMoSchedularTask::Construct (the resource's handle to +0x80, its +0x14), sets
//   +0x18 to the first actor's record +0x78 (0 without a record) and +0x1C to 0x4D730000, then 0x10062830 (SetCaster on
//   the attachments at +0x34) with the first actor and 0x10062880 (SetTarget) with the second. Its vtable slot 0 gives
//   CMoSchedularTask's class descriptor (0x10057090: 0x1032B7F8), which the game tests with CYyObject_IsKindOf
//   (0x10085820). The actor the game compares with a sequence's first actor: AfterimageTask_FindFirstKind (0x10062770:
//   GetCaster of +0x34, followed through CXiDollActor's own attachments at +0xC4 to the first actor that is not a
//   CXiDollActor); the second: Scheduler_ResolveOwner (0x100627D0), the same with GetTarget.
// - Its kind. The resource: *(+0x80) (a handle: a pointer to the slot holding the resource; the sequence holds a
//   reference from Scheduler_Execute's CMoResource_AddRefChain to its destructor's ReleaseChain). Its id is +0x20 (four
//   characters: UseMagic's sequences are found by the name "main", 0x6E69616D, or the action's own); the file holding
//   it: Resource_FindSelfLinkedNode (0x10072240) climbs the parent handles at +0x28 to the node that is its own parent,
//   whose +0x34 is the file number when its type (+0x24 & 0x7F) is 1, the list CMoResource::FindOrCreateTask
//   (0x100730E0) searches by that number.
// - An action's sequence: CXiControlActor_UseMagic_SchStatus (0x100A9230) chooses the file number from the action alone
//   (EFFECT_COMMANDS.md, "Which file an action's effect comes from"), asks FindOrCreateTask for it at 0x100A94C8, and
//   its callback (0x100A8FB0) runs Scheduler_Execute with first actor = the actor in the record's handle +8, which
//   UseMagic_SchStatus made from its own this (0x100A92DF..0x100A92EF). So for these, the first actor is the actor the
//   game ran UseMagic_SchStatus on. That this is the one using the spell or ability is the function's name (DancingMad's),
//   not read here; the probe (EFFECTS.md, P1) shows it.
// - Attached to an actor: every CXiActor keeps the attachments whose first actor it is in a list at +0x68 (linked at
//   the attachments' +0x2C) and those whose second at +0x6C (linked at +0x30): CMoAttachments::PushCasterLink
//   (0x10085D50) and PushTargetLink (0x10085D60), from SetCaster and SetTarget. An attachments' vtable slot 6 (+0x18)
//   gives its owner: a sequence's (vtable 0x1032B844) returns this - 0x34 (0x10057240), a generator's (0x1032B680)
//   this - 0x30 (0x10053830), the base 0 (0x1003B590). The game walks both lists so: 0x10085820 and 0x100858F0 for
//   sequences, 0x10085620 and 0x100856F0 for generators (CMoGeneratorClone, class 0x1032B108).
// - A running generator (CMoGeneratorClone::CreateInstance 0x100536C0) is a resource whose attachments are at +0x30 and
//   whose +0x28 is the handle of the generator it was made from (CreateInstance's own this): its kind is that one's id
//   and file.
//
// What this does not do (not shown by the code read): slow one effect. A sequence's own step is the one effects clock,
// [g_pResourceMng]+0xEB0 (CMoSchedularTask::Update 0x10057E6D: its countdown +0x98 -= the clock), which every effect
// reads (42 readers, HISTORY 87); no per-sequence rate is read in Update. clock() below reads it.
#pragma once
#include <string.h>
#include "xikit_sdk.hpp"

namespace xifx {

namespace detail {
template <class T> inline T at(const void *p, int off) { return *reinterpret_cast<const T *>(static_cast<const char *>(p) + off); }
inline bool is_kind(void *obj, uint32_t classdesc) {      // CYyObject_IsKindOf (0x1002C8F0): __thiscall (obj, desc), ret 4
  if (!obj) return false;
  typedef char (__thiscall *Fn)(void *, void *);
  return reinterpret_cast<Fn>(XI_GAME(0x1002C8F0u))(obj, XI_GAME(classdesc)) != 0;
}
typedef void *(__thiscall *Get)(void *);                // the getters below: __thiscall (this), ret 0 (data/purges.json)
inline void *call(uint32_t fn, void *self) { return self ? reinterpret_cast<Get>(XI_GAME(fn))(self) : nullptr; }
const uint32_t kSchedularClass = 0x1032B7F8u, kGeneratorCloneClass = 0x1032B108u, kActorClass = 0x1032CF7Cu;
const uint32_t kSequenceKey = 0x4D730000u;              // +0x1C of every sequence (Scheduler_CreateTask 0x10056D50)
}

// The task manager, or NULL before the game made it
inline void *task_manager() { return *xikit::game<void *>(0x1047D140u); }
// The effects clock: [g_pResourceMng (0x1047BFA8)] + 0xEB0, written once a frame by MoDX_Update (0x10069F90); -1 when
// the resource manager is not there
inline float clock() { void *m = *xikit::game<void *>(0x1047BFA8u); return m ? detail::at<float>(m, 0xEB0) : -1.0f; }

// A resource's kind: its id (+0x20) and the file number of the node holding it (-1: no file node above it)
struct Kind { void *res; uint32_t id; int file; };
inline Kind kind_of(void *res) {
  Kind k = { res, 0, -1 };
  if (!res) return k;
  k.id = detail::at<uint32_t>(res, 0x20);
  void *top = detail::call(0x10072240u, res);           // Resource_FindSelfLinkedNode
  if (top && (detail::at<uint32_t>(top, 0x24) & 0x7F) == 1) k.file = detail::at<int>(top, 0x34);
  return k;
}
inline void id_text(uint32_t id, char out[5]) {        // the four characters as kept (little-endian), '.' for others
  for (int i = 0; i < 4; i++) { char c = static_cast<char>((id >> (8 * i)) & 0xFF); out[i] = (c >= 0x20 && c < 0x7F) ? c : '.'; }
  out[4] = 0;
}

struct Effect {
  void *obj;            // the sequence (a CMoSchedularTask) or the running generator (a CMoGeneratorClone)
  int generator;        // 0 a sequence, 1 a generator
  void *first, *second; // the actors: a sequence's as the game resolves them (FindFirstKind, ResolveOwner); a
                        // generator's its attachments' GetCaster and GetTarget (NULL: none, or gone)
  Kind kind;
  int held;             // a sequence's word +0x22 (the pass skips it while not 0); a generator: -1
};

// A sequence's resource: *(+0x80), NULL while the handle or its slot is empty
inline void *sequence_resource(void *task) {
  void *const *h = task ? detail::at<void *const *>(task, 0x80) : nullptr;
  return h ? *h : nullptr;
}
inline Effect sequence(void *task) {
  Effect e = { task, 0, nullptr, nullptr, { nullptr, 0, -1 }, 0 };
  e.first = detail::call(0x10062770u, task);           // AfterimageTask_FindFirstKind
  e.second = detail::call(0x100627D0u, task);          // Scheduler_ResolveOwner
  e.kind = kind_of(sequence_resource(task));
  e.held = detail::at<uint16_t>(task, 0x22);
  return e;
}
inline bool is_sequence(void *task) {
  return task && detail::at<uint32_t>(task, 0x1C) == detail::kSequenceKey && detail::is_kind(task, detail::kSchedularClass);
}

// The sequences running now (at most max), in the pass's order. The walk stops after 0x10000 tasks: a guard of this
// header's (the game's own walks have none), so that a list being changed under it cannot hold it forever.
inline int sequences(Effect *out, int max) {
  void *m = task_manager(); int n = 0, guard = 0;
  for (void *t = m ? detail::at<void *>(m, 0xD50) : nullptr; t && guard < 0x10000; t = detail::at<void *>(t, 0xC), guard++)
    if (is_sequence(t) && n < max) out[n++] = sequence(t);
  return n;
}

// The effects attached to an actor, as the game walks them (0x10085820, 0x10085620): its list as first actor (+0x68,
// through +0x2C), then as second (+0x6C, through +0x30); each owner a sequence or a running generator. An effect in
// both lists of the same actor is listed twice. 0 for anything not a CXiActor. At most 0x1000 attachments each list
// (this header's guard).
inline int attached(void *actor, Effect *out, int max) {
  if (!detail::is_kind(actor, detail::kActorClass)) return 0;
  int n = 0;
  for (int list = 0; list < 2; list++) {
    void *a = detail::at<void *>(actor, list ? 0x6C : 0x68); int guard = 0;
    for (; a && guard < 0x1000; a = detail::at<void *>(a, list ? 0x30 : 0x2C), guard++) {
      typedef void *(__thiscall *Owner)(void *);
      void *o = reinterpret_cast<Owner *>(*reinterpret_cast<void **>(a))[0x18 / 4](a);   // the attachments' slot 6
      if (!o || n >= max) continue;
      if (detail::is_kind(o, detail::kSchedularClass)) out[n++] = sequence(o);
      else if (detail::is_kind(o, detail::kGeneratorCloneClass)) {
        Effect e = { o, 1, nullptr, nullptr, { nullptr, 0, -1 }, -1 };
        void *att = static_cast<char *>(o) + 0x30;
        e.first = detail::call(0x1003B6D0u, att);      // CMoAttachments::GetCaster
        e.second = detail::call(0x1003B700u, att);     // CMoAttachments::GetTarget
        void *const *src = detail::at<void *const *>(o, 0x28);
        e.kind = kind_of(src ? *src : nullptr);
        out[n++] = e;
      }
    }
  }
  return n;
}

// ---- holding: the game's own task suspend and resume
// Suspend (0x10074A30): +0x22 += 1 on the task and, recursively, on its child chain (+0x24, siblings +0x28); Resume
// (0x10074A50): -1 where it is above 0. The game suspends a sequence that waits for one it started (0x1005DBF4) and
// resumes it from the other's destructor (CMoSchedularTask::Destructor, its +0x84); and an actor's own pause suspends
// every sequence attached to it (0x10085820, under bit 2 or 8 of the actor's +0xB2) only where the resource's file node
// has bit 4 of +0x1A clear and the word is 0, and resumes only where it is not 0 (0x100858F0). hold() and release()
// keep to those tests, so a sequence already waiting is left alone; but a resume by the game (the other sequence
// ending, or the actor's pause ending) also ends a hold made here: the counter is shared.
inline bool holdable(void *task) {
  void *res = sequence_resource(task); void *top = detail::call(0x10072240u, res);
  return is_sequence(task) && top && !((detail::at<uint8_t>(top, 0x1A) >> 4) & 1);
}
inline bool hold(void *task) {
  if (!holdable(task) || detail::at<uint16_t>(task, 0x22) != 0) return false;
  detail::call(0x10074A30u, task); return true;
}
inline bool release(void *task) {
  if (!is_sequence(task) || detail::at<uint16_t>(task, 0x22) == 0) return false;
  detail::call(0x10074A50u, task); return true;
}
// Every sequence attached to an actor, held and let go by the game's own two functions (0x10085820, 0x100858F0; the
// tests above are theirs). Generators are not held by these (the game's pause does them with 0x10085620, which stops
// their emitting rather than holding: not offered here).
inline void hold_actor(void *actor) { if (detail::is_kind(actor, detail::kActorClass)) detail::call(0x10085820u, actor); }
inline void release_actor(void *actor) { if (detail::is_kind(actor, detail::kActorClass)) detail::call(0x100858F0u, actor); }

// ---- ending one kind: Scheduler_RemoveTasksFor (0x10056EB0, __thiscall (resource), ret 0) releases every running
// sequence of that resource (CMoTask_Release: the task's vtable +0x18 with 1, its destructor). The game calls it from a
// sequence's own command (CMoSchedularTask_Interpret) and when weather and zone objects go (YmCombineWeather::Release,
// 0x1018A7A0); the per-actor form, Scheduler_Kill, from CXiActor_KillAction. Ending a sequence early also ends what its
// later commands would have done (the generators it would have started, its motions and sounds) and runs its end
// callback (+0xAC, e.g. UseMagic's 0x100A9200) now: what that changes on screen is the probe's (EFFECTS.md, P3).
// Generators it had started run on (they are not its tasks). Returns how many sequences of it were running.
inline int end_kind(void *res) {
  if (!res) return 0;
  Effect e[256]; int n = sequences(e, 256), k = 0;
  for (int i = 0; i < n; i++) k += e[i].kind.res == res;
  if (k) detail::call(0x10056EB0u, res);
  return k;
}

// ---- S8: whose action's effect file is being chosen. In a hook of CMoResource::FindOrCreateTask (__stdcall
// (void **out, int number), ret 8), ret_slot is the hook's entry stack pointer (the address of its return address:
// (void **)__builtin_frame_address(0) + 1 in a function with a frame). When the call is UseMagic_SchStatus's at
// 0x100A94C8 (returning to 0x100A94CD), this gives the actor UseMagic_SchStatus runs on, else NULL. From its code: it
// keeps its this at [esp+0x10] of its body (0x100A923E, after `sub esp,0x10` and four pushes, with one argument pushed:
// [esp+0x14]); at 0x100A94C0 it pushes the number and &out and calls, so at the hook's entry that slot is
// [esp+0x1C] (the return address, 8 bytes of arguments, 0x10). The number it asks is then base + the action's id
// (EFFECT_COMMANDS.md), and the file is cached by that number alone, so asking another number here gives this one
// call another loaded file, without changing the file anyone else's same action finds.
inline void *action_file_actor(void *const *ret_slot) {
  if (!ret_slot || reinterpret_cast<uintptr_t>(ret_slot[0]) != XI_GAME(0x100A94CDu)) return nullptr;
  return ret_slot[0x1C / 4];
}

}  // namespace xifx
