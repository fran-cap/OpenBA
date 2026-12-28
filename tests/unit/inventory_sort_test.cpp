// ============================================================================
// tests/unit/inventory_sort_test.cpp -- the town hall's inventory sorts (src/game/Dialog/inventory_sort.h)
// ============================================================================
// The sort that looks each name up once against retail's two comparators (0x14007c710, 0x14007c620)
// on the same introsort: whole rows compared, padding included, over a real UI::StringTable with
// equal, empty and null texts, unknown keys and tied counts. docs/extensions/handins/CACHE_DIALOGS.md
// ============================================================================
#include "unit.h"
#include "Dialog/inventory_sort.h"
#include "ui/String.h"
#include "ui/StringTable.h"

#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace {

struct Row {
    const void* entity;
    int64_t     desc;   // index into the keys (the RawMaterialDescription's place)
    int32_t     value;
    int32_t     _pad;
};
static_assert(sizeof(Row) == 0x18);

struct Names {
    UI::StringTable* table;   // zeroed storage: only its entry array is read
    std::vector<System::String> keys;
};

const Names* g_names = nullptr;
int g_lookups = 0;

System::String NameOf(const Row* row) {
    ++g_lookups;
    UI::String text(::Object::ExternalPtr<UI::StringTable>(g_names->table), g_names->keys[row->desc]);
    return text.operator System::String();
}

bool RetailNameLess(const Row* a, const Row* b) {
    System::String nameA = NameOf(a);
    System::String nameB = NameOf(b);
    return nameA < nameB;
}

bool RetailCountLess(const Row* a, const Row* b) {
    if (a->value > b->value) return true;
    if (a->value < b->value) return false;
    return RetailNameLess(a, b);
}

}  // namespace

UNIT_TEST(inventory_sort_equals_retail) {
    std::mt19937 rng(333);
    constexpr int kSlots = 64;
    static InventorySort::NameSlot slots[kSlots];
    long long retailLookups = 0, lookups = 0;
    int fallbacks = 0;

    for (int round = 0; round < 4000; ++round) {
        const int entries = 1 + static_cast<int>(rng() % 40);
        std::vector<UI::StringTable::TextEntry> records(static_cast<size_t>(entries));
        for (auto& record : records) {
            // few distinct names and texts, so both repeat; now and then empty or null
            const std::string key = "k" + std::to_string(rng() % 30);
            const std::string text(rng() % 3, static_cast<char>('a' + rng() % 4));
            if (rng() % 12 != 0) record.name = System::String(rng() % 15 == 0 ? "" : key.c_str());
            if (rng() % 12 != 0) record.text = System::String(text.c_str());
        }
        alignas(16) static uint8_t storage[sizeof(UI::StringTable)];
        std::memset(storage, 0, sizeof(storage));
        UI::StringTable* table = reinterpret_cast<UI::StringTable*>(storage);
        table->_entries._data = records.data();
        table->_entries._size = entries;

        Names names;
        names.table = table;
        const int count = static_cast<int>(rng() % 80);
        for (int i = 0; i < count; ++i) {
            const std::string key = "k" + std::to_string(rng() % 34);   // some keys have no entry
            names.keys.push_back(rng() % 20 == 0 ? System::String() : System::String(key.c_str()));
        }
        g_names = &names;

        std::vector<Row> rows(static_cast<size_t>(count));
        const int spread = 1 + static_cast<int>(rng() % 50);
        for (int i = 0; i < count; ++i)
            rows[i] = Row{ &rows[i], i, static_cast<int32_t>(rng() % spread), static_cast<int32_t>(rng()) };

        for (int byCount = 0; byCount < 2; ++byCount) {
            std::vector<Row> want = rows;
            std::vector<Row> got = rows;
            g_lookups = 0;
            IntroSort24::Sort(want.data(), count, byCount ? &RetailCountLess : &RetailNameLess);
            const int byRetail = g_lookups;
            g_lookups = 0;
            const bool sorted = InventorySort::Sort(got.data(), count, byCount != 0, slots, kSlots, &NameOf);
            CHECK(sorted == (count <= kSlots));
            if (!sorted) {
                CHECK(count == 0 || std::memcmp(got.data(), rows.data(), sizeof(Row) * rows.size()) == 0);
                ++fallbacks;
                continue;
            }
            CHECK(count == 0 || std::memcmp(got.data(), want.data(), sizeof(Row) * rows.size()) == 0);
            CHECK(g_lookups <= count && g_lookups <= byRetail);
            retailLookups += byRetail;
            lookups += g_lookups;
            for (const InventorySort::NameSlot& slot : slots) CHECK(slot.name._data == nullptr);
        }
        for (const auto& record : records)   // every kept name was given back
            CHECK(record.text._data == nullptr || RtSystem::StringRefCount(record.text._data) == 1);
        table->_entries._data = nullptr;
        table->_entries._size = 0;
    }
    g_names = nullptr;
    CHECK(fallbacks > 100);
    CHECK(lookups * 4 < retailLookups);
}

// Nine rows (one more than the small sort takes), every assignment of three names or three counts.
UNIT_TEST(inventory_sort_equals_retail_on_every_nine_rows) {
    UI::StringTable::TextEntry records[3];
    const char* const texts[3] = { "a", "b", "b" };   // two names, one of them twice
    Names names;
    for (int i = 0; i < 3; ++i) {
        const std::string key = "k" + std::to_string(i);
        records[i].name = System::String(key.c_str());
        records[i].text = System::String(texts[i]);
        names.keys.push_back(records[i].name);
    }
    alignas(16) static uint8_t storage[sizeof(UI::StringTable)];
    std::memset(storage, 0, sizeof(storage));
    names.table = reinterpret_cast<UI::StringTable*>(storage);
    names.table->_entries._data = records;
    names.table->_entries._size = 3;
    g_names = &names;
    static InventorySort::NameSlot slots[9];
    int wrong = 0;
    for (int code = 0; code < 19683; ++code) {
        Row rows[9];
        int rest = code;
        for (int i = 0; i < 9; ++i, rest /= 3)
            rows[i] = Row{ nullptr, rest % 3, (rest + i) % 3, 100 + i };
        for (int byCount = 0; byCount < 2; ++byCount) {
            Row want[9], got[9];
            std::memcpy(want, rows, sizeof(rows));
            std::memcpy(got, rows, sizeof(rows));
            IntroSort24::Sort(want, 9, byCount ? &RetailCountLess : &RetailNameLess);
            InventorySort::Sort(got, 9, byCount != 0, slots, 9, &NameOf);
            if (std::memcmp(want, got, sizeof(want)) != 0) ++wrong;
        }
    }
    CHECK_EQ(wrong, 0);
    names.table->_entries._data = nullptr;
    names.table->_entries._size = 0;
    g_names = nullptr;
}
