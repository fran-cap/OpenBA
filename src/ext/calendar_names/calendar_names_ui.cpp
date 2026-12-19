// ============================================================================
// src/ext/calendar_names/calendar_names_ui.cpp -- ext.calendar_names: the names the seams read
// ============================================================================
// See calendar_names_ui.h. The 36 names are Dialog/CalendarNames.rsc:resource (embedded in the exe, like
// the other extension text), loaded the first time a seam asks with the row on. A table that will not load
// is logged once and the seams keep the game's text from then on.

#include "ext/calendar_names/calendar_names.h"
#include "ext/calendar_names/calendar_names_ui.h"
#include "ext/registry.h"

#include "object/External.h"
#include "object/TypeInfo.h"
#include "system/Filename.h"
#include "system/String.h"
#include "ui/String.h"
#include "ui/StringTable.h"

#include <cstdio>

namespace Ext {
namespace CalendarNames {

namespace {

constexpr const char* kTableRsc = "Dialog/CalendarNames.rsc";

enum class Load { Untried, Ready, Failed };
Load             g_load  = Load::Untried;
UI::StringTable* g_table = nullptr;

UI::StringTable* Table() {
    if (g_load == Load::Ready) return g_table;
    if (g_load == Load::Failed) return nullptr;
    g_table = Object::ExternalFactory::_singleton->FindOrLoadAs<UI::StringTable>(System::Filename(kTableRsc));
    if (!Object::IsDerivedFromNullSafe(g_table, UI::StringTable::TypeId())) {
        std::fprintf(stderr, "[CalendarNames] %s missing: the month names stay the game's\n", kTableRsc);
        g_table = nullptr;
        g_load  = Load::Failed;
        return nullptr;
    }
    g_load = Load::Ready;
    return g_table;
}

// The name's index in the table for `month` under the chosen calendar, or -1 for "leave the game's text".
int32_t Chosen(int32_t month) {
    if (!::Ext::Ext().calendar_names) return -1;
    return NameIndex(::Ext::Val().calendar_names_mode, month);
}

// The table each element held before our name replaced it (the game's, or a mod's).
UI::StringTable* g_gameTable[static_cast<int>(Shown::Count)] = {};

}  // namespace

void GiveBackGameTable(Shown which, UI::String* shown) {
    if (shown == nullptr) return;
    const int slot = static_cast<int>(which);
    if (g_table == nullptr || shown->table != g_table) {
        g_gameTable[slot] = shown->table;
        return;
    }
    if (g_gameTable[slot] != nullptr) shown->table = g_gameTable[slot];
}

bool StatusText(int32_t month, UI::String* out) {
    const int32_t index = Chosen(month);
    if (index < 0 || out == nullptr) return false;
    UI::StringTable* table = Table();
    if (table == nullptr) return false;
    const UI::String text(Object::ExternalPtr<UI::StringTable>(table),
                          System::String::Format("Name%i", index));
    if (!text.IsValid()) return false;
    *out = text;
    return true;
}

bool SeasonText(int32_t month, System::String* out) {
    UI::String text;
    if (out == nullptr || !StatusText(month, &text)) return false;
    *out = System::String(text);
    return true;
}

}  // namespace CalendarNames
}  // namespace Ext
