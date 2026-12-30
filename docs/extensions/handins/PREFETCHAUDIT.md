# PREFETCHAUDIT -- which stages of the walk's staged prefetch pay, one at a time

The staged prefetch of the update walk (`WalkPrefetchStaged`, `src/game/Entity/entitylist.cpp`; PREFETCH.md,
PREFETCHCOV.md, `docs/android/P13_WALK.md` section 5.3) audited stage by stage on x86-64. Base `a5c339de3`,
Ryzen 7 9800X3D (1 MB L2, 96 MB L3), perf build, `--mode repeatable`, 800 citizens, seed 31337.

**Result.** The pipeline as a whole is worth 11% of update at 10x and 18% at 50x. Two of its parts are dropped on
x86-64 (the component slot stage, the model array lines) and one is added there (the MoveTo lines, ARM only until now).
Together: walk -1.4%, update -1.2% by the paired measurement. ARM keeps every stage.

## 1. Method

- Every arm is the walk compiled with that arm's constants, all in one exe (a throwaway build, not in the tree), so the
  rest of the program is byte-identical.
- The arm changes every step frame, in a random order. A second letter in the exe shifts that order, so over 8 runs
  each frame of the town is walked by up to 8 different arms.
- `--mode repeatable` makes frame N the same work in every run (one `sim_hash` sequence over all runs of a set). The
  fit is log(cycles) = frame + run + arm, with outliers down-weighted. It removes the 20% spread between frames and
  leaves a standard error of about 0.1% (bootstrap over frames).
- Cycles are `rdtsc` around the walk (`walk`) and around `EntityList::Update` (`update`). The harness's `update_ms` also
  holds the rest of the sim; `EntityList::Update` is about 87% of it at 10x.
- **The layout floor.** Arms B and C are copies of the base at other addresses. They read up to 0.1% from it at 10x and
  0.6% at 50x. A single arm below that is not evidence by itself.

## 2. One part at a time

Percent of the walk's cycles against the base; positive = slower without it. 8 runs a set, 5,316 frames (10x) and 2,384
(50x). 5 of the 8 runs at 10x and 6 of the 8 at 50x were CLEAN, the others BUSY; the CLEAN ones alone give the same
table within 0.4 points. RTSS up (140 fps cap).

| arm | walk 10x | walk 50x | update 10x | update 50x |
|---|---|---|---|---|
| no walk prefetch at all | +13.7 | +23.5 | +10.7 | +17.7 |
| the old three-stage prefetch (`kWalkPrefetch = 1`) | +15.9 | +24.5 | +12.4 | +18.7 |
| - entity header (i+5) | +1.3 | +2.1 | +1.0 | +1.6 |
| **- component slots (i+4)** | **-0.6** | **-0.5** | -0.5 | -0.3 |
| - header and slots | +2.6 | +5.0 | +2.1 | +3.9 |
| - component objects (i+3) | -0.2 | +0.5 | -0.2 | +0.3 |
| - component objects' second and third line (i+3) | +0.5 | +0.9 | +0.3 | +0.7 |
| - character's action slot (i+2) | +0.5 | +0.6 | +0.4 | +0.5 |
| - model lines (i+2) | +0.4 | +0.3 | +0.3 | +0.1 |
| - character's action (i+1) | +3.8 | +4.7 | +3.1 | +3.7 |
| - action slot and action | +10.0 | +12.8 | +8.0 | +9.9 |
| **- model arrays (i+1)** | **-0.1** | **-0.2** | 0.0 | -0.2 |
| - particle lines (i+2, i+1) | +2.1 | +3.3 | +1.7 | +2.7 |
| - all of i+2 and i+1 | +6.6 | +9.2 | +5.1 | +6.9 |
| **+ MoveTo lines (i+1)** | **-0.4** | **-0.7** | -0.3 | -0.6 |
| stride 2 | +0.3 | +1.1 | +0.2 | +0.8 |
| - bucket round robin's prefetch | +0.8 | -0.4 | +0.7 | -0.3 |
| - `PostUpdate`'s prefetch (outside `update`) | +0.1 | +0.7 | 0.0 | +0.6 |

`PostUpdate`'s own loop: 11.6 us a frame with its prefetch, 13.4 without, at 10x (45.5 and 52.8 at 50x).

The old three-stage prefetch is worse than none here. The parts are not additive: the action slot alone costs 0.5%,
the action alone 3.8%, both 10%, probably because either stage
then makes the load the other one hides.

## 3. Combinations

Same protocol, a second exe. Third pair of columns: 4 runs at 10x while two threads of another process copied 512 MB
arrays (73 GB/s together), so the game keeps little of the L3. The base walk is then 26% slower. It stands in for a
part with a smaller L3; it also raises memory latency, so it is not a model of one. 3 of the 8 runs at 10x and 5 of the
8 at 50x were CLEAN (those alone: -1.3 and -1.5 on the walk for the shipped set); the flooded runs are loaded on purpose.

| arm | walk 10x | walk 50x | walk, L3 flooded | update 10x | update 50x | update, L3 flooded |
|---|---|---|---|---|---|---|
| base copy (null arm C) | +0.1 | +0.6 | -0.1 | 0.0 | +0.5 | -0.1 |
| - slots | -0.2 | -0.7 | -0.7 | -0.1 | -0.5 | -0.5 |
| + MoveTo | -0.5 | -0.7 | -0.7 | -0.4 | -0.6 | -0.5 |
| - slots, + MoveTo | -1.2 | -1.1 | -1.3 | -1.0 | -0.8 | -1.0 |
| **- slots, - model arrays, + MoveTo (shipped)** | **-1.4** | **-1.5** | **-1.1** | **-1.2** | **-1.3** | **-1.0** |
| - slots, + MoveTo, header at i+4 | -1.3 | -1.1 | -1.2 | -1.0 | -0.8 | -1.0 |
| - slots, + MoveTo without +0x43 | -1.2 | -1.4 | -1.2 | -0.9 | -1.0 | -0.9 |
| - slots, + MoveTo without +0x474 | -0.7 | -0.6 | -0.8 | -0.5 | -0.4 | -0.7 |
| - slots, - action slot, + MoveTo | -0.8 | -0.3 | -0.9 | -0.6 | -0.3 | -0.6 |
| - slots, + MoveTo, - model's last line | -0.9 | -0.9 | -0.5 | -0.7 | -0.6 | -0.5 |
| - slots, + MoveTo, - all model lines | -1.2 | -0.3 | -0.3 | -1.0 | -0.4 | -0.4 |
| - slots, + MoveTo, - bucket prefetch | -1.1 | -1.2 | -1.0 | -0.7 | -0.9 | +0.8 |

- The shipped set is first or level with the first in all three towns.
- The model arrays are the weakest part of the claim: dropping them on top of
  "- slots, + MoveTo" gives -0.2 (10x), -0.4 (50x) and +0.2 (flooded) on the walk, all inside the layout floor. They are dropped because they buy no
  time and cost instructions.
- The bucket round robin's prefetch stays: without it `update` is 1.8 points slower when the L3 is flooded.

## 4. The shipped exe against main

Two perf exes, interleaved A B B A, every run in this table CLEAN, RTSS up, `sim_hash` equal in every row of every run.
The harness's `update_ms` (rows from 1200 at 10x, from 600 at 50x):

| | main | this change | |
|---|---|---|---|
| 10x, 5 and 6 runs | 1.3309 (1.3233-1.3410) | 1.3202 (1.3102-1.3324) | **-0.80%** |
| 50x, 4 and 4 runs | 4.7138 (4.6650-4.7614) | 4.6816 (4.6124-4.7288) | **-0.68%** |
| draw ms, 10x | 1.0746 (1.0710-1.0771) | 1.0699 (1.0658-1.0729) | -0.44% |

The ranges overlap, so this pair on its own is weak; its sign and size agree with section 3. That is about 0.011 ms a
step frame at 10x and 0.032 ms at 50x. Capped fps does not move.

IBS, 30 s in each of two runs a side at 10x: tagged ops in the walk function 103,845 / 103,233 -> 87,752 / 87,770
(**-15%**), on the main thread 1,143,255 / 1,145,769 -> 1,127,739 / 1,127,614 (-1.5%). The PMU cycles of the walk
function alone (931 / 815 -> 862 / 847 M in 20 s) are too noisy to use.

Checks: `BANISHED_STRESS_COMPPROF=4`, 3,000 frames, main against this change: every sim shadow has the same checks and
mismatches (TickList 43,147,816 / 0; the known AnimBatchSim 25,103 and WalkBatchGrid 85,809 on both sides). Only the
draw side's counts differ, with the frame count. Unit tests, acceptance, the debug gate (new game, 78 s, no crash) and the
resave gate (golden md5 `4986645d9649c3e4a6bc9d8aed9f5b03`) pass.

## 5. Not measured

- **ARM.** The slots and the model arrays keep their stages under `__aarch64__`: a phone core hides less of a load, and
  the phone gained twice what the desktop did from the last round of prefetches. Dropping each is one pair of runs there.
- **The release build.** It is `-O3` with a PGO profile; the walk's code changed, so its records no longer match until
  `perf/pgo/train.sh --build` runs again.
- An x86-64 part with 16 to 32 MB of L3. The flooded runs above are the only stand-in.
