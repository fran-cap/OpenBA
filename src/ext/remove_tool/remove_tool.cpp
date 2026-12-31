// ============================================================================
// src/ext/remove_tool/remove_tool.cpp -- ext.remove_tool (see remove_tool.h)
// ============================================================================
#include "ext/remove_tool/remove_tool.h"

#include "ext/registry.h"
#include "ext/remove_tool/kinds.h"
#include "ext/ui/own_key.h"

#include "Component/ComponentDescription.h"
#include "Component/CreateRemovalDescription.h"
#include "Component/DestroyComponent.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/PlayerToolManager.h"
#include "Game/Toolbar.h"
#include "Player/RemovalTool.h"
#include "Player/Tool.h"
#include "Player/exe_bodies.h"
#include "input/Input.h"
#include "object/External.h"
#include "object/TypeInfo.h"

#include <array>
#include <cstdio>
#include <vector>

namespace Ext {
namespace RemoveTool {

namespace {

using Templates = std::array<ComponentDescription*, kKinds>;

Templates g_templates = {};                        // the game's tool for each kind, looked up when the key is pressed
const Tool* g_tool = nullptr;                      // the one this extension put in the hand
const ComponentDescription* g_toolOf = nullptr;
int g_ownedKey = -1;                               // the keyboard index of the key read in this frame
// The game's Cancel key went down in this frame. The toolbar hears of its buttons' keys a frame later.
bool g_cancel = false;

bool InHand(const PlayerToolManager& tools) {
    const Tool* tool = tools.currentTool.Get();
    return g_tool != nullptr && tool == g_tool && tool->descriptionPtr == g_toolOf && tool->IsA(RemovalTool::TypeId());
}

// The removal tools of the toolbar, a mod's too.
Templates FindTemplates() {
    std::vector<Offer> offers;
    std::vector<ComponentDescription*> of;
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    const ::Object::External* ext = nullptr;
    while (factory != nullptr && (ext = factory->FindNext(::Toolbar::TypeId(), ext)) != nullptr) {
        if (!::Object::IsDerivedFromNullSafe(ext, ::Toolbar::TypeId())) continue;
        const ::Toolbar* item = static_cast<const ::Toolbar*>(ext);
        if (!item->visible || item->actionType != 1 || item->componentDescription == nullptr) continue;
        const CreateRemovalDescription* removal =
            item->componentDescription->FindDescription<CreateRemovalDescription>();
        if (removal == nullptr) continue;
        Offer offer;
        offer.resources = removal->_removeResources;
        offer.resourceKinds = static_cast<size_t>(removal->_removeTypes._size);
        offer.roads = removal->_removeRoads;
        offer.buildings = removal->_removeBuildings;
        offer.other = removal->_cancelClear || removal->_increasePriority;
        offers.push_back(offer);
        of.push_back(item->componentDescription);
    }
    Templates found = {};
    for (int kind = 0; kind < kKinds; ++kind) {
        const int pick = PickOffer(offers, static_cast<Kind>(kind));
        if (pick >= 0) found[static_cast<size_t>(kind)] = of[static_cast<size_t>(pick)];
        static bool said[kKinds] = {};
        if (pick < 0 && !said[kind]) {
            said[kind] = true;
            std::fprintf(stderr, "[RemoveTool] the toolbar has no removal tool of kind %d\n", kind);
        }
    }
    return found;
}

// The removal tools read a tile the same way: the entity that blocks it, else the one that stands on it, and the
// road tests of RemovalTool::Draw.
Tile TileAt(Map& map, int cell) {
    const MapCell& at = map.cells.GetData()[cell];
    const ComponentEntity* entity = at.blocker.Get() != nullptr ? at.blocker.Get() : at.occupant.Get();
    Tile tile;
    // the marker on a tree that is to be removed could be pulled down as well; it is the tree's
    const bool marker = entity != nullptr && g_templates[0] != nullptr &&
                        entity->_description == g_templates[0]->FindDescription<CreateRemovalDescription>()->_remover;
    tile.building = entity != nullptr && !marker && entity->FindComponent<DestroyComponent>() != nullptr;
    const uint32_t ground = Bits(PathBitOf(at.terrainType));
    tile.road = (ground & (Bits(PathBits::Fast) | Bits(PathBits::Faster))) != 0 ||
                at.roadType != MapCell::kNoRoadBatch;
    const AvlNode28* ordered = map.pendingRoadCells.root;
    while (!tile.road && ordered != nullptr) {
        tile.road = ordered->key == cell;
        ordered = cell < ordered->key ? ordered->left : ordered->right;
    }
    return tile;
}

void Take(PlayerToolManager& tools, Kind kind) {
    ComponentDescription* wanted = g_templates[static_cast<size_t>(kind)];
    if (wanted == nullptr || (InHand(tools) && g_toolOf == wanted)) return;
    tools.SelectTool(wanted);
    g_tool = tools.currentTool.Get();
    g_toolOf = wanted;
}

void PutAway(PlayerToolManager& tools) {
    tools.CloseToolDialog();   // in a drag, or between its two clicks: the label beside the mouse
    tools.SelectTool(nullptr);
}

// The tool for the tile under the mouse. A drag keeps the one it started with, and so does the mouse over a dialog.
void Follow(PlayerToolManager& tools, bool onMap) {
    if (InHand(tools) && static_cast<const RemovalTool*>(g_tool)->dragState != DragState::Idle) return;
    const int cell = onMap ? PlayerRay_ScreenToCell_101270(nullptr) : -1;
    if (cell >= 0) {
        Take(tools, KindOf(TileAt(*GameUpdateLoop::_singleton->m_game, cell)));
    } else if (!InHand(tools)) {
        Take(tools, Kind::Resource);
    }
}

}  // namespace

void ReadHotkeys(PlayerToolManager& tools, bool onMap) {
    g_ownedKey = -1;
    g_cancel = OwnKey::CancelPressed();
    const bool held = InHand(tools);
    if (!held) g_tool = nullptr;
    if (!::Ext::Ext().remove_tool) {
        if (held) PutAway(tools);
        return;
    }
    // a text box has the keyboard; a tutorial step keeps its own tool
    const Input::Configuration* input = Input::Configuration::_singleton;
    if (input == nullptr || input->_keyMap->_suspendCount > 0 || tools.tutorialRestricted) return;
    g_ownedKey = OwnKey::PressedNow(Val().remove_tool_key);
    if (g_ownedKey >= 0 && !held) {
        tools.CloseToolDialog();   // the cost bar of a field or a bridge between its two clicks
        g_templates = FindTemplates();
    }
    if (g_ownedKey >= 0 || held) Follow(tools, onMap);
}

bool OwnsCameraKey(int view) { return OwnKey::IsCameraView(g_ownedKey, view); }

void LetGo() { g_tool = nullptr; }

bool TakesEscape(PlayerToolManager& tools) {
    if (!g_cancel || !InHand(tools)) return false;
    PutAway(tools);
    return true;
}

}  // namespace RemoveTool
}  // namespace Ext
