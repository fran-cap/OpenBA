// ============================================================================
// src/ext/building_hints/hint_text.cpp -- ext.building_hints (see hint_text.h)
// ============================================================================
#include "ext/building_hints/hint_text.h"

#include <cmath>

namespace Ext {
namespace BuildingHints {

namespace {

// The key's text with the numbers in it: "@0 of @1".
std::string Fill(const Words& words, const std::string& key, const std::string& first, const std::string& second = "") {
    std::string text = words(key);
    const std::string* const values[] = { &first, &second };
    for (int i = 0; i < 2; ++i) {
        const size_t at = text.find("@" + std::to_string(i));
        if (at != std::string::npos) text.replace(at, 2, *values[i]);
    }
    return text;
}

// `key` with the name behind it, where the table has a text of its own for that name.
std::string KeyFor(const Words& words, const std::string& key, const std::string& name) {
    const std::string own = key + "_" + name;
    return words(own).empty() ? key : own;
}

// "1", "12, max 25", "up to 4, max 6". The icon says which job it is: a name would need its plural in every language.
std::string WorkersText(const Facts& facts, const Words& words) {
    std::string text = std::to_string(facts.workers);
    if (facts.workersBySize && facts.workers > 1) text = Fill(words, "BuildingHintWorkersUpTo", text);
    if (facts.maxWorkers > facts.workers) {
        text = Fill(words, "BuildingHintWorkersMax", text, std::to_string(facts.maxWorkers));
    }
    return text;
}

// How much less (or more) fuel a house takes: "a third less firewood than a wooden house". Empty when it is the same.
std::string FuelText(float time, float wooden, const Words& words) {
    if (time <= 0.0f || wooden <= 0.0f) return std::string();
    const float change = wooden / time - 1.0f;
    const float size = std::fabs(change);
    if (size < 0.01f) return std::string();
    std::string part;
    for (int n = 2; n <= 7 && part.empty(); ++n) {
        if (std::fabs(size * static_cast<float>(n) - 1.0f) < 0.01f) {
            part = words("BuildingHintPart" + std::to_string(n));
        }
    }
    if (part.empty()) part = Fill(words, "BuildingHintPercent", std::to_string(static_cast<int>(size * 100.0f + 0.5f)));
    return Fill(words, change < 0.0f ? "BuildingHintFuelLess" : "BuildingHintFuelMore", part);
}

}  // namespace

std::vector<Part> PartsOf(const Facts& facts, const Words& words) {
    std::vector<Part> parts;
    if (facts.workers > 0) parts.push_back({ Icon::Job, WorkersText(facts, words) });
    if (facts.places > 0) {
        const std::string key = KeyFor(words, "BuildingHintPlaces", facts.teacher);
        parts.push_back({ Icon::People, Fill(words, key, std::to_string(facts.places)) });
    }
    if (facts.families == 1 && facts.familySize > 0) {
        parts.push_back({ Icon::People, Fill(words, facts.familySize == 1 ? "BuildingHintPerson" : "BuildingHintPeople",
                                             std::to_string(facts.familySize)) });
    } else if (facts.families > 1 && facts.familySize > 0) {
        parts.push_back(
            { Icon::People, Fill(words, "BuildingHintFamilies", std::to_string(facts.families),
                                 std::to_string(facts.familySize)) });
    }
    if (facts.storage > 0) {
        parts.push_back({ Icon::Storage, Fill(words, facts.storagePerTile ? "BuildingHintStorageTile" : "BuildingHintStorage",
                                              std::to_string(facts.storage)) });
    }
    if (facts.radius > 0) {
        parts.push_back({ Icon::Radius, Fill(words, "BuildingHintRadius", std::to_string(facts.radius)) });
    }
    if (facts.happyRadius > 0) {
        parts.push_back({ Icon::Radius, Fill(words, "BuildingHintHappiness", std::to_string(facts.happyRadius)) });
    }
    if (facts.loads > 0) {
        parts.push_back({ Icon::Product, Fill(words, "BuildingHintLoads", std::to_string(facts.loads)) });
    }
    const std::string fuel = FuelText(facts.fuelTime, facts.woodenFuelTime, words);
    if (!fuel.empty()) parts.push_back({ Icon::Firewood, fuel });
    return parts;
}

std::string WorkText(const Facts& facts, const Words& words) {
    return facts.work > 0 ? Fill(words, "BuildingHintWork", std::to_string(facts.work)) : std::string();
}

std::vector<int> RowsOf(const std::vector<int>& widths, int gap, int room) {
    std::vector<int> rows;
    int row = 0;
    int used = 0;
    for (const int width : widths) {
        if (used > 0 && used + gap + width > room) {
            ++row;
            used = 0;
        }
        used += (used > 0 ? gap : 0) + width;
        rows.push_back(row);
    }
    return rows;
}

}  // namespace BuildingHints
}  // namespace Ext
