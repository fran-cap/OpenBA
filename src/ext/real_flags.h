#pragma once
// ============================================================================
// src/ext/real_flags.h -- the names of the 27 RawMaterialFlags bits the kit's compiler knows
// (NOT RETAIL; standard C++)
// Dumped from the enum table of the shipped Tools-x64.exe (DAT_140214ea0, 16-byte entries {value, name}),
// 2026-10-26, and checked against a real mask: StorageBarn's 0x16220 = Edible | Tool | Health | Clothing |
// Textile. Bit 3 and bits 28..31 are unnamed. An entry (ext.extra_flags_limits) may add or remove any of
// these on a material: "Fuel", "-WoodFuel", "Custom4". (The constants in
// game/Component/RawMaterialDescription.h above bit 6 are older guesses and do not match this table.)
// ============================================================================
#include <cstdint>
#include <string>

namespace Ext {

struct RealFlagName {
    const char* name;
    uint32_t bit;
};

inline const RealFlagName* RealFlagNames(int* count) {
    static const RealFlagName kNames[] = {
        {"Fruit", 1u << 0},      {"Vegetable", 1u << 1}, {"Protein", 1u << 2},   {"Grain", 1u << 4},
        {"Edible", 1u << 5},     {"Fuel", 1u << 6},      {"WoodFuel", 1u << 7},  {"CoalFuel", 1u << 8},
        {"Tool", 1u << 9},       {"Wood", 1u << 10},     {"Stone", 1u << 11},    {"Iron", 1u << 12},
        {"Health", 1u << 13},    {"Clothing", 1u << 14}, {"ClothingWarm", 1u << 15}, {"Textile", 1u << 16},
        {"Alcohol", 1u << 17},
        {"Custom0", 1u << 18},   {"Custom1", 1u << 19},  {"Custom2", 1u << 20},  {"Custom3", 1u << 21},
        {"Custom4", 1u << 22},   {"Custom5", 1u << 23},  {"Custom6", 1u << 24},  {"Custom7", 1u << 25},
        {"Custom8", 1u << 26},   {"Custom9", 1u << 27},
    };
    *count = static_cast<int>(sizeof(kNames) / sizeof(kNames[0]));
    return kNames;
}

// The bit of a real flag name ("Fuel", "Custom4"); 0 for any other text. Case-sensitive, as the compiler is.
inline uint32_t RealFlagBit(const std::string& name) {
    int n = 0;
    const RealFlagName* names = RealFlagNames(&n);
    for (int i = 0; i < n; ++i)
        if (name == names[i].name) {
            return names[i].bit;
        }
    return 0;
}

}  // namespace Ext
