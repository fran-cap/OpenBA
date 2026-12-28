// src/game/Entity/resource_tally.h -- what CitizenBehavior::CountResources makes of one stored item (NOT RETAIL: faithful
// perf work, docs/extensions/handins/CACHE_SCHED.md section 3)
//
// Standard C++ with no game types, so the unit tests build it (tests/unit/resource_tally_test.cpp).
//
// CountResources (0x140089ed0) adds every item of every storage to the town's 21 resource counts, each step. Per
// item retail walks the item template's sub-descriptions to its RawMaterialDescription and tests its
// flags bit by bit. A town stores a few dozen materials in hundreds of item rows, so the answer is kept
// per template for the length of ONE count: nothing can change a template inside it, and nothing has to be told
// when one changes.
#pragma once

#include <cstddef>
#include <cstdint>

namespace ResourceTally {

constexpr int kEntries = 21;

// The resource entry of a material's flags: the first of retail's tests that hits, -1 when none does. Retail tests the
// bits 5, 7..14, 17, 16, 18..27 in this order.
inline int EntryOf(uint32_t flags) {
    static constexpr int8_t kEntryOfBit[28] = {-1, -1, -1, -1, -1, 5,  -1, 3,  9,  4,  0,  1,  2,  6,
                                               7,  -1, 10, 8,  11, 12, 13, 14, 15, 16, 17, 18, 19, 20};
    constexpr uint32_t kTested = 0x0FFF7FA0u;
    constexpr uint32_t kBit16 = 1u << 16;
    constexpr uint32_t kBit17 = 1u << 17;
    uint32_t tested = flags & kTested;
    if ((tested & kBit17) != 0) {
        tested &= ~kBit16;   // 17 is tested before 16
    }
    return tested == 0 ? -1 : kEntryOfBit[__builtin_ctz(tested)];
}

// What a template adds per item.
struct Material {
    int32_t weight;     // per unit (RawMaterialDescription +0x48)
    int8_t  entry;      // EntryOf(flags)
    int8_t  notify;     // the storage summary it counts in: 1 for the 0x1c40 materials, else 0; -1: no material
};

inline Material MaterialOf(int32_t weight, uint32_t flags) {
    return Material{weight, static_cast<int8_t>(EntryOf(flags)), static_cast<int8_t>((flags & 0x1c40u) != 0 ? 1 : 0)};
}
constexpr Material kNoMaterial = {0, -1, -1};

// The templates met in this count. Direct-mapped: a collision asks again.
class Memo {
public:
    void BeginCount() { ++count_; }

    template <class Resolve>
    const Material& Get(const void* item, Resolve resolve) {
        const uint32_t address = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(item) >> 4);   // CAST-OK: ptr_int (a hash)
        Row& row = rows_[(address * 0x9E3779B1u) >> (32 - kRowBits)];
        if (row.item != item || row.count != count_) {
            row.material = resolve();
            row.item = item;
            row.count = count_;
        }
        return row.material;
    }

private:
    static constexpr uint32_t kRowBits = 8;
    struct Row {
        const void* item = nullptr;
        uint64_t    count = 0;   // the count it was asked in
        Material    material = kNoMaterial;
    };
    Row      rows_[size_t{1} << kRowBits];
    uint64_t count_ = 0;
};

// The sums of one count. Unsigned: retail's ADD and IMUL wrap.
struct Totals {
    uint32_t entry[kEntries] = {};
    uint32_t stored[2] = {};     // ResourceNotifyEntry::current
    uint32_t capacity[2] = {};   // ResourceNotifyEntry::maxCapacity
};

// One storage: `item(i)` its i-th row's template, `count(i)` its quantity, resolve(template) its Material.
// `summary`: the storage buildings' list counts in the two summaries too, the markets' does not.
template <class ItemAt, class CountAt, class Resolve>
inline void AddStorage(Totals& totals, Memo& memo, int32_t rows, int32_t capacity, bool summary, ItemAt item,
                       CountAt count, Resolve resolve) {
    bool had[2] = {false, false};
    for (int32_t i = 0; i < rows; ++i) {
        const auto* tmpl = item(i);
        const Material& m = memo.Get(tmpl, [&] { return resolve(tmpl); });
        if (m.notify < 0) {
            continue;
        }
        const uint32_t quantity = static_cast<uint32_t>(count(i));
        if (summary) {
            totals.stored[m.notify] += static_cast<uint32_t>(m.weight) * quantity;
            had[m.notify] = true;
        }
        if (m.entry >= 0) {
            totals.entry[m.entry] += quantity;
        }
    }
    for (int k = 0; k < 2; ++k) {
        if (had[k]) {
            totals.capacity[k] += static_cast<uint32_t>(capacity);
        }
    }
}

}  // namespace ResourceTally
