// ============================================================================
// tests/unit/ext_radius_on_water_test.cpp -- ext.radius_on_water
// ============================================================================
// The registry row (class A, ON) and the rules in src/ext/radius_on_water/radius_on_water_math.h: which
// vertices of a work circle are lifted, to where, and where the circle sorts. The draw needs the running game.
// ============================================================================
#include "unit.h"
#include "ext/radius_on_water/radius_on_water_math.h"
#include "ext/registry.h"
#include "io/settings_file.h"

#include <string>

namespace {

using IO::SettingsFile::Entries;
using namespace Ext::RadiusOnWater;

bool EntriesLookup(void* ctx, const char* key, std::string& value) {
    const Entries* entries = static_cast<const Entries*>(ctx);
    for (const IO::SettingsFile::Entry& e : *entries) {
        if (e.key == key) {
            value = e.value;
            return true;
        }
    }
    return false;
}

Ext::State ResolveText(const char* text) {
    Entries entries = IO::SettingsFile::Parse(std::string(text));
    return Ext::Resolve(&EntriesLookup, &entries, nullptr, nullptr);
}

}  // namespace

UNIT_TEST(ext_radius_on_water_registry_row) {
    const Ext::Entry* e = Ext::FindEntry("radius_on_water");
    CHECK(e != nullptr);
    if (e == nullptr) return;
    CHECK(e->tier == Ext::Tier::Extension);
    CHECK(e->cls == Ext::Class::A);   // a draw-time lift, the decal is not changed
    CHECK(e->defaultOn);
    CHECK(e->formatVersion == 0);
    CHECK(Ext::SettingsKey(*e) == "ext.radius_on_water");
    CHECK(ResolveText("").ext.radius_on_water);
    CHECK(!ResolveText("ext.radius_on_water=0\n").ext.radius_on_water);
    CHECK(!ResolveText("profile=faithful\next.radius_on_water=1\n").ext.radius_on_water);
}

UNIT_TEST(ext_radius_on_water_land_vertex_keeps_its_height) {
    CHECK(DrawnHeight(0) == 0);
    CHECK(DrawnHeight(512) == 512);
    CHECK(DrawnHeight(-64) == -64);            // a shore cell above the waterline
    CHECK(DrawnHeight(kSurfaceRaw) == kSurfaceRaw);
    CHECK(!Submerged(kSurfaceRaw));
}

UNIT_TEST(ext_radius_on_water_submerged_vertex_goes_to_the_surface) {
    CHECK(Submerged(kWaterRaw));
    CHECK(DrawnHeight(kWaterRaw) == kSurfaceRaw);
    CHECK(DrawnHeight(-576) == kSurfaceRaw);   // -2.25, where the underwater tint is full
    CHECK(DrawnHeight(-32768) == kSurfaceRaw);
}

UNIT_TEST(ext_radius_on_water_surface_is_above_the_tint_and_the_water) {
    // The decal programs tint from -0.75 (raw -192) down: the surface height takes none.
    CHECK(kSurfaceRaw > kWaterRaw);
    // Still within a hair of the water: under a sixteenth of a cell.
    CHECK(kSurfaceRaw - kWaterRaw < 16);
}

UNIT_TEST(ext_radius_on_water_sorts_after_every_water_item) {
    CHECK(kSortKey > (0x3900 | 0x00ff));   // the river ranges
    CHECK(kSortKey > (0x4000 | 0x1fff));   // the lake ranges
    CHECK(kSortKey > 0x5fff);              // ext.better_water's shore strip
    CHECK(kSortKey > 3);                   // retail's term for the circle
}
