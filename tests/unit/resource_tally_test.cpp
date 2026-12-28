// ============================================================================
// tests/unit/resource_tally_test.cpp -- CitizenBehavior::CountResources' arithmetic (faithful perf work)
// ============================================================================
// ResourceTally (src/game/Entity/resource_tally.h, docs/extensions/handins/CACHE_SCHED.md section 3) against retail's
// two phases (0x140089ed0) written out again: the flag ladder test by test, the weight product, the 0x1c40 split, the
// capacity counted once per summary a storage had something for, the markets without a summary.
// ============================================================================
#include "unit.h"

#include "Entity/resource_tally.h"

#include <cstdint>
#include <vector>

namespace {

int RetailEntry(uint32_t flags) {
    if (flags & 0x20) return 5;
    if (flags & 0x80) return 3;
    if (flags & 0x100) return 9;
    if (flags & 0x200) return 4;
    if (flags & 0x400) return 0;
    if (flags & 0x800) return 1;
    if (flags & 0x1000) return 2;
    if (flags & 0x2000) return 6;
    if (flags & 0x4000) return 7;
    if (flags & 0x20000) return 8;
    if (flags & 0x10000) return 10;
    if (flags & 0x40000) return 11;
    if (flags & 0x80000) return 12;
    if (flags & 0x100000) return 13;
    if (flags & 0x200000) return 14;
    if (flags & 0x400000) return 15;
    if (flags & 0x800000) return 16;
    if (flags & 0x1000000) return 17;
    if (flags & 0x2000000) return 18;
    if (flags & 0x4000000) return 19;
    if (flags & 0x8000000) return 20;
    return -1;
}

struct Template {
    bool     material;
    int32_t  weight;
    uint32_t flags;
};
struct Item {
    const Template* tmpl;
    int32_t         count;
};
struct Storage {
    std::vector<Item> items;
    int32_t           capacity;
};

void RetailStorage(ResourceTally::Totals& t, const Storage& s, bool summary) {
    bool hadNormal = false;
    bool hadDead = false;
    for (const Item& item : s.items) {
        if (item.tmpl == nullptr || !item.tmpl->material) {
            continue;
        }
        const uint32_t total = static_cast<uint32_t>(item.tmpl->weight) * static_cast<uint32_t>(item.count);
        if (summary) {
            if ((item.tmpl->flags & 0x1c40) == 0) {
                t.stored[0] += total;
                hadNormal = true;
            } else {
                t.stored[1] += total;
                hadDead = true;
            }
        }
        const int entry = RetailEntry(item.tmpl->flags);
        if (entry >= 0) {
            t.entry[entry] += static_cast<uint32_t>(item.count);
        }
    }
    if (hadDead) t.capacity[1] += static_cast<uint32_t>(s.capacity);
    if (hadNormal) t.capacity[0] += static_cast<uint32_t>(s.capacity);
}

bool Same(const ResourceTally::Totals& a, const ResourceTally::Totals& b) {
    for (int e = 0; e < ResourceTally::kEntries; ++e) {
        if (a.entry[e] != b.entry[e]) {
            return false;
        }
    }
    return a.stored[0] == b.stored[0] && a.stored[1] == b.stored[1] && a.capacity[0] == b.capacity[0] &&
           a.capacity[1] == b.capacity[1];
}

}  // namespace

// Every combination of bits 5..25 and, with each, every combination of the bits around them that count for nothing.
UNIT_TEST(resource_tally_entry_of_every_flag_word) {
    int bad = 0;
    for (uint32_t mid = 0; mid < (1u << 21); ++mid) {
        const uint32_t flags = mid << 5;
        bad += ResourceTally::EntryOf(flags) == RetailEntry(flags) ? 0 : 1;
    }
    for (uint32_t high = 0; high < 256; ++high) {
        for (uint32_t low = 0; low < 128; ++low) {
            for (uint32_t bit = 0; bit < 32; ++bit) {
                const uint32_t flags = (high << 24) | low | (1u << bit);
                bad += ResourceTally::EntryOf(flags) == RetailEntry(flags) ? 0 : 1;
            }
        }
    }
    CHECK_EQ(bad, 0);
}

// Random towns through one memo, the templates changing between counts (a reload, a mod): more templates than memo rows.
UNIT_TEST(resource_tally_random_towns) {
    uint64_t s = 7;
    auto next = [&s] {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<uint32_t>(s >> 33);
    };
    static ResourceTally::Memo memo;
    std::vector<Template> templates(300);
    int bad = 0;
    for (int round = 0; round < 500; ++round) {
        for (Template& t : templates) {
            if (round == 0 || next() % 8 == 0) {
                t.material = next() % 6 != 0;
                t.weight = static_cast<int32_t>(next() % 50) - (next() % 40 == 0 ? 1000000000 : 0);
                t.flags = next() % 3 == 0 ? next() : 1u << (next() % 28);
            }
        }
        const uint32_t used = round % 2 == 0 ? 20 : 300;
        ResourceTally::Totals retail;
        ResourceTally::Totals fast;
        memo.BeginCount();
        for (int n = 0; n < 30; ++n) {
            Storage st;
            st.capacity = static_cast<int32_t>(next() % 10000);
            const uint32_t rows = next() % 25;
            for (uint32_t i = 0; i < rows; ++i) {
                const Template* t = next() % 20 == 0 ? nullptr : &templates[next() % used];
                st.items.push_back({t, static_cast<int32_t>(next() % 5000)});
            }
            const bool summary = n < 20;
            RetailStorage(retail, st, summary);
            ResourceTally::AddStorage(
                fast, memo, static_cast<int32_t>(st.items.size()), st.capacity, summary,
                [&st](int32_t i) { return st.items[static_cast<size_t>(i)].tmpl; },
                [&st](int32_t i) { return st.items[static_cast<size_t>(i)].count; }, [](const Template* t) {
                    return t != nullptr && t->material ? ResourceTally::MaterialOf(t->weight, t->flags)
                                                       : ResourceTally::kNoMaterial;
                });
        }
        bad += Same(retail, fast) ? 0 : 1;
    }
    CHECK_EQ(bad, 0);
}
