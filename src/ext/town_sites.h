// src/ext/town_sites.h -- what is being built in the town
//
// NOT RETAIL. For what an extension draws over the sites. It asks in every frame, so the list is kept until the town
// has changed (town_look.h). Nothing of it is saved.
#pragma once

#include <vector>

class CitizenBehavior;
class ComponentEntity;

namespace Ext {

// Being cleared, supplied or built. A field, an orchard and a stockpile are only cleared.
bool IsSite(const ComponentEntity& entity);

// `sites` becomes every entity the player has placed that is being built, bridges too.
void TownSites(const CitizenBehavior& town, std::vector<const ComponentEntity*>& sites);

}  // namespace Ext
