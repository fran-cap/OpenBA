# CACHE_CITIZENS -- the town scans ask a byte per citizen

Faithful perf work: the same answers by proof, unconditional, no toggle.
**No game run was done.** Checks are the builds, the unit tests and Cachegrind on a model; the shadows below
have never been read in a real town.

## The cost

Five walks over the town's citizen list (`CitizenBehavior::citizens`, 0x290 bytes per citizen, scattered on the
heap) and one over its residence list each answer a small question:

| walk | asks | when |
|---|---|---|
| `CitizenComponent::FindHome` (0x140110e70), prescan | is another adult homeless, or in a home of several households while mine has one | idle update of an adult who has a home and still has `_parent`, or shares one |
| the same, residence scan | which residence has a free household slot | idle update of an adult without a home, or past the prescan |
| `FindSpouse` (0x14010fe40) | the first single of the other gender past the marriage age, near my age | idle update of a housed single past the marriage age, until it marries |
| `GiveBirth` (0x140111b90) | two counts of the unmarried up to `marriageRange` years old | one per birth |
| `CitizenComp_AnyCitizenSick` (0x1400893c0) | is anyone sick | when a disease roll fires, and at each infection |

The first is the one worth having: in a town with waiting households its cost grows with the square of the
population (`perf/README.md`). The last two are rare and ride on the same bytes.

## The replacement

| piece | what |
|---|---|
| `src/game/Game/town_roster_core.h` | `FlagList`: one byte of flags per entry of a retail list, in list order, a count per flag, `Next(from, mask)` eight entries at a time. Pure, unit-tested |
| `src/game/Game/town_roster.{h,cpp}` | the two lists (citizens, residences), the flags read from the live records, the hooks |
| `FindHome` | the prescan is two counts; the residence loop visits the residences with a free slot |
| `FindSpouse`, `GiveBirth` | visit the unmarried past the marriage age, or all the unmarried; retail's own test runs on the live record |

The retail structures are untouched. The bytes are made from the live lists on the first question after
`Invalidate()`, or when the list is another one or has another length than the bytes; until then every hook is a
no-op. So world build and load are not hooked field by field.

**Why the answers are the same.**

- *Prescan.* It is an existence test, so the order cannot be seen. The asker has a home, so it is never among the
  homeless. The other homes matter only when its own has one slot, and then it is not among the shared. So
  "someone other than me" needs no test. An adult whose home has no `ResidenceComponent` (retail faults on it) sends
  the question to the walk, which stops or faults where it did.
- *Residence scan.* For a residence without a free slot, or with two slots when only single homes are wanted, retail
  walks two component lists and changes nothing; `Map::FillZones` and the reachability test are inside the free-slot
  branch. The others are visited in list order with retail's body unchanged. A residence with no component is visited.
- *FindSpouse.* Retail returns the first entry that passes a pure test. The flags leave out only entries that fail
  it: the married, and those not older than the marriage age. If two citizen descriptions disagree on that age, the
  asker whose age the flags are not kept for visits all the unmarried.
- *GiveBirth.* The counts are equal, so its one random draw is the same draw.

## What a future editor must respect

| store | hook | sites today |
|---|---|---|
| `CitizenComponent::home` | `NoteCitizen` after it | `SetHome` (citizen_assignworkplace.cpp, also reached for each child), force-work harness (citizenaicomponent.cpp) |
| `::school` | same | `TryEnrolInSchool`, `LeaveSchool` (attendancecomponent.cpp, through a reference) |
| `::spouse` | same, for both citizens | the marriage in `Update`, `OnRemove`, immigration couples, founding couples (starttown.cpp) |
| `::disease` | same | `Infect`, `RecoverOrDie` |
| `::age` | `NoteAge` in `Update`, `NoteCitizen` elsewhere | `Update`, `Initialize`, death_harness.cpp |
| `::description`, and `CitizenDescription::adultAge` in play | `NoteCitizen` / `Invalidate` | none: `Startup` runs before the citizen is in the list |
| the citizen list | `CitizenAdded` after an append, `CitizenLeaving` before `Remove` | `OnAdded`, `OnRemove` |
| the residence list | `ResidenceAdded`, `ResidenceLeaving` | `EnterBuilt`, `EvictAndUnregister` |
| the residence list's order, its length kept | `ResidencesReordered` | the employ cascade's house shuffle (`Shuffle896a0`, 0x1400896a0, citizen_employ_cascade.cpp) |
| a `Family`'s `_size` | `NoteResidence` | `AddResident`, `RemoveResident` |
| `residentSlots._size` | `Invalidate` (it is also part of the residents' flags) | `SetFamilyCount` |
| the load of either list | `Invalidate` | `CitizenBehavior::Serialize` |

`Array::Remove` takes out every equal entry, so `CitizenLeaving` does too, and a note covers every copy. The
citizen and residence serializers write the same fields with no hook: the load of the lists invalidates, and nothing
asks before the load is done.

## Checks

- Unit (`tests/unit/town_roster_test.cpp`), against transcriptions of retail's walks: the prescan on every town of up
  to three other citizens in six states, at every place of the asker; the singles on every town of up to four citizens
  in eight states; all five on 60 random towns through 600 random events each. The test sends its own notes, so it
  proves the flags and the questions, not that the game's writer list is complete.
- `BANISHED_STRESS_COMPPROF=4` proves the writer list; expect 0 mismatches: `HomePrescan` (retail's walk against the counts), `HomeScan` (each
  residence visited or not), `SpouseScan`, `BirthCount`, `AnySick`.
- Shadow run (stress town, 6,000 frames, faithful, with and without `--no-houses`): `HomePrescan` 1,053 checks,
  `HomeScan` 1,536, `SpouseScan` 42, `BirthCount` 158, 0 mismatches each; `AnySick` did not fire (nobody fell ill).
  The first run of it found the one writer the list above had missed: the employ cascade's house shuffle reorders
  `residences` with its length kept, and `HomeScan` showed 817 mismatches of 1,265 until `ResidencesReordered` was
  added. With it, a `--mode repeatable` stress run holds main's sim digest in every row.
- `town_roster.cpp` and the hooks are executed only by that run, not by the unit tests.

## Measured under Cachegrind only, on a model

2,000 citizens and 600 residences with the retail offsets, scattered on the heap; a settled town, so each walk
runs to its end; 4 MB of other data read between two calls. Per call, "before" being the tree at 053a0f5 (its prescan
already kept the last home). Misses are the function's own, the same with a last level of 1 and of 4 MB; with 32 MB
all of it fits and there are none.

| | instructions | last-level misses |
|---|---|---|
| prescan | 87,700 -> 90 | 11,550 -> 14 |
| residence scan, no free slot | 52,200 -> 500 | 7,140 -> 13 |
| FindSpouse, nobody found | 16,000 -> 1,570 | 3,250 -> 40 |
| GiveBirth's counts | 19,200 -> 21,800 | 3,050 -> 1,880 |
| anyone sick | 12,000 -> 40 | 2,250 -> 3 |

The price: a note is a search of the pointer list, 14,100 instructions and 254 misses in sequence, once per move, wedding,
coming of age, enrolment or illness. Making the bytes again is 166,000 instructions and about 13,900 misses, once after a load or
a new residence's slots. In a town where households keep failing to find a home the walks are far more frequent than either.

Cachegrind models no prefetching and gives no time. HITCH_POSTDRAIN.md puts all citizen updates of an early town at
about 6 us per step, so a default stress run may show nothing. Measure with `--no-houses` or an old save.
