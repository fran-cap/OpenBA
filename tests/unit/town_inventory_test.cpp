// ============================================================================
// tests/unit/town_inventory_test.cpp -- UpdateAll's lookups (src/game/Dialog/town_inventory.h)
// ============================================================================
// FindParts against retail's three finds on every type list of up to seven components (missing,
// repeated and out-of-order types included), and NodeMemo against a plain lookup on random key
// sequences that collide in its table. docs/extensions/handins/CACHE_DIALOGS.md
// ============================================================================
#include "unit.h"
#include "Dialog/town_inventory.h"

#include <cstdint>
#include <map>
#include <random>
#include <vector>

namespace {

constexpr uint32_t kStorage = 10, kResidence = 11, kTrade = 12, kOther = 13;

// ComponentEntity::FindComponent<T>: the first index of the type.
int Find(const std::vector<uint32_t>& types, uint32_t want) {
    for (int i = 0; i < static_cast<int>(types.size()); ++i)
        if (types[i] == want) return i;
    return -1;
}

}  // namespace

UNIT_TEST(town_inventory_parts_equal_the_three_finds) {
    int wrong = 0, lists = 0, reads = 0, retailReads = 0;
    for (int count = 0; count <= 7; ++count) {
        for (int code = 0; code < (1 << (2 * count)); ++code) {
            std::vector<uint32_t> types(static_cast<size_t>(count));
            for (int i = 0; i < count; ++i) types[i] = kStorage + ((code >> (2 * i)) & 3);
            const int storage = Find(types, kStorage);
            const int residence = Find(types, kResidence);
            const int column = residence >= 0 ? 2 : (Find(types, kTrade) >= 0 ? 1 : 0);
            int last = -1;
            const TownInventory::Parts parts =
                TownInventory::FindParts(count, kStorage, kResidence, kTrade, [&](int i) {
                    last = i;
                    ++reads;
                    return types[i];
                });
            const int got = parts.residence >= 0 ? 2 : (parts.trade >= 0 ? 1 : 0);
            if (parts.storage != storage || parts.residence != residence || got != column) ++wrong;
            // no component is looked at that retail does not look at
            const int retailLast = (storage < 0 || residence < 0) ? count - 1 : (storage > residence ? storage : residence);
            if (last > retailLast) ++wrong;
            retailReads += retailLast + 1;
            ++lists;
        }
    }
    CHECK_EQ(wrong, 0);
    CHECK_EQ(reads, retailReads);
    CHECK(lists > 20000);
}

UNIT_TEST(town_inventory_node_memo_equals_the_find) {
    std::mt19937 rng(1518);
    for (int round = 0; round < 50; ++round) {
        static uint8_t arena[1 << 16];
        std::map<const void*, int*> tree;
        std::vector<int> nodes(600);
        std::vector<const uint8_t*> keys;
        const int keyCount = 1 + static_cast<int>(rng() % 600);   // more keys than slots, now and then
        for (int i = 0; i < keyCount; ++i) {
            keys.push_back(arena + 16 * (rng() % 4096));
            if (rng() % 5 != 0) tree[keys.back()] = &nodes[i];     // some keys are not in the tree
        }
        keys.push_back(nullptr);
        int finds = 0;
        const auto find = [&](const uint8_t* key) {
            ++finds;
            const auto it = tree.find(key);
            return it == tree.end() ? nullptr : it->second;
        };
        TownInventory::NodeMemo<uint8_t, int> memo;
        for (int i = 0; i < 5000; ++i) {
            const uint8_t* key = keys[rng() % keys.size()];
            const auto it = tree.find(key);
            CHECK(memo.Get(key, find) == (it == tree.end() ? nullptr : it->second));
        }
        if (keyCount < 40) CHECK(finds < 3000);
    }
}
