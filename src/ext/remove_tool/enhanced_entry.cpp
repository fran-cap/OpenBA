// src/ext/remove_tool/enhanced_entry.cpp -- ext.remove_tool's row of the Enhanced tab (REMOVETOOL): "Removal key"
#include "ext/enhanced_tab/enhanced_tab.h"
#include "ext/enhanced_tab/key_row.h"
#include "ext/registry.h"

namespace Ext {
namespace EnhancedTab {

namespace {

KeyRow g_row("remove_tool_key", "textRemoveToolKey", "buttonRemoveToolKey", "textRemoveToolKeyName", "RemoveToolKeyFor",
             0x0DC00003);

void Open(UI::Element* page) { g_row.Open(page, Ext().remove_tool); }
void Apply() {}   // the key is taken at once
void Close() { g_row.Close(); }
bool Button(int32_t elementId) { return g_row.Button(elementId); }

}  // namespace

const Contribution& RemoveToolEntry() {
    static const Contribution c = { "remove_tool", Open, Apply, Close, Button };
    return c;
}

}  // namespace EnhancedTab
}  // namespace Ext
