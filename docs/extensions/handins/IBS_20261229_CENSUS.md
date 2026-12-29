# IBS_20261229_CENSUS -- cache misses by data address (type.field), default rows, 10x stress town

Main `a5c339de3` against its parent `36bcb2d8a`, Ryzen 7 9800X3D (1 MB L2, 96 MB L3), hypervisor off, uProf 5.3
unelevated. Player leg: `--mode player`. A/B pair: `--mode repeatable`; all ten `sim_hash` rows were equal.

**Load.** Every run's `machine load` line says BUSY. In the second block (all tables here) the only reason given is
"python processes rose above the baseline", which includes this kit's own; no compiler ran; median CPU 12-30%.
RTSS was up (140 fps cap). Counts and per-thread cycles are quoted, no frame times. One pair per claim.

## 1. Method (`perf/uprof/census/`)

- uProf's reports have no data addresses, but its raw `.prd` file does. An IBS op record is 112 bytes, header u32
  `0x00700045`: +0x18 pid, +0x20 tid, +0x38 OpData, +0x40 RIP of the op, +0x48 OpData2, +0x50 OpData3, +0x58 data linear
  address. A PMU record is 48 bytes, header `0x00300045`: +0x10 event select, +0x18 pid, +0x20 tid, +0x28 IP. Checked on
  a pointer chase over 512 MB: 146 of 148 samples of the load decode as an L2 miss served by DRAM, median 389 cycles.
- `snap.py` suspends the game after the collect and copies its memory. `census.py` walks the engine arena's boundary
  tags, so an address becomes block + offset; the block's vptr names the class and DWARF (gdb) the member. A block with
  no vptr is named by the field that points at it (`ModelComponent.meshInstance._nodes._data -> *`).
- Limits: a block freed between sample and snapshot is "freed block" or its new owner (about 1%). A CRT-heap vector is
  named by the nearest global pointer below it, so a few `vector X` labels are a neighbour's. Loads only.
- The interval must be 50,000 or more. `ibsop-ldlat` is useless here (298 samples in 15 s).
- `leg.sh` (perf lock held, stripped exe) -> `census.py <run> dense <full exe> <nm -C output>` -> `report.py`,
  `sites.py` (A/B by site), `pmcan.py` (cycles and load-stall cycles by site), `dtlb.py` (TLB events and refill latency).

## 2. How much is memory

The October passes put miss latency at 0.2-0.8% "of cycles". The divisor was tag-to-retire summed over ops, and
hundreds of ops are in flight at once, so that ratio does not say how much time is lost. Against thread cycles:

| thread | outstanding beyond-L2 load latency / thread cycles | load-stall cycles (PMCx0D6, umask 0xA2) |
|---|---|---|
| main | 96% (overlapping misses are summed) | 30.4% |
| render | 20% | 33.8%, but see below |

The stall event also counts plain L1 latency: it reads 30% on a chase that never leaves L1, 92% in L2, 98% in DRAM. Read
30% as an **upper bound**. Nearly every miss is an L3 hit of about 50 cycles; 1.7% of the main thread's beyond-L2
misses reach DRAM. A part with 8 to 32 MB of L3 will send more of them there.

**The render thread is mostly the limiter.** 58-60% of its cycles are one `rdtscp` in `RtlQueryPerformanceCounter`, with
RTSSHooks64 next. The caller was not traced; RTSS's wait loop is the likely one. Its game code is 19% of its cycles.

## 3. The ranking (player leg, share of the thread's beyond-L2 miss latency)

Main thread, 7,123 sampled misses. **It is flat: no field is above 8.3%.**

| structure | misses | latency |
|---|---|---|
| MeshInstance draw fields (`_materials._data`, vptr, `_animation._layers`, `_sortBias`, flags) | 14.0% | 12.4% |
| gather: `g_sides` records (8.2% alone) + scene grid nodes | 11.6% | 10.5% |
| draw-item lists and sort scratch | 5.1% | 7.7% |
| character grid, and the model position it reads | 7.6% | 6.4% |
| `MoveTo.isFollowing` 2.2, `.path[]` 1.6, `.speedMultiplier` 1.6, rest | 6.9% | 6.4% |
| **stress harness** (force-start scan, food census, update-end) | 1.9% | 5.9% |
| animation clips, pools, nodes | 5.5% | 5.2% |
| ext.render_culling tables (`s_visTbl` 3.5) | 5.4% | 5.0% |
| component vptr / flags (type tests) | 5.6% | 4.8% |
| ComponentEntity header + component array | 4.9% | 4.4% |
| everything else, each below 3.5% | 32% | 31% |

Render thread, 4,420 misses: `XformMemo` index 21.9%, animation / `_nodes` arrays 15.2% (12.8 is
`ModelComponent.meshInstance._nodes._data -> *`), the driver 12.4%, terrain and decal spans copied by `FillRun` 9.6%, the
rest below 7% each. The four path workers (`GridSearch::Searcher`): 18 to
32 beyond-L2 misses each, 2% L1 miss or less: nothing to take. The two gather helpers: about 800 each, in the gather.

The harness row is not a player's cost. `CropFieldForceStart_Tick` (`BANISHED_CROPFIELD_FORCE_START=2` is a stress default)
walks all 27,000 entities every 120 frames, for the whole run.

## 4. Do the merged changes earn their keep (`36bcb2d8a` -> `a5c339de3`, same town)

| site | beyond-L2 misses | their latency | ops sampled | Mcycles in 15 s |
|---|---|---|---|---|
| bucket round robin (prefetch) | 731 -> 86 | 36.4k -> 4.1k | 3,554 -> 4,501 | 82 -> 49 |
| `PostUpdate` (flat copy + prefetch) | 831 -> 123 | 42.2k -> 6.4k | 3,529 -> 8,451 | 124 -> 76 |
| XformMemo table, all its readers | 2,257 -> 931 | 181.5k -> 51.7k | | |
| XformMemo lookup functions | 848 -> 871 | 47.0k -> 46.6k | 30,828 -> 44,061 | withdrawn (note below) |
| main thread, all | 9,961 -> 6,904 | 513k -> 395k | -2.9% | 11,470 -> 11,096 (-3.3%) |
| render thread, game code only | | | | 6,003 -> 6,021 (none) |

- **Bucket prefetch: yes.** 88% fewer misses, 40% fewer cycles at the site.
- **PostUpdate flat copy: yes.** 85% fewer misses, 39% fewer cycles, although it runs 2.4 times the ops.
- **XformMemo storage: yes at the site, not in the thread total.** The savings are at the readers of the matrix
  (`SetTransform`, `Matrix::operator!=`), which used to miss on it. The render thread's own cycles did not move.
- **XformMemo lookup before the type test: no gain on this machine.** Before the change 2 of 665 sampled vptr reads
  went beyond L2; the four-line prefetch already hid them. It costs nothing visible either.

**Correction: the lookup row's cycles.** It read 361 -> 257. The site pattern is not the cause: with the source file added
to the match (`frames.py`) both exes give the same figures. The two counters disagree there: PMU ops fall 34% (1,107 -> 734 M)
while IBS ops, which name the exact instruction, rise 43%. PMU samples skid to a later instruction, so the split between
neighbouring functions is not reliable. The bucket row (PMU ops +38%, IBS +27%) and the PostUpdate row (+120%, +139%) agree and stand.

The two main-thread sites save about 81 Mcycles of 11,470 (0.7%). The rest of the -3.3% belongs to other parts of the
PR or to run-to-run spread, which one pair cannot separate.

## 5. What is left, with its ceiling

Load-stall cycles at the site (PMU, player leg, 5.2 GHz assumed). They include L1 latency, so these are ceilings. The main
thread spends about 4.9 Mcycles (0.94 ms) a frame.

| site | thread | ceiling |
|---|---|---|
| `ScoreCell`: grid slot -> character -> model -> position | main | 19 us a frame |
| `MoveTo` tail and path cell in ext.walk_batch, and `MoveTo::Execute` | main | 12.5 us |
| XformMemo index + the `_nodes` line | render | 11 us |
| `MeshInstance::AddDrawItems` | main | 9 us |
| ext.draw_gather walk | main | 17.5 us (first given as 6) |
| `CachedVisible` | main | 4 us |

**Correction: the gather row.** addr2line prints a template instance without its namespace, so the pattern `Ext::DrawGather`
missed most of the walk: it is 14% of the main thread's ops, not 2-3%, and 10% of its cycles. The tree walk row of
`sites.py` was low by 13% for the same reason. Both patterns now name the source file or the outer function as well.

No layout change found here is worth more than about 2% of the main thread on this CPU.

## 6. The DTLB on 4 KB pages, and what 2 MB pages could remove

Exe: the 2 MB page build of `perf/placement-arena-2mb` with the privilege name broken, so it runs on 4 KB pages.
`--mode repeatable`, COMPPROF=0, RTSS up; three legs at speed 50, two at speed 10. Counts, not timing. In each pair one leg
is BUSY (the kit's own python), the others CLEAN. `sim_hash` is equal in every row within each speed.

**The 2 MB side was not measured.** Windows Defender quarantined the stripped 2 MB exe before its first leg
(`Trojan:Win32/Bearfoos.A!ml`, a machine-learning verdict; probably a false positive). It was not worked around.
So the drop in misses is still not observed; what follows is what the 4 KB side allows.

Main thread, PMU events per 1,000 ops, and the walks' summed refill latency against the thread's cycles (`dtlb.py legs`):

| speed | L1 DTLB miss, L2 hit | page walk | ITLB L2 hit / walk | refill: L2 hit / walk | walks, share of cycles |
|---|---|---|---|---|---|
| 50 | 5.3-5.5 | 0.29-0.36 | 0.40-0.44 / 0.01 | 8 / 58-59 cycles | 4.4-5.1% |
| 10 | 4.1 | 0.41-0.47 | 0.34-0.37 / 0.03 | 8-9 / 53-55 cycles | 5.4-6.4% |

The render thread: 2.6-2.9 L2 hits, 0.25 walks, 1.8-2.2 ITLB L2 hits, walks 1.7-1.8% of cycles, at both speeds.

Where the main thread's refill latency falls (`dtlb.py fields`, one leg a speed; walks = 100%):

| | walk, demand load | walk, software prefetch | L2 hit, all loads |
|---|---|---|---|
| engine arena, speed 50 | 33.6% | 55.8% | 168% |
| everything else, speed 50 | 10.5% | 0.2% | 59% |
| engine arena, speed 10 | 39.4% | 44.7% | 148% |
| everything else, speed 10 | 16.0% | 0% | 45% |

- **No field dominates.** The largest demand rows at speed 50 are animation clip keys (10.6%), the arrays below
  `g_zoneLabels` read by `Map::GetTerrainPos` (8.0%) and `ComponentEntity._components._data` (4.1%). The prefetches are the
  tree walk's (59% of the prefetch walks), `PostUpdate`'s (16%) and the culled gather's (14%).
- **The 3% is within reach of the DTLB, but not shown to come from it.** Update is about 80% of the main thread's cycles at
  speed 50, so -3.2% of update is about 2.6% of the thread. The arena's walks sum to 3.9-4.6% of the thread and its
  L2 hits to another 7-9%. Both are sums of overlapping latencies, so ceilings. The arena's demand walks alone (1.5-1.7%) are too
  few: the gain would also need the prefetches' walks (late data) or the L2 hits.
- **Speed 10 has the larger walk share and no resolved gain** (1.330 against 1.337 ms), so the walk share does not predict
  the gain by itself.
- **Instruction side:** 0.01-0.03 walks per 1,000 ops on the main thread; nothing to take.

**Linux and phones (inference, not measured).** Linux on this CPU has the same ceiling where the kernel gives huge pages.
A phone core of the Cortex-A76 class has a 1,280-entry second level (5 MB on 4 KB pages) against 4,096 here. The main
thread's sampled arena loads touched 7,076 pages at speed 50 and 4,978 at speed 10. The 1,280 busiest pages hold 83% and 78%
of those loads, the 4,096 busiest 98% and 99%. So many loads that hit the second level here would walk there, and the
ceiling is higher. The Galaxy S10 at hand cannot show it: its kernel is built without transparent huge pages.

## 7. The same legs with 2 MB pages (`ext.large_pages`)

This is the side section 6 could not measure. One exe (`ext/large-pages`, `05753463d`, perf flavour, stripped; md5 checked on
every leg), row on against row off, so the code is identical. Every "on" leg printed `[LargePages] requested: active`.
`--mode repeatable`, COMPPROF=0, RTSS up on both sides. `sim_hash` is equal in every row within each speed.

**Timing, no profiler. All twelve legs CLEAN.** Speed 50 stops at frame 2,700, before the town collapses; speed 10 runs 6,000.

| speed | update ms, off | update ms, on | change |
|---|---|---|---|
| 50 | 4.763, 4.715, 4.719, 4.752 | 4.650, 4.622, 4.637, 4.637 | -2.1% |
| 10 | 1.330, 1.341 | 1.299, 1.296 | -2.8% |

No "on" leg reaches an "off" leg. The -3.2% first quoted for speed 50 came out as -2.1% here.

**Counters, two legs a side.** In each pair the leg with the memory snapshot is BUSY (the kit's own python), the other CLEAN.

| thread, speed | L1 miss / L2 hit per 1,000 ops | walks per 1,000 ops | walks, share of cycles | cycles per op |
|---|---|---|---|---|
| main, 50 | 5.35, 5.29 -> 0.66, 0.66 | 0.262, 0.278 -> 0.037, 0.036 | 4.1, 4.3% -> 0.7, 0.6% | -2.1% |
| main, 10 | 4.03, 4.12 -> 0.55, 0.56 | 0.543, 0.491 -> 0.084, 0.096 | 6.9, 6.4% -> 1.3, 1.5% | -3.1% |
| render, 50 | 2.90, 3.00 -> 2.05, 2.09 | 0.240, 0.230 -> 0.100, 0.107 | 1.7, 1.6% -> 0.8, 1.0% | -0.3% |
| render, 10 | 2.74, 2.69 -> 1.78, 1.83 | 0.255, 0.260 -> 0.110, 0.118 | 1.7, 1.8% -> 0.9, 0.9% | -0.3% |
| all others, 50 | 0.96, 0.88 -> 0.17, 0.21 | 0.730, 0.724 -> 0.156, 0.166 | 7.9, 8.3% -> 1.5, 1.7% | -1.2% |
| all others, 10 | 0.92, 0.94 -> 0.23, 0.15 | 0.806, 0.765 -> 0.174, 0.143 | 7.6, 7.5% -> 1.9, 1.5% | -2.9% |

- **The main thread's walks fall by 86% at speed 50 and 83% at speed 10**; its L2 hits by 88% and 86%.
- **The arena's walks are gone.** The committed arena is 127 MB, so all of it is inside the 192 MB. Sampled walks there, main
  thread: 1,272 -> 3 at speed 50, 728 -> 5 at speed 10. What is left is the CRT heap (67% of the remaining refill latency at
  speed 50), exe data (17%) and the kernel (13%). A larger budget would gain nothing in this town.

**Does it account for the gain? Mostly at speed 50, partly at speed 10.**

- Size: the main thread's cycles fall 2.3% and 3.7%. The walks' summed latency falls by 3.6 and 5.2 points of the thread, the
  L2 hits' by about 10 and 7. These are sums of overlapping latencies, so they show the drop is large enough, not what it is worth.
- Place: the functions holding a quarter of the main thread's cycles and 76% (82%) of its DTLB latency give 54% (50%) of
  the cycles saved. The quarter with almost no DTLB latency falls 0.8% +-0.7 (1.7% +-1.0), which is not resolved.
- Not the caches: sampled L1 misses at speed 50 are 38,674 -> 38,509, beyond-L2 misses 18,345 -> 18,561.
- Not all of it at speed 10: 25% of the cycles saved are kernel and system DLL time (kernel share 4.0% -> 3.2%). Page faults
  and commits that the boot-time commit avoids would fit; no fault was counted. At speed 50 that part is 1%.

**Linux and phones (inference, not measured).** Linux on this CPU should gain about the same 2 to 4% of the main thread, if the
kernel really backs the heap with huge pages. A phone core with a 1,280-entry second level (section 6) walks more on 4 KB pages and has
smaller caches for the page tables, so the relative gain should be at least this large; no figure is claimed. It needs a kernel with
transparent huge pages, which the Galaxy S10 lacks, and a 16 KB page kernel has part of the gain already.

**Kit.** `census.py` stores the arena's bounds and `dtlb.py fields` splits the arena at 192 MB. An arena that grows past 192 MB with the
row on is two memory regions, and `census.py` reads only the first: extend `rd` before using it on a larger town.
