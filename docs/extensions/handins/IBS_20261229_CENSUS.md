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
  `sites.py` (A/B by site), `pmcan.py` (cycles and load-stall cycles by site).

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
| XformMemo lookup functions | 848 -> 871 | 47.0k -> 46.6k | 30,828 -> 44,061 | 361 -> 257 |
| main thread, all | 9,961 -> 6,904 | 513k -> 395k | -2.9% | 11,470 -> 11,096 (-3.3%) |
| render thread, game code only | | | | 6,003 -> 6,021 (none) |

- **Bucket prefetch: yes.** 88% fewer misses, 40% fewer cycles at the site.
- **PostUpdate flat copy: yes.** 85% fewer misses, 39% fewer cycles, although it runs 2.4 times the ops.
- **XformMemo storage: yes at the site, not in the thread total.** The savings are at the readers of the matrix
  (`SetTransform`, `Matrix::operator!=`), which used to miss on it. The render thread's own cycles did not move.
- **XformMemo lookup before the type test: no gain on this machine.** Before the change 2 of 665 sampled vptr reads
  went beyond L2; the four-line prefetch already hid them. It costs nothing visible either.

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
| ext.draw_gather walk | main | 6 us |
| `CachedVisible` | main | 4 us |

No layout change found here is worth more than about 2% of the main thread on this CPU.
