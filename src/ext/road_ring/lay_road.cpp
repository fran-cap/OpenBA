// src/ext/road_ring/lay_road.cpp -- lay_road.h
#include "ext/road_ring/lay_road.h"

#include "Component/ComponentDescription.h"
#include "Component/CreateRoadDescription.h"
#include "Component/DecalDescription.h"
#include "Component/MapDescription.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/WorldGeometry.h"
#include "graphics/Material.h"

namespace Ext {

bool RoadFits(const MapCell& cell) {
    return (Bits(PathBitOf(cell.terrainType)) & Bits(PathBits::NoRoad)) == 0 && cell.blocker == nullptr;
}

bool LayRoad(const ComponentDescription& road, int cell) {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    const CreateRoadDescription* kind = road.FindDescription<CreateRoadDescription>();
    const DecalDescription* decal = road.FindDescription<DecalDescription>();
    const MapDescription* map = road.FindDescription<MapDescription>();
    if (kind == nullptr || decal == nullptr || map == nullptr) return false;
    if (game->m_game->cells.GetData()[cell].roadType <= kind->_index) return false;
    game->m_worldGeometry->StoreBatchMaterial(kind->_index, decal->_materials[0]);
    game->m_game->PlaceRoadCell(static_cast<uint32_t>(cell), kind->_index, static_cast<uint64_t>(cell), map->_cellType,
                                kind->_created);
    return true;
}

}  // namespace Ext
