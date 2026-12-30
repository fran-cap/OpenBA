# CLOUD_LINUX -- the unit suite, huge pages and PR #384's kernels on a cloud server core

Measured 2026-12-29 on a Linux cloud VM. **The game was not run: there is no game data on the machine.** So there is no
sim update time here, and none of the numbers is a share of one. Harnesses: `tests/bench/` (README there). Nothing in
the engine or the game is changed.

In short:

- Both branches build and pass on Linux: 2,732 tests on origin/main, 2,733 on `perf/placement-thp-posix`, 0 failures.
- The branch's heap gets huge pages for all of it, on a real kernel. A tick-like walk is 3% faster with them when the
  processor can overlap the loads and 9% faster when each load waits for the last. The blocks handed out are identical.
- Of the 30 rows of kernels, 28 are faster at the small town with L2 cold, 16 of them more than twice. `Map::HasIdentityInRect`
  is about 10% slower at both sizes; the other slow row, `resource_tally`, has a reference that is too fast.

## Environment

| | |
|---|---|
| kernel | Linux 6.18.44, x86_64, a Firecracker microVM under KVM: a real kernel, not gVisor |
| CPU | "Intel(R) Xeon(R) Processor @ 2.30GHz", family 6, model 167, AVX-512 and AMX; 4 vCPUs, one thread each |
| caches as reported | L1d 48 KB and L2 2 MB per core, L3 504 MB (the host's, shared) |
| memory | 16 GB, no swap |
| transparent huge pages | `enabled`: `madvise`; `defrag`: `madvise` |
| counters | no PMU in the VM (the kernel log says "no PMU driver, software events only"), so no dTLB misses |
| compiler | GCC 13.3.0 of Ubuntu 24.04, as on CI's `ubuntu-24.04` runner; the packages of `.github/actions/setup-linux` |

What this core has of the shared L3 (`latency_probe`: dependent loads over a random ring in huge pages):

| data | ns per load, median of 7 | lowest | highest |
|---|---|---|---|
| 32 KB | 1.4 | 1.3 | 1.5 |
| 64 KB | 4.7 | 4.3 | 4.8 |
| 128 KB | 8.6 | 4.5 | 11.3 |
| 256 KB | 5.3 | 4.8 | 21.6 |
| 512 KB | 5.1 | 4.6 | 6.5 |
| 1024 KB | 5.3 | 4.9 | 9.0 |
| 2048 KB | 11.9 | 11.0 | 12.5 |
| 4096 KB | 32.8 | 32.3 | 33.0 |
| 8192 KB | 34.1 | 33.7 | 34.5 |
| 16384 KB | 192.5 | 182.5 | 213.3 |
| 32768 KB | 207.6 | 200.8 | 215.2 |
| 65536 KB | 211.4 | 203.9 | 213.4 |
| 131072 KB | 200.8 | 197.8 | 209.7 |
| 262144 KB | 188.2 | 182.6 | 195.0 |
| 524288 KB | 188.4 | 182.8 | 195.3 |

L2 ends at 2 MB. The step to memory is between 8 and 16 MB, so **the usable last level cache is about 8 to 16 MB, not
504**. That is between the phone (2 MB) and the desktop (96 MB). A miss costs about 200 ns.

## 1. The unit suite

`tools/build.sh unit debug --shards 4`, submodules by `git submodule update --init --recursive`.

| branch | commit | tests | failures | skipped |
|---|---|---|---|---|
| origin/main | a5c339de3 | 2,732 | 0 | 17 |
| perf/placement-thp-posix | 093043163 | 2,733 | 0 | 17 |

The one more is `posix_allocator_seam_zeroes_a_large_range_on_recommit`; it ran on this kernel with huge pages on. The
skips are the same on both: 11 want game data or installed mods, 3 the kit's output, 2 are Windows-only and 1 wants a font
that is not installed. The optimised build and the sanitizer builds were not run.

## 2. Huge pages under the engine heap

**Method.** `heap_probe` links the real `allocator.cpp` with one POSIX platform file: origin/main's, or the branch's.

| | the game (local study) | the probe |
|---|---|---|
| range | one of 512 MB | one of 512 MB |
| live | about 126 MB | 130 MB |
| blocks | 13,000 to 27,000 | 26,222 |
| components | 48 to 1,216 bytes | the same, 3 to 6 per entity |
| entity to component, median | 936 bytes | 960 bytes |
| character to its action object, median | 32 MB | 35 MB |

3,600 entities are visited in address order, 150 passes. A visit reads the entity, one to four lines of each component
and two of the action object, and writes one line of each. In the *scattered* layout the same blocks are allocated in
random order. A real tick is probably between these two walks:

- **waiting**: every load waits for the one before it, so no two misses overlap;
- **overlapping**: the processor overlaps what it can.

Every run is a new process pinned to one vCPU. The five arms are interleaved (A B C D E, E D C B A), 40 rounds. Ratios are
taken inside a round; the interval is a bootstrap of their median. An earlier session of 16 rounds gave 0.917 and 0.967
for the first row of each ratio table.

**Waiting walk**

| arm | ns per visit, median | quartiles over runs | AnonHugePages / Rss, MB | dTLB misses per visit |
|---|---|---|---|---|
| base, clustered | 266.9 | 260.6 - 271.8 | 0 - 0 / 130 | no counter |
| branch, clustered | 241.8 | 238.2 - 249.5 | 132 - 132 / 132 | no counter |
| branch + MADV_NOHUGEPAGE, clustered | 266.8 | 261.7 - 273.4 | 0 - 0 / 130 | no counter |
| base, scattered | 449.6 | 444.3 - 461.7 | 0 - 0 / 130 | no counter |
| branch, scattered | 395.6 | 384.6 - 402.1 | 132 - 132 / 132 | no counter |

| ratio | median | 95% interval | rounds below 1 |
|---|---|---|---|
| branch, clustered / base, clustered | 0.912 | 0.901 - 0.920 | 38 of 40 |
| branch + MADV_NOHUGEPAGE, clustered / base, clustered | 0.999 | 0.985 - 1.015 | 21 of 40 |
| branch, clustered / branch + MADV_NOHUGEPAGE, clustered | 0.910 | 0.900 - 0.921 | 39 of 40 |
| base, scattered / base, clustered | 1.699 | 1.680 - 1.713 | 0 of 40 |
| branch, scattered / base, scattered | 0.883 | 0.871 - 0.893 | 40 of 40 |
| branch, scattered / branch, clustered | 1.630 | 1.573 - 1.648 | 0 of 40 |

**Overlapping walk**

| arm | ns per visit, median | quartiles over runs | AnonHugePages / Rss, MB | dTLB misses per visit |
|---|---|---|---|---|
| base, clustered | 54.9 | 53.8 - 56.1 | 0 - 0 / 130 | no counter |
| branch, clustered | 53.8 | 52.5 - 54.5 | 132 - 132 / 132 | no counter |
| branch + MADV_NOHUGEPAGE, clustered | 54.7 | 53.8 - 56.1 | 0 - 0 / 130 | no counter |
| base, scattered | 49.4 | 48.6 - 50.9 | 0 - 0 / 130 | no counter |
| branch, scattered | 47.0 | 46.0 - 47.7 | 132 - 132 / 132 | no counter |

| ratio | median | 95% interval | rounds below 1 |
|---|---|---|---|
| branch, clustered / base, clustered | 0.973 | 0.969 - 0.977 | 35 of 40 |
| branch + MADV_NOHUGEPAGE, clustered / base, clustered | 1.002 | 0.995 - 1.007 | 18 of 40 |
| branch, clustered / branch + MADV_NOHUGEPAGE, clustered | 0.973 | 0.971 - 0.977 | 35 of 40 |
| base, scattered / base, clustered | 0.905 | 0.900 - 0.908 | 40 of 40 |
| branch, scattered / base, scattered | 0.943 | 0.940 - 0.955 | 40 of 40 |
| branch, scattered / branch, clustered | 0.877 | 0.873 - 0.880 | 40 of 40 |

- `AnonHugePages` covers all of the branch's heap in every run and is 0 for origin/main and for the control.
- The control (the branch's file with its range set to `MADV_NOHUGEPAGE`) is as fast as origin/main. So the gain is the
  huge pages', not the alignment's or the 2 MB commit steps'.
- The scattered heap costs 70% in the waiting walk. **In the overlapping walk it is 10% faster, not slower**, so that
  walk fails the negative control: it does not see placement the way the game does (+10.7% sim time locally). The cause was
  not looked for. The waiting walk is the better guide to the direction, but it is all memory and no arithmetic, so its 9%
  is not what the game would gain.
- A guest's huge page helps only the guest's half of a page walk if the host backs it with small pages. The host's
  setting cannot be seen from here.

**The allocator's results are identical.** Offset, size and contents of every block as handed out, in order, through
holes, reuse and a freed and recommitted tail, folded into one hash: `da191411c30243d9` in all 120 clustered runs,
`1e66ae77b49b70ba` in all 80 scattered ones, whatever the arm.

## 3. PR #384's kernels, old walk against new

**Method.** `kernel_bench` includes the unit tests and times the two implementations each of them compares, one call at a
time, old new new old. x1 is 900 citizens, 27,000 entities, 300 buildings and a 256 map; x4 four times that and a 512
map. The times are for objects shuffled in memory (dense arrays have one layout) and with L2 emptied before each call.
*Warm* repeats the call at once. *Cold L3* reads 64 MB before it, so it starts from memory.
All 285 rows, with the ordered layout, quartiles and a second run: `CLOUD_LINUX_20261229_rows.md`. The two
runs' ratios differ by 5% in the median and by less than 27% in nine rows of ten (of the 227 rows with a ratio above
0.05), so a single row is good to about a quarter, no better.

| kernel | x1: old ns | new ns | new / old | x4: old ns | new ns | new / old | x1 warm | x1 cold L3 | x4 cold L3 |
|---|---|---|---|---|---|---|---|---|---|
| assign_candidates: the picks | 7,846,682 | 668,005 | **0.085** | 76,336,725 | 746,183 | **0.010** | 0.059 | 0.085 | 0.009 |
| breed_scan: 300 pastures | 4,494 | 3,245 | **0.722** | - | - | - | 0.600 | 0.736 | - |
| building_scan: the ice's buildings | 326,764 | 10,356 | **0.032** | 1,308,870 | 15,688 | **0.012** | 0.026 | 0.031 | 0.011 |
| cell_rect: 200 fields asked, no match | 92,384 | 101,084 | **1.101** | 602,771 | 666,115 | **1.089** | 1.088 | 1.187 | 1.124 |
| cell_rect: 40 pastures stamped | 69,693 | 53,286 | **0.765** | 293,616 | 238,066 | **0.819** | 0.426 | 0.732 | 1.043 |
| draw_gather: a frame's Clean | 99,604 | 36,548 | **0.362** | 531,604 | 149,511 | **0.284** | 0.246 | 0.145 | 0.160 |
| entitylist_ahead: 80 visits, empty ticks | 12,336 | 10,865 | **0.890** | 11,934 | 10,636 | **0.892** | 0.974 | 0.893 | 0.848 |
| entitylist_ahead: 80 visits, ticks of arithmetic | 61,063 | 20,108 | **0.332** | 52,423 | 19,997 | **0.379** | 0.307 | 0.458 | 0.368 |
| habitat_memo: one update | 12,118 | 8,818 | **0.759** | 46,412 | 16,493 | **0.354** | 0.666 | 0.791 | 0.406 |
| home_rows: AssignCitizens' costs | 3,470,804 | 1,149,642 | **0.351** | 38,075,412 | 12,615,479 | **0.331** | 0.349 | 0.352 | 0.347 |
| inventory_sort: by name | 227,576 | 22,254 | **0.103** | 3,511,220 | 219,300 | **0.062** | 0.096 | 0.124 | 0.068 |
| key_order_cursor: a save's table | 2,011,386 | 297,402 | **0.151** | 9,243,881 | 1,067,842 | **0.117** | 0.079 | 0.281 | 0.146 |
| nearest: GRIDPOS against main, 200 queries | 147,242 | 83,989 | **0.552** | 140,084 | 74,554 | **0.530** | 0.567 | 0.406 | 0.426 |
| nearest: main against retail, 200 queries | 154,384 | 78,910 | **0.560** | 201,712 | 138,111 | **0.681** | 0.551 | 0.575 | 0.662 |
| reference_slots: every saved id | 203,774 | 9,084 | **0.047** | 1,782,418 | 78,294 | **0.044** | 0.012 | 0.095 | 0.079 |
| region_pair: 1,000 distances | 36,284 | 20,029 | **0.566** | 47,005 | 24,717 | **0.527** | 0.576 | 0.531 | 0.559 |
| residence_stock: every home | 8,027 | 6,230 | **0.777** | 114,771 | 68,523 | **0.595** | 0.973 | 0.970 | 0.699 |
| resource_tally: CountResources | 6,249 | 7,511 | **1.191** | 43,956 | 33,906 | **0.784** | 1.228 | 1.129 | 0.593 |
| road_cells: a rebuild's scan | 177,738 | 31,865 | **0.183** | 655,443 | 131,401 | **0.205** | 0.172 | 0.114 | 0.118 |
| sorted_members: a PostUpdate frame | 66,878 | 39,804 | **0.597** | 344,896 | 194,102 | **0.547** | 0.619 | 0.453 | 0.432 |
| town_roster: FindHome prescan | 4,862 | 112 | **0.023** | 20,018 | 125 | **0.006** | 0.002 | 0.026 | 0.009 |
| town_roster: FindSpouse, nobody | 2,865 | 704 | **0.245** | 11,228 | 2,370 | **0.211** | 0.426 | 0.265 | 0.148 |
| town_roster: anyone sick | 2,552 | 84 | **0.033** | 9,827 | 88 | **0.009** | 0.007 | 0.046 | 0.016 |
| town_roster: birth counts | 2,960 | 2,022 | **0.680** | 12,777 | 7,275 | **0.579** | 2.390 | 0.634 | 0.428 |
| town_roster: residence scan | 2,424 | 124 | **0.050** | 8,272 | 178 | **0.021** | 0.062 | 0.090 | 0.033 |
| tree_blocks: a slice of the leaves' scan | 37,948 | 29,516 | **0.773** | 179,306 | 127,516 | **0.709** | 0.708 | 0.973 | 0.765 |
| type_rows: FindNext after a change | 167,852 | 10,422 | **0.063** | 658,470 | 50,436 | **0.077** | 0.186 | 0.061 | 0.042 |
| type_rows: FindNext, a kept list | 259,293 | 1,541 | **0.006** | 1,135,397 | 5,458 | **0.005** | 0.011 | 0.009 | 0.007 |
| work_bucket_index: 10 searches | 30,733 | 7,351 | **0.239** | 87,642 | 17,588 | **0.196** | 0.161 | 0.279 | 0.247 |
| zone_fill: the whole map | 477,940 | 362,023 | **0.761** | 1,470,030 | 1,137,374 | **0.767** | 0.765 | 0.801 | 0.786 |

**What stands out**

- The scans that became counts, lists or blocks win at every size and cache state: the roster's prescan and sick test,
  `FindNext`, the ice's buildings, the picks, the saved ids. They win warm too, so it is less work, not only fewer misses.
- The gain does not need a small cache for most of them. It is larger from memory than warm for `draw_gather`,
  `sorted_members`, `road_cells` and the birth counts. The birth counts are 2.4 times **slower** warm and faster only when L2 is cold.
- **`cell_rect`, the question (C24), is 6 to 19% slower** along the rows than down the columns, in every state and both
  runs. The stamp (C23) is faster at x1; at x4 the runs disagree (0.80 and 0.61 warm, 1.04 and 0.66 from memory).
- **`resource_tally` is slower at x1** in all but one row. Its reference leaves out what the memo saves in the game, the walk through a
  template's sub-descriptions to its flags. So this row does not show that the change loses.
- The round robin's prefetches are worth about 10% when a tick does nothing else, and much more when it does arithmetic
  that keeps the processor from reaching the next entity. With 100 entities, warm, the second ratio is 1.01, so the
  gain is the misses.

**Which kernels carry the frame.** Per call, small town, L2 cold, shuffled. How often each runs is from the hand-ins;
the products are not measured.

| kernel | runs | saved per call |
|---|---|---|
| `draw_gather` Clean | every frame, not in the update time | 63 us |
| `sorted_members` | every frame | 27 us |
| `work_bucket_index` | every step with idle citizens; 10 searches of 250 jobs assumed | 23 us |
| `entitylist_ahead` | every step | 1.5 us with empty ticks, 41 us with arithmetic |
| `town_roster` prescan | an idle update of some adults | 4.8 us each |
| `building_scan` | every 60th frame, with ice | 316 us, 5 us a frame |
| `home_rows`, `assign_candidates` | once in 300 sim seconds | 2.3 ms, 7.2 ms |

Of the rows that run in every step or frame of the simulation, the largest savings on these models are the bucket round robin, the post-update pass and the work search.
The passes of `AssignCitizens`, the inventory, the saved ids and the road rebuild are hitches, not frame costs. Where this
core falls between -5.5% (desktop) and -11.8% (phone) **cannot be said without the game**; its cache is between theirs.

**The nearest-character query's position memo** (`perf/misscensus-charactergrid`, 4ce500e39) needs 0.46 to 0.62 of
origin/main's time warm or with L2 cold at x1, and 0.41 to 0.44 from memory; at x4 0.40 to 0.66 over all states. The branch's own header was compiled beside
origin/main's; both gave the same answers. The memo's upkeep (`CharacterGrid::Place`, `NoteUnplaced`, `RefreshPositions`) is
in files that need the game and is not in these numbers.

**How far the models carry.** The objects are the tests' stand-ins, spaced at about the game's strides. Some reference
sides leave out pointer walks of the retail body, so the old side is too fast: `resource_tally`, `tree_blocks`,
`breed_scan`, `zone_fill`. In `home_rows` both sides look pairs up in a `std::map` where the game has a hash.
`breed_scan` has the test's fixed 300 pastures and no x4.

## 4. Not measured, and why

- Sim update time, frame time and the share of any kernel in them: no game data.
- dTLB misses or any other hardware counter: the VM has no PMU. `perf` is not installed either; the probe asked the kernel
  directly.
- What the host backs the guest's memory with, and how the L3 is divided.
- The memo's upkeep in `perf/misscensus-charactergrid` (above).
- Parts of #384 not timed. Tests without a plain old and new side to time: `citizen_walk`, `relocation_scan` (its model
  writes a log), `removal_field`, `removal_preview`, `town_inventory`, `ext_component_kinds`, `ext_overlay_ground`.
  Render-side changes to existing tests: `skin_memo`, `xform_memo`, `ext_render_pipe_snapshot`, `vulkan_set_table`.

## 5. Files

`tests/bench/` and one `include` line in `CMakeLists.txt`. The targets are outside the default build and outside `unit`.
The two files of other branches are read from git at configure time and are not copied into the tree.
