// ============================================================================
// src/ext/extra_limits/save_state.cpp -- ext.extra_flags_limits' per-town state for the save tail (class C)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/EXTRAFLAGSLIMITS.md, DESIGN.md "Class C state: the contract".
//
// The state is the town's 21 limits (extra_limits.h). Each is stored with its category NAME ("Custom16"),
// never an index, as the contract asks: the vocabulary is fixed, but a name keeps the record readable and
// lets a later build add categories without moving these.
//
// Wire format v2 (little-endian): u32 count (21), then per category { u32 length, u8 name[length], i32 limit
// }, in category order (that is all of v1, which still loads), then u32 samples (0..kMaxHistory) and, for
// each of the 21 categories in the same order, `samples` x i32: the stock history the Town Hall's Graphs tab
// plots (extra_limits.h; 0 samples when nothing was recorded). A decode refuses a payload with another count,
// a name that is not the category's own, a limit outside 0..kMaxLimit, bytes left over, or a layout this
// build does not know (the save is damaged), as it refuses a cut-short one. The counts are not saved: the
// first count cycle after a load recomputes them from the storages.
//
// Standard C++ only: tests/unit/ext_extra_limits_test.cpp links this file with
// extra_limits.cpp and savetail.cpp.

#include "ext/extra_limits/extra_limits.h"

#include "ext/savetail.h"

#include <string>
#include <vector>

namespace Ext {
namespace ExtraLimits {
namespace {

void Encode(std::vector<uint8_t>& payload) {
    const Limits& limits = Current();
    SaveTail::Writer w(payload);
    w.U32(static_cast<uint32_t>(kCategories));
    for (int c = 0; c < kCategories; ++c) {
        w.String(CategoryName(c));
        w.I32(limits.limit[c]);
    }
    bool any = false;
    for (int c = 0; c < kCategories && !any; ++c)
        for (int32_t v : HistoryOf(c)) {
            if (v != 0) {
                any = true;
                break;
            }
        }
    const uint32_t samples = any ? static_cast<uint32_t>(HistorySize()) : 0;
    w.U32(samples);
    for (int c = 0; samples != 0 && c < kCategories; ++c)
        for (uint32_t i = 0; i < samples; ++i) {
            w.I32(HistoryAt(c, static_cast<int>(i)));
        }
}

bool Decode(const uint8_t* bytes, size_t size, int32_t savedVersion) {
    // Validate already refused a NEWER version; v1 (no history) loads as it was
    if (savedVersion != 1 && savedVersion != 2) {
        return false;
    }
    SaveTail::Reader r(bytes, size);
    uint32_t count = 0;
    if (!r.U32(count) || count != static_cast<uint32_t>(kCategories)) {
        return false;
    }
    Limits limits;
    for (int c = 0; c < kCategories; ++c) {
        std::string name;
        int32_t value = 0;
        if (!r.String(name) || name != CategoryName(c) || !r.I32(value)) {
            return false;
        }
        if (value < 0 || value > kMaxLimit) {
            return false;
        }
        limits.limit[c] = value;
    }
    std::vector<std::vector<int32_t>> history(kCategories);
    if (savedVersion >= 2) {
        uint32_t samples = 0;
        if (!r.U32(samples) || samples > static_cast<uint32_t>(kMaxHistory)) {
            return false;
        }
        for (int c = 0; c < kCategories; ++c) {
            history[static_cast<size_t>(c)].reserve(samples < 100000u ? samples : 100000u);
            for (uint32_t i = 0; i < samples; ++i) {
                int32_t v = 0;
                // a count the payload cannot hold is a cut-short payload
                if (!r.I32(v)) {
                    return false;
                }
                history[static_cast<size_t>(c)].push_back(v);
            }
        }
    }
    if (!r.AtEnd()) {
        return false;
    }
    Apply(limits);
    SetHistory(history);   // a v1 record, or none recorded: every series empty
    return true;
}

void ResetState() {
    Reset();
}

}  // namespace

const SaveTail::StateCodec& Codec() {
    static const SaveTail::StateCodec c = { "extra_flags_limits", Encode, Decode, ResetState };
    return c;
}

}  // namespace ExtraLimits
}  // namespace Ext
