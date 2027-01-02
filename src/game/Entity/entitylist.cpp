// src/game/Entity/entitylist.cpp
// Clean reimplementation of EntityList methods from Application-x64.exe.
//
// EntityList (0xE8 bytes) — manages all ComponentEntity instances in the world.
// Called by GameUpdateLoop::Update.
//
//
// Methods reimplemented:
//   - EntityList::Update           (0x1400c4090) — deep reimpl (removal drain deferred one frame)
//   - EntityList::PreUpdate        (0x1400c3bd0) — deep reimpl
//   - EntityList::PostUpdate       (0x1400c43d0) — deep reimpl
//   - ComponentEntity::TickComponents (0x1400c2de0) — deep reimpl
//   - ComponentEntity::PostUpdateComponents (0x1400c2c70) — deep reimpl
//   - EntityList::PostUpdateStaging(0x1400c3ab0) — deep reimpl
//   - EntityList::RemoveEntity     (0x1400c38e0) — deep reimpl
//   - EntityList::FlagAggregation  (0x1400c3470) — is ComponentEntity::RefreshEntityFlags
//   - EntityList::Serialize        (0x1400c44a0) — deep reimpl
//
// Decompiled from Application-x64.exe using Ghidra.

#include "ui/UserInterface.h"
#include "options.h"
#include "ext/render_culling/render_culling.h"   // [PerfX] TREE_SNAPSHOT walk
#include "sampler.h"
#include <vector>
#include "Entity/EntityList.h"
#include "Entity/entitylist_bucket.h"   // the bucket round robin and bucket index
#include "Entity/ComponentEntity.h"
#include "Entity/sorted_members.h"  // NOT RETAIL, faithful perf (CACHE_SCHED.md): the post-update tree's flat copy
#include "Entity/tick_list.h"      // [PerfX WALKCACHE] the slot-8 walk, retail and cached
#include "object/TypeInfo.h"
#include "Game/GameUpdateLoop.h"   // B3R STORAGE: GameUpdateLoop::_singleton
#include "system/MemoryAllocator.h"   // System::MemoryAllocator::MemAlloc / MemFree
#include "Game/GameUpdateLoop.h"   // caller batch CB6: the world's named fields
#include "Dialog/EntityUI.h"             // caller batch CB6: TypeId()
#include "Player/EditTool.h"
#include "Game/PlayerToolManager.h"   // m_toolManager->currentTool
#include "Component/ModelComponent.h"
#include "Component/GrowthComponent.h"      // PostUpdate's prefetch (CACHE_SCHED.md)
#include "Component/NaturalResourceComponent.h"
#include "Object/type_cache.h"
#include "Component/ParticleComponent.h"   // AuditDyingEntity's particle arm
#include "Component/CharacterComponent.h"  // [PREFETCH] the staged walk prefetch (kWalkPrefetch == 2)
#include "graphics/ParticleInstance.h"     // [PREFETCHCOV] the emitter instance lines (kPrefetchCovParticle)
#include "Component/StateMachineComponent.h"   // [SMPARK] the park test
#include "Component/sm_park.h"
#include "Action/MoveTo.h"                 // [PREFETCHCOV] the MoveTo lines (kPrefetchCovMoveTo)
#include "Action/walk_hot.h"               // [WALKHOT] the walker's record, prefetched in their place
#include "stress_harness.h"               // g_compProfOn / CompProf_AddVtbl (BANISHED_STRESS)
#include "ext/walk_batch/walk_batch.h"    // EXT SEAM (NOT RETAIL, docs/extensions/handins/WALKBATCH.md, WALKGRID.md): ext.walk_batch (A) / ext.walk_batch_grid (B), the batched walk instantiations
#include "ext/walk_batch_grid/walk_batch_grid.h"   // EXT SEAM (NOT RETAIL, docs/extensions/handins/WALKGRID.md): ext.walk_batch_grid (B), the grid walk's character tick
#include "ext/registry.h"                    // Ext::Fix().stable_order
#include "ext/stable_order/stable_order.h"   // FIX stable_order (NOT RETAIL, docs/extensions/handins/STABLEORDER.md): the id-ordered visit
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "platform_time.h"   // Platform::PerfCounter for the g_elProfDrainTicks..g_elProfBucketTicks timers
#include "object/Internal.h"   // ENDGAME B.3.3 step 6B
#include "io/Serializer.h"   // ENDGAME B.3.4 caller batch D
#include "io/Stream.h"      // ENDGAME B.3.4 callers batch H: IO::Stream::GetDirection
#include "system/Value.h"   // ENDGAME B.3.4b System callers: System::Time
#include "system/Error.h"   // NOT RETAIL (review S-007): a damaged saved list is retail's fatal error box
#include "ui/DialogInstance.h"   // ENDGAME B.3.6 UI callers (K4)
#include <new>
#include <new>
#include "Entity/exe_bodies.h"
#include "Game/exe_bodies.h"
#include "Work/exe_bodies.h"   // WorkBST_RegisterWork_1a30, WorkBST_BSTRemove_a6e0
#include "object/class_vptr.h"   // Object::ClassVptr (the vptr hint)


// ============================================================
// ComponentEntity::TickComponents (0x1400c2de0)
// ============================================================
// Per-entity handler during update tree walk.
// Checks entity flag bit 2 (0x4) and calls component vtable +0x40
// on components that also have flag bit 2 set.
//
// Decompiled from 0x1400c2de0:
//   if ((entity+0x40 & 0x4) && !(entity+0x40 >> 10 & 1))
//     for each component:
//       if (comp+0x20 >> 2 & 1)  // component flag bit 2
//         call comp->vtable[+0x40](comp, time)
//       break if entity deleted (entity+0x40 & 0x400)
// [STRESS] EntityList_Update sub-phase accumulators (QPC ticks), read + reset by the
// stress harness's COMPPROF report. Only touched when g_compProfOn.
long long g_elProfDrainTicks = 0, g_elProfPreTicks = 0, g_elProfTreeTicks = 0, g_elProfBucketTicks = 0;
long long g_elProfTreeNodes = 0, g_elProfBucketVisits = 0, g_elProfBucketTicked = 0;
// EntityList::PostUpdate's (CACHE_SCHED.md section 4): the staging pass, the tree walk, the entries staged, the
// nodes walked.
long long g_elProfPostStageTicks = 0, g_elProfPostWalkTicks = 0, g_elProfPostStaged = 0, g_elProfPostNodes = 0;
extern "C" void CompProf_End(int slot, long long qpcTicks);

// One component's slot-8 Tick, as both walks call it.
static inline void TickOneComponent(Component* c, const System::Time* time) {
    // Component slot 8 (+0x40) Tick, by name.
    if (g_compProfOn >= 2) {
        // [STRESS] BANISHED_STRESS_COMPPROF=2: attribute the per-frame (slot 8) tick
        // per component type, separately from the slot-9 bucket Update (kind 1 =
        // "/tree"). Opt-in: ~30k QPC pairs per frame at 800x10 (~+0.8 ms/frame).
        // OFFSCREEN: a character's tick (and its model's) is also charged to its class x
        // visibility ([COMPPROF] /char rows, src/diag/char_prof.h); read outside the
        // timed bracket.
        const int slot = CompProf_BeginKind(c, 1);
        const int charTok = CharProf_Begin(c, slot);
        const long long q0 = CompProf_Now();
        c->Tick(time);
        const long long dt = CompProf_Now() - q0;
        CharProf_End(charTok, dt);
        CompProf_End(slot, dt);
    } else {
        c->Tick(time);
    }
}

// The retail body is written once, in Entity/tick_list.h (TickList::Retail /
// RetailFrom: the entity flag tests, the count read once, the slot re-read
// before the call, the deleted-bit break after every component). The tree walk
// and the snapshot walk's stale entries both run exactly that loop.
void ComponentEntity::TickComponents(const System::Time* time) {
    auto tick = [time](Component* c) { TickOneComponent(c, time); };
    TickList::Retail(this, tick);
}

// ============================================================
// ComponentEntity::PostUpdateComponents (0x1400c2c70)
// ============================================================
// Per-entity handler during post-update tree walk.
// Checks entity flag bit 4 (0x10) and calls component vtable +0x50
// on components that also have flag bit 4 set.
//
// Decompiled from 0x1400c2c70:
//   if ((entity+0x40 & 0x10) && !(entity+0x40 >> 10 & 1))
//     for each component:
//       if (comp+0x20 >> 4 & 1)  // component flag bit 4
//         call comp->vtable[+0x50](comp)
//       break if entity deleted (entity+0x40 & 0x400)
void ComponentEntity::PostUpdateComponents() {
    uint32_t entityFlags = _entityFlags;

    // Check entity has "needs post-update" flag (bit 4) and is not deleted (bit 10)
    if ((entityFlags & Bits(ComponentFlags::PostUpdate)) == 0) return;
    if (entityFlags & Bits(ComponentFlags::MarkedForRemoval)) return;

    int32_t compCount = _components._size;
    int64_t ci = 0;

    if (compCount <= 0) return;

    do {
        // Read component IBP and CheckPtr
        Component* c = _components[ci].Get();

        // Component flags at +0x20, bit 4 = "needs post-update"
        uint32_t compFlags = c->_flags;

        if (compFlags & Bits(ComponentFlags::PostUpdate)) {
            // CheckPtr again before vtable call; slot 10 (+0x50) PostUpdate, by name.
            _components[ci].Get()->PostUpdate();
        }

        ci++;

        // Break if entity was deleted during component processing
        if (_entityFlags & Bits(ComponentFlags::MarkedForRemoval)) break;

    } while (ci < compCount);
}

// (B3R W2-EZ: IBPTreeInsert_CppImpl / IBPTreeRemove_CppImpl, the plain-BST
// stand-ins engine_funcs.cpp installed when 0x140021a30 / 0x14001a6e0 resolved null,
// are gone with it. Both bodies are ported (the AVL templates in
// src/game/Work/KeyBst.h), so the fallback never ran; nothing else called them.)

// PERF A/B: successor prefetch in the update-tree walk. OFF by default — measured
// 2026-09-04 at 800x10: no prefetch 0.25 ms/iter, one level 0.26, two levels 0.27; the
// extra TreeSuccessor walk costs more than the hidden miss. BANISHED_TREE_PREFETCH=1 enables.
static const bool       g_treePrefetch = [] {
    const char* e = Opt().treePrefetch;
    return e && e[0] == '1';
}();

// ============================================================
// Helper: In-order tree traversal
// ============================================================
// Finds the leftmost node in the tree (minimum).
static EntityTreeNode* TreeMinimum(EntityTreeNode* node) {
    if (!node) return nullptr;
    for (;;) {
        EntityTreeNode* l = node->left;
        if (!l) return node;
        node = l;
    }
}

// In-order successor of a node.
static EntityTreeNode* TreeSuccessor(EntityTreeNode* node) {
    if (!node) return nullptr;

    // If right child exists, successor is leftmost of right subtree
    EntityTreeNode* r = node->right;
    if (r) {
        return TreeMinimum(r);
    }

    // Walk up until we find a node that is a left child of its parent
    EntityTreeNode* parent = node->parent;
    while (parent && parent->right == node) {
        node = parent;
        parent = node->parent;
    }
    return parent;
}

// ============================================================
// EntityList::Update (0x1400c4090)
// ============================================================
// This reimplementation replicates the logic from the Ghidra decompilation; step 5 runs
// at the top of the next frame's Update (see UpdateImpl's Step 0).
//
// Steps:
//   1. Accumulate time: *self += *time
//   2. PreUpdate: process staging arrays into trees
//   3. Tree walk: in-order traversal of update tree, call TickComponents per entity
//   4. 5-bucket round-robin: for each bucket, tick processCount entities with vtable[+0x48]
//   5. If removal list non-empty: PreUpdate again, PostUpdateStaging, then process removals
// ============================================================
// [PerfX TREE_SNAPSHOT -- NON-RETAIL data structure, IDENTICAL visit order]
// ============================================================
// The update tree is walked in order once per speed iteration (10x per frame at 10x)
// and is a plain BST of heap-pointer keys -- a pointer chase whose only product is the
// in-order entity sequence. That sequence changes only when a node is inserted or
// removed (PreUpdate / DrainRemovals, both OUTSIDE the walk: entities created during
// a tick land in the staging arrays, never directly in the tree), so it is cached as a
// flat array and rebuilt when either mutation site marks it dirty or the tree's node
// count no longer matches. The flat walk also prefetches the next entities' headers
// and component arrays. Faithful perf work since PERFXEXT (docs/extensions/handins/
// PERFXEXT.md): on in every flavour, no toggle; the kill-switch is kTreeSnapshot (was
// BANISHED_PERF_TREE_SNAPSHOT=0, default-on only in the perf build). WALKCACHE rides it.
static constexpr bool kTreeSnapshot = true;
// [PerfX TICKLIST2] the walk's entries carry the component pointers (Entity/tick_list.h PtrEntry,
// docs/extensions/handins/TICKLIST2.md): a cached visit does not read the entity. false = the
// 16-byte WALKCACHE entry and its visit.
static constexpr bool kTickEntryPointers = true;
using WalkEntry = std::conditional_t<kTickEntryPointers, TickList::PtrEntry<Object::InternalPtr<Component>>,
                                     TickList::Entry>;
static_assert(!kTickEntryPointers || sizeof(WalkEntry) == 32, "two TICKLIST2 entries a cache line");
// [PerfX SMPARK] the walk passes over an entity whose only slot-8 component is a state machine at
// rest (Component/sm_park.h, the awake bitset in Entity/tick_list.h). Needs the TICKLIST2 entry (a
// parked entity is not read at all) and SMMEMO (the memo is the proof). false = every entity is
// visited.
static constexpr bool kParkMachines = true && kTickEntryPointers && SmMemo::kEnabled;
static std::vector<ComponentEntity*> s_walkSnap;
static bool    s_walkDirty = true;
static int64_t s_walkCountAtBuild = -1;
static const EntityList* s_walkOwner = nullptr;
extern "C" void EntityList_MarkUpdateTreeDirty() { s_walkDirty = true; }

// [PerfX WALKCACHE -- NON-RETAIL side table, IDENTICAL ticks] (Entity/tick_list.h,
// docs/extensions/handins/WALKCACHE.md): one TickList::Entry per snapshot entity,
// the indices of its components that carry the slot-8 bit. Rebuilt (all stale)
// with the snapshot; an entry is built lazily after a retail pass over its
// entity. RefreshEntityFlags (every post-ctor writer of a component's flag low
// word calls it) marks its entity's entry stale through
// EntityList_TickListInvalidate. The snapshot is the tree's in-order walk, and the
// tree is keyed by the entity pointer (compared unsigned), so the lookup is a
// binary search; s_tickSorted re-proves the order at each rebuild and, if it
// ever fails, every entity takes the retail loop.
// TICKLIST2: MarkForRemoval stales its entity's entry too, and the EntityList ctor marks
// the snapshot dirty (the entries hold component pointers).
static std::vector<WalkEntry> s_tickList;
static bool s_tickSorted = false;
static std::vector<uint64_t> s_awake;   // [PerfX SMPARK] one bit per snapshot entity; empty when kParkMachines is off

// The EntityList whose post-update tree s_postList copies (CACHE_SCHED.md section 4, below); null: the copy is stale.
static const EntityList* s_postOwner = nullptr;

// FIX stable_order (NOT RETAIL, docs/extensions/handins/STABLEORDER.md, docs/retail_bugs.md §36):
// with the row on the walk visits s_walkSnap[s_walkOrder[j]], the snapshot's entities by
// ascending EntityList id (Ext::StableOrder::BuildIdOrder). The snapshot itself stays in
// the tree's pointer order, so s_tickList, the PERFXTBL side table and every pointer
// lookup above are unchanged. The order is stale when the snapshot is rebuilt
// (RebuildWalkSnapshot) or an id moves (RemoveEntity's swap of the last master entry);
// the row-on walk rebuilds it then. With the row off nothing reads these.
static std::vector<uint32_t> s_walkOrder;
static std::vector<int32_t>  s_walkOrderSlot;   // BuildIdOrder's scratch, one int32 per id
static bool s_walkOrderValid = false;

void EntityList_TickListInvalidate(const ComponentEntity* entity) {
    if (!s_tickSorted) return;
    const int64_t i = TickList::IndexOf(s_walkSnap.data(), s_walkSnap.size(), entity);
    if (i >= 0) s_tickList[(size_t)i].state = TickList::kStale;
    if (kParkMachines && i >= 0) TickList::AwakeSet(s_awake.data(), (size_t)i);
}

void EntityList_TickListWake(const ComponentEntity* entity) {
    if (!kParkMachines || !s_tickSorted) return;
    const int64_t i = TickList::IndexOf(s_walkSnap.data(), s_walkSnap.size(), entity);
    if (i >= 0) TickList::AwakeSet(s_awake.data(), (size_t)i);
}

// [PerfX SMPARK] the entry lists one component, a state machine whose next slot-8 tick is a skip.
template <class En>   // En is WalkEntry
[[gnu::always_inline]] static inline bool EntryAtRest(const En& en, const void* smVt) {
    if constexpr (kParkMachines) {
        if (en.state != TickList::kCached || en.count != 1) return false;
        const Component* c = en.comp[0].Get();
        if (*reinterpret_cast<const void* const*>(c) != smVt) return false;  // CAST-OK: vslot (the vptr names the class)
        return SmTickWouldSkip(static_cast<const StateMachineComponent*>(c)->stateMachine);
    }
    return false;
}

// kReserve: the faithful walk's rebuild (EntityList::Update) as it always was; ext.walk_batch's
// walk (EntityList::UpdateWalkBatch) rebuilds without the capacity hint, so the faithful
// copy keeps its single inlined std::vector::reserve and compiles as before (WALKBATCH.md
// section 6). The snapshot built is the same either way.
template <bool kReserve>
[[gnu::always_inline]] static inline void RebuildWalkSnapshot(EntityList* self) {
    s_walkSnap.clear();
    s_tickList.clear();
    s_tickSorted = false;
    s_walkOrderValid = false;   // FIX stable_order: the id order follows the snapshot
    s_walkOwner = self;
    s_walkCountAtBuild = self->updateTree._count;
    EntityTreeNode* treeRoot = self->updateTree._root;
    if (!treeRoot) { s_walkDirty = false; Ext::RenderCulling::OnWalkSnapshot(nullptr, 0, true); return; }
    EntityTreeNode* node = TreeMinimum(treeRoot);
    if constexpr (kReserve)
        s_walkSnap.reserve((size_t)(self->updateTree._count > 0 ? self->updateTree._count : 16));
    while (node) {
        ComponentEntity* entity = node->element;
        s_walkSnap.push_back(entity);
        node = TreeSuccessor(node);
    }
    s_tickList.assign(s_walkSnap.size(), WalkEntry{});
    static_assert(TickList::kStale == 0, "a zeroed entry is stale");
    if constexpr (kParkMachines) {   // every entity awake, no bit past the last one
        const size_t n = s_walkSnap.size();
        s_awake.assign(TickList::AwakeWords(n), ~uint64_t{0});
        if (n % 64 != 0) s_awake.back() = (uint64_t{1} << (n % 64)) - 1;
    }
    s_tickSorted = TickList::StrictlyAscending(s_walkSnap.data(), s_walkSnap.size());
    // [PerfX PERFXTBL] the per-entity PerfX side table (ext/render_culling/side_table.h) follows the
    // snapshot: live per-frame state moves with its entity, the rest goes back to
    // PerfX's hash table.
    Ext::RenderCulling::OnWalkSnapshot(s_walkSnap.data(), s_walkSnap.size(), s_tickSorted);
    s_walkDirty = false;
}

// [PerfX PREFETCH -- NON-RETAIL hints only, IDENTICAL ticks] (docs/extensions/handins/
// PREFETCH.md). The snapshot walk's software prefetch, chosen at compile time:
//   0 = none (measures what the pipeline buys at all);
//   1 = the three-stage walk prefetch (TREE_SNAPSHOT / WALKCACHE: header i+3, component
//       array i+2, the components' flag words i+1) -- the walk shipped before PREFETCH;
//   2 = SHIPPED (PREFETCH, 2026-10-12: treeWalk -3..-6% over 1, -13..-16% over 0, same sign in
//       every interleaved pair, stride 1 the best of 1 / 2 / 4 / 8; handins/PREFETCH.md section 9):
//       the staged tick prefetch: the same chain one stage deeper, plus the first lines
//       the slot-8 ticks read (the whole component object, the character's current
//       action, the model's animation layers and pose array). WalkPrefetchStaged below.
// A prefetch never faults and never changes a value; every address a stage computes is
// re-derived from live objects in that same stage (nothing is carried between stages
// but the TickList entry, validated against the live count as the visit does).
static constexpr int kWalkPrefetch = 2;
// Stage spacing for kWalkPrefetch == 2: stage k sits k * kWalkPrefetchStride entities ahead
// (1 = one entity apart; the PREFETCH stride sweep measured 1 / 2 / 4 / 8).
static constexpr size_t kWalkPrefetchStride = 1;
// [PerfX PREFETCHCOV -- NON-RETAIL hints only, IDENTICAL ticks] (docs/extensions/handins/
// PREFETCHCOV.md; IDEAS_20261012 section 2.1, "prefetch coverage II"). Sub-arms of the
// kWalkPrefetch == 2 pipeline: no new stage, the stride unchanged, the same rules. Each is
// its own switch so the A/B can take them one at a time; all OFF = the shipped variant 2
// (the object is the same code). Every one is a measured keep / drop (PREFETCH.md section 7).
//   kPrefetchCovParticle     ParticleComponent: the emitter slot array (i+2); each live
//                            emitter's ParticleSystemInstance lines the tick and its Update
//                            read (+0x00 vptr / _dirtyFlags / _localBounds, +0x7C _opacity,
//                            +0xC0 _resource / _boundsPtr) (i+1). The first kPrefetchCovEmitters
//                            emitters only.
//   kPrefetchCovMoveTo       CharacterComponent, stage i+1: besides the current Action's head, the
//                            lines a walking character's MoveTo is read at next (ext.walk_batch's
//                            Eligible and MoveTo::Execute): +0x00..+0x43 (vptr, _status, _next,
//                            character, description, destination), +0x60 (pathIndex, pathCount),
//                            +0x474 (isFollowing, speedMultiplier). The vptr is not resident at
//                            i+1, so the lines are named for any action; a shorter one wastes the
//                            two far prefetches. First measured on the Galaxy S10
//                            (docs/android/P13_WALK.md), then on the desktop (PREFETCHAUDIT.md).
// Two parts of the pipeline that do not earn their instructions on x86-64 and stay on for ARM,
// where they were not measured on their own (docs/extensions/handins/PREFETCHAUDIT.md):
//   kPrefetchSlots           stage i+4, the component IBP slots (stage i+3 reads them itself):
//                            the walk is 0.2 to 0.7% faster without it.
//   kPrefetchModelArrays     stage i+1, a model's animation layer array and pose array: no
//                            measurable difference at 10x, 0.4% at 50x.
static constexpr bool kPrefetchCovParticle     = true;
static constexpr int  kPrefetchCovEmitters     = 4;
static constexpr bool kPrefetchCovMoveTo       = true;
#if defined(__aarch64__)
static constexpr bool kPrefetchSlots           = true;
static constexpr bool kPrefetchModelArrays     = true;
#else
static constexpr bool kPrefetchSlots           = false;
static constexpr bool kPrefetchModelArrays     = false;
#endif

// kWalkPrefetch == 2. One entity apart per stage (an entity visit is ~75 ns, about one
// DRAM latency), each stage touching only lines the stage before pulled in:
//   i+5  entity header: the _components line and the _entityFlags line (+0x30 / +0x40
//        straddle a line for a quarter of the 16-aligned entities);
//   i+4  the component IBP slots the visit reads (the listed ones, or the first six)
//        (kPrefetchSlots: ARM only);
//   i+3  each such component object's first 0x80 bytes: vptr, _flags, and the whole of
//        a CharacterComponent (0x80), ParticleComponent (0x48), StateMachineComponent
//        (0x58), the head of a ModelComponent;
//   i+2  by dynamic type (the vptr, resident since i+3): a character's current action
//        slot; a model's remaining lines (+0x80 .. +0x16F: the MeshInstance, the transform);
//   i+1  a character's current Action object (vptr, _next, _status; kPrefetchCovMoveTo); a
//        model's animation layer array and pose array (MeshInstance::Update / IsAnimating read
//        them first; kPrefetchModelArrays: ARM only).
//
// Every piece is always_inline: GCC treats __builtin_prefetch as touching no memory, so a
// helper that is not inlined early and only prefetches is classed `pure' by IPA and its
// calls are deleted as dead (seen in the first build of this block: the whole stage set
// vanished from the perf object).
struct WalkVptrs { const void* character; const void* model; };
// [PREFETCHCOV] the vptr only the coverage arm compares (null when its arm is off).
// A struct of its own so WalkVptrs keeps its size and the arms-off object stays the
// shipped code.
struct WalkCovVptrs { const void* particle; };

template <class En, class Fn>   // En is WalkEntry
[[gnu::always_inline]] static inline void ForEachWalkCandidate(const ComponentEntity* e, const En& en,
                                        bool cached, Fn&& fn) {
    if constexpr (kTickEntryPointers) {   // TICKLIST2: the slots are in the entry, the entity is not read
        if (cached && en.state == TickList::kCached) {
            for (int k = 0; k < en.count; ++k) fn(en.comp, k);
            return;
        }
        cached = false;   // stale or wide: the live slots, below
    }
    const Object::InternalPtr<Component>* comps = e->_components._data;
    int cc = e->_components._size;
    if (!comps || cc <= 0) return;
    if (cached && en.state == TickList::kCached) {
        for (int k = 0; k < en.count; ++k) {
            if (en.idx[k] >= cc) break;   // a stale key; the visit rebuilds it
            fn(comps, (int)en.idx[k]);
        }
    } else {
        if (cc > 6) cc = 6;
        for (int k = 0; k < cc; ++k) fn(comps, k);
    }
}

// [PREFETCHCOV] kPrefetchCovParticle, stage i+2: the emitter slot array (the component's
// +0x38 header, resident since i+3). Slots are 0x18 apart: the first and the last of the
// first kPrefetchCovEmitters name their lines.
[[gnu::always_inline]] static inline void PrefetchCovParticleSlots(const ParticleComponent* p) {
    const ParticleEmitterSlot* d = p->emitters._data;
    const int sz = p->emitters._size;
    if (!d || sz <= 0) return;
    __builtin_prefetch(d);
    __builtin_prefetch(&d[(sz < kPrefetchCovEmitters ? sz : kPrefetchCovEmitters) - 1]._pad14);
}

// [PREFETCHCOV] stage i+1: each live emitter's instance (the slot lines, from i+2, are read
// here; the same live test as the tick's Update arm: instance set, sceneId >= 0).
[[gnu::always_inline]] static inline void PrefetchCovParticleInstances(const ParticleComponent* p) {
    const ParticleEmitterSlot* d = p->emitters._data;
    int sz = p->emitters._size;
    if (!d || sz <= 0) return;
    if (sz > kPrefetchCovEmitters) sz = kPrefetchCovEmitters;
    for (int k = 0; k < sz; ++k) {
        const Graphics::ParticleInstance* inst = d[k].instance;
        if (!inst || d[k].sceneId < 0) continue;
        __builtin_prefetch(inst);              // vptr, _dirtyFlags, _localBounds
        __builtin_prefetch(&inst->_opacity);   // _opacity / _opacityPrev, the transform's head
        __builtin_prefetch(&inst->_resource);  // _resource / _boundsPtr (Update)
    }
}

// `at` maps a visit position to its snapshot index: the identity for retail's order, the
// fix.stable_order permutation with that row on (the stages then run ahead in the visit
// order, not the snapshot's).
template <class AtFn>
[[gnu::always_inline]] static inline void WalkPrefetchStaged(ComponentEntity* const* arr, const WalkEntry* tl,
                                      size_t n, size_t i, bool cached, const WalkVptrs& vt,
                                      const WalkCovVptrs& cv, AtFn&& at) {
    if (i + 5 * kWalkPrefetchStride < n) {
        const ComponentEntity* e = arr[at(i + 5 * kWalkPrefetchStride)];
        // TICKLIST2: a cached visit does not read the header. With one candidate (a model, a particle
        // or a state machine) its tick rarely does either; a character's ticks (two) find siblings.
        const WalkEntry& ahead = tl[at(i + 5 * kWalkPrefetchStride)];
        if (!kTickEntryPointers || !cached || ahead.state != TickList::kCached || ahead.count > 1) {
            __builtin_prefetch(&e->_components);
            __builtin_prefetch(&e->_entityFlags);
        }
    }
    if (kPrefetchSlots && i + 4 * kWalkPrefetchStride < n) {
        ForEachWalkCandidate(arr[at(i + 4 * kWalkPrefetchStride)], tl[at(i + 4 * kWalkPrefetchStride)], cached,
            [](const Object::InternalPtr<Component>* comps, int k) __attribute__((always_inline)) {
                __builtin_prefetch(&comps[k]);
            });
    }
    if (i + 3 * kWalkPrefetchStride < n) {
        ForEachWalkCandidate(arr[at(i + 3 * kWalkPrefetchStride)], tl[at(i + 3 * kWalkPrefetchStride)], cached,
            [](const Object::InternalPtr<Component>* comps, int k) __attribute__((always_inline)) {
                const char* c = reinterpret_cast<const char*>(comps[k].Get());  // CAST-OK: crash_walk (a prefetch names a line, never a value)
                if (!c) return;
                __builtin_prefetch(c);
                __builtin_prefetch(c + 0x40);
                __builtin_prefetch(c + 0x7F);
            });
    }
    if (i + 2 * kWalkPrefetchStride < n) {
        ForEachWalkCandidate(arr[at(i + 2 * kWalkPrefetchStride)], tl[at(i + 2 * kWalkPrefetchStride)], cached,
            [&vt, &cv](const Object::InternalPtr<Component>* comps, int k) __attribute__((always_inline)) {
                const Component* c = comps[k].Get();
                if (!c) return;
                const void* vp = *reinterpret_cast<const void* const*>(c);  // CAST-OK: vslot (the vptr picks the stage)
                if (vp == vt.character) {
                    // [WALKHOT] a live record stands in for the entry, the node and the MoveTo.
                    if (WalkHot::PrefetchRecord(static_cast<const CharacterComponent*>(c))) return;
                    const ActionStack& st = static_cast<const CharacterComponent*>(c)->actionStack;
                    const int32_t cur = st.current;
                    if (cur >= 0 && cur < st.actions._size && st.actions._data)
                        __builtin_prefetch(&st.actions._data[cur]);
                } else if (vp == vt.model) {
                    const char* m = reinterpret_cast<const char*>(c);  // CAST-OK: crash_walk (a prefetch names a line, never a value)
                    __builtin_prefetch(m + 0x80);
                    __builtin_prefetch(m + 0xC0);
                    __builtin_prefetch(m + 0x100);
                    __builtin_prefetch(m + 0x140);
                    __builtin_prefetch(m + sizeof(ModelComponent) - 1);
                } else {
                    // [PREFETCHCOV] the other arms (empty when all of them are off).
                    if constexpr (kPrefetchCovParticle) {
                        if (vp == cv.particle) {
                            PrefetchCovParticleSlots(static_cast<const ParticleComponent*>(c));
                            return;
                        }
                    }
                }
            });
    }
    if (i + 1 * kWalkPrefetchStride < n) {
        ForEachWalkCandidate(arr[at(i + 1 * kWalkPrefetchStride)], tl[at(i + 1 * kWalkPrefetchStride)], cached,
            [&vt, &cv](const Object::InternalPtr<Component>* comps, int k) __attribute__((always_inline)) {
                const Component* c = comps[k].Get();
                if (!c) return;
                const void* vp = *reinterpret_cast<const void* const*>(c);  // CAST-OK: vslot (the vptr picks the stage)
                if (vp == vt.character) {
                    // [WALKHOT] prefetched at i+2; the entry's line was not.
                    if (WalkHot::PrefetchRecord(static_cast<const CharacterComponent*>(c))) return;
                    const ActionStack& st = static_cast<const CharacterComponent*>(c)->actionStack;
                    const int32_t cur = st.current;
                    if (cur >= 0 && cur < st.actions._size && st.actions._data) {
                        const char* a = reinterpret_cast<const char*>(st.actions._data[cur].Get());  // CAST-OK: crash_walk (a prefetch names a line, never a value)
                        if (a) {
                            __builtin_prefetch(a);
                            if constexpr (kPrefetchCovMoveTo) {
                                __builtin_prefetch(a + offsetof(MoveTo, destination) + 0xB);
                                __builtin_prefetch(a + offsetof(MoveTo, pathIndex));
                                __builtin_prefetch(a + offsetof(MoveTo, isFollowing));
                            } else {
                                __builtin_prefetch(a + 0x1F);
                            }
                        }
                    }
                } else if (kPrefetchModelArrays && vp == vt.model) {
                    const Graphics::MeshInstance& mi = static_cast<const ModelComponent*>(c)->meshInstance;
                    if (mi._animation._layers._data) __builtin_prefetch(mi._animation._layers._data);
                    if (mi._nodes._data) __builtin_prefetch(mi._nodes._data);
                } else {
                    // [PREFETCHCOV] the other arms (empty when all of them are off).
                    if constexpr (kPrefetchCovParticle) {
                        if (vp == cv.particle) {
                            PrefetchCovParticleInstances(static_cast<const ParticleComponent*>(c));
                            return;
                        }
                    }
                }
            });
    }
}

// NOT RETAIL: hints only, identical ticks (docs/extensions/handins/CACHE_SCHED.md section 2). The bucket round
// robin's look-ahead, one visit apart per stage as WalkPrefetchStaged above and always_inline for its reason: the
// entity's two lines, then its component pointers, then the head of each of the first six components (vptr,
// _flags at +0x20, the first fields its Update reads). The entry is read from the live bucket at each stage, as the
// visit does; removals wait for the next Update, so a listed entity is alive for the whole pass.
[[gnu::always_inline]] static inline void BucketPrefetchStage(const UpdateBucket* bkt, int64_t idx,
                                                              int32_t stage) {
    const ComponentEntity* e = bkt->_data[idx].Get();
    if (stage == 0) {
        __builtin_prefetch(&e->_lastUpdateTime);
        __builtin_prefetch(&e->_entityFlags);
        return;
    }
    if ((e->_entityFlags & Bits(ComponentFlags::Update)) == 0) {
        return;   // the visit reads no component
    }
    const Object::InternalPtr<Component>* comps = e->_components._data;
    if (stage == 1) {
        __builtin_prefetch(comps);
        return;
    }
    const int32_t count = e->_components._size < 6 ? e->_components._size : 6;
    for (int32_t k = 0; k < count; ++k) {
        const char* c = reinterpret_cast<const char*>(comps[k].Get());  // CAST-OK: crash_walk (a prefetch names a line, never a value)
        __builtin_prefetch(c);
        __builtin_prefetch(c + 0x3F);
    }
}

// The walk's per-component tick: the faithful one exactly as before, or a batched one.
// kWalk is a Ext::WalkBatch::Walk (walk_batch.h).
template <int kWalk>
static inline auto MakeWalkTick(const System::Time* time) {
    if constexpr (kWalk != Ext::WalkBatch::kWalkFaithful) {
        // EXT SEAM (NOT RETAIL, docs/extensions/handins/WALKBATCH.md, WALKGRID.md): ext.walk_batch (class A) / ext.walk_batch_grid (class B) -- a
        // CharacterComponent (told by its vptr, as the walk prefetch does) gets
        // Ext::WalkBatch::TickCharacter (kWalkPlace) or Ext::WalkBatchGrid::TickCharacter (kWalkNoPlace), which
        // take MoveTo::Execute's walking branch with a short step and run
        // CharacterComponent::Tick for everything else (src/ext/walk_batch/walk_batch.h); every
        // other component gets the faithful tick. Out of line on purpose: this TU's faithful
        // code stays as it was.
        const void* const charVt = Object::ClassVptr<CharacterComponent>::Get();
        return [time, charVt](Component* c) {
            if (*reinterpret_cast<const void* const*>(c) == charVt) {  // CAST-OK: vslot (the vptr names the class)
                if constexpr (kWalk == Ext::WalkBatch::kWalkNoPlace)
                    Ext::WalkBatchGrid::TickCharacter(static_cast<CharacterComponent*>(c), time);
                else
                    Ext::WalkBatch::TickCharacter(static_cast<CharacterComponent*>(c), time);
            } else {
                TickOneComponent(c, time);
            }
        };
    } else {
        return [time](Component* c) { TickOneComponent(c, time); };
    }
}

// Returns true when the snapshot walk ran (so the tree walk is skipped).
// kWalk (a Ext::WalkBatch::Walk): kWalkPlace is the instantiation EntityList::UpdateWalkBatch runs
// (ext.walk_batch), kWalkNoPlace EntityList::UpdateWalkBatchGrid's (ext.walk_batch_grid);
// kWalkFaithful is the faithful walk (EntityList::Update), the body as it was, with no test in
// its loop.
// kIdOrder: FIX stable_order (NOT RETAIL, docs/extensions/handins/STABLEORDER.md) -- false is
// retail's pointer order, the body as it was; true visits the snapshot by ascending entity id
// through s_walkOrder (the same entities, the same per-entity visit, another order).
template <int kWalk, bool kIdOrder>
static bool WalkUpdateTreeSnapshot(EntityList* self, const System::Time* time, bool prof) {
    if (!kTreeSnapshot) return false;
    if (s_walkDirty || s_walkOwner != self || s_walkCountAtBuild != self->updateTree._count) {
        RebuildWalkSnapshot<kWalk == Ext::WalkBatch::kWalkFaithful>(self);
    }
    const size_t n = s_walkSnap.size();
    ComponentEntity* const* arr = s_walkSnap.data();
    WalkEntry* tl = s_tickList.data();
    const uint32_t* ord = nullptr;
    if constexpr (kIdOrder) {
        if (!s_walkOrderValid || s_walkOrder.size() != n) {
            const size_t misplaced = Ext::StableOrder::BuildIdOrder(arr, n, self->masterArray._size, s_walkOrder,
                                                                    s_walkOrderSlot);
            s_walkOrderValid = true;
            static int s_misplacedLines = 0;   // capped: never more than 4 lines a session
            if (misplaced != 0 && s_misplacedLines < 4) {
                ++s_misplacedLines;
                std::fprintf(stderr, "[StableOrder] %zu of %zu update-tree entities carry no usable id; "
                                     "they tick last, in pointer order\n", misplaced, n);
            }
        }
        ord = s_walkOrder.data();
    }
    // The visit position's snapshot index: the identity (retail) or the id permutation.
    auto at = [ord](size_t j) __attribute__((always_inline)) -> size_t {
        if constexpr (kIdOrder) return ord[j];
        else return j;
    };
    (void)ord;
    const bool cached = s_tickSorted;
    auto tick = MakeWalkTick<kWalk>(time);
    // BANISHED_STRESS_COMPPROF=4: the WALKCACHE shadow (TickList::Cached<true>) checks
    // every component the cached walk skips against retail's read of it.
    auto report = [](bool ok, int64_t detail) { StressHarness_Verify("TickList", ok, (long long)detail); };
    const bool verify = g_verifyOn != 0;
    WalkVptrs vt{nullptr, nullptr};
    if constexpr (kWalkPrefetch == 2)
        vt = {Object::ClassVptr<CharacterComponent>::Get(), Object::ClassVptr<ModelComponent>::Get()};
    WalkCovVptrs cv{nullptr};   // [PREFETCHCOV] set only when the arm is on
    if constexpr (kWalkPrefetch == 2 && kPrefetchCovParticle) cv.particle = Object::ClassVptr<ParticleComponent>::Get();
    // One entity's visit, by snapshot index.
    auto visit = [&](size_t si) __attribute__((always_inline)) {
        ComponentEntity* entity = arr[si];
        Ext::RenderCulling::g_walkIndex = static_cast<int64_t>(si);   // [PerfX PERFXTBL] the ticks' side-table slot
        // TICKLIST2: a cached entry answers the deleted test; TickComponents and a stale entry's visit make it.
        if (kTickEntryPointers || !(entity->_entityFlags & Bits(ComponentFlags::MarkedForRemoval))) {
            if (!cached)      entity->TickComponents(time);
            else if (verify)  TickList::Cached<true>(entity, tl[si], tick, report);
            else              TickList::Cached<false>(entity, tl[si], tick, report);
        }
        if (prof) ++g_elProfTreeNodes;
    };
    // [PerfX SMPARK] the awake entities only, in the same order (Component/sm_park.h). Under
    // BANISHED_STRESS_COMPPROF=4 the full scan below visits the parked ones too and checks them, and
    // with fix.stable_order on it visits every entity.
    const bool parks = kParkMachines && !kIdOrder && cached;
    const void* smVt = nullptr;
    uint64_t* awake = nullptr;
    if constexpr (kParkMachines) {
        smVt = Object::ClassVptr<StateMachineComponent>::Get();
        awake = s_awake.data();
        static_assert(5 * kWalkPrefetchStride < TickList::AwakeCursor::kAhead, "the cursor looks ahead as far as the stages");
        if (parks && !verify) {
            TickList::AwakeCursor cur;
            auto ahead = [&cur](size_t j) __attribute__((always_inline)) -> size_t { return cur.at[j]; };
            for (cur.Seat(awake, n, 0); cur.count != 0; cur.Advance(awake, n)) {
                if constexpr (kWalkPrefetch == 2) WalkPrefetchStaged(arr, tl, cur.count, 0, cached, vt, cv, ahead);
                const size_t si = cur.at[0];
                visit(si);
                if (EntryAtRest(tl[si], smVt)) TickList::AwakeClear(awake, si);
            }
            Ext::RenderCulling::g_walkIndex = -1;   // [PerfX PERFXTBL] outside the walk: binary search
            return true;
        }
    }
    for (size_t i = 0; i < n; ++i) {
        if constexpr (kWalkPrefetch == 2) WalkPrefetchStaged(arr, tl, n, i, cached, vt, cv, at);
        if constexpr (kWalkPrefetch == 1) {
        // Three-deep prefetch pipeline: entity header (i+3) -> its component IBP array
        // (i+2, header already resident) -> the component objects' flag words (i+1,
        // array already resident). Each level only touches memory the previous level
        // pulled in, so no prefetch ever waits on a miss. With a built tick list
        // (WALKCACHE) only the listed components are fetched: the others are not read.
        if (i + 3 < n) __builtin_prefetch(&arr[i + 3]->_components);
        if (i + 2 < n) {
            const Object::InternalPtr<Component>* comps = arr[i + 2]->_components._data;
            if (comps) __builtin_prefetch(comps);
        }
        if (i + 1 < n) {
            const ComponentEntity* pe1 = arr[i + 1];
            const Object::InternalPtr<Component>* comps = pe1->_components._data;
            int cc = pe1->_components._size;
            if (comps && cc > 0) {
                if (cached && tl[i + 1].state == TickList::kCached) {
                    const WalkEntry& e1 = tl[i + 1];
                    for (int k = 0; k < e1.count; ++k) {
                        if (e1.idx[k] >= cc) break;   // a stale key; the visit rebuilds it
                        const Component* c = comps[e1.idx[k]].Get();
                        if (c) __builtin_prefetch(&c->_flags);
                    }
                } else {
                    if (cc > 6) cc = 6;
                    for (int k = 0; k < cc; ++k) {
                        const Component* c = comps[k].Get();
                        if (c) __builtin_prefetch(&c->_flags);
                    }
                }
            }
        }
        }   // kWalkPrefetch == 1
        const size_t si = at(i);   // the snapshot index of visit i (i itself in retail's order)
        // The SMPARK shadow: a parked entity's machine must be one that skips, now.
        if (parks && !TickList::AwakeTest(awake, si) && !EntryAtRest(tl[si], smVt)) report(false, TickList::kDiffParked);
        visit(si);   // at COMPPROF=4 the skip itself runs in full under SmTickNoop
        if (parks && EntryAtRest(tl[si], smVt)) TickList::AwakeClear(awake, si);
    }
    Ext::RenderCulling::g_walkIndex = -1;   // [PerfX PERFXTBL] outside the walk: binary search
    return true;
}

// FIX stable_order (NOT RETAIL, docs/extensions/handins/STABLEORDER.md): the id-ordered walk, out of
// line so EntityList::Update's faithful walk (inlined there) compiles as it did before the row.
// Not gnu::flatten: under LTO that attribute inlines every reachable callee of the whole program into
// this one function (134,786 inline copies, down to the allocator and the error dialog), and the
// release link's partition holding it ran past 12 GB without finishing.
template <int kWalk>
[[gnu::noinline]] static bool WalkUpdateTreeSnapshotById(EntityList* self, const System::Time* time,
                                                         bool prof) {
    return WalkUpdateTreeSnapshot<kWalk, true>(self, time, prof);
}

// ============================================================
// 0x1400c3f90 — EntityList::EntityList
// ============================================================
// The member initialisers are retail's stores in its order: +0x00 = 0; the
// master Array's two zero qwords (+0x08 / +0x10); the five bucket Arrays
// (0x14003accc over 0x140008080, the same two qwords each); the two Sets'
// root qword and count dword (+0x68 / +0x70, +0x78 / +0x80); the staging and
// removal Arrays; then the body: the +0xE0 byte, the five process counts (the
// +0xB8 store is retail's qword of 2, H7: two stores) and the cursors.
EntityList::EntityList() {
    s_postOwner = nullptr;                 // NOT RETAIL (CACHE_SCHED.md section 4): the flat copy is another list's
    s_walkDirty = true;                    // NOT RETAIL (TICKLIST2): so is the walk snapshot, whose entries point at components
    accumulatedTime._ticks = 0;            // +0x00 (retail: before the Arrays)
    shuttingDown = false;                  // +0xE0
    processCount[0] = 0x32;                // +0xA8 50
    processCount[1] = 0xf;                 // +0xAC 15
    processCount[2] = 8;                   // +0xB0
    processCount[3] = 5;                   // +0xB4
    processCount[4] = 2;                   // +0xB8 (retail's qword store of 2: with +0xBC)
    cursor[0] = 0;                         // +0xBC
    cursor[1] = 0;                         // +0xC0 (retail: two qword stores of 0)
    cursor[2] = 0;                         // +0xC4
    cursor[3] = 0;                         // +0xC8
    cursor[4] = 0;                         // +0xCC
}

// ============================================================
// 0x1400c3e60 — EntityList::~EntityList
// ============================================================
// The body is the Shutdown call (0x1400c3e7d); the members are destroyed after
// it in reverse declaration order: removalList, stagingPostUpdate,
// stagingUpdate (~Array: MemFree, two zero qwords), postUpdateTree,
// updateTree (Set Clear: both subtrees, the root, root = 0, count = 0), the
// buckets 4..0 (0x14003ad30 with 0x140001740), masterArray.
EntityList::~EntityList() {
    Shutdown();   // 0x1400c3d30
}

template <int kWalk>
[[gnu::always_inline]] inline void EntityList::UpdateImpl(const System::Time* time) {
    // Step 0 (SA DEVIATION — one-frame removal deferral): drain the removal list
    // that was BUILT LAST FRAME, at the TOP of this frame's update, instead of at
    // the bottom of the same frame it was built (retail drains at the end — the
    // 0x1400c4090 `param_1[0x1b]` block after the component loop).
    //
    // WHY: an entity is marked-for-removal (0x400) + pushed onto removalList during
    // its own component tick (destroy SM state-5 -> Destroy_MarkAndPushRemoval).
    // Retail relies on the open info dialog's STRONG datasource ref to keep the
    // entity's memory alive (marked-but-alive) until the dialog closes, so retail's
    // unguarded per-frame dialog slots (e.g. ResidenceUI::Slot7 0x1400B51F0) only
    // ever read valid memory. In standalone the dialog controllers don't hold that
    // strong ref, so an end-of-frame drain FREES the entity in the same frame it is
    // marked — and this frame's later UI pump (GameUpdateLoop step 9) + EditTool
    // tick (step ~984) then read freed memory (ACCESS_VIOLATION in IsDerivedFrom,
    // ResidenceUI_Slot7 <- freed entity, 2026-07-21).
    //
    // Deferring the free by one frame restores the "marked but alive" window every
    // SA_DialogEntityAlive guard and the EditTool close-on-entity-death path (Task
    // #1) depend on: frame N marks; frame N's UI pump + EditTool tick see 0x400 ->
    // guards bail and the tool closes the panel; frame N+1 drains + frees with no
    // dialog left pointing at it. Marked entities are inert meanwhile — every update
    // loop above already skips bit-10 (0x400) entities.
    int64_t pq0, pq1;
    const bool prof = g_compProfOn != 0;
    if (prof) Platform::PerfCounter(&pq0);
    DrainRemovals();
    if (prof) { Platform::PerfCounter(&pq1); g_elProfDrainTicks += pq1 - pq0; pq0 = pq1; }

    // Step 1: Accumulate time
    // NOT RETAIL (review S-038): a wrapping add (EntityListBucket::AddTicks), as retail's ADD.
    accumulatedTime._ticks = EntityListBucket::AddTicks(accumulatedTime._ticks, time->_ticks);

    // Step 2: PreUpdate — process staging arrays into update tree
    PreUpdate();
    if (prof) { Platform::PerfCounter(&pq1); g_elProfPreTicks += pq1 - pq0; pq0 = pq1; }

    // Step 3: In-order traversal of update tree (+0x68)
    EntityTreeNode* treeRoot = updateTree._root;
    // [ext.walk_batch / ext.walk_batch_grid] kWalk: the batched snapshot walks. The tree walk
    // below (the walk when kTreeSnapshot is off) is retail's in every instantiation.
    // FIX stable_order (NOT RETAIL, docs/extensions/handins/STABLEORDER.md): the row is read once per
    // Update; with it on the snapshot walk visits the entities by EntityList id, else retail's order.
    // The tree walk below stays retail's pointer order either way.
    const bool idOrder = Ext::Fix().stable_order;
    if (treeRoot && (idOrder ? WalkUpdateTreeSnapshotById<kWalk>(this, time, prof)
                             : WalkUpdateTreeSnapshot<kWalk, false>(this, time, prof))) {
        treeRoot = nullptr;   // [PerfX] flat snapshot walk ran -- identical order, no tree chase
    }
    if (treeRoot) {
        // Find leftmost node (in-order start)
        EntityTreeNode* node = TreeMinimum(treeRoot);

        while (node) {
            // CheckPtr on the node (it's an IBP)
            ComponentEntity* entity = node->element;

            // Prefetch the in-order successor's entity header + component array before
            // ticking this one (PERF 2026-09-04: the walk is a pointer chase — node ->
            // entity -> component IBP array -> component -> vtable — and the entity
            // miss showed as the hottest self-time line). The real successor is still
            // computed AFTER the handler, exactly as retail does, so a node the handler
            // inserts as our successor is not skipped; this is a hint only.
            if (g_treePrefetch) {
                EntityTreeNode* pf = TreeSuccessor(node);
                if (pf) {
                    const ComponentEntity* pe = pf->element;
                    __builtin_prefetch(&pe->_components);
                    const Object::InternalPtr<Component>* comps = pe->_components._data;
                    if (comps) __builtin_prefetch(comps);
                }
            }

            // Check entity not deleted (bit 10 of flags at entity+0x40)
            if (!(entity->_entityFlags & Bits(ComponentFlags::MarkedForRemoval))) {
                // Call tree node handler (inline for Update, calls vtable +0x40)
                entity->TickComponents(time);
            }

            // Move to in-order successor
            node = TreeSuccessor(node);
            if (prof) ++g_elProfTreeNodes;
        }
    }
    if (prof) { Platform::PerfCounter(&pq1); g_elProfTreeTicks += pq1 - pq0; pq0 = pq1; }

    // Step 4: 5-bucket round-robin
    g_samplerTag = static_cast<int>(SamplerTag::EntityListBuckets);   // [Sampler] sub-tag: bucket (slot-9) ticks
    // the tag goes back to EntityList at the end
    struct BucketTagReset {
        ~BucketTagReset() { g_samplerTag = static_cast<int>(SamplerTag::EntityList); }
    } bucketTagReset;
    int64_t currentTime = accumulatedTime._ticks;

    for (int bucket = 0; bucket < 5; bucket++) {
        UpdateBucket* bkt = &buckets[bucket];
        if (bkt->_size == 0) continue;

        // The walk, the cursor clamp and the wrap: EntityListBucket::RoundRobin
        // (Entity/entitylist_bucket.h). The bucket count is read once, as retail does.
        auto bucketSize = [bkt] { return bkt->_size; };
        auto tickEntry = [&](int64_t idx) {
            // Re-read bucket data pointer each iteration (may be reallocated)
            Object::InternalPtr<ComponentEntity>* arrBase = bkt->_data;

            // Read entity IBP and CheckPtr
            ComponentEntity* entIBP = arrBase[idx].Get();
            if (prof) ++g_elProfBucketVisits;

            // Check not deleted (bit 10)
            if (!(entIBP->_entityFlags & Bits(ComponentFlags::MarkedForRemoval))) {
                // +0x20 is the entity's last-update System::Time (Serialize below
                // writes it through Time::Serialize)
                // NOT RETAIL (review S-038): a wrapping subtract (EntityListBucket::TicksSince),
                // as retail's SUB; both times come from the save.
                int64_t delta = EntityListBucket::TicksSince(currentTime, entIBP->_lastUpdateTime._ticks);

                if (delta > 0) {
                    if (prof) ++g_elProfBucketTicked;
                    ComponentEntity* ent = entIBP;

                    // Check entity has "needs bucket update" flag (bit 3)
                    // and is not deleted (bit 10)
                    if ((ent->_entityFlags & Bits(ComponentFlags::Update)) != 0 &&
                        (ent->_entityFlags & Bits(ComponentFlags::MarkedForRemoval)) == 0) {

                        int32_t compCount = ent->_components._size;
                        System::Time deltaTime = { delta };

                        for (int64_t ci = 0; ci < compCount; ci++) {
                            // Read component IBP and CheckPtr
                            Component* comp = ent->_components[ci].Get();

                            // Component flags at byte +0x20, bit 3 = "needs Update tick"
                            // Verified from disassembly: MOV ECX,[RAX+0x20]; SHR ECX,3
                            if (comp->_flags & Bits(ComponentFlags::Update)) {

                                // Component slot 9 (+0x48) Update, by name.
                                if (g_compProfOn) {
                                    // [STRESS] per-component-type Update cost. Keyed by
                                    // vtable, so the only per-call cost is two QPC reads.
                                    const int slot = CompProf_Begin(comp);
                                    const long long q0 = CompProf_Now();
                                    comp->Update(&deltaTime);
                                    CompProf_End(slot, CompProf_Now() - q0);
                                } else {
                                    comp->Update(&deltaTime);
                                }
                            }

                            // Reload self pointer (matches original: param_1 = local_res8)
                            // The entity list pointer is stored in GameUpdateLoop and
                            // component updates may cause reallocation. In the original,
                            // param_1 is reloaded from a local. We just re-read current time.
                            currentTime = accumulatedTime._ticks;

                            // Check if entity deleted during component update
                            if (ent->_entityFlags & Bits(ComponentFlags::MarkedForRemoval)) break;
                        }
                    }

                    // Update entity timestamp
                    entIBP->_lastUpdateTime._ticks = currentTime;
                }
            }
        };

        // Walk, then save the cursor position
        // (RoundRobinAhead: NOT RETAIL, the same visits with a prefetch look-ahead, CACHE_SCHED.md section 2)
        auto prefetch = [bkt](int64_t idx, int32_t stage) __attribute__((always_inline)) {
            BucketPrefetchStage(bkt, idx, stage);
        };
        cursor[bucket] = EntityListBucket::RoundRobinAhead(bucketSize, cursor[bucket], processCount[bucket],
                                                           tickEntry, prefetch);
    }
    if (prof) { Platform::PerfCounter(&pq1); g_elProfBucketTicks += pq1 - pq0; }

    // Step 5: removal drain DEFERRED to the TOP of the NEXT EntityList::Update (see the
    // DrainRemovals call + rationale at the head of this function). What
    // state-5 pushed onto removalList this frame stays marked-but-alive through this
    // frame's UI pump + EditTool tick, and is freed at the next frame's Step 0.
}

// 0x1400c4090. The body is UpdateImpl<kWalkFaithful> (defined above these three, so it is
// inlined here); UpdateImpl<kWalkPlace> is ext.walk_batch's (UpdateWalkBatch) and
// UpdateImpl<kWalkNoPlace> ext.walk_batch_grid's (UpdateWalkBatchGrid): the same body whose
// snapshot walk offers each character's tick to Ext::WalkBatch::TickCharacter / TickCharacterGrid.
// GameUpdateLoop::Update picks one per sim iteration (Ext::WalkBatch::Select).
void EntityList::Update(const System::Time* time) {
    UpdateImpl<Ext::WalkBatch::kWalkFaithful>(time);
}

// EXT SEAM (NOT RETAIL, docs/extensions/handins/WALKBATCH.md): ext.walk_batch (class A), src/ext/walk_batch/walk_batch.h.
void EntityList::UpdateWalkBatch(const System::Time* time) {
    UpdateImpl<Ext::WalkBatch::kWalkPlace>(time);
}

// EXT SEAM (NOT RETAIL, docs/extensions/handins/WALKGRID.md): ext.walk_batch_grid (class B), src/ext/walk_batch_grid/walk_batch_grid.h.
void EntityList::UpdateWalkBatchGrid(const System::Time* time) {
    UpdateImpl<Ext::WalkBatch::kWalkNoPlace>(time);
}

// Close any still-open info dialog whose data-source entity is marked-for-removal
// (0x400) this drain, BEFORE the entity is freed below. A PINNED info panel is driven
// by the UI pump, NOT by EditTool, so EditTool's close-on-death (EditTool::Update, edittool.cpp) can
// never reach it; next frame the panel would read its dangling +0x28, and because the
// freed entity's +0x40 no longer has the 0x400 bit it FALSE-POSITIVES the per-panel
// guard and dereferences freed memory. Confirmed crash 2026-07-22 (pin a house panel,
// demolish it -> ResidenceUI_Slot7 -> IsDerivedFrom(freed)). We close during the marked
// window (entity still ALIVE here — reading data-source+0x40 is safe) so the free frame
// has no dialog pointing at it. This is what retail's strong data-source ref achieves;
// the standalone dialog holds only a weak ref, so we close explicitly. Fixes every
// entity panel (pinned or not), not just ResidenceUI.
static void EntityList_CloseDialogsForDyingEntities() {
    GameUpdateLoop* gw = GameUpdateLoop::_singleton;
    if (!gw)
        return;
    UI::UserInterface* ui = gw->m_userInterface;
    if (!ui) return;

    // EntityUI is the shared frame controller on every entity info dialog; its +0x28 is
    // the data-source entity.
    const uint32_t s_tidEntityUI = EntityUI::TypeId();   // caller batch CB6: was a lazy by-name cache
    if (s_tidEntityUI == 0 || s_tidEntityUI == 0xFFFFFFFFu) return;

    // Collect first, close after — UI::UserInterface::CloseDialog mutates the list we're walking.
    UI::DialogInstance* toClose[16];
    int nClose = 0;

    // B.3.2: UI::UserInterface::_dialogs IS a Collection::LinkedList<DialogInstancePtr>
    // at +0x000, and retail's UI::UserInterface::GetFirstDialog (0x180031150) is just
    // `*(void**)retval = _dialogs._head`. Walking the container by name replaces the
    // raw head-fetch + `node + 0x10` next-pointer arithmetic; the node layout it read
    // (element +0x00, prev +0x08, next +0x10) is exactly LinkedList<T>::Node.
    auto& dialogs = ui->_dialogs;
    for (auto it = dialogs.GetFirst(); it && nClose < 16; ++it) {
        // node[0] = DialogInstance*
        UI::DialogInstance* dialog = *it;
        if (dialog) {
            Object::InternalPtr<UI::DialogController> ctrlRef = dialog->GetController(s_tidEntityUI);
            UI::DialogController* ctrl = ctrlRef.Get();
            if (ctrl != nullptr) {
                Object::Base* ds = ctrl->_dataSource;   // +0x28
                // The data source's +0x40 entity flags, read with no type check (standalone-only code)
                // (unchecked: the tree's EntityUI controllers hold a ComponentEntity; B10's check is not made here, as before)
                if (ds &&
                    (static_cast<const ComponentEntity*>(ds)->_entityFlags & Bits(ComponentFlags::MarkedForRemoval)))
                    toClose[nClose++] = dialog;
            }
        }
    }

    for (int i = 0; i < nClose; i++) {
        UI::UserInterface* dlgUI = toClose[i]->_ui;   // +0x10
        if (!dlgUI) dlgUI = ui;
        Object::InternalPtr<UI::DialogInstance> dialogRef(toClose[i]);
        dlgUI->CloseDialog(&dialogRef);
        printf("[EntityList] closed info dialog %p on dying (marked-for-removal) entity\n",
               static_cast<void*>(toClose[i]));
    }
}

// Sibling of the dialog-close above, same crash class (weak ref to a dying entity),
// same marked-window timing. The active world tool (EditTool) keeps the selected entity
// in an InternalBasePtr at +0x30 that its per-frame outline-follow (Impl_HighlightFollow,
// tool_base_render.cpp) dereferences. That ref is NOT generation-invalidated when the
// entity is freed, so the frame after a selected building is demolished the follow reads
// freed memory (Sub7080 -> GetTypeId on a garbage component ptr — confirmed crash on the
// LIVE_DESTROY path 2026-07-23). EditTool's own dead-ref cleanup keys off its dialog ref
// (+0x28) and also runs AFTER the follow, so it cannot save it. Clear the tool's selection
// here, during the marked window (entity still ALIVE — reading +0x40 is safe), so next
// frame there is nothing dangling to follow. Reaches the tool the same way the tool tick
// does: PlayerToolManager == GameWorld+0x120, active-tool IBP at its +0x28 (PlayerToolManager::Update 0x1401026a0).
static void EntityList_ClearToolSelectionForDyingEntities() {
    GameUpdateLoop* gw = GameUpdateLoop::_singleton;
    if (!gw) return;
    PlayerToolManager* toolManager = gw->m_toolManager;
    if (!toolManager) return;
    if (toolManager->currentTool == nullptr) return;   // +0x28
    Tool* currentTool = toolManager->currentTool.Get();
    if (!currentTool) return;

    const uint32_t s_tidEditTool = EditTool::TypeId();   // caller batch CB6: was a lazy by-name cache
    if (s_tidEditTool == 0 || s_tidEditTool == 0xFFFFFFFFu) return;
    if (!::Object::IsDerivedFromNullSafe(currentTool, s_tidEditTool)) return;
    EditTool* tool = static_cast<EditTool*>(currentTool);   // after the type check (B10)

    // Selected-entity IBP at EditTool+0x30 (the outline-follow target).
    // +0x30 holds null or the entity SelectEntity stored (edittool_select.cpp). No
    // address-range test: one rejected every valid entity above 0x7FFFFFFFFFFF (an
    // arm64 mmap address, issue #364).
    ComponentEntity* ent = tool->lastEntityRef;
    if (ent == nullptr) return;
    // ComponentEntity +0x40
    if ((ent->_entityFlags & Bits(ComponentFlags::MarkedForRemoval)) == 0) return;

    // Drop both the dialog ref (+0x28) and the selected-entity ref (+0x30), exactly as
    // EditTool::CloseInfoDialog does — leaving +0x30 set would keep the follow chasing it.
    tool->entityRef = 0;
    tool->lastEntityRef = 0;
    printf("[EntityList] cleared EditTool selection on dying (marked-for-removal) "
           "entity %p\n", static_cast<void*>(ent));
}

// ============================================================
// [diag] "why does a destroyed entity leave a LIVE node in
// Graphics::Scene?" (the open question from the wild-food seed-crash wave).
//
// Nothing in the free path removes scene geometry: RemoveEntity only unlinks the
// entity from the buckets/trees and DeletePtr's the last strong ref. The ONLY
// unlink is MarkForRemoval's (0x1400c2ea0) +0x38 broadcast, fired at MARK time —
// so any re-registration between the mark and the free ships a scene node that
// points into memory the drain is about to recycle.
//
// Checked on every entity the drain is about to free (the ParticleComponent arm below
// makes the same test on an emitter's sceneId):
//   liveModel    — a ModelComponent-derived component whose modelId (+0x16c) is
//                  >= 0, i.e. it is STILL registered in Graphics::Scene as the
//                  allocation goes back to the heap. This is the dangling node.

// Audit + LAST-CHANCE SCENE UNLINK for one entity the drain is about to free.
//
// ROOT CAUSE this closes (measured 2026-08-14, PREREG A/B arm): an entity can be
// marked-for-removal BEFORE its own registration has run, so the mark-time +0x38
// broadcast finds modelId == -1 and unlinks nothing; the registration OnAdded pass
// (0x1400c2f60, component slot 6) then runs ModelComponent::Draw unconditionally —
// it has no notion of the 0x400 removal bit — and registers geometry that lives
// inside the allocation this drain is about to recycle. 44 of 109 freed entities in
// the repro arm were freed exactly like that; Graphics::Scene::Clean then walks a
// recycled node (RAX = two packed floats) and faults.
//
// Retail never needs a net here because it drains at the end of the same frame and
// (in the correct order) nothing registers after a mark. Our drain is already a
// deliberate SA deviation (see the one-frame deferral above), so the net lives here
// rather than as a guard inside a byte-faithful function: re-fire the component's
// own +0x38 handler, which is a no-op unless modelId >= 0 — i.e. unless something
// really did re-register after the mark.
//
// Row 792, LEFT (D.4 ROWS): the net goes with the deferral, not before it. Dropping it
// alone brings back the measured Scene::Clean fault. The deferral goes when the entity
// info dialogs hold retail's strong data-source reference (EntityUI, Dialog/entityui*.cpp)
// and the drain moves back to the end of the same frame (0x1400c4090's tail).
static void AuditDyingEntity(ComponentEntity* entity) {
    if (entity == nullptr) return;

    const uint32_t s_tidModel = ModelComponent::TypeId();   // caller batch CB6: was a lazy by-name cache


    int models = 0, live = 0;
    int   n   = entity->_components._size;
    Object::InternalPtr<Component>* arr = entity->_components._data;
    if (s_tidModel && s_tidModel != 0xFFFFFFFFu) {
        for (int i = 0; i < n && arr; ++i) {
            Component* c = arr[i].Get();
            if (c == nullptr) continue;
            if (!::Object::IsDerivedFromNullSafe(c, s_tidModel)) continue;
            ModelComponent* model = static_cast<ModelComponent*>(c);
            ++models;
            if (model->modelId < 0) continue;
            ++live;
            // Unlink it (vtable +0x38 = the removed-from-world handler; on
            // ModelComponent that is Scene::RemoveObject + modelId = -1). Dispatched
            // virtually so derived overrides (NaturalResourceComponent) still apply.
            // Caller batch CB6: slot 7 `OnRemove` of the proved ModelComponent (the
            // IsDerivedFrom test above); a compiler table's slot is never null.
            model->OnRemove();
        }
    }

    // The same net for a ParticleComponent (B4 H5 P1): its OnAdded (slot 6, 0x140052f70)
    // starts the autoStart emitters (StartEmitter 0x140052a50 -> Scene::AddObject) with
    // the same blindness to the 0x400 mark, and its dtor 0x140053310 now DELETES every
    // emitter instance (retail does; the tree leaked them before) without unregistering
    // it -- retail relies on the mark-time OnRemove 0x140052e80. Without this, an emitter
    // registered after the mark would leave Graphics::Scene a node pointing at the freed
    // instance. Re-fire the component's own OnRemove only when an emitter is still in
    // the scene (sceneId >= 0), as the model arm does on modelId.
    const uint32_t tidParticle = ParticleComponent::TypeId();
    for (int i = 0; i < n && arr; ++i) {
        Component* c = arr[i].Get();
        if (!::Object::IsDerivedFromNullSafe(c, tidParticle)) continue;
        ParticleComponent* particle = static_cast<ParticleComponent*>(c);
        for (int j = 0; j < particle->emitters._size; ++j) {
            if (particle->emitters[j].sceneId >= 0) {
                particle->OnRemove();   // slot 7
                break;
            }
        }
    }
}

// The retail step-5 body (0x1400c4090 tail), relocated so it drains the PRIOR
// frame's removalList. Faithful otherwise: PreUpdate + PostUpdateStaging then
// RemoveEntity per pending IBP, then clear the list.
void EntityList::DrainRemovals() {
    int32_t removalCount = removalList._size;
    if (removalCount <= 0) return;

    // Close dialogs + clear tool selection bound to the entities we're about to free
    // (see helpers above) — both are weak refs the free does not invalidate.
    EntityList_CloseDialogsForDyingEntities();
    EntityList_ClearToolSelectionForDyingEntities();

    PreUpdate();
    PostUpdateStaging();

    for (int64_t i = 0; i < removalCount; i++) {
        ComponentEntity* entityIBP = removalList._data[i];
        AuditDyingEntity(entityIBP);
        RemoveEntity(&entityIBP);
    }

    // B.3.2: Collection::Array<T>::SetSize — retail 0x1400032e0, stride 8 align 8,
    // new tail zeroed. Element is the 8-byte entity InternalBasePtr (byte-copy).
    removalList.SetSize(0);

}

// ============================================================
// EntityList::PreUpdate (0x1400c3bd0)
// ============================================================
// Processes the staging update array (+0x88/+0x90):
// For each staged entity IBP, checks if entity has flag bit 2 set and is not deleted.
//   - If yes: inserts into update tree (+0x68) via BST insert
//   - If no: searches update tree for the entity and removes it via BST remove
// Then clears the staging array.
//
// Decompiled from 0x1400c3bd0.
void EntityList::PreUpdate() {
    int32_t stagingCount = stagingUpdate._size;
    if (stagingCount <= 0) {
        // B.3.2: Collection::Array<T>::SetSize — retail 0x1400032e0, stride 8 align 8,
        // new tail zeroed. Element is the 8-byte entity InternalBasePtr (byte-copy).
        stagingUpdate.SetSize(0);
        return;
    }

    for (int i = 0; i < stagingCount; i++) {
        ComponentEntity** ibpPtr = &stagingUpdate._data[i];

        uint32_t entityFlags = (*ibpPtr)->_entityFlags;
        bool hasUpdateFlag = (entityFlags & Bits(ComponentFlags::Tick)) != 0;
        bool isDeleted = (entityFlags & Bits(ComponentFlags::MarkedForRemoval)) != 0;

        if (hasUpdateFlag && !isDeleted) {
            // Insert into update tree
            EntityTreeNode* outBuf = nullptr;
            WorkBST_RegisterWork_1a30(&updateTree, &outBuf, ibpPtr);
            EntityList_MarkUpdateTreeDirty();
        } else {
            // Search for entity in update tree, remove if found
            EntityTreeNode* node = updateTree._root;

            while (node != nullptr) {
                ComponentEntity* ibpVal = *ibpPtr;

                if (ibpVal < node->element) {
                    node = node->left;
                } else {
                    if (ibpVal <= node->element) {
                        // Found — remove from tree (0x1400c3caa CALL 0x14001a6e0)
                        WorkBST_BSTRemove_a6e0(&updateTree, node);
                        EntityList_MarkUpdateTreeDirty();
                        break;
                    }
                    node = node->right;
                }
            }
        }
    }

    // B.3.2: Collection::Array<T>::SetSize — retail 0x1400032e0, stride 8 align 8,
    // new tail zeroed. Element is the 8-byte entity InternalBasePtr (byte-copy).
    stagingUpdate.SetSize(0);
}

// NOT RETAIL: faithful perf work (docs/extensions/handins/CACHE_SCHED.md section 4). The post-update tree's in-order
// sequence as a flat array for EntityList::PostUpdate's walk. The tree stays as it is and stays the truth.
// It changes in PostUpdateStaging (the pass is merged in, Entity/sorted_members.h), in RemoveEntity (one erase) and
// with the EntityList itself (the constructor marks the array stale: a new list can have the old one's address).
// A stale array, or one whose size is not the tree's count, is taken from the tree at the next walk.
static std::vector<ComponentEntity*>                    s_postList;
static std::vector<ComponentEntity*>                    s_postScratch;
static std::vector<SortedMembers::Change<ComponentEntity>> s_postChanges;
// (s_postOwner, the list the array stands for, is declared with the update tree's snapshot above)

static void PostListRebuild(const EntityList* self) {
    s_postList.clear();
    for (EntityTreeNode* node = TreeMinimum(self->postUpdateTree._root); node != nullptr; node = TreeSuccessor(node)) {
        s_postList.push_back(node->element);
    }
    // the merge needs the order by address; were the tree ever in another, every walk would come here
    s_postOwner = TickList::StrictlyAscending(s_postList.data(), s_postList.size()) ? self : nullptr;
}

// BANISHED_STRESS_COMPPROF=4: the array against the tree's own walk, expect 0 mismatches (detail = the tree's count).
static void PostListVerify(const EntityList* self) {
    size_t i = 0;
    bool ok = true;
    for (EntityTreeNode* node = TreeMinimum(self->postUpdateTree._root); node != nullptr; node = TreeSuccessor(node)) {
        ok = ok && i < s_postList.size() && s_postList[i] == node->element;
        ++i;
    }
    StressHarness_Verify("PostUpdateList", ok && i == s_postList.size(), static_cast<long long>(i));
}

// ============================================================
// EntityList::PostUpdateStaging (0x1400c3ab0)
// ============================================================
// Same pattern as PreUpdate but for the post-update tree (+0x78)
// and staging array (+0x98/+0xa0), checking flag bit 4 (0x10).
//
// Decompiled from 0x1400c3ab0.
void EntityList::PostUpdateStaging() {
    int32_t stagingCount = stagingPostUpdate._size;
    if (stagingCount <= 0) {
        // B.3.2: Collection::Array<T>::SetSize — retail 0x1400032e0, stride 8 align 8,
        // new tail zeroed. Element is the 8-byte entity InternalBasePtr (byte-copy).
        stagingPostUpdate.SetSize(0);
        return;
    }

    for (int i = 0; i < stagingCount; i++) {
        ComponentEntity** ibpPtr = &stagingPostUpdate._data[i];

        uint32_t entityFlags = (*ibpPtr)->_entityFlags;
        bool hasPostUpdateFlag = (entityFlags & Bits(ComponentFlags::PostUpdate)) != 0;
        bool isDeleted = (entityFlags & Bits(ComponentFlags::MarkedForRemoval)) != 0;
        if (s_postOwner == this) {   // NOT RETAIL (CACHE_SCHED.md section 4): the flat copy follows
            s_postChanges.push_back({*ibpPtr, static_cast<uint32_t>(i), hasPostUpdateFlag && !isDeleted});
        }

        if (hasPostUpdateFlag && !isDeleted) {
            // Insert into post-update tree
            EntityTreeNode* outBuf = nullptr;
            WorkBST_RegisterWork_1a30(&postUpdateTree, &outBuf, ibpPtr);
        } else {
            // Search for entity in post-update tree, remove if found
            EntityTreeNode* node = postUpdateTree._root;

            while (node != nullptr) {
                ComponentEntity* ibpVal = *ibpPtr;

                if (ibpVal < node->element) {
                    node = node->left;
                } else {
                    if (ibpVal <= node->element) {
                        // Found — remove from tree (0x1400c3b8a CALL 0x14001a6e0)
                        WorkBST_BSTRemove_a6e0(&postUpdateTree, node);
                        break;
                    }
                    node = node->right;
                }
            }
        }
    }

    // B.3.2: Collection::Array<T>::SetSize — retail 0x1400032e0, stride 8 align 8,
    // new tail zeroed. Element is the 8-byte entity InternalBasePtr (byte-copy).
    stagingPostUpdate.SetSize(0);
    SortedMembers::Apply(s_postList, s_postChanges, s_postScratch);   // NOT RETAIL (CACHE_SCHED.md section 4)
    s_postChanges.clear();
}

// NOT RETAIL: hints only (docs/extensions/handins/CACHE_SCHED.md section 4). PostUpdate's look-ahead, a stage per
// visit: the entity's two lines, its component pointers, the heads of its first six components, then the lines
// GrowthComponent::PostUpdate (the one PostUpdate body) reads through its own pointers.
static constexpr int kPostUpdateStages = 4;
[[gnu::always_inline]] static inline void PostUpdatePrefetchStage(const ComponentEntity* e, int stage) {
    if (stage == 0) {
        __builtin_prefetch(&e->_components);
        __builtin_prefetch(&e->_entityFlags);
        return;
    }
    if ((e->_entityFlags & Bits(ComponentFlags::PostUpdate)) == 0 ||
        (e->_entityFlags & Bits(ComponentFlags::MarkedForRemoval)) != 0) {
        return;   // the visit reads no component
    }
    const Object::InternalPtr<Component>* comps = e->_components._data;
    if (stage == 1) {
        __builtin_prefetch(comps);
        return;
    }
    const int32_t count = e->_components._size < 6 ? e->_components._size : 6;
    for (int32_t k = 0; k < count; ++k) {
        const Component* c = comps[k].Get();
        if (stage == 2) {
            __builtin_prefetch(c);
            __builtin_prefetch(&c->_flags);
            continue;
        }
        if ((c->_flags & Bits(ComponentFlags::PostUpdate)) == 0 || TypeCache::TypeOf(c) != GrowthComponent::TypeId()) {
            continue;
        }
        const GrowthComponent* growth = static_cast<const GrowthComponent*>(c);
        const NaturalResourceComponent* resource = growth->resource.Get();
        const ModelComponent* model = growth->model.Get();
        if (resource != nullptr && model != nullptr) {   // the body's own test
            __builtin_prefetch(&resource->resourceScale);
            __builtin_prefetch(&model->meshInstance._color[0], 1);
            __builtin_prefetch(&model->meshInstance._color[3], 1);
        }
    }
}

// ============================================================
// EntityList::PostUpdate (0x1400c43d0)
// ============================================================
// Processes post-update staging array, then does in-order tree walk
// of the post-update tree (+0x78), calling PostUpdateComponents per entity.
//
// Decompiled from 0x1400c43d0.
void EntityList::PostUpdate() {
    const bool prof = g_compProfOn != 0;
    int64_t pq0, pq1;
    if (prof) {
        g_elProfPostStaged += stagingPostUpdate._size;
        Platform::PerfCounter(&pq0);
    }

    // Step 1: Process staging post-update array
    PostUpdateStaging();
    if (prof) { Platform::PerfCounter(&pq1); g_elProfPostStageTicks += pq1 - pq0; pq0 = pq1; }

    // Step 2: In-order traversal of post-update tree (+0x78)
    EntityTreeNode* treeRoot = postUpdateTree._root;
    if (!treeRoot) return;

    // NOT RETAIL (CACHE_SCHED.md section 4): retail goes from the leftmost node to each in-order successor; this visits
    // the same entities in the same order from the flat copy, with a prefetch look-ahead. No visit changes the
    // tree: a flag change goes to stagingPostUpdate (RefreshEntityFlags), and removals wait for the next Update.
    if (s_postOwner != this || s_postList.size() != static_cast<size_t>(postUpdateTree._count)) {
        PostListRebuild(this);
    }
    if (g_verifyOn != 0) {
        PostListVerify(this);
    }
    const size_t n = s_postList.size();
    ComponentEntity* const* const list = s_postList.data();
    for (size_t i = 0; i < n; ++i) {
        for (int stage = 0; stage < kPostUpdateStages; ++stage) {
            const size_t ahead = i + static_cast<size_t>(kPostUpdateStages - stage);
            if (ahead < n) {
                PostUpdatePrefetchStage(list[ahead], stage);
            }
        }
        ComponentEntity* entity = list[i];

        // Check entity not deleted (bit 10 of flags at entity+0x40)
        if (!(entity->_entityFlags & Bits(ComponentFlags::MarkedForRemoval))) {
            entity->PostUpdateComponents();
        }
    }
    if (prof) {
        Platform::PerfCounter(&pq1);
        g_elProfPostWalkTicks += pq1 - pq0;
        g_elProfPostNodes += postUpdateTree._count;
    }
}

// ============================================================
// EntityList::RemoveEntity (0x1400c38e0)
// ============================================================
// Removes an entity from its bucket, the master array, and both trees.
// Also calls InternalBasePtr::DeletePtr to release the entity reference.
//
// Entity metadata layout (on the entity itself):
//   +0x18: int32 — index in master array
//   +0x1C: packed field — low 24 bits = index in bucket, high 8 bits include bucket ID
//   +0x1F: int8 — bucket index (0-4, where 6 means "not in any bucket")
//
// Decompiled from 0x1400c38e0.
void EntityList::RemoveEntity(ComponentEntity** entityIBP) {
    ComponentEntity* entity = *entityIBP;


    // Read bucket index from entity+0x1F (the category byte of _handle)
    int8_t bucketIdx = static_cast<int8_t>(entity->_handle >> 24);

    // Step 1: Remove from bucket (if in one; bucket 6 means "none")
    if (bucketIdx != 6) {
        // The entity's bucket: buckets[bucketIdx] (retail `param_1 + 0x18 + idx * 0x10`)
        UpdateBucket* bucket = &buckets[bucketIdx];

        // Last element index in bucket
        int32_t lastIdx = bucket->_size - 1;

        entity = *entityIBP;

        // Entity's index within bucket (low 24 bits of +0x1C)
        int32_t entityBucketIdx = EntityListBucket::IndexOf(entity->_handle);

        if (lastIdx != entityBucketIdx) {
            // Swap last element into removed element's slot
            Object::InternalPtr<ComponentEntity>* bucketData = bucket->_data;
            bucketData[entityBucketIdx] = bucketData[lastIdx];

            // Update swapped entity's bucket index field
            ComponentEntity* swappedEntity = bucket->_data[entityBucketIdx].Get();

            // Update low 24 bits of +0x1C with new index
            swappedEntity->_handle = swappedEntity->_handle ^ ((swappedEntity->_handle ^ entityBucketIdx) & 0xFFFFFF);
        }

        // Shrink bucket array.
        // B.3.2: Collection::Array<T>::SetSize — retail 0x1400032e0, stride 8 align 8,
        // new tail zeroed. Element is the 8-byte entity InternalBasePtr (byte-copy).
        bucket->SetSize((int)lastIdx);
    }

    // Step 2: Remove from master array (+0x08)
    int32_t lastMasterIdx = masterArray._size - 1;

    entity = *entityIBP;
    int32_t entityMasterIdx = entity->_entityId;

    if (lastMasterIdx != entityMasterIdx) {
        // Swap last element into removed element's slot
        Object::InternalPtr<ComponentEntity>* masterData = masterArray._data;
        masterData[entityMasterIdx] = masterData[lastMasterIdx];

        // Update swapped entity's master array index
        masterData[entityMasterIdx]->_entityId = entityMasterIdx;
        // FIX stable_order (NOT RETAIL, docs/extensions/handins/STABLEORDER.md): an id moved, so the
        // id-ordered walk recomputes its order. A store only; retail's order never reads it.
        s_walkOrderValid = false;
    }

    // Shrink master array.
    // B.3.2: Collection::Array<T>::SetSize — retail 0x1400032e0, stride 8 align 8,
    // new tail zeroed. Element is the 8-byte entity InternalBasePtr (byte-copy).
    masterArray.SetSize(lastMasterIdx);

    // Step 3: Search and remove from update tree (+0x68)
    EntityTreeNode* updateNode = updateTree._root;
    while (updateNode != nullptr) {
        if (*entityIBP < updateNode->element) {
            updateNode = updateNode->left;
        } else {
            if (*entityIBP <= updateNode->element) {
                break;  // Found
            }
            updateNode = updateNode->right;
        }
    }

    // Step 4: Search and remove from post-update tree (+0x78)
    EntityTreeNode* postUpdateNode = postUpdateTree._root;
    while (postUpdateNode != nullptr) {
        if (*entityIBP < postUpdateNode->element) {
            postUpdateNode = postUpdateNode->left;
        } else {
            if (*entityIBP <= postUpdateNode->element) {
                break;  // Found
            }
            postUpdateNode = postUpdateNode->right;
        }
    }

    // Remove found nodes from trees
    if (updateNode != nullptr) {
        WorkBST_BSTRemove_a6e0(&updateTree, updateNode);
        EntityList_MarkUpdateTreeDirty();
    }
    if (postUpdateNode != nullptr) {
        WorkBST_BSTRemove_a6e0(&postUpdateTree, postUpdateNode);
        if (s_postOwner == this) {
            SortedMembers::Remove(s_postList, *entityIBP);   // NOT RETAIL (CACHE_SCHED.md section 4)
        }
    }

    // Step 5: Delete the entity IBP reference. Object::InternalBasePtr::DeletePtr
    // (0x1800c0150) on the slot: delete the object through its virtual dtor, then
    // null the slot.
    if (ComponentEntity* dying = *entityIBP) {
        delete dying;
        *entityIBP = nullptr;
    }
}

// ============================================================
// EntityList::Serialize (0x1400c44a0)
// ============================================================
// Save/load the entity list. Steps:
//   1. Construct Serializer from stream
//   2. Flush PreUpdate and PostUpdateStaging
//   3. On save: process removal list
//   4. Serialize time (System::Time::Serialize)
//   5. Serialize master array count, then each IBP
//   6. After load: verify each IBP is a ComponentEntity (clear if not)
//   7. Serialize bucket data via helper
//   8. Serialize processCount[5] and cursor[5] arrays
//   9. Per-entity metadata: master index, bucket index, bucket ID, time
//
// Decompiled from 0x1400c44a0.

// Steps 2 and 3 of EntityList::Serialize (0x1400c44a0), straight-line in retail between the
// Serializer's construction and accumulatedTime; a member (NOT RETAIL as a function) so
// ext.background_save can run it on the main thread before the rest of the serialise moves
// to a worker. It writes no stream bytes, and a second call finds every list empty (PreUpdate
// / PostUpdateStaging only SetSize(0) an empty staging array), so Serialize's own call is then
// a no-op.
void EntityList::FlushForSerialize(IO::Stream& stream) {
    // Step 2: Flush staging arrays
    PreUpdate();
    PostUpdateStaging();

    // Step 3: On save (stream+0x08 == 1), process removal list
    if (static_cast<int>(stream.GetDirection()) == 1) {   // IO::Stream::GetDirection, retail 0x180006200
        int32_t removalCount = removalList._size;
        if (removalCount > 0) {
            // NOT RETAIL: the nets of DrainRemovals. Retail drains at the end of Update
            // (0x1400c434f), so this list is near empty when a save runs and the info
            // dialogs hold a strong ref. The port's one-frame drain deferral leaves this
            // frame's marks here, and freeing them without the nets leaves a pinned info
            // panel, the EditTool selection and Graphics::Scene pointing at freed memory.
            EntityList_CloseDialogsForDyingEntities();
            EntityList_ClearToolSelectionForDyingEntities();
            for (int64_t i = 0; i < removalCount; i++) {
                ComponentEntity* localIBP = removalList._data[i];
                AuditDyingEntity(localIBP);
                RemoveEntity(&localIBP);
            }
            // B.3.2: Collection::Array<T>::SetSize — retail 0x1400032e0, stride 8
            // align 8, new tail zeroed. Element is the entity InternalBasePtr.
            removalList.SetSize(0);
        }
    }
}

// NOT RETAIL (review S-007): a saved entity list whose placements do not describe its own
// arrays cannot be loaded: retail's own fatal error box (System::Error::SetText(.., true) +
// Display: the box, then exit), as Map::Serialize refuses a damaged map (review F-026).
static void RefuseDamagedEntityList() {
    std::fprintf(stderr, "[EntityList::Serialize] FATAL: the saved entity placements are damaged\n");
    std::fflush(stderr);
    System::Error::SetText("This save's entity list is damaged and cannot be loaded.", true);
    System::Error::Display();   // the box; _stopApplication then exits the process
}

void EntityList::Serialize(IO::Stream& stream) {
    // Step 1: Construct Serializer (version 0; destroyed at the end, as retail)
    IO::Serializer serializer(stream, 0);

    // Steps 2 and 3: flush the staging arrays; on save, process the removal list
    FlushForSerialize(stream);

    accumulatedTime.Serialize(serializer);

    // Step 5: Serialize master array count
    int32_t masterCount = masterArray._size;
    int32_t serializedCount = masterCount;
    serializer.Serialize(serializedCount, nullptr);

    // On load (mode == 0): resize master array to deserialized count
    if (static_cast<int>(serializer.GetDirection()) == 0) {   // IO::Serializer::GetDirection, retail 0x180006210
        // B.3.2: Collection::Array<T>::SetSize — retail 0x1400032e0, stride 8 align 8,
        // new tail zeroed. Element is the 8-byte entity InternalBasePtr (byte-copy).
        masterArray.SetSize(serializedCount);
    }

    // Serialize each entity IBP in master array
    Object::InternalPtr<ComponentEntity>* ibpIter = masterArray._data;
    int64_t ibpCount = (int64_t)serializedCount;
    if (ibpCount > 0) {
        for (int64_t j = 0; j < ibpCount; j++) {
            Object::InternalPtr<ComponentEntity>* currentIBP = &ibpIter[j];
            currentIBP->Object::InternalBasePtr::Serialize(serializer);   // IAT 0x140152aa0 (0x1400c4587)

            // After loading, verify it's a ComponentEntity
            // NOT RETAIL (F-143): null and type tests on the held Internal*, before any
            // downcast to ComponentEntity*; the answer is the same.
            if (!currentIBP->IsNull()) {
                bool isDerived = ::Object::IsDerivedFromNullSafe(*currentIBP, ComponentEntity::TypeId());
                if (!isDerived) {
                    *currentIBP = Object::InternalPtr<ComponentEntity>();
                }
            }
        }
    }

    // Step 6: Serialize bucket trees via helper (5 buckets starting at +0x18)
    serializer.Serialize(5, buckets, nullptr);   // 0x1400c45b9 -> 0x140021ba0, IO::Serializer::Serialize<UpdateBucket> (MSVC's n = 5 clone)

    // Step 7: Serialize processCount[5] and cursor[5] as bulk arrays
    // Retail (0x1400c45d0 / 0x1400c45e8) calls dispatch slot 0x140151278 =
    // IO::Serializer::Serialize(int count, int* data, name) — the INT-array
    // overload, 20 bytes per call. We were calling slot 0x140152400
    // (fn_Serializer_SerializeBulk), the BYTE overload, which read only 5 bytes
    // each and left the stream 30 bytes short for every load — silently
    // desyncing Geometry and everything after it. The offsets prove the width:
    // processCount is at +0xA8 and cursor at +0xBC, exactly 5 ints apart.
    serializer.Serialize(5, processCount, nullptr);
    serializer.Serialize(5, cursor, nullptr);

    // Step 8: Per-entity metadata serialization
    const bool loading = static_cast<int>(serializer.GetDirection()) == 0;
    int32_t entityIdx = 0;
    if (masterArray._size > 0) {
        do {
            // NOT RETAIL (review S-007): a master slot the load left null (a null or
            // non-ComponentEntity record, cleared by the F-143 filter above) is refused before
            // the reads below dereference it. Retail reads through it.
            if (loading && masterArray._data[entityIdx].IsNull()) {
                RefuseDamagedEntityList();
                return;
            }

            // Read master array index from entity+0x18
            int32_t masterIdxField = masterArray._data[entityIdx]->_entityId;

            // Read bucket index (low 24 bits of entity+0x1C)
            int32_t bucketIdxField = EntityListBucket::IndexOf(masterArray._data[entityIdx]->_handle);

            // Read bucket ID from entity+0x1F (the category byte of _handle)
            int32_t bucketId = (int32_t)static_cast<int8_t>(masterArray._data[entityIdx]->_handle >> 24);

            // Serialize the three metadata fields
            serializer.Serialize(masterIdxField, nullptr);
            serializer.Serialize(bucketIdxField, nullptr);
            serializer.Serialize(bucketId, nullptr);

            // Serialize entity's timestamp at +0x20 (System::Time)
            masterArray._data[entityIdx]->_lastUpdateTime.Serialize(serializer);

            // Write back deserialized metadata to entity
            masterArray._data[entityIdx]->_entityId = masterIdxField;

            ComponentEntity* ent = masterArray._data[entityIdx].Get();
            ent->_handle = ent->_handle ^ ((static_cast<uint32_t>(bucketIdxField) ^ ent->_handle) & 0xFFFFFF);

            // The category byte +0x1F: retail stores the BYTE, the
            // +0x1C dword's byte [3] (ComponentEntity::_handleBytes).
            masterArray._data[entityIdx]->_handleBytes[3] = (int8_t)bucketId;

            entityIdx++;
        } while (entityIdx < masterArray._size);
    }

    // NOT RETAIL (review S-007): the master / bucket placements just read are the ones
    // RemoveEntity and the bucket round robin index with, unchecked (retail stores them at
    // 0x1400c46b9..0x1400c46dd and RemoveEntity 0x1400c38e0 writes through them). A list whose
    // placements do not describe its own arrays is refused, as Map::Serialize refuses a
    // damaged map (review F-026). A valid save always passes.
    if (loading) {
        auto master = [this](int32_t i) {
            return masterArray._data[i].Get();
        };
        auto bucketSize = [this](int32_t b) {
            return buckets[b]._size;
        };
        auto bucket = [this](int32_t b, int32_t i) {
            return buckets[b]._data[i].Get();
        };
        if (!EntityListBucket::PlacementsConsistent<ComponentEntity>(masterArray._size, master, bucketSize,
                                                                     bucket)) {
            RefuseDamagedEntityList();
            return;
        }
    }

    // Step 9: the Serializer's destructor runs here
}

