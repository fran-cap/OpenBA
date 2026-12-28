// ============================================================================
// tests/unit/removal_field_test.cpp -- RemovalTool::CanRemoveField against its three parts
// ============================================================================
// RemovalTool::Draw asks FieldDrag, IsFieldTarget and FieldCellPasses (Player/removal_preview.h)
// instead of retail's member 0x1401048a0. Both bodies are the real ones (tool_base_path.cpp, linked),
// over random remover templates, type lists, entities and cells, with the real Map::TestPlacement
// under them. docs/extensions/handins/CACHE_DIALOGS.md
// ============================================================================
#include "unit.h"
#include "Player/RemovalTool.h"
#include "Player/removal_preview.h"
#include "Component/ComponentDescription.h"
#include "Component/CreateDragDescription.h"
#include "Component/CreateRemovalDescription.h"
#include "Component/DestroyComponent.h"
#include "Component/NaturalResourceComponent.h"
#include "Component/StateMachineComponent.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/WorldGeometry.h"
#include "object/TypeInfo.h"

#include <cstdint>
#include <cstring>
#include <random>

namespace {
::Object::Base* NoObject() { return nullptr; }
::Object::Base* NoObjectInPlace(void*) { return nullptr; }
}  // namespace

// The type records tool_base_path.cpp reads; their classes' translation units are not linked. The ids
// stay 0xFFFFFFFF (no Factory::Startup in the unit build): descriptions and components are never
// searched for each other's types, so the two that matter here need not differ.
::Object::BaseTypeInfo DestroyComponent::_typeInfo("DestroyComponent", "Component", nullptr, &NoObject,
                                                   &NoObjectInPlace);
::Object::BaseTypeInfo StateMachineComponent::_typeInfo("StateMachineComponent", "Component", nullptr, &NoObject,
                                                        &NoObjectInPlace);
::Object::BaseTypeInfo NaturalResourceComponent::_typeInfo("NaturalResourceComponent", "Component", nullptr,
                                                           &NoObject, &NoObjectInPlace);
::Object::BaseTypeInfo CreateDragDescription::_typeInfo("CreateDragDescription", "Description", nullptr, &NoObject,
                                                        &NoObjectInPlace);

namespace {

uint32_t DragType(const void*) {
    return CreateDragDescription::TypeId();
}
uint32_t ResourceType(const void*) {
    return NaturalResourceComponent::TypeId();
}
uint32_t OtherType(const void*) {
    return 0x1234u;
}

// A vtable whose every slot answers one type id (only Type() is called).
struct Table {
    void* slots[64];
    explicit Table(uint32_t (*type)(const void*)) {
        for (void*& slot : slots) slot = reinterpret_cast<void*>(type);
    }
};

// Zeroed storage of a T whose constructor is not linked.
template <class T>
struct Raw {
    alignas(16) uint8_t bytes[sizeof(T)] = {};
    T* Get() { return reinterpret_cast<T*>(bytes); }
};

constexpr int kDim = 12;

struct World {
    Raw<GameUpdateLoop> loop;
    Raw<Map> map;
    Raw<WorldGeometry> geometry;
    Raw<MapCell> cells[kDim * kDim];
    int16_t heights[(kDim + 1) * (kDim + 1)] = {};
    Object::Factory factory;

    World() {
        map.Get()->size = kDim;
        map.Get()->cells._data = cells[0].Get();
        map.Get()->cells._size = kDim * kDim;
        geometry.Get()->_gridSize = kDim;
        geometry.Get()->_heightRowStride = kDim + 1;
        geometry.Get()->_heights.data = heights;
        geometry.Get()->_heights.size = (kDim + 1) * (kDim + 1);
        geometry.Get()->_heights.capacity = geometry.Get()->_heights.size;
        loop.Get()->m_worldGeometry = geometry.Get();
        loop.Get()->m_game = map.Get();
        GameUpdateLoop::_singleton = loop.Get();
        Object::Factory::_singleton = &factory;
    }
    ~World() {
        map.Get()->cells._data = nullptr;
        map.Get()->cells._size = 0;
        GameUpdateLoop::_singleton = nullptr;
        Object::Factory::_singleton = nullptr;
    }
};
static_assert(sizeof(Raw<MapCell>) == sizeof(MapCell));

}  // namespace

UNIT_TEST(removal_field_parts_equal_the_retail_member) {
    static Table dragTable(&DragType);
    static Table resourceTable(&ResourceType);
    static Table otherTable(&OtherType);
    std::mt19937 rng(1048);
    int wrong = 0, removable = 0, refusedByCell = 0, notTarget = 0, noDrag = 0;
    for (int round = 0; round < 3000; ++round) {
        World world;
        for (int16_t& height : world.heights) height = static_cast<int16_t>(rng() % 512);
        Raw<ComponentEntity> blocker;
        for (auto& raw : world.cells) {
            MapCell* cell = raw.Get();
            cell->terrainType = static_cast<PathType>(rng() % 8);
            cell->footprintCount = static_cast<uint8_t>(rng() % 4 == 0 ? 1 : 0);
            if (rng() % 3 == 0) *reinterpret_cast<ComponentEntity**>(&cell->blocker) = blocker.Get();
        }

        // The remover template: no drag description, one, or two that differ; or no template.
        Raw<CreateDragDescription> subs[4];
        Description* subList[4];
        const int subCount = static_cast<int>(rng() % 5);
        for (int i = 0; i < subCount; ++i) {
            CreateDragDescription* sub = subs[i].Get();
            *reinterpret_cast<void***>(sub) = rng() % 2 == 0 ? dragTable.slots : otherTable.slots;
            sub->_placeBits = rng() & 0xFFu;
            sub->_ignoreZones = rng() % 2 == 0;
            subList[i] = sub;
        }
        Raw<ComponentDescription> remover;
        remover.Get()->_subDescs = subList;
        remover.Get()->_subDescCount = subCount;

        Raw<ComponentDescription> kinds[4];
        ComponentDescription* removeTypes[3];
        const int typeCount = static_cast<int>(rng() % 4);
        for (int i = 0; i < typeCount; ++i) removeTypes[i] = kinds[rng() % 4].Get();
        Raw<CreateRemovalDescription> removal;
        removal.Get()->_removeResources = rng() % 6 != 0;
        removal.Get()->_remover = rng() % 8 != 0 ? remover.Get() : nullptr;
        removal.Get()->_removeTypes._data = removeTypes;
        removal.Get()->_removeTypes._size = typeCount;

        Raw<NaturalResourceComponent> components[3];
        Object::InternalPtr<Component> list[3];
        std::memset(static_cast<void*>(list), 0, sizeof(list));
        const int componentCount = static_cast<int>(rng() % 4);
        for (int i = 0; i < componentCount; ++i) {
            *reinterpret_cast<void***>(components[i].bytes) = rng() % 2 == 0 ? resourceTable.slots : otherTable.slots;
            *reinterpret_cast<uint8_t**>(&list[i]) = components[i].bytes;
        }
        Raw<ComponentEntity> raw;
        raw.Get()->_description = kinds[rng() % 4].Get();
        raw.Get()->_components._data = list;
        raw.Get()->_components._size = componentCount;

        Raw<RemovalTool> tool;
        tool.Get()->removalDesc = removal.Get();

        const CreateDragDescription* const drag = RemovalPreview::FieldDrag(removal.Get());
        for (int row = -1; row <= kDim; ++row) {
            for (int col = -1; col <= kDim; ++col) {
                ComponentEntity* entity = rng() % 8 != 0 ? raw.Get() : nullptr;
                const bool want = static_cast<uint8_t>(tool.Get()->CanRemoveField(&entity, col, row)) != 0;
                const bool target =
                    drag != nullptr && entity != nullptr && RemovalPreview::IsFieldTarget(removal.Get(), entity);
                const bool got = target && RemovalPreview::FieldCellPasses(drag, col, row);
                if (want != got) ++wrong;
                if (want) ++removable;
                else if (target) ++refusedByCell;
                else if (drag == nullptr) ++noDrag;
                else ++notTarget;
            }
        }
        removal.Get()->_removeTypes._data = nullptr;
        raw.Get()->_components._data = nullptr;
    }
    CHECK_EQ(wrong, 0);
    CHECK(removable > 1000);   // every arm is reached
    CHECK(refusedByCell > 1000);
    CHECK(notTarget > 1000);
    CHECK(noDrag > 1000);
}
