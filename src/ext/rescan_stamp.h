// ============================================================================
// src/ext/rescan_stamp.h -- when a periodic rescan of the loaded resources has anything new to find
// ============================================================================
// NOT RETAIL. ext.extra_flags_limits looks through the game's loaded resources every ~600 frames for the
// blocks a mod loads late. On a big mod set that walk is a hitch of its own, so it only runs when the
// game's table of loaded resources has changed since the last walk: its entry count or its clean
// generation (Object::ExternalFactory::_resources._count and ::_generation). A stamp holds the two numbers
// of the last walk. A new game or load (the lock epoch) resets it, so the next frame walks.
// ============================================================================
#pragma once

#include <cstdint>

namespace Ext {

struct ResourceStamp {
    int32_t count = -1;
    int32_t generation = -1;

    // True when the resources differ from the last walk's, or there was none: the caller walks, then Takes.
    bool Changed(int32_t nowCount, int32_t nowGeneration) const {
        return nowCount != count || nowGeneration != generation;
    }
    void Take(int32_t nowCount, int32_t nowGeneration) {
        count = nowCount;
        generation = nowGeneration;
    }
    void Reset() {
        count = -1;
        generation = -1;
    }
};

}  // namespace Ext
