// tests/bench/bench_residence_stock.cpp -- CACHE_COMPS C34: a home's food and fuel, two walks against one
#include "../unit/residence_stock_test.cpp"

#include "bench.h"

BENCH(residence_stock) {
    std::mt19937 rng(34);
    bench::Arena<Material> materials(20, 0x100, shape.shuffled, 9);
    for (int i = 0; i < materials.Size(); ++i) {
        materials.At(i)->_flags = rng() & 0xff;
        materials.At(i)->blocked = false;
    }
    struct FiveRows {
        Row rows[5];
    };
    bench::Arena<FiveRows> homes(shape.buildings, 0x200, shape.shuffled, 10);
    for (int i = 0; i < homes.Size(); ++i) {
        for (Row& row : homes.At(i)->rows) {
            row = Row{ materials.At(static_cast<int>(rng() % 20)), static_cast<int32_t>(rng() % 40), 0 };
        }
    }
    std::vector<Row> rows(5);
    bench::Compare(
        "residence_stock: every home", shape,
        [&] {
            uint64_t sum = 0;
            for (int i = 0; i < homes.Size(); ++i) {
                rows.assign(homes.At(i)->rows, homes.At(i)->rows + 5);   // the test's walks take a vector
                sum = bench::Mix(sum, static_cast<uint64_t>(RetailFood(rows, false)));
                sum = bench::Mix(sum, static_cast<uint64_t>(RetailFuel(rows)));
            }
            return sum;
        },
        [&] {
            uint64_t sum = 0;
            for (int i = 0; i < homes.Size(); ++i) {
                rows.assign(homes.At(i)->rows, homes.At(i)->rows + 5);
                const ResidenceStock::Totals totals = ResidenceStock::Count(
                    rows.data(), 5, [](const Row& row) { return row._resource; }, [](const Material*) { return false; });
                sum = bench::Mix(sum, static_cast<uint64_t>(totals.food));
                sum = bench::Mix(sum, static_cast<uint64_t>(totals.fuel));
            }
            return sum;
        });
}
