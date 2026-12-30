# CACHE_S10 -- the CACHE_* change on a phone's caches

`CACHE_MEMO.md` left open what the change is worth on a CPU with a small L2 and L3. This is the
measurement on a Galaxy S10 (Snapdragon 855; the main and render threads on Cortex-A76 cores with
256 KB of L2 each, 2 MB of shared L3), base 36bcb2d8a against a5c339de3.

## Setup

- The perf flavour apk (-O2, no PGO, no LTO) of both sides: a release build has no profile for the
  functions the change touched. The figures are not comparable with release figures.
- The stress town, 800 citizens, speed 10, no frame cap, 4800 frames, `fix.stable_order=1` and
  `BANISHED_STRESS_PATH_INLINE=1`. Every row of every leg has the same `sim_hash` on both sides.
- Each leg starts at a battery temperature of 32.0 C or less, thermal status 0 at both ends.
- Figures are medians of the seven rows from frame 1200 on. Leg order A B B A.

## Result

| | base (A1, A2) | change (B1, B2) |
|---|---|---|
| fps | 69.1, 67.3 | 76.2, 76.8 |
| frame ms | 14.46, 14.86 | 13.12, 13.02 |
| update ms | 10.28, 10.40 | 9.12, 9.13 |
| draw ms | 12.18, 12.47 | 10.63, 10.59 |
| PostSim ms | 1.08, 1.14 | 0.33, 0.33 |
| GPU ms | 11.26, 11.24 | 11.41, 11.30 |

About +12% fps, -11.8% update ms **in the repeatable town**, which is not what ships: it adds
`fix.stable_order` and searches paths on the main thread. `draw ms` includes hand-off waits; the main half
of the draw did not change (2.27-2.30 ms).

What the shipped rows gain is not established. There is one leg a side, both under the profiler and in
different towns: 69.0 -> 70.6 fps (+2.3%), update 10.18 -> 9.68 ms (-4.9%).

The absolute figures hold for that session only. The same apk of the change ran the same repeatable town at
85-88 fps in later sessions on the same phone; the cause was not found. Compare legs of one A B B A only.

By part, from cycle samples (one profiled leg a side, millions of cycles a drawn frame):

| Part | base | change |
|---|---|---|
| Main thread | 31.2 | 27.5 |
| the draw gather's dirty set (`ExtClean`) | 1.70 | 0.15 |
| `EntityList::PostUpdate`'s flat list | 0.63 | 0.21 |
| Render thread | 10.6 | 9.8 |
| `XformMemo::Table::Find` | 1.64 | 1.29 |

The stress town has no roads and opens no panels, so the road mesh and the resource table are not measured.

## What is left

Nearly every L1 miss on the main thread also misses the L2 (11.8 and 11.6 per 1000 instructions).
Four places were patched together in a prototype (branch `perf/smallcache-s10-proto`, not for landing as
it is) and measured:

| Place | Prototype | base | prototype |
|---|---|---|---|
| `XformMemo::Table::Find`, the index slot | prefetch the slot 8 items ahead, ARM only | 1.29 | 0.15 |
| `WriteParticles`, stores into the mapped buffer | build 8 particles on the stack, copy forward | 1.38 | 0.30 |
| the overlap snapshot (`CopyRange`, `ReadMeshFacts`, `BuildLean`) | prefetch the live objects | 2.13 | 1.00 |
| `CachedVisible` behind the side table | test the planes, no second table | 1.11 | about 0.4 |

(Millions of cycles a drawn frame, one profiled leg a side. The first two are the render thread's. The
last row's prototype figure is the callers' and the plane test's growth. `memcpy` grew by 0.17 on the main
thread and `ExtDrawItemList` by 0.15 on the render thread, so the net is smaller than the rows' sum.)

Frame rate: **no gain is proven.** 76.2, 76.8, 76.0, 76.9 fps without and 77.9, 77.5 with the prototype
(+1.6% between the means), from legs that were not one interleaved A B B A, against a spread of 1.2% between
legs of one apk. Only the four together were timed, never one alone. The cycles saved mostly became waiting
for the other thread or the GPU.

At far zoom the render thread is not the limit either, so the first two rows can return no frame time there.
Measured on a5c339de3 at speed 1, no cap, one leg a row (cycles from a profiled leg):

| View | fps | frame ms | GPU ms | GPU busy at 585 MHz | `Find` + `WriteParticles`, Mcycles a frame |
|---|---|---|---|---|---|
| `town,130` | 88.8 | 11.25 | 11.08 | 96-99% | not profiled |
| `town,200` | 50.3 | 19.92 | 19.90 | 97-99% | 2.88 + 1.53 of the render thread's 14.2 |
| `town,130`, render scale 25, `VideoShadowScalar=3` | 104.3 | 9.58 | 9.44 | 93-98% | 1.45 + 1.11 of 9.4 |

A third prototype leg ran at 80.6 fps, but `ext.render_pipe`'s overlap governor had switched its
snapshots off for most of it. It is not a prototype result. One leg of the unpatched change with the
governor forced off gave 76.8 fps, level with the governor on, and a p95 frame of 19.6 ms against
23.4-23.8. One leg does not settle it.

## Checks

- `sim_hash` equal in every row of every repeatable leg, prototype included.
- COMPPROF=4 on the phone, change and prototype: `XformMemo`, `PerfXVerdict`, `PerfXSim`, `DrawBatchWide`
  0 mismatches. `AnimBatchSim` and `WalkBatchGrid` are nonzero with equal counts on both, as documented
  (`PERFXEXT.md`, `WALKBATCH.md`).
- **Open:** `FrustumCull` is nonzero on both (55,825 of 99.6M checks without the prototype), where
  `FRUSTUMCULL.md` expects 0. The logged pairs differ in one bit of a partial mask. It predates the
  prototype; whether it predates a5c339de3 was not checked, and the cause was not looked for.
- `RenderPipeSnapshotLean` did not run: no snapshot is taken in a COMPPROF=4 run on this phone. The
  snapshot prototype adds prefetch hints only.
- **Desktop: not measured.** An earlier version of this file gave desktop figures for the prototype. They are
  void: `stress_run.sh --no-build` does not deploy, and all four legs ran one leftover exe (md5 `a83370ea`,
  neither the base's `dac2ea36` nor the prototype's `15d8999b`).
