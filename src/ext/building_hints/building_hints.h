#pragma once
// ============================================================================
// src/ext/building_hints/building_hints.h -- ext.building_hints: a building's numbers in its hint
// ============================================================================
// NOT RETAIL. docs/extensions/handins/BUILDINGHINTS.md. Class A: a picture only. The words are hint_text.h's; this
// reads a building's template and puts the line into the hint window.
// ============================================================================

class ComponentDescription;
namespace UI {
class DialogInstance;
}

namespace Ext {
namespace BuildingHints {

// The seam at the end of BuildRequirementUI::OnCreated: `hint` shows `building`. A window without a description text
// (the bar of a building in hand) stays as it is.
void Opened(UI::DialogInstance* hint, const ComponentDescription* building);

}  // namespace BuildingHints
}  // namespace Ext
