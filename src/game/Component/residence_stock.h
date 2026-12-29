#pragma once
// ============================================================================
// src/game/Component/residence_stock.h -- a home's food and fuel in one walk over its rows
// ============================================================================
// NOT RETAIL's shape, the same two sums (docs/extensions/handins/CACHE_COMPS.md).
//
// ResidenceComponent::HeatTick asks GetFoodCount (0x14012a9d0) and then GetFuelCount
// (0x14012ab00). Each finds the StorageComponent and, per row, the item's
// RawMaterialDescription to test one flag of it. Nothing between the two calls changes a
// row, so one walk gives both sums.
//
// GetFoodCount and GetFuelCount have other callers and stay; HeatTick compares the sums
// with them under COMPPROF=4 (shadow `ResidenceStock`).
//
// Pure: the row and material types are the caller's (tests/unit/residence_stock_test.cpp).
// ============================================================================
#include <cstdint>

namespace ResidenceStock {

constexpr uint32_t kEdible = 1u << 5;   // RawMaterialDescription::_flags (+0x5c)
constexpr uint32_t kFuel   = 1u << 6;

struct Totals {
    int food = 0;
    int fuel = 0;
};

// materialOf(row) -> the row's material (dereferenced with no test, as retail does);
// foodBlocked(material) is asked for an edible row only, as in GetFoodCount.
template <class Row, class MaterialOf, class FoodBlocked>
Totals Count(const Row* rows, int rowCount, MaterialOf materialOf, FoodBlocked foodBlocked) {
    Totals totals;
    for (int i = 0; i < rowCount; ++i) {
        const auto* material = materialOf(rows[i]);
        const uint32_t flags = material->_flags;
        const int available = rows[i]._count - rows[i]._reserve;
        if ((flags & kEdible) != 0 && !foodBlocked(material)) {
            totals.food += available;
        }
        if ((flags & kFuel) != 0) {
            totals.fuel += available;
        }
    }
    return totals;
}

}  // namespace ResidenceStock
