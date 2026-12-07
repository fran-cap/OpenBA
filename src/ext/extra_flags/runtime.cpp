// src/ext/extra_flags/runtime.cpp -- ext.extra_flags_limits' game glue (NOT RETAIL; exe only)
//
// docs/extensions/handins/EXTRAFLAGSLIMITS.md. Once per frame (GameUpdateLoop::Update) it reads the row
// and, every ten seconds when the loaded resources have changed, the flag entries of the goods, storages
// and storage locations that have loaded since (object_entries.h). The side masks are found by the
// resource's path the first time a material or a storage is asked about, and cached per object until the
// epoch changes (a new game, a load, a reload). The objects of a game keep their addresses, and the cache
// is dropped before the next game's resources load.

// The runtime type headers first (moddialog.cpp's note: Volume.h's Rectangle).
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/String.h"
#include "system/Filename.h"
#include "Component/Description.h"
#include "Component/RawMaterialDescription.h"
#include "Component/StorageComponent.h"
#include "Component/BuildComponent.h"
#include "Component/BuildDescription.h"
#include "Component/ComponentDescription.h"
#include "Component/StorageLocationComponent.h"
#include "Component/StorageLocationDescription.h"
#include "Component/StorageDescription.h"
#include "Entity/ComponentEntity.h"
#include "Entity/EntityList.h"
#include "Game/GameUpdateLoop.h"

#include "ext/extra_flags/extra_flags.h"
#include "ext/rescan_stamp.h"
#include "ext/registry.h"
#include "ext/object_entries.h"

#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Not `printf`: the release build strips that (src/app/log_strip.h). The trace stays on stderr.
#define XLOG(...) std::fprintf(stderr, __VA_ARGS__)

namespace Ext {
namespace ExtraFlags {

namespace {

uint32_t s_epoch = ~0u;
Config   s_config;
std::unordered_set<const void*> s_read;           // the descriptions whose entries were read this epoch
std::unordered_map<const void*, uint32_t> s_mask;   // a resource -> the side mask its path grants (0 = none)
// What an entry can change of a description's own flags: the flags of a material, the accept mask of a
// storage, or the accept mask of a storage location.
enum class FlagField { Material, Storage, Location };
struct Changed {
    ::Object::External* desc;
    FlagField field;
    uint32_t original;
};
std::vector<Changed> s_stripped;  // the descriptions whose own flags the table changed, with their values
std::unordered_set<const void*> s_touched;  // the descriptions already looked at this epoch (changed or not)
int s_framesToScan = 0;
Ext::ResourceStamp s_stamp;   // the loaded resources of the last walk (rescan_stamp.h)
std::mutex s_lock;  // the pathfinding workers may ask too (ext.path_workers); only while the row is on

std::string PathOf(const ::Object::External* e) {
    const System::Filename path = e->GetPath();
    return path._data != nullptr ? ObjectEntries::NormalizePath(path._data) : std::string();
}

// True when the game has loaded or dropped resources since the last walk. The stamp is taken here.
bool NewResources(Ext::ResourceStamp& stamp) {
    const ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return true;
    }
    const int32_t count = static_cast<int32_t>(factory->_resources._count);
    const int32_t generation = static_cast<int32_t>(factory->_generation);
    if (!stamp.Changed(count, generation)) {
        return false;
    }
    stamp.Take(count, generation);
    return true;
}

uint32_t ExtOf(const ::Object::External* e) {
    if (e == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> hold(s_lock);
    const auto hit = s_mask.find(e);
    if (hit != s_mask.end()) {
        return hit->second;
    }
    const uint32_t mask = s_config.MaskOf(PathOf(e));
    s_mask.emplace(e, mask);
    return mask;
}

uint32_t FieldTypeId(FlagField f) {
    switch (f) {
        case FlagField::Material: return RawMaterialDescription::TypeId();
        case FlagField::Storage:  return StorageDescription::TypeId();
        default:                  return StorageLocationDescription::TypeId();
    }
}

uint32_t* FieldOf(::Object::External* e, FlagField f) {
    switch (f) {
        case FlagField::Material: return &static_cast<RawMaterialDescription*>(e)->_flags;
        case FlagField::Storage:  return &static_cast<StorageDescription*>(e)->_rawMaterialFlags;
        default:                  return &static_cast<StorageLocationDescription*>(e)->_locationType;
    }
}

constexpr FlagField kFields[] = { FlagField::Material, FlagField::Storage, FlagField::Location };

// The descriptions a mod's table changes: "-all" clears their own flags, "-Name" removes one, a bare real
// name adds one (Config::RealFlagsOf). A material's flags, a storage's accept mask and a storage location's
// mask are the three: so the retail counters, fuel burn and storage tests see the new flags, not the file's.
// The originals are put back when the game ends or the row is off. A description is only touched or restored
// while the factory still holds it.
void RestoreFlags() {
    if (!s_stripped.empty()) {
        ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
        if (factory != nullptr) {
            for (const FlagField field : kFields) {
                const uint32_t tid = FieldTypeId(field);
                const ::Object::External* prev = nullptr;
                int guard = 0;
                while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
                    for (const Changed& c : s_stripped)
                        if (c.desc == prev && c.field == field
                                && ::Object::IsDerivedFromNullSafe(prev, tid)) {
                            *FieldOf(c.desc, field) = c.original;
                            break;
                        }
                }
            }
        }
        s_stripped.clear();
    }
    s_touched.clear();
}

// A storage copies its description's accept mask when it is built, and the copy is saved with the game; so a
// storage that already stands (the start town's, one built before the table was applied) keeps the file's
// mask unless the same change is made to it. The change is the same function of the old mask on both sides,
// so it can be made again (a save loaded with the row on holds masks that are already changed) and gives the
// same result. The accept mask retail gives a construction site that has started: the ordinary flags of every
// material its building costs (BuildComponent state 1). Worked out from the materials as they are now, so the
// table's changes to them are in it.
bool SiteRealMask(StorageComponent* storage, uint32_t& mask) {
    ComponentEntity* entity = storage->_entity.Get();
    if (entity == nullptr) {
        return false;
    }
    BuildComponent* site = entity->FindComponent<BuildComponent>();
    if (site == nullptr || site->IsBuildComplete()) {
        return false;
    }
    Description* d = site->_description;
    if (!::Object::IsDerivedFromNullSafe(d, BuildDescription::TypeId())) {
        return false;
    }
    const BuildDescription* build = static_cast<const BuildDescription*>(d);
    mask = 0;
    for (int i = 0; i < build->_costCount; ++i) {
        const ComponentDescription* cost = build->_costs[i].material;
        if (cost == nullptr) {
            continue;
        }
        for (int k = 0; k < cost->_subDescCount; ++k) {
            Description* child = cost->_subDescs[k];
            if (child->Type() != RawMaterialDescription::TypeId()) {
                continue;
            }
            if (::Object::IsDerivedFromNullSafe(child, RawMaterialDescription::TypeId()))
                mask |= static_cast<RawMaterialDescription*>(child)->_flags;
            break;
        }
    }
    return true;
}

int ApplyToStorages() {
    GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_entityList == nullptr) {
        return 0;
    }
    const EntityList* list = game->m_entityList;
    int changed = 0;
    const int count = list->masterArray._size;
    for (int i = 0; i < count; ++i) {
        ComponentEntity* entity = list->masterArray._data[i].Get();
        if (entity == nullptr) {
            continue;
        }
        StorageComponent* storage = entity->FindComponent<StorageComponent>();
        if (storage == nullptr || storage->_description == nullptr) {
            continue;
        }
        // A site that has started holds the mask retail worked out from its materials, not its building's
        // storage flags: the table's change to those flags must not be made to it (it took Lumber's Custom0
        // out of a Pottery's site and put Custom6 in, every ten seconds, so the lumber was never fetched). It
        // gets the mask retail would give it now, which also mends a site whose mask an earlier run spoiled.
        uint32_t siteMask = 0;
        if (SiteRealMask(storage, siteMask)) {
            if (storage->capacity > 0 && siteMask != storage->rawMaterialFlags) {
                storage->rawMaterialFlags = siteMask;
                ++changed;
            }
            continue;
        }
        const std::string path = PathOf(storage->_description);
        if (!s_config.TouchesRealFlags(path)) {
            continue;
        }
        const uint32_t now = s_config.RealFlagsOf(path, storage->rawMaterialFlags);
        if (now == storage->rawMaterialFlags) {
            continue;
        }
        storage->rawMaterialFlags = now;
        ++changed;
    }
    return changed;
}

void ApplyOwnFlags() {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    bool any = false;
    for (const Entry& e : s_config.entries) {
        any = any || e.addReal != 0 || e.removeReal != 0;
    }
    if (!any) {
        return;
    }
    for (const FlagField field : kFields) {
        const uint32_t tid = FieldTypeId(field);
        const ::Object::External* prev = nullptr;
        int guard = 0;
        while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
            if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
                continue;
            }
            if (s_touched.count(prev) != 0) {
                continue;
            }
            const std::string path = PathOf(prev);
            if (!s_config.TouchesRealFlags(path)) {
                continue;
            }
            s_touched.insert(prev);
            ::Object::External* d = const_cast<::Object::External*>(prev);
            uint32_t* flags = FieldOf(d, field);
            const uint32_t now = s_config.RealFlagsOf(path, *flags);
            if (now == *flags) {
                continue;
            }
            s_stripped.push_back({d, field, *flags});
            XLOG("[ExtraFlags] %s: own flags 0x%X -> 0x%X (compiled entries)\n", path.c_str(),
                static_cast<unsigned>(*flags), static_cast<unsigned>(now));
            *flags = now;
        }
    }
    const int storages = ApplyToStorages();
    if (storages > 0) {
        XLOG("[ExtraFlags] %d storage(s) standing had their accept mask changed (compiled entries)\n",
            storages);
    }
}

// The flags the loaded goods, storages and storage locations carry in their compiled entries
// (object_entries.h). Run again as more resources load, because a mod's blocks can load late. Returns the
// number of entries it added.
int LoadEntries() {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return 0;
    }
    std::lock_guard<std::mutex> hold(s_lock);
    int added = 0;
    for (const FlagField field : kFields) {
        const uint32_t tid = FieldTypeId(field);
        const ::Object::External* prev = nullptr;
        int guard = 0;
        while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
            if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
                continue;
            }
            if (!s_read.insert(prev).second) {
                continue;
            }
            std::vector<std::pair<std::string, std::string>> entries;
            ObjectEntries::Of(prev, entries);
            for (const auto& en : entries) {
                if (en.first != "_flags" && en.first != "_storageFlags") {
                    continue;
                }
                FlagDelta delta;
                if (!ParseFlagDelta(en.second, delta)) {
                    XLOG("[ExtraFlags] %s: '%s' is not a flag list\n", PathOf(prev).c_str(),
                        en.second.c_str());
                    continue;
                }
                s_config.Add(PathOf(prev), delta);
                ++added;
            }
        }
    }
    if (added > 0) {
        s_mask.clear();   // the masks cached so far were worked out from fewer entries
        uint32_t used = 0;
        for (const Entry& e : s_config.entries) {
            used |= e.mask;
        }
        int flags = 0;
        for (int b = 0; b < kFlags; ++b) {
            flags += (used >> b) & 1u;
        }
        XLOG("[ExtraFlags] %d resource(s) carry flags, %d side flag(s) in use\n",
            static_cast<int>(s_config.entries.size()), flags);
    }
    return added;
}

}  // namespace

uint32_t MaterialExt(const RawMaterialDescription* material) {
    return ExtOf(material);
}

uint32_t PathExt(const std::string& normalisedPath) {
    if (!g_on) {
        return 0;
    }
    std::lock_guard<std::mutex> hold(s_lock);
    return s_config.MaskOf(normalisedPath);
}

bool PathTouchesRealFlags(const std::string& normalisedPath) {
    if (!g_on) {
        return false;
    }
    std::lock_guard<std::mutex> hold(s_lock);
    return s_config.TouchesRealFlags(normalisedPath);
}

uint32_t StorageExt(const StorageComponent* storage) {
    return storage != nullptr ? ExtOf(storage->_description) : 0;
}

uint32_t SiteExt(const StorageComponent* storage) {
    if (storage == nullptr) {
        return 0;
    }
    ComponentEntity* entity = storage->_entity.Get();
    if (entity == nullptr) {
        return 0;
    }
    BuildComponent* site = entity->FindComponent<BuildComponent>();
    if (site == nullptr || site->IsBuildComplete()) {
        return 0;
    }
    Description* d = site->_description;
    if (!::Object::IsDerivedFromNullSafe(d, BuildDescription::TypeId())) {
        return 0;
    }
    const BuildDescription* build = static_cast<const BuildDescription*>(d);
    uint32_t mask = 0;
    for (int i = 0; i < build->_costCount; ++i) {
        const ComponentDescription* cost = build->_costs[i].material;
        if (cost == nullptr) {
            continue;
        }
        // the material's RawMaterialDescription, as AcceptsMaterial finds it
        for (int k = 0; k < cost->_subDescCount; ++k) {
            Description* child = cost->_subDescs[k];
            if (child->Type() != RawMaterialDescription::TypeId()) {
                continue;
            }
            if (::Object::IsDerivedFromNullSafe(child, RawMaterialDescription::TypeId()))
                mask |= ExtOf(child);
            break;
        }
    }
    return mask;
}

bool LocationAccepts(const RawMaterialDescription* material, const StorageLocationDescription* location,
                     const StorageLocationComponent* component) {
    const uint32_t wanted = MaterialExt(material);
    if (wanted == 0) {
        return false;
    }
    uint32_t offered = ExtOf(location);
    if (location == nullptr || location->_locationType == 0) {
        // Retail falls back to the owner storage's mask when the location names none: so does the side mask.
        if (component != nullptr && component->_entity.Get() != nullptr)
            offered |= StorageExt(component->_entity->FindComponent<StorageComponent>()) |
                       // a construction site: its cost materials' side flags
                       SiteExt(component->_entity->FindComponent<StorageComponent>());
    }
    return (wanted & offered) != 0;
}

void BeginFrame() {
    const uint32_t epoch = LockEpoch();
    if (epoch != s_epoch) {  // a new game, a load or a reload: other resources, maybe another file
        s_epoch = epoch;
        g_on = false;
        s_framesToScan = 0;
        s_stamp.Reset();
        RestoreFlags();
        std::lock_guard<std::mutex> hold(s_lock);
        s_config = Config();
        s_read.clear();
        s_mask.clear();
    }
    if (!Ext::Ext().extra_flags_limits) {                // class C: the game's locked value
        g_on = false;
        RestoreFlags();
        return;
    }
    if (--s_framesToScan <= 0) {   // a mod's resources that load late are caught within about ten seconds
        s_framesToScan = 600;
        if (NewResources(s_stamp)) {   // nothing loaded since the last walk: nothing new to find
            LoadEntries();
            g_on = !s_config.Empty();
            if (g_on) {
                ApplyOwnFlags();
            }
        }
    }
    g_on = !s_config.Empty();
}

}  // namespace ExtraFlags
}  // namespace Ext
