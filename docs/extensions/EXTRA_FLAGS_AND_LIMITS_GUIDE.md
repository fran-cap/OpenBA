# Extra Flags and Limits: a guide

This guide explains the OpenBA extension **Extra flags and limits**: 21 more storage flags and 21 more limit categories, named
`Custom10` to `Custom30`, that a mod can use besides the retail game's own set. It is for players who want to know what the extension
does, and for mod authors who want to use it. This extension is on the Extensions window's Experimental tab: it is new, and it only works with mods compiled by bacc. Details and code notes are in `handins/EXTRAFLAGSLIMITS.md`.

---

## 1. The idea in five minutes

**Flags decide who can hold what.** Every good (a "raw material") carries flags such as `Wood`, `Grain` or `Custom4`. Every place that
stores goods carries a list of flags too: a barn, a stockpile, a market, a trading post, and each citizen's own small storage. A place
accepts a good when the two share a flag. **Limits decide when production stops.** A workshop keeps working until the town holds as
much of its category as the player's limit allows.

The retail game has room for ten new flags and ten new limits that a mod can name (`Custom0` to `Custom9`), and its compiler knows no
others. This extension adds 21 more of each, so a mod can sort its goods into more categories: furniture, household goods, metalware.

**Nothing happens until a mod uses them.** The extension adds the room. A mod fills it, by writing the new names in its own files. The
retail game plays the same mod as plain vanilla.

---

## 2. For players

* Switch on **Extra flags and limits** in the Extensions menu. It is off by default. It is locked for the town you start, and the limits
  you set are saved with it.
* Play a mod that ships the UI files for the new categories (MegaMod does). They supply the names, icons and rows. The new limits then
  show in the **Limits window**, the **Town Hall** (including its Graphs tab) and the **Status Bar**, and each can be set like the
  existing ones. A trading post that the mod prepares also lists the new goods categories on its Purchase tab. There is no separate mod
  to enable.
* With the extension off, those windows show only the retail rows, with the mod's usual names and icons, and the game behaves like
  vanilla. In the retail game the extra rows would do nothing: use the mod with OpenBA.
* A good that only a new flag admits is not a fuel and counts in no retail status number. The goods a game creates at the start (its
  starting stock) are counted by their real flags, so such a good has no starting stock.

---

## 3. For mod authors: write the field twice

A mod compiled with bacc's `/extraflags` names the new flags and limits in its own `.rsc` files. To give something a new flag, or to
make it **only** a new flag, write the field twice: the vanilla value first, which the retail game uses, then the value you want in
OpenBA.

```
RawMaterialFlags _flags = Fuel | WoodFuel;   // vanilla: what the retail game gets
RawMaterialFlags _flags = Custom14;          // OpenBA: only Custom14
```

The retail compiler keeps the first line and prints "Second definition skipped". bacc compiles the same value and also records the
second line. A limit works the same way:

```
ResourceLimit _resourceLimit = Fuel;       // vanilla
ResourceLimit _resourceLimit = Custom14;   // OpenBA: this recipe stops at the Custom14 limit
```

The first line must always be the right value for the retail game: on its own, the retail compiler would turn a good into one with no
flags, and a recipe's limit into `Log`.

| What | Where the two lines go |
|---|---|
| A good's flags | the good's `RawMaterialDescription`, `_flags` |
| What a barn, stockpile, market or trading post holds | its `StorageDescription`, `_storageFlags` |
| What a citizen can carry | `Template/Citizen.rsc`, its `storage` block, `_storageFlags` |
| What a trading post's boat sells, buys at full price and at a discount | each merchant's `_sellFlags`, `_wantFlags`, `_buyFlags` |
| What a market keeps stocked | each `_fillType` entry's `_flags` (keep its `_ratio`) |
| A recipe's production limit | each product's `_resourceLimit` |
| A crop field, forester, hunter, fishing dock, herbalist, livestock pen or orchard | its `_resourceLimit`. A forester, a fishing dock and a herbalist that name none follow their goods: when every good they gather carries a `Custom10` to `Custom30` flag of one category, that category is their limit. A building whose goods have no such flag, or are in different categories, keeps the limit it was compiled with. |

A block that starts from another inherits the flags and the new flag together; if it writes its own `_flags`, it has only its own.

**Give the flag to everything on the route.** A good only moves if every place on its route accepts it: the barns, the citizens (the
one most easily forgotten), a market and a trading post that should trade it.

Compile and package with bacc, with the option on (`bacc /build ... /extraflags`, then `bacc /mod ... /extraflags`). bacc's own guide,
`docs/EXTRAFLAGS_GUIDE.md` in its repository, explains the writing, the compiling and the packaging step by step. Package with bacc's
`/mod`: the retail tool drops these objects from the package.

---

## 4. The UI files

A mod that wants the new categories shown ships the standard rows and names for the 31 categories (`Custom0` to `Custom30`): the Limits
window, the Town Hall (Production tab and Graphs tab), the Status Bar and a small status bar, with a name and an icon for each. MegaMod
ships them in its own `Dialog` and `Template` files. `OpenBAExtraLimitsUI` is the standalone example of the same file set, for another mod
author to read or to merge into the UI files of their own mod (its `gen_limits_ui.py` generator is not part of the game). The extension
does not draw the windows; it fills in what a file cannot (the stock of each row, the rows a Town Hall template leaves out, a workshop's
own limit row, the Purchase tab's rows). A mod's goods and storages carry their flags themselves; the UI files carry none.

### Two sets, one mod

The mod's files describe the **standard** layout: the retail rows only. What the extension adds when it is on:

* **Names and icons.** `Dialog/NewLimitStringTable.rsc` and `Dialog/NewLimitSpriteSheet.rsc` are the standard set. Next to each sits a
  twin named `<File>Extra.rsc` (`NewLimitStringTableExtra.rsc`, `NewLimitSpriteSheetExtra.rsc`): the new names and icons. With the
  extension on, the texts of a string table are replaced by those of its twin, by key, and the contents of a sprite sheet are traded with
  its twin's. With it off, a twin is never read. Requirements, checked at load (a failure is written to the log and the swap is skipped):
  every key of an Extra table exists in the standard one, and the two sheets list the same sprite names in the same order.
* **Rows.** The extra rows are not in the standard windows. They are pieces the mod ships (listed in its manifest so the compiler keeps
  them) and the extension finds by name: the groups `limit21` to `limit41` and the rows `resourceLimitExtraLimitN` /
  `resourceLimitConfigCustomN` (Town Hall and Limits window), `groupExtraLimitN` in `tableSmall` (small Status Bar) and `tableExtraStats`
  (full Status Bar). With the extension on it appends them to the window's tables; with it off the table is hidden or never extended.
  A mod that wants the extra rows follows these names.

---

## 5. If something does not work

OpenBA's log (`standalone_error.log`) says what the extension read:

| Log line | Meaning |
|---|---|
| `[ExtraFlags] N resource(s) carry flags, M side flag(s) in use` | the goods and storages whose entries were read |
| `[ExtraFlags] <path>: own flags 0x.. -> 0x.. (compiled entries)` | a real flag an entry changed |
| `[ExtraLimits] <path>: N of M recipe(s) gated by another category` | a workshop whose recipes follow a new limit |
| `[ExtraLimits] <path>: limit row A -> B (the compiled object)` | a building's own limit moved to a new category |
| `[ExtraLimits] N merchant(s) deal in extra flags` and `N market(s) keep extra flags stocked` | trade and market lists read |

| What you see | Likely cause |
|---|---|
| Nothing changes | The extension is off, or the mod was compiled without `/extraflags`. |
| A good never leaves where it is made | A holder on the route, usually the citizens, lacks the flag. |
| The new rows have no names or icons | The mod that supplies the UI files is not loaded. |
| The new rows or names do not show | The extension is off (the windows show only the retail rows then). |
| `[ExtraLimits] ... Extra set` lines name a problem | A twin file breaks the two requirements above; the standard set stays. |
| A store still holds the good | Goods already stored stay when the rules change; only new goods follow them. |

---

## 6. Honest status

| Piece | Status |
|---|---|
| New flags on goods, barns, stockpiles, citizens, a market, a trading post | Seen working |
| A good that only a new flag admits, and a good derived from another | Seen working |
| A workshop's limit, in its window and in the Town Hall | Seen working |
| A herbalist's limit and its limit spinner | Seen working |
| One recipe of several gated by its own limit | Seen applied in the log only |
| A boat selling and buying new-flag goods, a market stocking them | Seen working |
| The same mod in the retail game | Seen working: plain vanilla |
| A forester's limit, and a forester following its goods | Seen working |
| A hunter's, fishing dock's, crop field's, livestock pen's and orchard's own limit, and a fishing dock's and herbalist's following their goods | Built, not looked at in a game: no mod object uses a new flag in these |
| A building whose cost is a good that has only a new flag | Seen working |
| The limits you set, through a save and reload | Seen working |
| The Town Hall, the Limits window and the full and small Status Bar, with MegaMod's own UI files, extension off and on | Seen working |
| A MegaMod town played to year 7 across six saves, each reloaded to continue, extension on | Seen working |
| The entries of cached resources, with the game's resource cache on (its default) and off | Seen in the log: the same 1616 resources found with the cache on (365,109 loads from it) and off |
| A save with goods stored under the new flags, reloaded in OpenBA | Seen working |
| The same save in the retail game | Loaded and resaved without trouble; play after loading not checked, so not claimed fully compatible |
