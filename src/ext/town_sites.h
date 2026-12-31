// src/ext/town_sites.h -- what is being built in the town, and what is being pulled down
//
// NOT RETAIL. For what an extension draws over the sites. It asks in every frame, so the list is kept until the town
// has changed (town_look.h). Nothing of it is saved.
#pragma once

#include <vector>

class CitizenBehavior;
class ComponentEntity;

namespace Ext {

enum class SiteWork { None, Building, Demolition };

// Building: being cleared, supplied or built. A field, an orchard and a stockpile are only cleared.
SiteWork SiteWorkOf(const ComponentEntity& entity);

// Every entity the player has built or placed that `work` is going on at, bridges too.
std::vector<const ComponentEntity*> TownSites(const CitizenBehavior& town, SiteWork work);

}  // namespace Ext
