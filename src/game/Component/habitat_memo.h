#pragma once
// ============================================================================
// src/game/Component/habitat_memo.h -- PopulationComponent's habitat scans, remembered
// ============================================================================
// NOT RETAIL, the same densities by proof (docs/extensions/handins/CACHE_COMPS.md).
//
// PopulationComponent::Update rescans 1/16 of the habitat cells per call; on a 512 map
// that streams 16,384 MapCell records to learn that nothing changed. A scan's answer
// depends only on the block's terrain types and blockers and on the numbers in Key.
// CellStamp (Game/cell_stamp.h) holds a write clock over exactly those cell fields, so an
// answer recorded at clock C still stands when no cell of the block has a newer stamp.
//
// The table belongs to a Key, not to a component: two components with equal keys have
// equal answers, so nothing has to be dropped when a component dies or a save is loaded.
// A new cell array has a new CellStamp table, whose stamps are newer than every C here.
//
// Pure: standard C++ only (tests/unit/habitat_memo_test.cpp).
// ============================================================================
#include <cstddef>
#include <cstdint>
#include <vector>

namespace HabitatMemo {

// Everything ScanHabitability reads besides the cells of the block.
struct Key {
    const void* cells = nullptr;    // the map's cell array
    int32_t  mapSize = 0;
    int32_t  habitatDim = 0;
    int32_t  habitatCells = 0;      // the component's cell count
    int32_t  block = 0;             // _habitatBlock
    uint32_t habitatTerrain = 0;
    uint32_t blockingTerrain = 0;
    int32_t  habitatDensity = 0;
    bool     blockedByEntity = false;

    bool operator==(const Key& o) const {
        return cells == o.cells && mapSize == o.mapSize && habitatDim == o.habitatDim &&
               habitatCells == o.habitatCells && block == o.block && habitatTerrain == o.habitatTerrain &&
               blockingTerrain == o.blockingTerrain && habitatDensity == o.habitatDensity &&
               blockedByEntity == o.blockedByEntity;
    }
};

struct Entry {
    uint64_t clock = 0;     // CellStamp::Now() right after the scan (0 = never scanned)
    int32_t  density = 0;   // what the scan stored
};

class Table {
public:
    // The entries for `key`, all "never scanned" when the key is not the last one used.
    // A town has one population (the deer). A second one with other numbers (a mod's) would
    // take turns here: every Update after the other's clears the whole table and then rescans as
    // retail does, so that town pays the clear on top of retail's scans. Same results.
    Entry* Use(const Key& key) {
        if (!(key == _key) || _entries.size() != static_cast<size_t>(key.habitatCells)) {
            _key = key;
            _entries.assign(static_cast<size_t>(key.habitatCells), Entry{});
        }
        return _entries.data();
    }

private:
    Key _key;
    std::vector<Entry> _entries;
};

// Does the recorded answer stand? `stamp` is CellStamp::RectStamp of the block; its
// kUncacheable (~0) is newer than every clock.
inline bool Stands(const Entry& entry, uint64_t stamp) {
    return entry.clock != 0 && stamp <= entry.clock;
}

}  // namespace HabitatMemo
