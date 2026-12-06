# The `@openba` entries: the format

An object that a mod compiles can carry extra values for OpenBA in its dependency list, one text entry per
value. `ext.extra_flags_limits` reads them to learn which of the 21 extra storage flags (`Custom10` to
`Custom30`) a good or a storage has, and which of the 21 extra limit categories a recipe or a building uses.
This page is the specification of that input. It does not depend on any tool: bacc writes the entries from a
mod author's second line, but any program, or a hand edit of the compiled object, that writes the same text
gives the same result. How to write a mod with bacc is in `EXTRA_FLAGS_AND_LIMITS_GUIDE.md`; what the
extension does with the values is in `handins/EXTRAFLAGSLIMITS.md`.

The retail game reads an object's dependency list and never uses entries of this kind, so a mod that carries
them plays as vanilla in the retail game.

## 1. The entry

```
@openba|<field>|<text>
```

* The entry is one string in the object's dependency list, next to the paths of the resources the object
  names. The prefix `@openba|` is exact (lower case); a string that does not start with it is an ordinary
  dependency and is skipped.
* `<field>` ends at the next `|`. It names a field of the object the entry is on (section 2). It is not empty.
* `<text>` is everything after that `|`, with leading and trailing white space removed. It is not empty, and
  may contain `|`.
* A string with no second `|`, an empty field or an empty text is not an entry and is skipped.
* All names are case-sensitive: `Custom14`, `Fuel`, `WoodFuel`, `_flags`.

Entries are read from the loaded object itself. The extension looks through the game's loaded resources
shortly after a game starts and again every few seconds when the set of loaded resources has changed (a mod's
blocks can load late), so an object that loads late is read when it appears.

## 2. The field

A field is either a plain name, or a list member:

```
_flags
_products[2]._resourceLimit
```

A list member is `<list>[<index>].<member>`: the list's name, a decimal index, a dot and one member name. One
level only: a member with `.`, `[` or `]` in it is not read. The index counts from 0 in the order the object's
own list has; an index past the end of the list is skipped.

| field | on | text | read as |
|---|---|---|---|
| `_flags` | a good (`RawMaterialDescription`) | a flag list | the good's side flags, and the real flags it gains or loses |
| `_storageFlags` | a storage (`StorageDescription`), a storage location (`StorageLocationDescription`) | a flag list | what the storage takes |
| `_products[N]._resourceLimit` | a `consumeproduce` block | a limit name | recipe N is gated by that category; it wins over the category its product's side flag names |
| `_resourceLimit` | a crop field, fishing dock, herbalist, hunter, forester, livestock pen or orchard | a limit name | the building's own limit number is replaced by that category's ledger row |
| `_resourceLimit` | a `ResourceLimitUIConfig` | a limit name | the limit spinner of the building's window shows that category |
| `_merchants[N]._sellFlags`, `_wantFlags`, `_buyFlags` | a trade description | a flag list | merchant N's lists gain side flags and gain or lose real flags |
| `_fillType[N]._flags` | a market | a flag list | each side flag gets a stocking entry of its own, with entry N's ratio; real flags are added or removed on entry N |

A field that is not in the table is skipped, and so is a known field on an object of another type.

## 3. A flag list

A flag list is names separated by commas. White space around a name is ignored, and an empty name (two commas
in a row, or a comma at the end) is skipped.

```
Custom12
-Fuel,-WoodFuel,Custom14
Custom4,Fuel
```

| name | meaning |
|---|---|
| `Custom10` to `Custom30` | adds that side flag (21 of them) |
| a real flag name, for example `Fuel` | adds that real flag |
| `-` and a real flag name, for example `-WoodFuel` | removes that real flag |

The real flag names are the 27 the kit's compiler knows: `Fruit`, `Vegetable`, `Protein`, `Grain`, `Edible`,
`Fuel`, `WoodFuel`, `CoalFuel`, `Tool`, `Wood`, `Stone`, `Iron`, `Health`, `Clothing`, `ClothingWarm`,
`Textile`, `Alcohol` and `Custom0` to `Custom9`. A side flag cannot be removed: `-Custom14` is not a name.

How a list is applied:

* The real flags a list removes are removed first, then the ones it adds are added: a good's flags after the
  entries are `(own & ~removed) | added`. The side flags are kept apart from the object's own flag field, so
  an entry never writes a side flag into a field that has no room for it.
* A list that names a flag both added and removed is refused as a whole.
* A list with an unknown name (a name in another case, `Custom31`, `-Custom14`, a typing mistake) is refused
  as a whole, and so is a list with no name in it. The object is then read as if it had no entry for that
  field.
* Several entries for one resource path are added together (the side flags and the real flags are OR-ed). A
  path is the resource's path, compared without regard to case or the direction of the slashes.

## 4. A limit name

A limit name is one of the 42 rows of the town's ledger:

| name | rows |
|---|---|
| `Log`, `Stone`, `Iron`, `Fuel`, `Tools`, `Food`, `Herbs`, `Clothing`, `Alcohol`, `Coal`, `Textile` | 0 to 10, retail's own |
| `Custom0` to `Custom9` | 11 to 20, retail's own |
| `Custom10` to `Custom30` | 21 to 41, the extension's |

Any other text is not a limit name, and the entry is skipped. When an object has more than one
`_resourceLimit` entry, the first one whose text is a limit name is used.

A good's side flag also counts as the limit category of the same name: a good that carries `Custom11` is
counted in the `Custom11` category, and a recipe that makes it is gated by it, unless the recipe's own
`_products[N]._resourceLimit` entry names another. A forester, a fishing dock and a herbalist that have no
`_resourceLimit` entry take the one category their goods share. A crop field, hunter, livestock pen and
orchard name no goods, and need the entry.

## 5. Inheritance

The extension reads the entries an object carries and nothing else: it does not follow a template to find
more. What a block that starts from another block (`Type name : "Template/Other.rsc:block"`) carries is
decided when the mod is compiled. bacc's guide says such a block gets the template's flags together with the
new flag, and has only its own when it writes the field itself.

## 6. What happens to an entry that cannot be used

Nothing stops the game. An entry that is not an entry, names a field the object does not have, has an index
past its list, or has text that does not parse (sections 3 and 4) is skipped, and the object behaves as it
would without it.

Only one case is reported. A `_flags` or `_storageFlags` entry whose text is not a valid flag list is written
to the log (`standalone_error.log`) as `[ExtraFlags] <resource path>: '<text>' is not a flag list`. The other
fields (`_resourceLimit`, the merchants' lists, a market's `_flags`) skip a bad entry without a message.
Each object is read once while a game runs, so a bad entry is reported once.

The log also says how much was read, for example `[ExtraFlags] 12 resource(s) carry flags, 5 side flag(s) in
use`, and one line for each `_resourceLimit` entry that changed a limit. A count lower than expected is the
way to see that something was not read.

With the row off, entries are not read at all, and the objects are the retail game's own.

## 7. Not covered

* A market's stocking list cannot gain a new entry from a second line. A side flag written on a `_fillType`
  entry is stocked at that entry's ratio.
* The happiness goods test (`_requiredTypes`) does not see the new flags.
* A save with goods stored under the new flags is seen working when reloaded in OpenBA. The same save in
  the retail game has not been checked.
* The own limit of a hunter, a crop field, a livestock pen, an orchard and a fishing dock has not been tried
  in a game: no mod object of those kinds uses a flag the retail game lacks.
* There is no check that a flag list on a storage matches the goods that should reach it. A good moves only
  when every place on its route takes it (the citizens' own storage, a barn, a market, a trading post), and
  `EXTRA_FLAGS_AND_LIMITS_GUIDE.md` lists them.
