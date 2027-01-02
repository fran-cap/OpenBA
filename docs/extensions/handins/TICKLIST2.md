# TICKLIST2 -- the update walk reads its entry, not the entity

Faithful perf work on top of WALKCACHE (`WALKCACHE.md`) and SMMEMO (`SMMEMO.md`): no toggle, no registry
entry, no settings line, no flag. Nothing here was measured; no game, shadow or A/B run backs it yet.

Kill switches (`src/game/Entity/entitylist.cpp`, next to `kTreeSnapshot`): `kTickEntryPointers` (section 1).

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
