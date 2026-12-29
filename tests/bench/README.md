# Timing harnesses without the game

Four small Linux executables. None is part of `OpenBA` or of `unit`, and nothing builds them unless asked. No game
data, no environment flags. Results: `docs/extensions/handins/CLOUD_LINUX_20261229.md`.

```bash
cmake -S . -B build/cmake-perf -G Ninja -DBANISHED_FLAVOUR=perf
cmake --build build/cmake-perf -t bench
build/cmake-perf/kernel_bench                              # about a minute; --filter town_roster, --scale 1
python3 tests/bench/heap_ab.py build/cmake-perf --chain 1  # the heap arms, interleaved; --chain 0 too
build/cmake-perf/latency_probe
```

| executable | what |
|---|---|
| `kernel_bench` | the walks PR #384 replaced against their replacements. Each `bench_*.cpp` includes one test of `tests/unit/` and times the two implementations that test compares |
| `heap_probe_base`, `heap_probe_thp` | one source over the real allocator with origin/main's POSIX platform file, or with the one of `perf/placement-thp-posix` |
| `latency_probe` | one dependent load against the size of the data: how much of a shared last level cache there is |

`bench.cmake` reads the two files of other branches with `git show <commit>:<path>` at configure time. In a clone
without those commits their arms are left out.

## How `kernel_bench` times

- One call at a time, in the order old new new old; a ratio is taken inside each such group. A row gives the medians
  and the quartiles of the ratios.
- Both answers are compared at every sample, and a difference ends the run. Where a side goes on from its last call (a
  round robin, a slice of the map), the two sides are half a lap apart and their answers are not comparable; the unit
  test has checked them.
- `warm`: the call before was the same one. `cold L2`: 4 MB of other data are read before each call, `cold L3`: 64 MB
  (`--l2-kb`, `--l3-kb`). In the game most of these run once a tick or more rarely, after other work.
- `in order`: the objects lie in memory in list order. `shuffled`: in random order. Kernels over dense arrays have
  one layout.
- x1 is 900 citizens, 27,000 entities, 300 buildings, a 256 map; x4 four times that and a 512 map.
- The call goes through a `noipa` function. Without it GCC moves a kernel that only reads out from between the clock
  reads.
- The clock's own cost is taken off. A result below about 10 ns only says "too short to time".

The reference sides are the unit tests' transcriptions, over the tests' small stand-in objects. Where that leaves out
work of the retail walk, the bench file says so.
