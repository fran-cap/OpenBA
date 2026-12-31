// ============================================================================
// tests/unit/ext_building_hints_test.cpp -- ext.building_hints: the words of a building's hint
// ============================================================================
// src/ext/building_hints/hint_text.cpp without the game, with the words of Dialog/ExtensionsStringTable.rsc.
// ============================================================================
#include "unit.h"

#include "ext/building_hints/hint_text.h"
#include "ext/resources/text_parser.h"
#include "ext_rsc_text.h"

#include <cstring>
#include <map>
#include <string>
#include <vector>

using namespace Ext::BuildingHints;

namespace {

// The table as the exe carries it.
std::map<std::string, std::string> Table() {
    std::map<std::string, std::string> table;
    for (int i = 0; i < Ext::RscText::kEmbeddedCount; ++i) {
        const Ext::RscText::EmbeddedFile& file = Ext::RscText::kEmbedded[i];
        if (std::strcmp(file.path, "Dialog/ExtensionsStringTable.rsc") != 0) continue;
        Ext::RscText::File parsed;
        std::string error;
        if (!Ext::RscText::Parse(file.text, file.size, parsed, error) || parsed.objects.empty()) return table;
        const Ext::RscText::Field* strings = parsed.objects[0].body.Find("_strings");
        if (strings == nullptr) return table;
        for (const auto& block : strings->blocks) {
            const Ext::RscText::Field* name = block.Find("_name");
            const Ext::RscText::Field* text = block.Find("_text");
            if (name != nullptr && text != nullptr && !name->tokens.empty() && !text->tokens.empty()) {
                table[name->tokens[0].text] = text->tokens[0].text;
            }
        }
    }
    return table;
}

std::string Word(const std::string& key) {
    static const std::map<std::string, std::string> table = Table();
    const auto found = table.find(key);
    return found != table.end() ? found->second : std::string();
}

Facts Job(const char* job, int workers, int max) {
    Facts facts;
    facts.job = job;
    facts.workers = workers;
    facts.maxWorkers = max;
    return facts;
}

Facts Home(int families, int size) {
    Facts facts;
    facts.families = families;
    facts.familySize = size;
    return facts;
}

std::string Line(const Facts& facts) {
    std::string line;
    for (const Part& part : PartsOf(facts, Word)) line += (line.empty() ? "" : " | ") + part.text;
    return line;
}

// The fuel of a house whose wood lasts `time` where a wooden house's lasts 60.
std::string Fuel(float time) {
    Facts facts;
    facts.fuelTime = time;
    facts.woodenFuelTime = 60.0f;
    return Line(facts);
}

}  // namespace

UNIT_TEST(ext_building_hints_jobs) {
    CHECK_EQ(Line(Job("Teacher", 1, 1)), std::string("1 teacher"));
    CHECK_EQ(Line(Job("Vendor", 12, 25)), std::string("12 vendors, max 25"));
    CHECK_EQ(Line(Job("Blacksmith", 1, 2)), std::string("1 blacksmith, max 2"));
    CHECK_EQ(Line(Job("Fisherman", 4, 4)), std::string("4 fishermen"));
    CHECK_EQ(Line(Job("Fisherman", 1, 5)), std::string("1 fisherman, max 5"));
    // a house has a work entry without a job
    CHECK_EQ(Line(Job("", 1, 1)), std::string());
    // the places of a field grow with it
    Facts field = Job("Farmer", 4, 6);
    field.workersBySize = true;
    CHECK_EQ(Line(field), std::string("up to 4 farmers, max 6"));
    field.workers = 1;
    CHECK_EQ(Line(field), std::string("1 farmer, max 6"));
}

UNIT_TEST(ext_building_hints_people_and_storage) {
    CHECK_EQ(Line(Home(1, 5)), std::string("5 people"));
    CHECK_EQ(Line(Home(1, 1)), std::string("1 person"));
    CHECK_EQ(Line(Home(5, 5)), std::string("5 families of 5"));
    Facts school = Job("Teacher", 1, 1);
    school.places = 20;
    school.teacher = "teacher";
    CHECK_EQ(Line(school), std::string("1 teacher | 20 students"));
    school.teacher = "doctor";
    CHECK_EQ(Line(school), std::string("1 teacher | 20 patients"));
    school.teacher = "priest";
    CHECK_EQ(Line(school), std::string("1 teacher | 20 visitors"));
    Facts store;
    store.storage = 6000;
    CHECK_EQ(Line(store), std::string("holds 6,000"));
    store.storage = 250;
    store.storagePerTile = true;
    CHECK_EQ(Line(store), std::string("holds 250 per tile"));
    store.storage = 1234567;
    store.storagePerTile = false;
    CHECK_EQ(Line(store), std::string("holds 1,234,567"));
}

UNIT_TEST(ext_building_hints_the_rest_of_the_line) {
    Facts mine = Job("Miner", 15, 30);
    mine.loads = 2000;
    mine.radius = 30;
    const std::vector<Part> parts = PartsOf(mine, Word);
    CHECK_EQ(Line(mine), std::string("15 miners, max 30 | radius 30 | 2,000 loads in total"));
    CHECK(parts.size() == 3 && parts[0].icon == Icon::Job && parts[1].icon == Icon::Radius &&
          parts[2].icon == Icon::Product);
    Facts well;
    well.happyRadius = 20;
    CHECK_EQ(Line(well), std::string("happiness radius 20"));
    CHECK_EQ(Fuel(90.0f), std::string("a third less firewood"));
    CHECK_EQ(Fuel(80.0f), std::string("a quarter less firewood"));
    CHECK_EQ(Fuel(120.0f), std::string("half less firewood"));
    CHECK_EQ(Fuel(50.0f), std::string("a fifth more firewood"));
    CHECK_EQ(Fuel(65.0f), std::string("8% less firewood"));
    CHECK_EQ(Fuel(60.0f), std::string());
    CHECK_EQ(Line(Facts()), std::string());
}

UNIT_TEST(ext_building_hints_work) {
    Facts facts;
    CHECK_EQ(WorkText(facts, Word), std::string());
    facts.work = 80;
    CHECK_EQ(WorkText(facts, Word), std::string("80 work"));
    facts.work = 1200;
    CHECK_EQ(WorkText(facts, Word), std::string("1,200 work"));
}

UNIT_TEST(ext_building_hints_rows) {
    CHECK(RowsOf({ 60, 70, 60 }, 10, 216) == (std::vector<int>{ 0, 0, 0 }));
    CHECK(RowsOf({ 100, 106, 10 }, 10, 216) == (std::vector<int>{ 0, 0, 1 }));
    CHECK(RowsOf({ 100, 107 }, 10, 216) == (std::vector<int>{ 0, 1 }));
    CHECK(RowsOf({ 400, 20, 20 }, 10, 216) == (std::vector<int>{ 0, 1, 1 }));   // too wide on its own: a row for it
    CHECK(RowsOf({}, 10, 216).empty());
}
