// src/ext/town_sites.cpp -- town_sites.h
#include "ext/town_sites.h"

#include "ext/registry.h"
#include "ext/town_look.h"

#include "Component/BuildComponent.h"
#include "Component/BuildDescription.h"
#include "Component/BuildingState.h"
#include "Component/ClearAreaComponent.h"
#include "Component/ClearAreaDescription.h"
#include "Component/ComponentDescription.h"
#include "Component/StateMachineComponent.h"
#include "Component/ToolbarDescription.h"
#include "Entity/CitizenBehavior.h"
#include "Entity/ComponentEntity.h"
#include "Entity/EntityList.h"
#include "Game/GameUpdateLoop.h"

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace Ext {

namespace {

// What is built, or only cleared and has a name in the toolbar: a field, an orchard, a stockpile. The marker the
// removal tools put on a tree or a stone has the clearing work too, but no name, and nothing is built there.
bool CanBeSite(const ComponentDescription& tmpl) {
    return tmpl.FindDescription<BuildDescription>() != nullptr ||
           (tmpl.FindDescription<ClearAreaDescription>() != nullptr &&
            tmpl.FindDescription<ToolbarDescription>() != nullptr);
}

// The town's buildings by template: a site is among them from the moment it is placed.
void AddSites(const TemplateBucket* node, std::vector<const ComponentEntity*>& sites) {
    if (node == nullptr) return;
    AddSites(node->left, sites);
    if (node->element.key != nullptr && CanBeSite(*node->element.key)) {
        for (int i = 0; i < node->element.entities._size; ++i) {
            const ComponentEntity* entity = node->element.entities._data[i].Get();
            if (entity != nullptr && SiteWorkOf(*entity) != SiteWork::None) sites.push_back(entity);
        }
    }
    AddSites(node->right, sites);
}

int CountBuildings(const TemplateBucket* node) {
    if (node == nullptr) return 0;
    return node->element.entities._size + CountBuildings(node->left) + CountBuildings(node->right);
}

int64_t Milliseconds() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// A site and its place in the game's list of everything.
struct Site {
    const ComponentEntity* entity;
    int32_t id;
};

struct Sites {
    TownLook look;
    std::vector<Site> all;
};

// One thread draws at a time. Never destroyed: the draw may still run on the render thread while statics are destroyed
// at exit.
Sites& Kept() {
    static Sites* sites = new Sites();
    return *sites;
}

// None of them is gone: a removed one is no longer at its place in the list, and is not touched.
bool AllStand(const std::vector<Site>& sites, const MasterEntityArray& town) {
    return std::all_of(sites.begin(), sites.end(), [&town](const Site& site) {
        return site.id >= 0 && site.id < town._size && town._data[site.id].Get() == site.entity;
    });
}

void Read(const CitizenBehavior& town, std::vector<Site>& out) {
    std::vector<const ComponentEntity*> sites;
    AddSites(town.entitiesByTemplate._root, sites);
    // what is no zone of the map is only on the builders' list
    for (int i = 0; i < town.buildComponents._size; ++i) {
        const BuildComponent* build = town.buildComponents._data[i].Get();
        const ComponentEntity* entity = build != nullptr ? build->_entity.Get() : nullptr;
        if (entity != nullptr && SiteWorkOf(*entity) != SiteWork::None) sites.push_back(entity);
    }
    std::sort(sites.begin(), sites.end());
    sites.erase(std::unique(sites.begin(), sites.end()), sites.end());
    out.clear();
    for (const ComponentEntity* entity : sites) out.push_back(Site{ entity, entity->_entityId });
}

}  // namespace

// A finished building keeps its components, so the state decides. (Reclear is the field's work of every autumn, no
// site.)
SiteWork SiteWorkOf(const ComponentEntity& entity) {
    if (entity.FindComponent<BuildComponent>() == nullptr && entity.FindComponent<ClearAreaComponent>() == nullptr) {
        return SiteWork::None;
    }
    const StateMachineComponent* machine = entity.FindComponent<StateMachineComponent>();
    if (machine == nullptr) return SiteWork::None;
    const StateMachine& state = machine->stateMachine;
    switch (AsBuildingState(state.pendingState < 0 ? state.currentInput : state.pendingState)) {
    case BuildingState::ClearSite:
    case BuildingState::GatherMaterials:
    case BuildingState::Construct:
        return SiteWork::Building;
    case BuildingState::HaulAway:
    case BuildingState::Deconstruct:
        return SiteWork::Demolition;
    default:
        return SiteWork::None;
    }
}

std::vector<const ComponentEntity*> TownSites(const CitizenBehavior& town, SiteWork work) {
    std::vector<const ComponentEntity*> sites;
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_entityList == nullptr) return sites;
    Sites& kept = Kept();
    TownLook now;
    now.town = &town;
    now.epoch = LockEpoch();
    now.buildings = CountBuildings(town.entitiesByTemplate._root);
    now.builders = town.buildComponents._size;
    now.time = Milliseconds();
    if (LookAgain(kept.look, now) || !AllStand(kept.all, game->m_entityList->masterArray)) {
        Read(town, kept.all);
        kept.look = now;
    }
    for (const Site& site : kept.all) {
        if (SiteWorkOf(*site.entity) == work) sites.push_back(site.entity);
    }
    return sites;
}

}  // namespace Ext
