# EXTRAFLAGSLIMITS hand-in

`ext.extra_flags_limits` ("Extra flags and limits"): one class C row, **off by default**, on the Extensions window's **Experimental** tab (`Ext::Experimental`: a new kind of mod
data that only bacc compiles, and this is its first run; only where the row is listed changes), no page of its own. It gives a mod 21 more
storage flags and 21 more limit categories, `Custom10` to `Custom30`, and the merchants and markets that deal in them. The flags half
(sections 1.1 and 3) and the limits half (sections 1.2 and 4) share the entries a mod carries (section 2), the row and its state
(section 5) and the tests (section 8).

## 1. What it does

### 1.1 Flags

A storage accepts a material when `StorageComponent::rawMaterialFlags` (or a storage location's `_locationType`) and the material's
`RawMaterialDescription::_flags` share a bit. Those are `u32` fields of compiled data with five bits left, and the kit's compiler knows
no name for a new one. With the row active, a material and a storage can also carry a **side mask** of 21 more flags, held outside those
fields. Wherever the game tests "material flags AND storage mask", the test also passes when the material's side mask and the storage's
side mask share a bit. A material can have both ordinary flags and side flags, or only side flags.

The names `Custom10` to `Custom30` are case-sensitive; `Custom15` is the sixth flag, bit 5 of the side mask. The same entries can also
add or remove the **real** flags (the 27 the compiler knows, `src/ext/real_flags.h`): a material can stop being a fuel, a storage can
stop taking one category and start taking another.

### 1.2 Limits

Retail's town ledger (`CitizenBehavior::professionResources`) has 21 `ResourceLimit` categories: the 11 named ones and `Custom0` to
`Custom9`. A mod that wants another (a "Fruit" limit apart from "Food") has no slot left, and the kit's compiler knows only those names.
With the row active the ledger holds **21 more** (ledger rows 21 to 41), and:

* **Stock.** On the town's count cycle (`CitizenBehavior::CountResources`) the stock of each good that carries a side flag is added to
  the category of the same name, besides the retail category it already counts in.
* **Gate.** A recipe or a building that names a category gets it as its limit, so retail's production gate (`consumeproduce.cpp` and
  the buildings' own tests: stock >= limit stops the job, the status icon shows it) works on it. The originals are put back when the
  game ends or the row is off.
* **Limits.** The player sets each category's limit in the game's own **Limits** window (a mod's standard UI rows; 0 to 999999, default
  1000, as `Custom0` to `Custom9`). The new rows also show in the Town Hall (its Production tab and its Graphs tab) and the Status Bar.

Retail's own 21 categories are untouched. The extra categories have no low-stock notification (as `Custom0` to `Custom9`).

## 2. Where the values come from

A mod compiled with bacc's `/extraflags` carries them in its own objects (`src/ext/object_entries.h`). For each field in which the author
wrote a `Custom10` to `Custom30` name, bacc adds a dependency entry to the compiled object: `@openba|<field path>|<text>`. For a flag
field the text is a flag list: `Custom12` adds a side flag, `-Fuel` removes a real flag, a bare real name (`Custom4`, `Fuel`) adds one.

The author writes the field twice: the vanilla value first, then the OpenBA value. The retail compiler keeps the first statement and
prints "Second definition skipped", so a retail player gets the vanilla value, and the retail game reads an object's dependency list and
never uses it. bacc keeps both, and writes the difference between them as the entry. bacc's own guide for the author is
`docs/EXTRAFLAGS_GUIDE.md` in its repository, and `docs/extensions/EXTRA_FLAGS_AND_LIMITS_GUIDE.md` here is the player's and mod
author's guide to the result.

| Entry field | Object | Read by | Effect |
|---|---|---|---|
| `_flags` | a good (`RawMaterialDescription`) | `LoadEntries` | the good's side flags and real-flag changes |
| `_storageFlags` | a storage or a storage location (`StorageDescription`, `StorageLocationDescription`) | `LoadEntries` | what the storage takes |
| `_products[N]._resourceLimit` | a `consumeproduce` block | `PatchRecipes` | recipe N stops at that category; wins over its product's own flag |
| `_resourceLimit` | a crop field, fishing dock, herbalist, hunter, forester, livestock pen or orchard | `PatchLimitFields` | the building's one limit number is replaced by the category's ledger row. With no entry, a forester (the tree's raw material), a fishing dock (its fish) and a herbalist (its herbs, all alike) take the category their goods' `Custom10`..`Custom30` side flag names, as a recipe does; a hunter, crop field, livestock pen and orchard name no goods and need the entry |
| `_resourceLimit` | a `ResourceLimitUIConfig` | `RowIndex` | the limit spinner in the building's window shows that category |
| `_merchants[N]._sellFlags`, `_wantFlags`, `_buyFlags` | a trade description | `BindTradeMerchants` | the merchant's lists take side flags and real-flag changes (`MerchantMatches`) |
| `_fillType[N]._flags` | a market | `BindMarkets` | a side flag gets a stocking entry of its own with the entry's ratio; a compiled entry left with no real flag is dropped (`MarketItemEdit`, applied in `marketwork.cpp`) |

The citizens' storage, a barn, a market's and a trading post's storage are all storages: each needs the flag its goods carry (a good only
moves when every holder on its route accepts it).

A limit name is a ledger row (`LimitOrdinalFromName`): retail's own names are rows 0 to 10, `Custom0` to `Custom9` rows 11 to 20,
`Custom10` to `Custom30` rows 21 to 41. A good without an entry still counts in the category of its side flag (`CategoryOfSideMask`),
and a recipe whose product is counted in a category is gated by it (a yard that makes lumber and firewood gates only the lumber recipe).

## 3. The flag sites, and when the flags are read

All the places where storage acceptance is tested are the same shape (a `u32` AND). They were found with `rawMaterialFlags`,
`_locationType` and `AcceptsMaterial`:

| site | file | role |
|---|---|---|
| `StorageComponent::AcceptsMaterial`, so `CanAdd` | `Action/action_pf_ctors.cpp` | the storage's own accept test: the material's side mask AND the storage description's |
| the route search's source test | `Action/action_pf_roots_route.cpp` | a source location's accept mask against the material |
| the finder's storage-location test | `Component/citizenai_findhelpers.cpp` | which storage a citizen walks to |
| the same, second copy | `Component/citizenai_findtarget.cpp` | `FindBestTarget`'s test |
| `Pickup_helper_d990`, the gate `HasStorageFor` uses | `Work/pickup_gate.cpp` | whether the town has a storage that takes the resource |
| `CitizenBehavior::HasStorageForFast`, the fast copy of that gate | `Work/pickup_gate.cpp` | the same answer as `Pickup_helper_d990`: a pile whose real flags are zero is still picked up when a side flag lets a storage take it |

Each is `if (narrow test passes) ... else if (Ext::ExtraFlags::g_on && LocationAccepts(...))`: with the row off it is one load and a
not-taken branch, and retail's test is first and unchanged. A storage location that names no mask falls back to its owner's side mask,
and to the side masks of the cost materials when the owner is a construction site that is not complete.

`src/ext/extra_flags/runtime.cpp` (exe only). Every ten seconds `LoadEntries` reads the entries of the goods, storages and storage
locations that have loaded since (a mod's blocks can load late) into a `Config` (`extra_flags.h`: a path's side mask, the real flags it
adds and removes). Each material or storage is looked up by its resource path the first time it is asked about and the answer is cached
by object address until the epoch changes; the cache is dropped when more entries arrive. The cache is behind a mutex because the
pathfinding workers (`ext.path_workers`) may call the accept tests, and the mutex is taken only while the row is on.

The real flags an entry changes are written into the description's own field (a material's `_flags`, a storage's
`_rawMaterialFlags`, a location's `_locationType`) and put back when the game ends or the row goes off. A storage that already stands
keeps its own copy of the mask in the save, so the same change is made to it; it is a function of the old mask, so a loaded save that
already holds the changed mask gives the same result. A construction site that has started keeps the mask retail worked out from its
materials.

**Before the start town.** `GameUpdateLoop::Load` calls `Ext::ExtraFlags::BeginFrame()` just before it builds the start town, so the
start town's stores and goods are sorted by the changed flags and not by the compiled ones. The start counts stay per real flag
(`_initialFuelCount` counts goods that carry `Fuel`), so a good with only a side flag has no start stock.

## 4. The limits in the game's windows

A mod ships the standard UI file set (MegaMod does; `OpenBAExtraLimitsUI` is the standalone example): the Town Hall, the Limits window
and the full and small Status Bar, with their names, icons and string tables. The extension draws no windows of its own. It maps each
row by its config's name (`...:resourceLimitConfigCustom12` is category 3), which `RowIndex` turns into a ledger row, and fills in what
a file cannot.

**Two sets, one mod.** The names and the art come in two sets, so the windows are right with the row off as well as on:

* **Standard.** `Dialog/NewLimitStringTable.rsc` and `Dialog/NewLimitSpriteSheet.rsc`: what the windows show with the row off. The
  retail rows keep the mod's usual names and icons. The standard sheet also lists the Extra sheet's sprite names, in the same order.
* **Extra.** The twins `Dialog/NewLimitStringTableExtra.rsc` and `Dialog/NewLimitSpriteSheetExtra.rsc`: the names and icons of the
  extra categories, and the new names of the retail ones.

With the row on, `ApplyStringSets` replaces the texts of a string table by those of its `<File>Extra.rsc` twin, entry by entry (by
key), and `ApplySheetSets` trades the contents of a sprite sheet with its twin's (sprite table, material, texture name and size).
`RestoreStringSets` and `RestoreSheetSets` put the originals back when the row goes off or the game ends. A pair is skipped, and the
log says why, when a key of the Extra table is not in the standard one or when the two sheets do not list the same sprite names in the
same order. The originals are engine strings: the list that holds them is leaked on purpose, so no destructor releases them after the
engine's allocator is gone at exit. A twin is never read with the row off.

**Rows added at run time.** The extra rows are not in the standard files' tables. They are pieces the mod ships and lists in its
manifest (so the compiler keeps them), and the extension finds them by name:

* **Town Hall.** `AddTownHallRows` appends the rows `resourceLimitExtraLimitN`, each with its `resourceLimitConfigCustomN`, and
  `ExtendTownHallTables` extends the Limits table (`ExtendTwoColumnTable`: groups `limit21` to `limit41`, two to a row, after the
  retail rows) in the descriptions the game loaded. `RestoreTownHallTables` puts the tables back when the row goes off.
* **The Limits window** (the toolbar's, built from a `UIDescription`). `AddLimitsWindowRows`, called at the end of
  `UIDescription::AddControllers`, adds the same rows to a window that has the group `limit21`; any other window gets nothing.
* **The small Status Bar.** `ExtendSmallStatusTable` appends the groups `groupExtraLimit1` to `groupExtraLimit21` to `tableSmall`, three
  to a row, so the small bar scrolls down to the extra numbers. **The full bar** has them in one table, `tableExtraStats`, which
  `StatusBarExtras` shows with the row on and hides with it off.
* **Case.** The paths come back in the case the package stored them: a mod the kit compiled keeps `Dialog/StatusBar.rsc:tableSmall`,
  MegaMod's compiled paths are all lower case. Every comparison of a path ignores the case (`EndsWithNoCase`); a `FindOrLoad` with a
  literal path already does.

With the row off the extra pieces are hidden or never added, and the Town Hall, the Limits window and both Status Bars show only
retail's rows, with the standard names and icons. In the retail game the extra rows would do nothing, so a mod that ships them is
meant to be used with OpenBA.

What a file cannot hold is filled in by the extension:

* **The Town Hall.** `AddTownHallRows` appends the extra rows to a Town Hall template that does not list them; `CollectStats` records
  the stock of each extra category into the extension's own history (retail's history has series for its 21 categories only), and the
  Graphs tab's combo lists every category the UI mod names (`Custom<N>LimitShort` of its string table), with its `Custom<N>Graph` name.
* **A workshop's window** carries the name and icon compiled into the building; `StyleWorkshopRow` (the extra categories) and
  `StyleWorkshopRowReal` (`Custom0` to `Custom9`) rewrite them from the UI mod's slot sheet.
* **The Purchase tab.** `ExtendTradeGroups` adds one row per category to a trade description whose sprite sheet has `LimitCustom<N>` and
  whose string table has `Custom<N>LimitShort`; `OrderMatches` matches a good to the row by its side flag.
* **The Status Bar** fills its `numberCustom<N>` labels from the extension's stock.

## 5. The row, and the state

Class C (DESIGN.md section 2): sim-divergent, locked for the game, and recorded in the save as a pseudo-mod, because a town whose
storages hold materials that only a side flag admitted would behave differently with the data gone. The only state is the town's
limits, per town, so DESIGN.md's test makes the row class C and the limits never live in `settings.cfg`. The entries are mod data, not
town state, and are not saved. No serialized class changes (the 32-bit fields, the saves and the description types are untouched).

| | |
|---|---|
| row | `extra_flags_limits`, `Tier::Extension`, `Class::C`, default OFF, `formatVersion` 2 |
| record | the row's own record in the tail chunk; written whenever the row is active; zero bytes for a faithful game |
| codec | `Ext::ExtraLimits::Codec()` (`src/ext/extra_limits/save_state.cpp`), registered in `src/ext/state_codecs.cpp` |
| wire format v2 | little-endian: `u32 count` (21), per category { `u32 length`, `u8 name[length]` ("Custom16"), `i32 limit` }, then `u32 samples` and 21 x `samples` x `i32` of stock history (0 samples when every value is 0); v1 records load with no history |
| by name | the vocabulary name, not an index; a decode refuses another count, a name that is not the category's own, a limit outside 0..999999, bytes left over, a cut-short payload or a layout this build does not know |
| counts | not saved: the first count cycle after a load recomputes them from the storages |
| reset | `ResetAllState()` after `LockForGame` and `UnlockForGame`; `Reset()` also clears `g_ready` |

**The ledger is never grown inside retail's Serialize.** `CitizenBehavior::Serialize` writes retail's 21 entries whatever the live size
(`citizenlist_serialize.cpp`), so by design a save written with the row on reads in a retail build and in a build with the row off. A save
written with the row on is meant to load in retail (the notice says the extension is missing, like a missing mod) and in this build with the row
off. In retail: the latest save of the MegaMod town (year 7, written by this build with the row on) loaded and was resaved with the new MegaMod
build copied over; an earlier try with a large MegaMod town had not finished loading after 10 minutes, and the cause of that one is not known. What
the retail game does with the goods after loading was not examined: the mod's vanilla first lines apply there, the new flags and limits do nothing. Loading in this build with the row off: stored items stay where they are, retail's own accept test simply no longer admits new ones of a side-flag kind, the ledger is 21
entries, the tail's record is dropped and the extra limits are forgotten. A workshop whose recipes were re-pointed goes back to its
compiled category.

## 6. Where

| file | change |
|---|---|
| `src/ext/object_entries.{h,cpp}`, `object_entries_game.cpp` | the entry text (`SplitEntry`, `SplitListPath`, `NormalizePath`) and the one place a loaded object's entries are read |
| `src/ext/extra_flags/extra_flags.{h,cpp}` | the flag vocabulary (`FlagFromName`, `FlagName`), a flag list (`ParseFlagDelta`), the `Config` of what the loaded objects grant, `g_on` |
| `src/ext/extra_flags/runtime.cpp` (exe only) | `BeginFrame`, `LoadEntries`, `MaterialExt`, `StorageExt`, `LocationAccepts`, the real-flag changes and their undo |
| `src/ext/real_flags.h` | the compiler's 27 flag names and bits |
| `src/ext/extra_limits/extra_limits.{h,cpp}` | the limit vocabulary (`CategoryFromName`, `LimitOrdinalFromName`, `CategoryOfSideMask`), the row names, the town's limits and history, `g_ready` |
| `src/ext/extra_limits/save_state.cpp`, `src/ext/state_codecs.cpp` | the codec and its registration (section 5) |
| `src/ext/extra_limits/runtime.cpp` (exe only) | `BeginFrame` (grow the ledger, patch recipes and buildings every ~600 frames for blocks that load late, bind merchants and markets, copy the limits into the ledger), the row styling, `OrdinalOfMaterial`, `RowIndex` |
| the five game files of section 3, `gameupdateloop.cpp`, `gameupdateloop_load.cpp` | the flag seams and `BeginFrame()` |
| `src/game/Entity/citizenbehavior.cpp` | `CountResources`: the count loop runs over the whole ledger, and each side-flag good's stock is added to its extra row |
| `src/game/Game/citizenlist_serialize.cpp` | the Serialize rule of section 5 |
| `src/game/Dialog/resourcelimitui.cpp`, `statusbarui.cpp`, `townhallui.cpp`, `townhall_helpers.cpp` | the rows (section 4); in `statusbarui.cpp` also `FindNamed`: the controller's own container is searched first, and `StatusBarExtras` is called from `OnOpened` |
| `src/game/Dialog/toolui.cpp` | one call after the controllers of a `UIDescription` window: `AddLimitsWindowRows` (section 4) |
| `src/game/Component/tradecomponent*.cpp`, `TradeComponent.h`, `src/game/Dialog/tradeui*.cpp` | the merchants' tests and the Purchase tab's groups: `ExtSyncBuyOrders` (the post's orders brought up to the groups), the table grown in `TradeUI` and the clamp in `RefreshOrderDisplay` for a save with more orders than the dialog has rows |
| `src/game/Work/marketwork.cpp` | the market's stocking list (`MarketPlan`) |
| `src/ext/registry.{h,cpp}`, `tools/ext_icons/extraflagslimits.py`, `ExtensionsSprites.rsc`, `ext_sprites_data.h` | the row and its icon (programmer art) |
| `tests/unit/ext_extra_flags_test.cpp`, `ext_extra_limits_test.cpp`, `ext_extra_limits_stock_stub.cpp`, `sources.cmake` | the tests (section 8) |

## 7. Behaviour notes, and what is not covered

* **Off is retail.** Every seam tests `g_on` or `g_ready` first; with the row off, or on under the faithful profile (forced off), the
  ledger is 21 entries and the edited sites are retail's own.
* **The group marker.** An appended goods group or market entry has the flag word `0x80000000 | category`. It counts as one only
  with the row ready, nothing else above the category byte and a category below 21 (`IsExtraGroup`), so a real mask that carries
  bit 31 (a mod's "any good") is matched by retail's `mask & flags` in every state.
* **The Status Bar.** Every element lookup in `StatusBarUI::OnOpened` (`FindNamed`) searches the controller's own container first and
  then the whole dialog, because a dialog can hold two status bars that name their elements alike (a mod's small bar on the minimized
  page); a name the container does not hold (the status icons and the title) is found dialog-wide as before. With one status bar the
  result is retail's, as no retail name occurs twice. The `numberCustom10` to `numberCustom30` labels, which retail never looks up,
  go through the same lookup (`FindOwnNumber`).
* **Additive stock.** A side-flag good counts in its retail category and in its extra one. Retail's per-transaction counters
  (consumed, produced) are not kept for the extra rows: only `currentCount`, `previousCount` and `maxCount` are.
* **Late-loading blocks.** The recipe and building patches run on the first frame and are checked every 600 frames, but a check walks
  the loaded resources only when the game's table of them has changed since the last walk (`src/ext/rescan_stamp.h`: its entry
  count or its clean generation). The walk had been a brief hitch about every ten seconds on a big mod set, and with the stamp it
  is gone (seen in a game, 2026-11-28). A block that loads later is patched within about ten seconds of loading. Goods are looked
  up by path when first counted.
* The happiness goods mask is a separate `u32` test (`happinesscomponent.cpp`); a side flag does not reach it.
* Retail's per-category pickers (`ef40`'s five category bits) are untouched: the side flags are storage categories, not item categories.
* A construction site takes a cost material that has only a side flag (`SiteExt`). Seen in a running game on Windows (2026-10-26, 2026-11-28):
  a barn built with a good that has only a side flag as its cost, and a building whose cost is a good flagged `Custom30`.
* **Map Data Views.** `ext.map_overlays`' resource pickers and its Production, Consumption and Stock views match a good by its side
  mask too (`MaterialExt`), with one category per side flag a loaded good carries (`Custom10`..`Custom30`).

## 8. Tests, verified and not verified

* VERIFIED in a running game (Windows, a test mod written only in `.rsc` and compiled with `/extraflags`):
  * Flags: a good made only `Custom14` by a replacement line goes into barns and not stockpiles, houses have no fuel for it, the
    citizens carry it with the flag added to their storage, a good derived from the first behaves the same, and a market and a trading
    post take it.
  * Limits: a workshop's recipe moved to `Custom14` is gated by that limit in the workshop's window and in the Town Hall; a
    herbalist's spinner shows and follows `Custom17`; a market stocks a `Custom14` good and a trading post's boat sells and buys it;
    the limit values set in the game are kept through a save and reload.
  * The same package loaded in the retail game plays as vanilla.
* The log only: `Custom16` on one of a Tailor's three recipes (`1 of 3 recipe(s) gated by another category`).
* Unit (`tests/unit/ext_extra_flags_test.cpp`, `ext_extra_limits_test.cpp`): the flag vocabulary and `ParseFlagDelta`, the `Config`
  (masks and real changes, a path that is added twice), the entry text helpers; the limit names and ledger rows, the town's limits
  (clamped, reset), the save-tail codec (round trip, defaults, damaged payloads, history), the state travelling in the tail. The
  engine glue (`runtime.cpp` and the seams) is not unit tested.
* Seen in a running game on Windows (2026-11-28): goods stored under the new flags and the limit values survive a save and reload; a forester
  with no entry follows its goods' category (its limit spinner shows it, it gates, and it is the same after a reload) and a vanilla forester
  keeps its own limit.
* Seen in a running game on Windows with MegaMod's own UI files (2026-12-06): the Town Hall, the Limits window and the full and the small
  Status Bar with the row off (retail rows only, the standard names and icons) and on (the extra rows, names and icons; the small bar
  scrolls down to the 21 extra numbers). The small bar first stopped at `Custom9` under MegaMod, because its table's path is lower case
  there; the comparison now ignores the case.
* Seen in a game log on Windows with `ext.stream_cache` on (its default) and the save locking this row on: a MegaMod load served
  365,109 of 379,536 resource loads from the stream cache (the other 14,427 were too big to record) and the extension found
  1616 resources carrying entries and 21 side flags in use. The entries are read from the loaded object's `_refs`, which the
  serializer fills from the stream, so a cache-served object carries them. The same save loaded with `ext.stream_cache=0` (the log has no stream cache lines) found the
  same 1616 resources and 21 side flags.
* Seen in a running game on Windows: a MegaMod town played to year 7 across six saves, each reloaded to continue, with the row on.
  MegaMod's goods lose real flags and gain the new ones in these runs.
* Seen in a running game on Windows: the latest save of that town (written with the row on) loaded in the retail game with the new MegaMod
  build and was resaved. Play after loading, and the resaved file in this build, were not checked; with this much flag rearranging the save
  is not claimed fully compatible.
* NOT VERIFIED in a running game: the own-limit patch of a fishing dock, a herbalist (by its goods), a hunter, a crop field, a livestock pen and an orchard. MegaMod has no
  object of those kinds that uses a flag the retail game lacks, so there is nothing to try them with (a forester and a herbalist's spinner are
  the ones it has).
* NOT RUN: the Windows gate, the resave gate (and no resave golden for this class C row yet), the stress town (hook rule 6).
