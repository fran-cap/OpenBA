# CACHE_SCHED -- cache locality in the work scheduler, the entity buckets, the town count and PostUpdate

Faithful perf work: the same results by proof, unconditional, no toggle. Four candidates of the cache survey, all
implemented. **No game run was done** (built in a container with no game data): the gate, the resave check, the
COMPPROF=4 shadows and the stress A/B are open. All numbers are from models of the loops at assumed sizes, not
from the game.

## 1. The idle work search keeps its job lists

**The cost.** `Helper_7830` (0x1400f7830) searches a profession bucket for each idle citizen. WORKCAND replaced
retail's transient tree by a sorted array, but still built it per search: one scattered 0x30-byte id node and one
scattered Work per posted job, although most jobs were already rejected in the same step.

**The replacement.** `WorkCandidates::BucketIndex` (`src/game/Component/WorkBucketIndex.h`, pure) keeps each
bucket's jobs sorted by (`Work::_queueOrder`, `Work::_workId`), 32 bytes per job. `src/game/Component/work_buckets.h` is
the game's instance, `Helper_sub_79b0_Kept` (`citizenai_housing_idle.cpp`) its reader. A fresh post takes the
next queue order, so it is an append; a finished job's entry is blanked and swept out later. An entry also mirrors
the job's reject stamp, so a job already rejected in this step is skipped without touching the Work.

**Why the results are the same.** The visiting order is a strict order over the set of jobs (WORKCAND.md section 3).
The stamp is trusted in one direction: it is only ever set to `stepCount`, so "rejected in this step" stays
true for the step, and anything else reads the job's own stamp. A visit runs game code that can change the
buckets or search again; retail walks a snapshot, so a walk holds its list by reference count and a change goes
into a copy, and after a change every stamp is read from the job. When the first pass (the workplace's jobs)
changed a bucket, the second pass is built from the live tree as before (`BuildFlat`), from the leftmost node
found before the first pass, as retail does.

If a job is filed under a profession its `GetTarget` no longer answers, retail frees the Work and leaves its node in the
old bucket. That memory can become another job, whose key and entity the old bucket's searches then read. So a bucket
with such a node is marked (`NoteStranded`) and its list is built for every search, as before this change, until the next
load or teardown.

**Writers to respect** (each calls `WorkBuckets`):

| writer | call |
|---|---|
| `WorkScheduler::Insert`, `Rekey` (`citizenai_work_scheduler.cpp`) | `NoteInsert`, `NoteRemove`; `InvalidateAll` if a filed job is posted again |
| `WorkScheduler::TaskCleanup` (`action_base_complete.cpp`) | `NoteRemove` before the erase; `NoteStranded` on a miss |
| `WorkScheduler::PrioritizeWork` (`keystone_a_removalcalcpath.cpp`) | `InvalidateAll` (it moves `_queueOrder` of a filed job) |
| `WorkScheduler::Serialize`, loading (`goals_serialize.cpp`) | `DropAll`; `NoteStranded` for a dead job it deletes |
| `WorkScheduler::Teardown` (`gameupdateloop_teardown.cpp`) | `DropAll` |

A new writer of a bucket's id tree, or of `_workId` / `_queueOrder` / `_entity` of a filed Work, must call it too. A new
writer of `_lastRejectStep` may only store `stepCount`. A bucket whose `count` differs from the list's is built again,
which catches a forgotten insert or remove but not a moved key.

**Checks.** `tests/unit/work_bucket_index_test.cpp`: 400 random histories of 300 events and all 59,049 histories of
5 events against retail's search on a second copy of the scheduler, with visits that change buckets and search again.
Mutations of the copy-on-change, the stamp mirror and three of the hooks each fail it. COMPPROF=4: `WorkCandidates`
(retail's tree against the kept list, per pass) and `WorkBucketStamp`, both expected 0.

**Model** (Cachegrind, 4 MB LL, per step, the other work of the step taken off):

| jobs / searches / jobs replaced per step | instructions before -> after | last-level data misses before -> after |
|---|---|---|
| 1000 / 10 / 5 | 552 k -> 98 k | 3,220 -> 1,520 |
| 1000 / 1 / 20 | 57 k -> 22 k | 2,820 -> 1,520 |
| 100 / 10 / 5 | 55 k -> 12 k | 320 -> 160 |

With a 32 MB LL neither side misses. The jobs per bucket and the searches per step of a real town are not measured.
The model's visits only reject; it does not contain `Execute`, which will be the larger part.

## 2. The bucket round robin prefetches

**The cost.** `EntityList::Update` ticks up to 80 entities a step from five buckets. Each entity was last visited a lap
ago, and the visit follows entity, component array and component one miss at a time.

**The replacement.** `EntityListBucket::RoundRobinAhead` (`entitylist_bucket.h`) makes `RoundRobin`'s visits and names each
coming entry three, two and one visits early; `BucketPrefetchStage` (`entitylist.cpp`) prefetches the entity, its
component pointers, then the heads of its components.

**Why the results are the same.** A prefetch changes nothing, and no state is copied, so there is no writer to
hook. The look-ahead reads through the live bucket array; removals wait for the next `Update`, so a listed entity is
alive during the pass. **Rule for an editor:** an entity must not be freed inside the bucket pass.

**Checks.** `tests/unit/entitylist_ahead_test.cpp`: the visits and cursors of every count to 9, cursor and quota, with
appends, and that the look-ahead names only entries the pass visits. The prefetches are in the perf object
(`objdump`).

**Model** (wall clock on a shared Xeon; Cachegrind does not model prefetches): with ticks of about half a
microsecond the pass takes 25-50% less time, more the colder the cache; with empty ticks it is neutral within the noise
(three of nine pairs slower). PREFETCHCOV dropped arms that measured worse in the game, so this one needs the
same A/B on `buckets` in the `[COMPPROF]` report, and goes if it is neutral on a small-L3 machine.

## 3. CountResources asks each template once per count

**The cost.** `CitizenBehavior::CountResources` (0x140089ed0) runs every step. Per item row it walked the template's
sub-descriptions to its RawMaterialDescription and tested 21 flags; per storage it asked each component's type.

**The replacement.** `ResourceTally` (`src/game/Entity/resource_tally.h`, pure): a template's entry, weight and summary are kept
for the length of one count. The storage's component slot is remembered per list place and used only while that
place holds the same entity and the slot holds a StorageComponent (an entity has one).

**Why the results are the same.** The outputs are integer sums, the body has no other effect, and nothing can change
a template during the count. No writer has to be hooked. Retail's loops stay as `CountStoragesRetail`.

**Not done: running totals** kept up to date by the stock writers. They would add hooks to about a dozen writers (one
edits items directly, in the trade dock) for a phase that measured 1.7 us per step in total (HITCH_PAIRSPREAD.md).
`Ext::ItemLimits::CountTown` still walks the same lists its own way when a limit is set.

**Checks.** `tests/unit/resource_tally_test.cpp`: every combination of the flag bits 5..25 and random words around them against
retail's ladder, 500 random towns with templates changing between counts. COMPPROF=4: `CountResources`, expected 0.

**Model** (60 storages of 20 rows, 40 materials, per count): 136 k -> 44 k instructions, 1,290 -> 940 last-level data
misses at 4 MB, about half the time.

## 4. PostUpdate walks a flat copy of its tree

**The cost.** `EntityList::PostUpdate` (0x1400c43d0) chased the post-update tree once per frame, for every plant whose drawn size
is still easing. No phase timer showed it.

**The replacement.** The tree is unchanged. `s_postList` (`entitylist.cpp`) is its in-order sequence. The members change in one
pass a frame (`PostUpdateStaging`), so that pass is sorted and merged in (`src/game/Entity/sorted_members.h`, pure) instead of
rebuilding the array from the tree, which would cost the walk it saves. The walk prefetches four visits ahead, down
to the lines `GrowthComponent::PostUpdate` reads. The tree's own inserts and removes stay, with their allocations.

**Why the results are the same.** The array is the tree's order, by address. No visit changes the tree: a flag change goes
to the staging array and removals wait for the next `Update`.

**Writers to respect.** Every change of `postUpdateTree`: `PostUpdateStaging`, `RemoveEntity`, and the constructor, which marks
the copy stale. Who appends to `stagingPostUpdate` does not matter. An array whose size is not the tree's count is taken
from the tree again.

**Checks.** `tests/unit/sorted_members_test.cpp`: every pass of up to 4 steps over 4 items from all 16 start sets, and 2,000
random passes, against `std::set`. COMPPROF=4: `PostUpdateList`, expected 0.

**Model** (wall clock, 500 to 10,000 members, 100 to 1,000 changes a frame): 155-315 ns per member before, 87-184 ns after,
the merge included and the tree's inserts and removes left out of both. It costs instructions: under Cachegrind with 1,000
members and 100 changes the frame goes from about 73 k to 204 k instructions (97 k of that the look-ahead, 34 k the merge), for about 840
fewer last-level misses. If the member count is small or the lines are warm, it can lose; the count decides.

**To read in a stress run:** the new `[COMPPROF] EntityList_PostUpdate` line gives the staging time, the walk time and the member
count. If the staging pass is the larger part, the next step is the tree itself, not the walk.

## 5. For the coordinator

- Shadows: `BANISHED_STRESS_COMPPROF=4 tools/build.sh stress`; `WorkCandidates`, `WorkBucketStamp`, `CountResources` and
  `PostUpdateList` must show checks above 0 and 0 mismatches. Use the priority tool, load a save and return to the menu
  once with the shadow on: those are the paths that drop the lists.
- Shadow run (stress town, 6,000 frames, faithful and the default rows): `WorkCandidates` 26,816 checks,
  `WorkBucketStamp` 798,542, `CountResources` 60,000, `PostUpdateList` 5,915, 0 mismatches each. The priority tool,
  a load and a return to the menu were not part of that run. The game's `WorkBuckets::NoteStranded` (the search
  over every bucket) and its call sites have no unit test: the unit test calls the index's own `NoteStranded`.
- The gate, the resave check, then an interleaved A/B on a machine with 8 to 32 MB of L3.
- Each candidate is its own commit (section 3 has a follow-up for its hash) and can be dropped alone.
