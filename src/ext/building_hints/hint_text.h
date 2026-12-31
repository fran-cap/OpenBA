#pragma once
// ============================================================================
// src/ext/building_hints/hint_text.h -- ext.building_hints: what a building's hint says about it
// ============================================================================
// NOT RETAIL. docs/extensions/handins/BUILDINGHINTS.md. Without the game: from a building's numbers to the
// parts of its line. The words are Dialog/ExtensionsStringTable.rsc's.
// ============================================================================

#include <functional>
#include <string>
#include <vector>

namespace Ext {
namespace BuildingHints {

// A building's numbers, as its template has them. 0 or empty: it has none.
struct Facts {
    std::string job;           // the profession's name in the game: "Teacher"
    int workers = 0;           // the places when it is built
    int maxWorkers = 0;        // what the player can raise them to
    bool workersBySize = false;
    std::string teacher;       // the resource of the profession the places need: "teacher"
    int places = 0;
    int families = 0;
    int familySize = 0;
    int storage = 0;           // by weight
    bool storagePerTile = false;
    int radius = 0;            // where it works
    int happyRadius = 0;       // where homes are happier for it
    int loads = 0;             // what a mine or a quarry gives before it is empty
    float fuelTime = 0.0f;     // how long one piece of fuel lasts, and in a wooden house
    float woodenFuelTime = 0.0f;
    int work = 0;              // to build it; where the costs are per unit of length, this is too
};

enum class Icon { Job, People, Storage, Radius, Product, Firewood };

struct Part {
    Icon icon;
    std::string text;
};

// The text of a key of Dialog/ExtensionsStringTable.rsc, with @0 and @1 for the numbers. Empty: no such key.
using Words = std::function<std::string(const std::string& key)>;

// The line, in the order it is read: "1 teacher", "20 students".
std::vector<Part> PartsOf(const Facts& facts, const Words& words);

// "80 work". Empty without any.
std::string WorkText(const Facts& facts, const Words& words);

// The row each part stands in, for parts of these widths `gap` apart in rows of at most `room`.
std::vector<int> RowsOf(const std::vector<int>& widths, int gap, int room);

}  // namespace BuildingHints
}  // namespace Ext
