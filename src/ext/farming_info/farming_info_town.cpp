// ============================================================================
// src/ext/farming_info/farming_info_town.cpp -- ext.farming_info: the farm types and the fields of the town
// ============================================================================
// NOT RETAIL. docs/extensions/handins/FARMINGINFO.md. Read only: nothing here writes game state.
//
// The types are what the Town Hall's own Agriculture tab lists (TownHallUI::InitAgriculture): every
// ComponentDescription with a SelectDescription. A type is owned when it is in
// CitizenBehavior::availableFarmTypes (UpdateAgriculture's list, and the one the Crop, Orchard and Pasture
// boxes offer). The crop fields and orchards are the town's workplaces (the tree
// TownHallUI::UpdateInventory reads, each entity once); the pastures are the town's own pasture list.
// ============================================================================
#include "ext/farming_info/farming_info.h"
#include "ext/farming_info/farming_info_town.h"

#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"

#include "Component/ComponentDescription.h"
#include "Component/CropFieldComponent.h"
#include "Component/OrchardComponent.h"
#include "Component/MapComponent.h"
#include "Component/PastureComponent.h"
#include "Component/SelectDescription.h"
#include "Component/WorkPlaceComponent.h"
#include "Entity/CitizenBehavior.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Profession.h"
#include "Game/ProfessionList.h"

#include <unordered_set>

namespace Ext {
namespace FarmingInfo {

namespace {

// One field of the town: its entity, which section it is in, the type it holds and what it adds to a tally.
struct Field {
    ComponentEntity* entity = nullptr;
    int category = kCrop;
    const ComponentDescription* type = nullptr;
    int tiles = 0;
    int items = 0;   // plants, trees or animals
};

template <class F>
void ForEachWorkplace(CitizenBehavior* town, F&& visit) {
    GameUpdateLoop* loop = GameUpdateLoop::_singleton;
    if (loop == nullptr || loop->m_professionList == nullptr) return;
    ProfessionList* professions = loop->m_professionList;
    std::unordered_set<const ComponentEntity*> seen;
    const int profCount = professions->professions.GetSize();
    for (int p = 0; p < profCount; ++p) {
        Profession* key = professions->professions.GetData()[p];
        ProfessionBucket* node = town->workplacesByProfession._root;
        while (node != nullptr) {
            Profession* nodeKey = node->element.key;
            if (key < nodeKey) node = node->left;
            else if (key > nodeKey) node = node->right;
            else break;
        }
        if (node == nullptr) continue;
        const int count = node->element.entities._size;
        for (int i = 0; i < count; ++i) {
            ComponentEntity* entity = node->element.entities._data[i].Get();
            if (entity != nullptr && seen.insert(entity).second) visit(entity);
        }
    }
}

std::vector<Field> Fields() {
    std::vector<Field> out;
    GameUpdateLoop* loop = GameUpdateLoop::_singleton;
    if (loop == nullptr || loop->m_citizenList == nullptr) return out;
    CitizenBehavior* town = loop->m_citizenList;
    ForEachWorkplace(town, [&](ComponentEntity* entity) {
        if (CropFieldComponent* crop = entity->FindComponent<CropFieldComponent>()) {
            if (crop->hasCrop && crop->cropDescription != nullptr) {
                // The squares of the grid, and the plants standing on them (the slots with a planted entity).
                int planted = 0;
                for (int i = 0; i < crop->slots._size; ++i) {
                    if (crop->slots._data[i].entity.Get() != nullptr) ++planted;
                }
                out.push_back(Field{entity, kCrop, crop->cropDescription, crop->slots._size, planted});
            }
        }
        if (OrchardComponent* orchard = entity->FindComponent<OrchardComponent>()) {
            if (orchard->treeType != nullptr) {
                // The squares the plot takes up (its footprint, width x height), not its tree slots (a tree
                // to every spacingX x spacingY squares): the slot count is the fallback when the footprint
                // is not there.
                int tiles = orchard->slotCount;
                if (const MapComponent* map = entity->FindComponent<MapComponent>()) {
                    const int w = map->tileX1;
                    const int h = map->tileY1;
                    if (w > 0 && h > 0) tiles = w * h;
                }
                // The trees standing: the slots with a tree bound (a plot just placed has its positions, no
                // tree).
                int planted = 0;
                for (int i = 0; i < orchard->slotCount; ++i) {
                    if (orchard->slots[i].state == OrchardSlotState::Planted) ++planted;
                }
                out.push_back(Field{entity, kOrchard, orchard->treeType, tiles, planted});
            }
        }
    });
    for (int i = 0; i < town->pastures._size; ++i) {
        PastureComponent* pasture = town->pastures._data[i].Get();
        if (pasture == nullptr || pasture->livestockType == nullptr) continue;
        ComponentEntity* entity = pasture->_entity.Get();
        if (entity == nullptr) continue;
        int tiles = 0;   // the pasture's plot, width x height, as the game's own capacity rule reads it
        if (const MapComponent* map = entity->FindComponent<MapComponent>()) {
            if (map->tileX1 > 0 && map->tileY1 > 0) tiles = map->tileX1 * map->tileY1;
        }
        out.push_back(Field{entity, kPasture, pasture->livestockType, tiles, pasture->animals._size});
    }
    return out;
}

}  // namespace

std::vector<Entry> ListTypes() {
    std::vector<Entry> out;
    GameUpdateLoop* loop = GameUpdateLoop::_singleton;
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (loop == nullptr || loop->m_citizenList == nullptr || factory == nullptr) return out;

    // Every farm type, in the factory's order (the Agriculture tab's), then grouped by section.
    std::vector<Entry> all;
    const uint32_t descId = ComponentDescription::TypeId();
    const ::Object::External* found = factory->FindNext(descId, nullptr);
    while (found != nullptr) {
        if (::Object::IsDerivedFromNullSafe(found, descId)) {
            const ComponentDescription* desc = static_cast<const ComponentDescription*>(found);
            for (int j = 0; j < desc->_subDescCount; ++j) {
                ::Object::Base* sub = desc->_subDescs[j];
                if (sub == nullptr || !::Object::IsDerivedFromNullSafe(sub, SelectDescription::TypeId())) {
                    continue;
                }
                const int group = static_cast<int>(static_cast<SelectDescription*>(sub)->_group);
                if (ValidCategory(group)) {
                    Entry e;
                    e.type = desc;
                    e.category = group;
                    all.push_back(e);
                }
                break;
            }
        }
        found = factory->FindNext(descId, found);
    }
    for (int c = 0; c < kCategoryCount; ++c) {
        for (Entry& e : all) {
            if (e.category == c) out.push_back(e);
        }
    }
    return out;
}

void Count(std::vector<Entry>& out) {
    GameUpdateLoop* loop = GameUpdateLoop::_singleton;
    if (loop == nullptr || loop->m_citizenList == nullptr) return;
    CitizenBehavior* town = loop->m_citizenList;
    for (Entry& e : out) {
        e.owned = false;
        e.tally = Tally();
        for (int i = 0; i < town->availableFarmTypes._size; ++i) {
            if (town->availableFarmTypes._data[i] == e.type) {
                e.owned = true;
                break;
            }
        }
    }
    for (const Field& f : Fields()) {
        for (Entry& e : out) {
            if (e.category == f.category && e.type == f.type) {
                AddField(e.tally, f.tiles, f.items);
                break;
            }
        }
    }
}

std::vector<ComponentEntity*> FieldsOf(const ComponentDescription* type, int category) {
    std::vector<ComponentEntity*> out;
    for (const Field& f : Fields()) {
        if (f.category == category && f.type == type) out.push_back(f.entity);
    }
    return out;
}

}  // namespace FarmingInfo
}  // namespace Ext
