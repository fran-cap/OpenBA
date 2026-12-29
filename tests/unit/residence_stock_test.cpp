// ============================================================================
// tests/unit/residence_stock_test.cpp -- a home's food and fuel in one walk
// ============================================================================
// src/game/Component/residence_stock.h against transcriptions of
// ResidenceComponent::GetFoodCount (0x14012a9d0, with ext.restricted_foods' test) and
// GetFuelCount (0x14012ab00). docs/extensions/handins/CACHE_COMPS.md
// ============================================================================
#include "unit.h"
#include "Component/residence_stock.h"

#include <random>
#include <vector>

namespace {

struct Material {
    uint32_t _flags;
    bool     blocked;
};

struct Row {
    const Material* _resource;
    int32_t         _count;
    int32_t         _reserve;
};

int RetailFood(const std::vector<Row>& rows, bool restrictFoods) {
    int total = 0;
    for (const Row& row : rows) {
        if ((row._resource->_flags >> 5 & 1) != 0 && !(restrictFoods && row._resource->blocked)) {
            total += row._count - row._reserve;
        }
    }
    return total;
}

int RetailFuel(const std::vector<Row>& rows) {
    int total = 0;
    for (const Row& row : rows) {
        if ((row._resource->_flags >> 6 & 1) != 0) {
            total += row._count - row._reserve;
        }
    }
    return total;
}

}  // namespace

UNIT_TEST(residence_stock_equals_the_two_retail_walks) {
    std::mt19937 rng(5);
    int differences = 0;
    for (int round = 0; round < 20000; ++round) {
        std::vector<Material> materials(8);
        for (Material& material : materials) {
            material._flags = rng() & 0xff;
            material.blocked = rng() % 3 == 0;
        }
        std::vector<Row> rows(rng() % 9);
        for (Row& row : rows) {
            row._resource = &materials[rng() % materials.size()];
            row._count = static_cast<int32_t>(rng() % 40);
            row._reserve = static_cast<int32_t>(rng() % 45);   // more promised than stored happens too
        }
        const bool restrictFoods = round % 2 == 0;
        const ResidenceStock::Totals totals = ResidenceStock::Count(
            rows.data(), static_cast<int>(rows.size()), [](const Row& row) { return row._resource; },
            [restrictFoods](const Material* material) { return restrictFoods && material->blocked; });
        differences += totals.food != RetailFood(rows, restrictFoods);
        differences += totals.fuel != RetailFuel(rows);
    }
    CHECK_EQ(differences, 0);
}
