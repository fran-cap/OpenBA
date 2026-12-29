# CACHE_MEMO -- the storage of `XformMemo` and `SkinMemo`

Faithful perf work: the same `SetTransform` / `SetBones` calls with the same bytes in the same order,
unconditional, no toggle. What the memos cache and when an entry is valid is unchanged (`XFORM.md`,
`SKINMEMO.md`, `docs/android/I253_RENDER.md` section 4). Only where the bytes live has changed.

**No game run was done.** All numbers below come from models on a Linux container.

## 1. XformMemo: an index and a matrix pool

**Cost.** 32,768 slots of 88 bytes, each with its matrix inside: 2.9 MB. A stress town asks about 25,000 times
per `Renderer::Draw` for 9,000 to 12,500 distinct keys, in hash order. `t` was hashed, so every key moved to
another slot each frame and a still town cycled through the whole table.

**Replacement** (`src/engine/graphics/xform_memo.h`, `Table`).

| piece | what |
|---|---|
| index | 32,768 slots of 16 bytes (geometry, packed, stamp), four to a line: 512 KB. The same home slot and 8-slot probe |
| pool | one 64-byte line per matrix, appended in the order first asked for, from the front again each generation. Starts at 256 KB, doubles when needed, never above 32,768 matrices |

A generation is one (scope epoch, `t`). `Table::Open` starts a new one when either changes. A slot is live when its
stamp was handed out in the open generation, so nothing is cleared, except every 4 billion stamps when they wrap.

**Why the results are the same.** A hit needs the same geometry, packed and `t` in the same epoch, as before, and
the pool entry is the one that key's miss filled. An eviction takes over the evicted key's matrix and drops that
key, as before. The pool can move when it grows, and only in `Claim`: the callers copy the matrix before the next
request, which was already the rule.

## 2. XformMemo: the lookup before the type test, and a hint in retail's loop

**Cost.** `typeid(geometry)` read the vptr on every request, hits included. Retail's own `DrawItemList` loop
(ext.draw_batch off) had no look-ahead, so its misses on scattered instances were taken one by one.

**Replacement.** `XformMemo::Transform` looks up first and tests the type on a miss. The four-line prefetch of
ext.draw_batch is now `XformMemo::PrefetchInputs`, used by both loops, four items ahead.

**Why the results are the same.** `Claim` has one call site, after the type test, and no geometry is built or freed
inside a scope, so a live key proves an exact `MeshInstance`. Any other class misses, fails the test and gets its
virtual call. The counters keep their meaning. A prefetch has no effect a program can see.

**Tried and not kept:** a look-ahead that prefetches the index slot 8 items on and asks the memo 4 items on whether
the inputs will be needed. It was slower in all three rounds of the model (best 991 to 1059 us, against 745 to
777 us without it). Prefetching only the index slot was slower too. Both hash each key again.

## 3. SkinMemo: a key table and a bump buffer

**Cost.** 4,096 slots with a fixed region of 48 matrices each: 12.6 MB, zero-filled at the first skinned draw, for
about 105 keys a frame that landed in other regions each frame because `t` was hashed.

**Replacement** (`src/engine/graphics/skin_memo.h`, `Table`). 2,048 slots of one cache line (the 56-byte key, the
scope, the region) with an 8-slot probe, 128 KB, and a buffer from which each miss takes exactly its `count`
matrices. The buffer restarts at every scope and grows in 128 KB chunks that never move, because callers hold the
pointer until `SetBones` has copied it.

**Why the results are the same.** A hit still compares all 56 bytes of the key, `t` included, inside one epoch.
`GetBones` writes only `out[0 .. count)`, so regions that touch do not overlap. When a probe window is full the new
key is computed into a spill buffer and not kept. That replaces the old eviction, and the `/skin` row's `evictions`
column now counts it.

## What a future editor must respect

No state is mirrored, so there is no writer to hook. The rules are the memos' own:

- Nothing may write a `MeshInstance`'s transform pair, `_nodes`, `_color` or mesh, a pose array, a mesh's node array
  or the AnimationManager inside a `SkinMemo::Scope` (`Renderer::Draw`, and pass 2 of ext.render_pipe), nor build
  or free a geometry there.
- The epoch moves only in `SkinMemo::BeginScope` / `EndScope`. Call `Open` before `Find` / `Claim`.
- `XformMemo::Table::Claim` stays behind the exact-type test. The lookup order depends on it.
- An XformMemo pointer is good until the next request. A SkinMemo pointer is good until the scope ends, or until the
  next request when it came from the spill buffer.

## Checks

- `tests/unit/xform_memo_test.cpp`: slots, epochs and `t`; the probe window with wrap-around and eviction; the
  pool's order and growth; the stamp wrap; two renderers compared bit for bit, once more with crowded
  windows that evict and a second `t` inside the scope; and the real `XformMemo::Transform` with an exact
  `MeshInstance` and a derived class at the same key.
- `tests/unit/skin_memo_test.cpp`: slots and scopes, a full window with the spill, regions over several chunks, and
  360,000 requests compared bit for bit, and the scope-number wrap (after 4 billion scopes).
- The COMPPROF=4 shadows `XformMemo` and `SkinBones` recompute every hit in the game. Shadow run (stress town,
  6,000 frames, faithful): `XformMemo` 156,751,085 checks, `SkinBones` 4,298,171, 0 mismatches each. They are the
  check of `skin_memo.cpp` itself: `skin_memo_test.cpp` drives the real `Table` with a copy of `SkinMemo::Bones`.

## Measured, on models only

The models use the real table headers and the 0x38-byte items, with stand-ins for the geometry and the producers.
12,500 scattered 0x120-byte instances, three passes, 24,979 requests a frame, 51% hits; 105 skinned keys of 12 to
28 bones, 275 requests a frame. Other memory is streamed between frames.

Time per frame on a Xeon with 2 MB of L2 per core and a 260 MB L3 shared with other jobs, 16 MB streamed, median
of 9 runs:

| model | before | after |
|---|---|---|
| XformMemo, storage (section 1) | 1080 us | 950 us |
| the same, and lookup first (section 2) | | 956 us: no difference |
| retail's loop: old memo, no hint | 1304 us | |
| retail's loop: new memo and lookup first, no hint | | 1069 us |
| retail's loop: the same with the hint | | 956 us |
| SkinMemo (section 3) | 114 us | 94 us |

The spread between runs was about 10 to 25% for the XformMemo rows, so read those as a direction, not a size.

Cachegrind, last-level misses per frame inside the lookup and the producer (the memo and the inputs a miss reads),
4 MB streamed:

| last-level cache | 1 MB | 4 MB | 8 MB |
|---|---|---|---|
| XformMemo before | 102.1k | 73.1k | 53.9k |
| section 1 | 89.0k | 66.8k | 41.7k |
| sections 1 and 2 | 75.1k | 64.9k | 46.8k |

Instructions of the lookup went **up**: 1.73 M to 2.01 M a frame with section 1 and 2.17 M with section 2. A CPU
whose L2 already held the old table could lose a little. SkinMemo's bone writes miss about as often as before with
1 MB and 4 MB (4.1k to 4.0k), and 1.1k to 0 with 8 MB; instructions 1.34 M to 1.33 M. Cachegrind models no
prefetching, so it cannot show the hint.

Open: draw ms in the stress town, on a CPU with a small L2 and L3 and on a phone. The last change to this memo's
size gave 0 fps on the S25.
