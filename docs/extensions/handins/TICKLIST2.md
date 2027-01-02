# TICKLIST2 -- the update walk reads its entry, not the entity

Faithful perf work on top of WALKCACHE (`WALKCACHE.md`) and SMMEMO (`SMMEMO.md`): no toggle, no registry
entry, no settings line, no flag. Nothing here was measured; no game, shadow or A/B run backs it yet.

Kill switches (`src/game/Entity/entitylist.cpp`, next to `kTreeSnapshot`): `kTickEntryPointers` (section 1) and
`kParkMachines` (section 2; it needs the first and `SmMemo::kEnabled`).

## 1. The entry with the component pointers

### 1.1 What changed

WALKCACHE's 16-byte `TickList::Entry` holds the indices of the components that tick. A cached visit still
loads the entity's header (`_entityFlags`, `_components`) and the component slots. `TickList::PtrEntry`
(32 bytes) holds the slots themselves (at most three), their indices, the count retail reads at entry, and
a state whose `kCached` also means "the entity's word had Tick set and MarkedForRemoval clear". A cached
visit reads the entry and the ticking components. The component's own `_flags` is still read live.

| visit | reads |
|---|---|
| `kCached` | the entry; per listed component its `_flags`, then the tick; the entry's state after the tick |
| state changed by a tick | the entity's word; then `RetailFrom(ci + 1, count at entry)` and a rebuild, as WALKCACHE |
| `kStale`, `kWide` (more than 3 candidates, more than 255 components, a null slot) | retail's whole body (0x1400c2de0), then a build unless wide |

The prefetch stages take the component pointers from the entry too. Stage i+5 (the entity header) is skipped
for a cached entry with one candidate; with two or more (a character and its model) it stays, because the
character's own tick looks up its siblings. That split is a guess to be measured.

### 1.2 Every writer of a mirrored field

Found by grep, then proved by the compiler: the members were made `const` (`_components` through a wrapper
with const elements), every translation unit that includes the header was compiled, and every error was
accounted for. Every source file that names one of the members is in the Linux build. 53 of the errors are
component scans (29 in `src/diag`) that take a non-const element pointer; none of them stores through it.

| field | writer | why the entry is right |
|---|---|---|
| `_entityFlags` | `ComponentEntity::RefreshEntityFlags` (componententity.cpp, two stores) | calls `EntityList_TickListInvalidate` |
| | `ComponentEntity::MarkForRemoval` (action_base_hunt.cpp) | calls it since TICKLIST2 |
| | `ComponentEntity::Persist` (`Serialize(_entityFlags)`) | a load: not in the tree yet. A save writes nothing |
| | both ctors | not in the tree yet |
| | starttown.cpp `StartTown_RunOnCreatePass` takes the address | reads only |
| `_components` | the ctor from a description (`SetSize`, the slots, the `_size` correction) | not in the tree yet |
| | the dtor (nulls the slots), `~Array` | `RemoveEntity` took the entity out of the tree first |
| | `Persist`: `SetSize`, each slot's `Serialize`, the `IsDerivedFrom` null-out, the insert of missing components | a load: not in the tree yet. On a save `InternalFactory::PersistObject` returns the slot's own pointer, so each slot is stored back unchanged |

**Why none of the "not in the tree" writers can meet a cached entry.** An entity enters the update tree only
in `EntityList::PreUpdate`, from `stagingUpdate`, which `RegisterUpdateDraw` and `RefreshEntityFlags` fill;
both need `_entityList`, set by `RegisterEntity` or by the post-load pass, after the ctor or `Persist` is done.
It leaves in `PreUpdate` or `RemoveEntity`, and `RemoveEntity` deletes it after the erase. The three
mutation sites mark the snapshot dirty, and a rebuilt snapshot has every entry stale. `Persist` loads build
new objects (`PersistObject` creates each from its factory). The `EntityList` ctor marks the snapshot dirty,
so a new world's list at the old one's address cannot meet the old entries.

**Component `_flags` (+0x20).** The same proof was run on this word, since the list of candidates depends on
it (WALKCACHE section 2 is older than some of the sites). 41 stores: 37 follow retail's idiom and end in
`RefreshEntityFlags`; `OrFlagsInCtor` and `Component::Persist` run before the entity is in the tree;
diseasecomponent.cpp and mapcomponent.cpp touch bits 21 and 20 only.

### 1.3 Identity

WALKCACHE section 3 holds unchanged for the components that are skipped. What is new is that the entity's
word, the count and the slots are not read. Each has the value it had at the build, because every writer
stales the entry (1.2), nothing runs between two ticks of one entity, and the entry's state is re-read right
after each tick. When it is no longer `kCached` the entity is read, the deleted bit first, as retail does
after every component. A mark and an un-mark inside one tick stale the entry; the live word then decides.

### 1.4 The shadow

`BANISHED_STRESS_COMPPROF=4`: `TickList::Cached<true>` checks the skipped components as before, and compares
the two flag bits, the count and each pointer with the live entity before the visit and after every tick.
Reported under `TickList`: detail = a component index, -2 the entity's word, -3 the count. Expected 0.

The `(data, size)` key of the old entry is gone, so an array change with no `RefreshEntityFlags` (no writer
does that) is caught by the shadow only, not repaired.

## 2. Machines at rest leave the walk (SMPARK)

### 2.1 What changed

With SMMEMO a resting state machine's slot-8 tick is a compare and a counter. Its entity is still visited, and
in a town most of those entities have no other slot-8 component. The walk now keeps one bit per snapshot entity
(`s_awake`, `TickList::Awake*`). After a visit, if the entry lists one component, that component is a
`StateMachineComponent`, and its next tick would be an SMMEMO skip (`SmTickWouldSkip`, the test the tick
makes), the bit is cleared. The walk takes the set bits in ascending order and does not touch the others, not
even their entries.

An entity with a second slot-8 component (an animated building, a smoking chimney) is visited as before.

### 2.2 Every writer that can end a park

Parked means: the memo equals the word, so `pendingState < 0` (SMMEMO section 1.2). From there the four bytes
can change only after a store of `pendingState >= 0`, because the two transition phases are entered on nothing
else. Same compiler proof: `currentInput`, `activeState`, `pendingState`, `transitionState` and `current` made
`const`, all 257 dependent translation units compiled, every error accounted for. Every source file that names
one of the members is in the Linux build; no pointer to one of the four bytes is taken.

| writer | hook |
|---|---|
| `ControllerLive::RequestStateTransition` (controller_state_table.h) | `NoteSmRequest` |
| `OrchardRequestState` (orchardcomponent_states.cpp) | `NoteSmRequest` |
| `ForceSMState` (firecomponent_smstate.cpp) | `NoteSmRequest` |
| `DestroyComponent::RunStateMachine` (keystone_a_removalcalcpath.cpp) | `NoteSmRequest` |
| `ResourceProduceComponent::RequestProduce` (work_leaf_hunt.cpp) | `NoteSmRequest` |
| the start town's two pending stamps (starttown.cpp) | `NoteSmRequest` |
| the finish-builds harness (finish_builds_harness.cpp) | `NoteSmRequest` |
| `StateMachine::Tick` (statemachine_tick.cpp), `SM_RunPhase` (keystone_a_removalcalcpath.cpp) | none: they write inside the phase a pending state opened |
| ctor, `Startup`, `Persist`, `RelinkAndResume` | none: the entity is not in the update tree yet |

`NoteSmRequest` finds the entity through the current node's owner component and sets the bit
(`EntityList_TickListWake`). It does not stale the entry: nothing the entry mirrors has changed. Everything
else that could matter (a component flag, the entity's word, a removal) goes through
`EntityList_TickListInvalidate`, which sets the bit too. A rebuilt snapshot has every entity awake.

### 2.3 Identity

- A skipped visit writes nothing in retail's terms: that is SMMEMO's claim, tested at the same word. The only
  omitted store is the `SmMemo::g_skipped` counter, which the profiler reads.
- Order: the set bits are taken ascending, the snapshot's order. The next one is read from the live words after
  each visit, so an entity woken by a tick and later in the order is visited in the same pass, and one already
  passed in the next pass, as retail's walk does. The prefetch look-ahead (`AwakeCursor`) never decides a visit.
- `fix.stable_order` on: the id-ordered walk scans every entity and parks none. The bits stay in step, so the
  row can be switched at any time.

### 2.4 The shadow, and what the counters now say

`BANISHED_STRESS_COMPPROF=4` scans every entity. A parked one whose machine would not skip at that moment is
reported under `TickList` with detail -4 (a missed writer). The skip itself runs the full tick under
`SmTickNoop`, as before. Expected 0 for both.

At `BANISHED_STRESS_COMPPROF=1..3` the walk parks, as it ships: `nodes/frame` in the EntityList line counts the
visits made, and the `/sm` row and the `StateMachineComponent` `/tree` row lose the parked ticks. Compare
`treeWalk` ms/frame, not those rows, across builds.

## 3. Unit tests

- `tick_list_test.cpp`: every WALKCACHE script also runs through `PtrEntry`, plain and under the shadow, against
  retail's loop. New: build states; marks of other entities, and a mark with an un-mark inside one tick; the
  shadow reports an array change, a mark or a replaced slot that forgot to stale the entry. The bitset's next-bit
  search; the cursor against a linear scan with wakes and parks in both directions mid-walk.
- `sm_memo_test.cpp`: `sm_memo_two_worlds_bit_identical` also runs with parking, on the real
  `StateMachine::Tick`: the same full ticks and handler calls as without, and identical machines and logs. A
  pending stamp that forgets its hook diverges (`sm_memo_broken_variants_diverge`).
- Not covered by a unit test: `WalkUpdateTreeSnapshot` itself and the real hooks. The shadow covers those.

## 4. Doubts

- The gain is unknown. Both parts remove loads the staged prefetch already hides, so the saving may be
  mostly instructions and memory traffic. `IBS_20261229_CENSUS.md` bounds what is left here.
- Stage i+5's rule for one-candidate entries (section 1.1) is untested against always and never.
- An entity with exactly four candidates was cached by WALKCACHE and is wide now.
- A future writer of `pendingState` must call `NoteSmRequest`; without it the transition waits until something
  else wakes the entity (a bucket `Update` still runs it). Only the shadow would say so.
