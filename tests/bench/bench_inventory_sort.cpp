// tests/bench/bench_inventory_sort.cpp -- CACHE_DIALOGS: the town hall's sort by name
#include "../unit/inventory_sort_test.cpp"

#include "bench.h"

BENCH(inventory_sort) {
    if (shape.shuffled) {
        return;   // rows and strings are what they are: one layout only
    }
    const int entries = 80 * shape.scale;   // the materials of the game; four times as many with mods
    std::mt19937 rng(333);
    std::vector<UI::StringTable::TextEntry> records(static_cast<size_t>(entries));
    Names names;
    std::vector<Row> rows(static_cast<size_t>(entries));
    for (int i = 0; i < entries; ++i) {
        const std::string key = "Material" + std::to_string(i);
        const std::string text = "Name " + std::to_string(rng() % 100000);
        records[static_cast<size_t>(i)].name = System::String(key.c_str());
        records[static_cast<size_t>(i)].text = System::String(text.c_str());
        names.keys.push_back(System::String(key.c_str()));
        rows[static_cast<size_t>(i)] = Row{ nullptr, i, static_cast<int32_t>(rng() % 5000), 0 };
    }
    alignas(16) static uint8_t storage[sizeof(UI::StringTable)];
    std::memset(storage, 0, sizeof(storage));
    names.table = reinterpret_cast<UI::StringTable*>(storage);
    names.table->_entries._data = records.data();
    names.table->_entries._size = entries;
    g_names = &names;

    constexpr int kSlots = 512;
    static InventorySort::NameSlot slots[kSlots];
    std::vector<Row> sorted;
    const auto hash = [&] {
        uint64_t h = 0;
        for (const Row& row : sorted) {
            h = bench::Mix(h, static_cast<uint64_t>(row.desc));
        }
        return h;
    };
    bench::Compare(
        "inventory_sort: by name", shape,
        [&] {
            sorted = rows;
            IntroSort24::Sort(sorted.data(), entries, &RetailNameLess);
            return hash();
        },
        [&] {
            sorted = rows;
            InventorySort::Sort(sorted.data(), entries, false, slots, kSlots, &NameOf);
            return hash();
        });
    names.table->_entries._data = nullptr;
    names.table->_entries._size = 0;
    g_names = nullptr;
}
