// src/ext/road_ring/road_ring.cpp -- ext.road_ring (see road_ring.h)
//
// NOT RETAIL. docs/extensions/handins/ROADRING.md. The ring is worked out from the map each time the mouse comes to
// another building, and again a few times a second while it stays; nothing is kept but the cells to show.

#include "ext/road_ring/road_ring.h"

#include "ext/registry.h"
#include "ext/road_ring/lay_road.h"
#include "ext/road_ring/ring.h"
#include "ext/road_ring/under_mouse.h"

#include "Component/ComponentDescription.h"
#include "Component/CreateRoadDescription.h"
#include "Component/MapComponent.h"
#include "Component/MapDescription.h"
#include "Component/ToolbarDescription.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/PlayerToolManager.h"
#include "Game/WorldGeometry.h"
#include "Game/inputbindings.h"
#include "Player/RoadTool.h"
#include "Player/exe_bodies.h"
#include "input/Input.h"
#include "math/Math.h"
#include "volume/Volume.h"

#include <algorithm>
#include <vector>

namespace Ext {
namespace RoadRing {

namespace {

constexpr int kLookAgainFrames = 15;       // the town may change under a mouse that rests
constexpr size_t kTilesPerDraw = 1000;     // the overlay's vertices go through a buffer of a fixed size
constexpr uint32_t kFits = 0xff00ff00u;    // ARGB, the road tool's green and red
constexpr uint32_t kBlocked = 0xffff0000u;
constexpr int kTextFits = 0;               // the road tool's texts by what RoadTool::CalcCost gives
constexpr int kTextBlocked = 3;

// What the road tool shows and does while the mouse is on a building.
struct Ring {
    const RoadTool* tool = nullptr;            // whose; compared only
    const ComponentEntity* round = nullptr;    // the building under the mouse; compared only
    const ComponentEntity* pressed = nullptr;  // the one the mouse button went down on; compared only
    std::vector<int> fits;                     // the ring's cells a road can lie on
    std::vector<int> blocked;                  // and the ones it cannot
    int laid = 0;                              // how many of `fits` have no road as good yet: a click orders them
    int barFrom = 0;                           // the building's first and last cell, where the cost bar goes
    int barTo = 0;
    int age = 0;                               // frames since it was worked out

    bool AllBlocked() const { return fits.empty() && !blocked.empty(); }
};
// Never destroyed: Draw may still run on the render thread while statics are destroyed at exit.
Ring& g_ring = *new Ring;

Map& TownMap() { return *GameUpdateLoop::_singleton->m_game; }

// A bridge or a tunnel is on the cell, finished or not: a part of a road, no building.
bool HasPassage(const MapCell& at) {
    const ComponentEntity* standing = at.blocker.Get();
    if (standing == nullptr || standing->_description == nullptr) return false;
    const MapDescription* map = standing->_description->FindDescription<MapDescription>();
    if (map == nullptr) return false;
    const PathType type = static_cast<PathType>(map->_cellType);
    return type == PathType::Bridge || type == PathType::Tunnel;
}

bool Taken(int cell) {
    const MapCell& at = TownMap().cells.GetData()[cell];
    if (at.blocker != nullptr) return !HasPassage(at);
    return at.terrainType == PathType::Occasional || at.terrainType == PathType::Immovable;
}

bool Fits(int cell) { return RoadFits(TownMap().cells.GetData()[cell]); }

// The building the mouse is on and its cells; null when it is on none.
const ComponentEntity* BuildingUnderMouse(std::vector<int>& cells) {
    const Map& map = TownMap();
    const auto cellsOf = [&](const ComponentEntity* entity) {
        cells.clear();
        const MapComponent* place = entity != nullptr ? entity->FindComponent<MapComponent>() : nullptr;
        if (place == nullptr) return false;
        for (int row = place->tileY0; row < place->tileY0 + place->tileY1; ++row) {      // tileX1 and tileY1 are
            for (int col = place->tileX0; col < place->tileX0 + place->tileX1; ++col) {   // the width and height
                if (Taken(map.size * row + col)) cells.push_back(map.size * row + col);
            }
        }
        return !cells.empty();
    };
    const ComponentEntity* picked = EntityUnderMouse();
    if (cellsOf(picked)) return picked;
    // a tree, an animal or a person may stand in front of one
    const int ground = PlayerRay_ScreenToCell_101270(nullptr);
    if (ground < 0 || !Taken(ground)) return nullptr;
    const ComponentEntity* standing = map.cells.GetData()[ground].blocker.Get();
    return cellsOf(standing) ? standing : nullptr;
}

void WorkOut(const RoadTool& tool, const ComponentEntity* building, const std::vector<int>& cells) {
    const Map& map = TownMap();
    g_ring.tool = &tool;
    g_ring.round = building;
    g_ring.age = 0;
    g_ring.fits.clear();
    g_ring.blocked.clear();
    g_ring.laid = 0;
    const MapComponent* place = building->FindComponent<MapComponent>();
    g_ring.barFrom = map.size * place->tileY0 + place->tileX0;
    g_ring.barTo = g_ring.barFrom + map.size * (place->tileY1 - 1) + place->tileX1 - 1;
    for (const int cell : RingOf(BlockOf(cells, map.size, Taken), map.size)) {
        if (!Fits(cell)) {
            if (!HasPassage(map.cells.GetData()[cell])) g_ring.blocked.push_back(cell);
            continue;
        }
        g_ring.fits.push_back(cell);
        if (map.cells.GetData()[cell].roadType > tool.roadDesc->_index) ++g_ring.laid;
    }
}

void Forget() {
    g_ring.round = nullptr;
    g_ring.fits.clear();
    g_ring.blocked.clear();
}

// The road tool's own bar, beside the building: the cost, or that no road fits. None when the ring is there already,
// nor for a block too large to have one.
void ShowBar(const RoadTool& tool) {
    PlayerToolManager& tools = *tool.dialogPtr;
    const bool blocked = g_ring.AllBlocked();
    if (g_ring.laid == 0 && !blocked) {
        tools.CloseToolDialog();
        return;
    }
    if (tools.toolDialog == nullptr) {
        UI::DialogInstance* made = nullptr;
        tools.OpenToolDialog(&made, tool.descriptionPtr);
    }
    const ToolbarDescription* texts = tool.descriptionPtr->FindDescription<ToolbarDescription>();
    System::String status;
    const int text = blocked ? kTextBlocked : kTextFits;
    if (texts != nullptr && texts->_entries._size > text) status = texts->_entries._data[text];
    const ::Box box;
    const Math::Transform still;
    tools.UpdateCreateBar(g_ring.laid, g_ring.laid, &status, !blocked, blocked, !blocked, g_ring.laid, g_ring.barFrom,
                          g_ring.barTo, &box, &still);
}

void Lay(const RoadTool& tool) {
    int count = 0;
    for (const int cell : g_ring.fits) {
        if (LayRoad(*tool.descriptionPtr, cell)) ++count;
    }
    if (count > 0) {
        GameUpdateLoop::_singleton->m_worldGeometry->RebuildRoadMesh(&TownMap());
        DragTool_PlayPlaceSound_1000f0(nullptr);
    } else {
        DragTool_PlayErrorSound_100140(nullptr);
    }
}

}  // namespace

bool OnKey(RoadTool& tool, char key) {
    if (g_ring.tool != &tool) g_ring = Ring();
    if (!Ext().road_ring || key == 0 || tool.roadDesc == nullptr || tool.descriptionPtr == nullptr ||
        tool.dialogPtr == nullptr || tool.dialogPtr->tutorialRestricted) {
        Forget();   // the game's own handling closes the bar
        return false;
    }
    const bool idle = tool.dragState == DragState::Idle;
    if (idle || tool.singleClick != 0) g_ring.pressed = nullptr;
    std::vector<int> cells;
    const ComponentEntity* building = idle || g_ring.pressed != nullptr ? BuildingUnderMouse(cells) : nullptr;
    if (building == nullptr || (!idle && building != g_ring.pressed)) {
        // a road is dragged, or the mouse is on open ground
        if (idle && g_ring.round != nullptr) tool.dialogPtr->CloseToolDialog();
        Forget();
        return false;
    }
    if (building != g_ring.round || ++g_ring.age >= kLookAgainFrames) WorkOut(tool, building, cells);
    ShowBar(tool);

    const Input::KeyMap* keys = Input::Configuration::_singleton->_keyMap;
    if (idle) {
        if (keys->Pressed(0, ToUnderlying(GameKey::MouseLeft))) {
            // to pull a road out of the building; on a roof the ground under the mouse can be behind it
            tool.startCell = tool.endCell = tool.lastEndCell =
                NearestOf(cells, PlayerRay_ScreenToCell_101270(nullptr), TownMap().size);
            tool.dragState = DragState::Dragging;
            g_ring.pressed = building;
        }
        return true;
    }
    if (keys->Released(0, ToUnderlying(GameKey::MouseLeft)) ||
        keys->GetValue(0, ToUnderlying(GameKey::MouseLeft)) == 0) {
        WorkOut(tool, building, cells);
        Lay(tool);
        WorkOut(tool, building, cells);
        tool.dragState = DragState::Idle;
        g_ring.pressed = nullptr;
    }
    return true;
}

bool Draw(const RoadTool& tool, Video::Context* context) {
    if (g_ring.tool != &tool || g_ring.round == nullptr) return false;
    if (g_ring.fits.empty() && g_ring.blocked.empty()) return false;   // no ring: the road tool's own red cell
    if (g_ring.laid == 0 && !g_ring.AllBlocked()) return true;         // it is there already
    const int size = TownMap().size;
    Collection::Array<ToolTileRecord> tiles;
    const Collection::Array<ToolSegmentRecord> none;
    const auto flush = [&] {
        if (tiles._size > 0) PlayerTileRender_DrawOverlay_08c0(nullptr, context, &tiles, &none);
        tiles.SetSize(0);
    };
    const auto add = [&](const std::vector<int>& cells, uint32_t color) {
        for (const int cell : cells) {
            tiles.SetSize(tiles._size + 1, ToolTileRecord{ cell % size, cell / size, 1, color, 0 });   // 1: a road tile
            if (static_cast<size_t>(tiles._size) == kTilesPerDraw) flush();
        }
    };
    add(g_ring.fits, kFits);
    add(g_ring.blocked, kBlocked);
    flush();
    return true;
}

void OnShutdown(RoadTool& tool) {
    if (g_ring.tool != &tool) return;
    if (g_ring.round != nullptr && tool.dialogPtr != nullptr) tool.dialogPtr->CloseToolDialog();
    g_ring = Ring();
}

void MoveOffBuildings(int32_t& startCell, int32_t& endCell) {
    if (!Ext().road_ring) return;
    startCell = Beside(startCell, TownMap().size, Taken, Fits);
    endCell = Beside(endCell, TownMap().size, Taken, Fits);
}

void MoveOffBuildings(uint32_t& startCell, uint32_t& endCell) {
    int32_t start = static_cast<int32_t>(startCell);
    int32_t end = static_cast<int32_t>(endCell);
    MoveOffBuildings(start, end);
    startCell = static_cast<uint32_t>(start);
    endCell = static_cast<uint32_t>(end);
}

}  // namespace RoadRing
}  // namespace Ext
