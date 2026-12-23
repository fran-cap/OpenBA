// ============================================================================
// src/ext/output_spot_occupant/output_spot_occupant_rule.h -- fix.output_spot_occupant: the pure rule
// ============================================================================
// NOT RETAIL. docs/retail_bugs.md §39. Standard C++ only, so
// tests/unit/ext_output_spot_occupant_test.cpp links it without the world.
//
// ConsumeProduce::Execute (retail 0x1400e7840) looks at each output spot of a workshop whose output
// is blocked or whose inputs are short, and offers the worker the job of the object lying there: the
// pile to haul. It reads that object's WorkComponent with no test (0x1400e8a72). A mod's workshop
// with a spot outside its own footprint leaves that cell free for a tree, which has none.
// ============================================================================
#pragma once

namespace Ext {
namespace OutputSpotOccupant {

// True when the spot is passed by: the row is on and the object there offers no work. Off, retail's
// read runs whatever is there.
inline bool Skip(bool fixOn, bool hasWork) {
    return fixOn && !hasWork;
}

// Which skips are written to the log: the first of each cell, up to kMaxLines in a session (the
// pass runs again for every worker who comes by).
struct LogLimit {
    static constexpr int kMaxLines = 8;
    int cells[kMaxLines] = {};
    int count = 0;

    bool Take(int cell) {
        for (int i = 0; i < count; ++i) {
            if (cells[i] == cell) return false;
        }
        if (count >= kMaxLines) return false;
        cells[count++] = cell;
        return true;
    }
};

}  // namespace OutputSpotOccupant
}  // namespace Ext
