# CACHE_PIPE -- render_pipe snapshot and Vulkan descriptor lookups

Cache-locality work on the render hand-off. Same output by proof, unconditional, no toggle. Two of three
candidates are in, one is declined.

**No game run was done**: the work was made on a machine with no game data and no Vulkan device. The numbers are
Cachegrind on models of the loops (synthetic draw lists and keys), not on the game. Cachegrind does not count
prefetch hints as filling the cache, so on a CPU a part of these misses is already hidden.

| candidate | verdict |
|---|---|
| C17 snapshot table sized by items | implemented |
| C21 Vulkan descriptor-set lookups | implemented |
| C10 80-byte records for batch followers | declined |

## C17: the snapshot's geometry table

`src/ext/render_pipe/snapshot_table.h`, `snapshot.cpp` (`BeginBuild`, `BuildLean`).

**Cost.** The lean builder sized `PointerTable` by the draw items. 60,000 items took 131,072 slots of 16 bytes (2 MB),
where their 23,000 geometries need half. The storage never shrinks, and the whole of it was probed. Pass A also walked
the 56-byte draw items for a pointer that the pre-pass had already put in a dense array.

**Replacement.**

- `ExpectedGeometries` asks for the last snapshot's geometries and a quarter more, at most one per item. A packet
  that outgrows it costs one `Grow`.
- `PointerTable` probes only the slots the last `Reset` or `Grow` asked for, inside the storage it has.
- The instanced-state table is reset to the last packet's state count, at least 64. Before, it kept its grown size only
  because the storage did.
- After the pre-pass (8,192 items or more), pass A reads the dense array and touches an item only for a
  WorldGeometry's key. Smaller packets walk the items as before.

**Why the same.** An entry's index is the order its geometry was first seen, and `Find` answers the same at any size.
So the entries, their offsets, the arena bytes and the item pointers are the same. The dense array is filled from the
same items in the same call.

**Writers to respect.** Only `snapshot.cpp` writes this scratch, on the main thread. Two rules for an editor:

- nothing between `ReadAhead` and the end of pass A may change an item's `_geometry`;
- `ReadAhead` and pass A must walk the lists in the same order.

**Checks.** Unit: a run of 60 packets whose counts jump both ways, against a table of the old size
(`ext_render_pipe_snapshot_table_sized_by_last_packet_gives_the_same_entries`). In the game: COMPPROF=4
`RenderPipeSnapshotLean`, whose reference builder keeps the item-sized table. Expected 0, **not run**.

**Measured** (model of the pre-pass gather, pass A and pass C, one packet, 23,000 geometries):

| draw items | instructions | LL misses, 1 MB | LL misses, 4 MB | LL misses, 8 MB |
|---|---|---|---|---|
| 60,000 before | 6.87 M | 356 k | 212 k | 2.0 k |
| 60,000 after | 6.40 M | 291 k | 148 k | 0.8 k |
| 33,000 before | 4.66 M | 202 k | 68 k | 0 |
| 33,000 after | 4.26 M | 169 k | 61 k | 0 |

The snapshot is taken only while the overlap governor is on, which is mostly on phones, and its copies cost more than
this pass. Expect a small gain.

## C21: descriptor sets by a compact hash

`src/render/vulkan/set_table.h` (new), `draw.cpp` (`StageSet`, `BindPixelSet`, `BindVertexSet`).

**Cost.** `StageSet` hashed a 656-byte key one byte at a time per draw and stage, then followed a map node and a bucket
to a wide key. `BindVertexSet` walked 592-byte keys. The maps freed every node at the start of every frame.

**Replacement.**

- `SetTable` keeps {hash, entry, generation} in 16-byte slots and the wide keys beside them. A lookup reads a wide key
  only where the whole 64-bit hash matches.
- The hash takes 8-byte words, and only the ones that tell sets apart.
- `StageSet` compares the stage's last set first (`Frame::lastSet`), as the two pair paths already did.
- `Clear` keeps the storage for the slot's next frame, at the size of its largest frame. `DrawShutdown` frees it.

**Why the same.** The caller compares the whole key where the hash matches, and keys in a table are distinct. So the
set found is the only one with those contents, as before, and a set is allocated exactly when one was. The `sets=`,
`pushes=` and `pixel binds=` counters of the frame line cannot change.

**Writers to respect.**

- The tables are cleared only where the slot's pools are reset (`DrawBeginFrame`) or destroyed (`DrawShutdown`).
- `Frame::lastSet`, `Frame::vertex` and `Frame::pixel` remember entries or sets of that slot. They are reset at the
  same two places by `g_frame = Frame{}`. A new place that clears the tables must reset them too.
- A new field in a key must take part in its compare. It may be left out of the hash.

**Checks.** Unit (`tests/unit/vulkan_set_table_test.cpp`): equal to the replaced buckets on random keys, with all keys
under one hash and with eight hashes, and across a generation wrap. The frame line's counters and the validation layer
on a device: **not run**.

**Measured** (model, 4,000 draws a frame in runs of about three; per frame after the first):

| lookup | distinct sets | instructions before | after |
|---|---|---|---|
| `StageSet` | 300 | 17.30 M | 1.66 M |
| `BindPixelSet` | 300 | 2.53 M | 1.13 M |
| `BindVertexSet` | 40 | 1.66 M | 1.20 M |
| `BindVertexSet` | 8 | 1.14 M | 1.18 M |

Last-level misses do not change (the tables fit in 512 KB): this saves instructions, not memory traffic. The first
frame of a slot misses more (`StageSet` 14.9 k -> 19.8 k), as the arrays grow.

`StageSet` runs only without a pair layout (no push descriptors, or an oversize pair), and no tested device is known to
take it for most draws. `BindPixelSet` is the 1.1 path (the S10). `BindVertexSet` is every pair-path device; with very
few vertex sets the walk was slightly cheaper than the hash. How many a frame has is not recorded.

## C10: 80-byte records for batch followers -- declined

The proposal: a geometry that only follows in instancing batches gets a record of its transform pair, colour and mesh
in the snapshot, in place of its full copy (384 bytes or more).

A model says the saving is real when the snapshot runs. With 23,000 geometries of which 90% are followers (an assumed
share), the copy and the emit's reads miss 428 k -> 197 k lines a packet with a 4 MB cache.

It is not built because:

- **The roles are not known in one place.** The emit reads whole objects outside the leader: `CutGoesOn` calls `KeyOf`
  on `items[cut]` and `items[cut + 1]` (opacity pair, dynamic type, mesh), `XformMemo` reads each follower's type, and
  the COMPPROF=4 paths read everything. A geometry can follow in one list and lead in another. The snapshot would have
  to repeat the emit's batching, ext.draw_batch's wide batches included, before it copies.
- **A missed reader is a crash or a wrong draw**, and it shows only on real draw lists, which this machine does not have.
- **A drop-in follower does not save enough.** A `Geometry` subclass that overrides `GetInstanceTransform` needs no
  change in the emit, but it carries the 0xC0-byte header, so it saves under a third, and its type changes what `KeyOf`
  answers. The 80-byte record means changing both emit loops and `XformMemo`.
- **It is usually off.** The measured desktop runs took 0 snapshots (P13_OVERLAP.md section 10). A related change,
  reusing the copies of the last packet, gave 0 fps on the S25 and was dropped (I253_RENDER.md section 3.1).

Worth another look only with a phone profile in which the copy limits the frame.
