// ============================================================================
// src/ext/building_hints/hint_text.cpp -- ext.building_hints (see hint_text.h)
// ============================================================================
#include "ext/building_hints/hint_text.h"

#include <cmath>

namespace Ext {
namespace BuildingHints {

namespace {

// 6000 -> "6,000"
std::string Figure(int number) {
    std::string text = std::to_string(number);
    for (int at = static_cast<int>(text.size()) - 3; at > 0; at -= 3) text.insert(static_cast<size_t>(at), ",");
    return text;
}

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

// "1 teacher", "4 fishermen": the profession's name in the game, small.
std::string WorkersText(const Facts& facts, const Words& words) {
    std::string job = facts.job;
    for (char& c : job) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    const std::string key =
        facts.workers == 1 ? std::string("BuildingHintWorker") : KeyFor(words, "BuildingHintWorkers", facts.job);
    std::string text = Fill(words, key, Figure(facts.workers), job);
    if (facts.workersBySize && facts.workers > 1) text = Fill(words, "BuildingHintWorkersUpTo", text);
    if (facts.maxWorkers > facts.workers) {
        text = Fill(words, "BuildingHintWorkersMax", text, Figure(facts.maxWorkers));
    }
    return text;
}

// How much less (or more) fuel a house takes than a wooden one: "a third less firewood". Empty when it is the same.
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
    if (facts.workers > 0 && !facts.job.empty()) parts.push_back({ Icon::Job, WorkersText(facts, words) });
    if (facts.places > 0) {
        parts.push_back(
            { Icon::People, Fill(words, KeyFor(words, "BuildingHintPlaces", facts.teacher), Figure(facts.places)) });
    }
    if (facts.families == 1 && facts.familySize > 0) {
        parts.push_back({ Icon::People, Fill(words, facts.familySize == 1 ? "BuildingHintPerson" : "BuildingHintPeople",
                                             Figure(facts.familySize)) });
    } else if (facts.families > 1 && facts.familySize > 0) {
        parts.push_back(
            { Icon::People, Fill(words, "BuildingHintFamilies", Figure(facts.families), Figure(facts.familySize)) });
    }
    if (facts.storage > 0) {
        parts.push_back({ Icon::Storage, Fill(words, facts.storagePerTile ? "BuildingHintStorageTile" : "BuildingHintStorage",
                                              Figure(facts.storage)) });
    }
    if (facts.radius > 0) {
        parts.push_back({ Icon::Radius, Fill(words, "BuildingHintRadius", Figure(facts.radius)) });
    }
    if (facts.happyRadius > 0) {
        parts.push_back({ Icon::Radius, Fill(words, "BuildingHintHappiness", Figure(facts.happyRadius)) });
    }
    if (facts.loads > 0) {
        parts.push_back({ Icon::Product, Fill(words, "BuildingHintLoads", Figure(facts.loads)) });
    }
    const std::string fuel = FuelText(facts.fuelTime, facts.woodenFuelTime, words);
    if (!fuel.empty()) parts.push_back({ Icon::Firewood, fuel });
    return parts;
}

std::string WorkText(const Facts& facts, const Words& words) {
    return facts.work > 0 ? Fill(words, "BuildingHintWork", Figure(facts.work)) : std::string();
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
