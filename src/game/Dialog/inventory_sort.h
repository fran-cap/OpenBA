#pragma once
// ============================================================================
// src/game/Dialog/inventory_sort.h -- the town hall's inventory sorts, each name looked up once
// ============================================================================
// Retail's comparators (0x14007c710 name ascending; 0x14007c620 count descending, name on a tie)
// build both rows' localized names on every comparison, and each name is a linear search of the
// string table. The table does not change during a sort, so a row's name is looked up at its first
// comparison and kept until the sort ends: every comparison answers as retail's, so the introsort
// (unstable, introsort24.h) makes the same swaps.
//
// A row carries its slot number in its padding (+0x14, which no comparator reads) while it moves; the
// padding is put back before the sort returns. docs/extensions/handins/CACHE_DIALOGS.md
// ============================================================================

#include <cstdint>
#include "system/String.h"
#include "Dialog/introsort24.h"

namespace InventorySort {

struct NameSlot {
    System::String name;
    int32_t        padding = 0;
    bool           known   = false;
};

// The order of retail's 0x140015200 (byCount false) or 0x140015500 (true). `resolve(row)` is the
// row's localized name; `slots` is scratch, its names empty between calls. False, nothing touched,
// when the rows outnumber the slots: the caller runs retail's sort.
template <class Row, class Resolve>
bool Sort(Row* rows, int count, bool byCount, NameSlot* slots, int slotCount, Resolve resolve) {
    if (count > slotCount) return false;
    for (int i = 0; i < count; ++i) {
        slots[i].padding = rows[i]._pad;
        slots[i].known = false;
        rows[i]._pad = i;
    }
    auto nameOf = [&](const Row* row) -> const System::String& {
        NameSlot& slot = slots[row->_pad];
        if (!slot.known) {
            slot.name = resolve(row);
            slot.known = true;
        }
        return slot.name;
    };
    auto less = [&](const Row* a, const Row* b) {
        if (byCount && a->value > b->value) return true;
        if (byCount && a->value < b->value) return false;
        const System::String& nameA = nameOf(a);
        const System::String& nameB = nameOf(b);
        return nameA < nameB;
    };
    IntroSort24::Sort(rows, count, less);
    for (int i = 0; i < count; ++i) rows[i]._pad = slots[rows[i]._pad].padding;
    for (int i = 0; i < count; ++i) slots[i].name = System::String();
    return true;
}

}  // namespace InventorySort
