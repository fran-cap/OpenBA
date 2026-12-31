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
    CHECK(DrawnHeight(0, kSurfaceRaw) == 0);
    CHECK(DrawnHeight(512, kSurfaceRaw) == 512);
    CHECK(DrawnHeight(-64, kSurfaceRaw) == -64);   // a shore cell above the waterline
    CHECK(DrawnHeight(kSurfaceRaw, kSurfaceRaw) == kSurfaceRaw);
    CHECK(!Submerged(kSurfaceRaw, kSurfaceRaw));
}

UNIT_TEST(ext_radius_on_water_submerged_vertex_goes_to_the_surface) {
    CHECK(Submerged(kWaterRaw, kSurfaceRaw));
    CHECK(DrawnHeight(kWaterRaw, kSurfaceRaw) == kSurfaceRaw);
    CHECK(DrawnHeight(-576, kSurfaceRaw) == kSurfaceRaw);   // -2.25, where the underwater tint is full
    CHECK(DrawnHeight(-32768, kSurfaceRaw) == kSurfaceRaw);
}

UNIT_TEST(ext_radius_on_water_surface_is_above_the_tint) {
    // The decal programs tint from -0.75 (raw -192) down: the surface height takes none.
    CHECK(kSurfaceRaw > kWaterRaw);
    // Still within a hair of the water: under a sixteenth of a cell.
    CHECK(kSurfaceRaw - kWaterRaw < 16);
}

UNIT_TEST(ext_radius_on_water_surface_clears_the_highest_water_plane) {
    // Rivers only (planes at -192 and below): the lowest surface.
    CHECK(SurfaceFor(-192) == kSurfaceRaw);
    CHECK(SurfaceFor(-230) == kSurfaceRaw);
    CHECK(SurfaceFor(-32768) == kSurfaceRaw);
    // A lake plane at or above it: the surface goes just over the plane.
    CHECK(SurfaceFor(-186) == -184);
    CHECK(SurfaceFor(-150) == -148);
    // A bank under that plane (dry to the eye, behind the water's depth) counts as under the surface.
    CHECK(Submerged(-160, SurfaceFor(-150)));
    CHECK(DrawnHeight(-160, SurfaceFor(-150)) == -148);
    CHECK(!Submerged(-100, SurfaceFor(-150)));
    // Never above the ground level.
    CHECK(SurfaceFor(-1) == 0);
    CHECK(SurfaceFor(500) == 0);
    CHECK(SurfaceFor(32767) == 0);
}

UNIT_TEST(ext_radius_on_water_sorts_after_the_water_and_before_the_shore_strip) {
    CHECK(kSortKey > (0x3900 | 0x00ff));   // the river ranges
    CHECK(kSortKey > (0x4000 | 0x1ffd));   // the lake ranges (the strip's own term is the one above them)
    CHECK(kSortKey < 0x5fff);              // ext.better_water's shore strip: it writes depth along the banks
    CHECK(kSortKey > 3);                   // retail's term for the circle
}
