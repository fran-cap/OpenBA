#pragma once
// ============================================================================
// src/ext/extra_flags/extra_flags.h -- ext.extra_flags_limits, the flags half
// (class C, default OFF; see CLASS C)
// NOT RETAIL. docs/extensions/handins/EXTRAFLAGSLIMITS.md. A storage accepts a material when the storage's
// mask and the material's RawMaterialFlags share a bit (StorageComponent::AcceptsMaterial and the finders'
// copies of the test). The mask is a u32 with 5 bits left and no way to name a new one in the kit's
// compiler. This extension adds 21 more flags, Custom10..Custom30, held OUT of those fields: a side mask
// per material and per storage.
//
// WHERE THE FLAGS COME FROM. A mod compiled with bacc's `/extraflags` carries them in its own objects
// (object_entries.h): a good's `_flags`, a storage's or a storage location's `_storageFlags`. Each entry is a
// flag list: "Custom12" adds a side flag, "-Fuel" removes a real flag, a bare real name ("Custom4", "Fuel")
// adds one. The author writes the field twice (the vanilla value, then the OpenBA value), the retail compiler
// keeps the first, and bacc writes the difference as the entry.
//
// WHAT IT DOES. While the row is active: wherever the game tests "material flags AND storage mask", the test
// also passes when the material's side mask and the storage's side mask share a bit. The sites are the
// storage's own accept test (StorageComponent::AcceptsMaterial, and so CanAdd), the route search's source
// test, the two finders' storage-location test and the pickup gate -- all of them the same shape. The real
// flags an entry removes or adds are changed in the description's own field (the retail counters, the fuel
// burn and the storage tests see them) and put back when the game ends. The 32-bit fields, the saves and the
// six description types are otherwise untouched.
//
// CLASS C. The side masks come from the descriptions, so this half has no per-town state; the row is class C
// because the limits half (ext.extra_limits) keeps the town's limits in the save tail. The row is locked for
// the game and recorded in the save (a pseudo-mod, DESIGN.md section 2): a town whose storages hold materials
// that only a side flag admitted would otherwise change behaviour with the file. With the row off or the
// faithful profile every seam is retail's test, one load and a not-taken branch.
//
// NOT COVERED. The happiness goods mask and the start-town counts (they are per real flag). (A construction
// site takes a cost material that has only a side flag: SiteExt, seen working in a game.)
//
// Standard C++ only here: tests/unit/ext_extra_flags_test.cpp links extra_flags.cpp on its own. The game glue
// (the lookup of loaded resources, the location test) is runtime.cpp (exe only).
// ============================================================================
#include <cstdint>
#include <string>
#include <vector>

namespace Object {
    class External;
}
class StorageComponent;
class StorageLocationComponent;
class StorageLocationDescription;
class RawMaterialDescription;

namespace Ext {
namespace ExtraFlags {

constexpr int kFlags = 21;           // Custom10..Custom30
constexpr int kFirstFlag = 10;       // Custom10 is the first (retail's compiler stops at Custom9)

// "Custom15" -> 5 (the bit of the side mask); -1 for any other text. Case-sensitive, like the hook's names
// were, so a name written in another case is not a flag.
int FlagFromName(const std::string& name);
std::string FlagName(int bit);       // 5 -> "Custom15"

// A flag list as a bacc /extraflags entry writes it ("-Fuel,-WoodFuel,Custom14,Custom4"):
// the side flags Custom10..30 (bit n = Custom<10+n>), the real flags added (a bare real name) and the real
// flags removed ("-Name"). False for an unknown name, a flag both added and removed, or an empty list.
// The code is standard C++ and unit-tested.
struct FlagDelta {
    uint32_t side = 0;
    uint32_t addReal = 0;
    uint32_t removeReal = 0;
};
bool ParseFlagDelta(const std::string& text, FlagDelta& out);

// ---- the flags the loaded objects carry -------------------------------------------------------------------
struct Entry {
    std::string path;     // lower case, '/' turned into '\\'
    uint32_t    mask;     // the side mask the path grants (every entry for the path, OR-ed)
    // "Fuel", "Custom4": real RawMaterialFlags bits (ext/real_flags.h) a material gains
    uint32_t    addReal = 0;
    uint32_t    removeReal = 0; // "-WoodFuel", "-Custom5": real bits a material loses (before the adds)
};
struct Config {
    std::vector<Entry> entries;
    bool Empty() const {
        return entries.empty();
    }
    // Adds what an object's entry grants and changes; a path that is already there gets both.
    void Add(const std::string& normalisedPath, const FlagDelta& delta);
    // The side mask a (normalised) path grants, or 0.
    uint32_t MaskOf(const std::string& normalisedPath) const;
    // The material's own flags after the entries: (own & ~removeReal) | addReal. Without an entry
    // for it, `own` comes back unchanged.
    uint32_t RealFlagsOf(const std::string& normalisedPath, uint32_t own) const;
    // True when an entry for the path changes the material's own flags (a real flag added or removed).
    bool TouchesRealFlags(const std::string& normalisedPath) const;
};

// ---- run time (the seams) ---------------------------------------------------------------------------------
// This frame: the row is active (the game's locked value) and some loaded object carries flags.
// Every seam tests it first.
extern bool g_on;

// GameUpdateLoop::Update, once per frame beside the other BeginFrame calls (runtime.cpp).
void BeginFrame();

// The side masks, found by the resource's path on first use and cached per object (0 = none). runtime.cpp.
uint32_t MaterialExt(const RawMaterialDescription* material);
// The side mask a (normalised) resource path grants, 0 when the row is off. Used by ext.extra_limits to find
// the category of the good a recipe makes. runtime.cpp.
uint32_t PathExt(const std::string& normalisedPath);
// True when the entries for the (normalised) resource path change the resource's own real flags; false when
// the row is off.
bool PathTouchesRealFlags(const std::string& normalisedPath);
uint32_t StorageExt(const StorageComponent* storage);
// The side mask a construction site's storage accepts: the side flags of the materials its building costs
// (retail ORs their ordinary flags into the site's mask when the site starts; this is the same for the side
// flags). 0 for any other storage, and once the building's labour is done. Worked out when asked, so a save
// loaded mid-construction needs nothing stored. runtime.cpp.
uint32_t SiteExt(const StorageComponent* storage);    // its description's mask

// The accept test of a storage location for a material: true when the material's side mask and the location's
// share a bit. The location's mask is its own description's when that description names a narrow mask, else
// (as retail falls back to the owner's StorageComponent flags) the owner storage's side mask too. Called only
// when the narrow test failed. runtime.cpp.
bool LocationAccepts(const RawMaterialDescription* material, const StorageLocationDescription* location,
                     const StorageLocationComponent* component);

}  // namespace ExtraFlags
}  // namespace Ext
