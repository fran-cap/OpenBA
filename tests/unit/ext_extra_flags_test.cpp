// ============================================================================
// tests/unit/ext_extra_flags_test.cpp -- ext.extra_flags_limits, the flags half
// ============================================================================
// src/ext/extra_flags/extra_flags.{h,cpp} and src/ext/object_entries.cpp without the game: the registry row
// (class C, off by default), the flag vocabulary, a flag list (side flags, real flags added and removed), the
// flags the loaded objects carry (what a path grants and changes) and the text helpers for the entries a
// compiled object carries. The lookup of loaded resources and the accept test at the six sites are
// runtime.cpp and the seams (exe only), looked at in a run.
// ============================================================================
#include "unit.h"
#include "ext/extra_flags/extra_flags.h"
#include "ext/real_flags.h"
#include "ext/registry.h"
#include "ext/savetail.h"
#include "ext/object_entries.h"
#include "io/settings_file.h"

#include <string>

namespace {

using IO::SettingsFile::Entries;
using namespace Ext::ExtraFlags;

bool EntriesLookup(void* ctx, const char* key, std::string& value) {
    const Entries* entries = static_cast<const Entries*>(ctx);
    for (const IO::SettingsFile::Entry& e : *entries)
        if (e.key == key) {
            value = e.value;
            return true;
        }
    return false;
}

Ext::State ResolveText(const char* text) {
    Entries entries = IO::SettingsFile::Parse(std::string(text));
    return Ext::Resolve(&EntriesLookup, &entries, nullptr, nullptr);
}

}  // namespace

UNIT_TEST(ext_extra_flags_flag_names) {
    CHECK_EQ(FlagFromName("Custom10"), 0);                            // the vocabulary starts at Custom10
    CHECK_EQ(FlagFromName("Custom15"), 5);
    CHECK_EQ(FlagFromName("Custom29"), 19);                           
    CHECK_EQ(FlagFromName("Custom30"), 20);                           // the last
    CHECK_EQ(FlagFromName("Custom31"), -1);
    CHECK_EQ(FlagFromName("Custom9"), -1);
    CHECK_EQ(FlagFromName("Custom9"), -1);  // retail's own Custom0..9 are the compiler's
    CHECK_EQ(FlagFromName("Custom010"), -1);
    CHECK_EQ(FlagFromName("Custom109"), -1);
    CHECK_EQ(FlagFromName("custom20"), -1);  // case-sensitive, as the hook's names were
    CHECK_EQ(FlagFromName("Custom"), -1);
    CHECK_EQ(FlagFromName("Fuel"), -1);
    CHECK_EQ(FlagFromName(""), -1);
    CHECK(FlagName(0) == "Custom10" && FlagName(20) == "Custom30");
    CHECK(FlagName(21).empty() && FlagName(-1).empty());
    for (int b = 0; b < kFlags; ++b) {
        CHECK_EQ(FlagFromName(FlagName(b)), b);
    }
}

UNIT_TEST(ext_object_entries_text_helpers) {
    CHECK(Ext::ObjectEntries::Trim("  a b \t\r\n") == "a b");
    CHECK(Ext::ObjectEntries::Trim("   ").empty());
    CHECK(Ext::ObjectEntries::NormalizePath("  Template/RawMaterial.rsc:RawMaterial ") ==
          "template\\rawmaterial.rsc:rawmaterial");
}

UNIT_TEST(ext_extra_flags_config_grants_masks_and_real_changes) {
    using namespace Ext::ExtraFlags;
    const std::string good = "template\\a.rsc:rawmaterial";
    Config cfg;
    CHECK(cfg.Empty());
    FlagDelta side;
    CHECK(ParseFlagDelta("Custom12,Custom14", side));
    cfg.Add(good, side);
    CHECK(!cfg.Empty());
    CHECK_EQ(static_cast<int>(cfg.MaskOf(good)), (1 << 2) | (1 << 4));
    CHECK_EQ(static_cast<int>(cfg.MaskOf("template\\b.rsc:rawmaterial")), 0);   // another path grants nothing
    CHECK(!cfg.TouchesRealFlags(good));
    const uint32_t fuel = Ext::RealFlagBit("Fuel");
    const uint32_t wood = Ext::RealFlagBit("Wood");
    // untouched: its own flags
    CHECK_EQ(static_cast<int>(cfg.RealFlagsOf(good, fuel)), static_cast<int>(fuel));
    FlagDelta real;
    CHECK(ParseFlagDelta("-Fuel,Wood,Custom15", real));
    cfg.Add(good, real);   // a path that is added twice gets both
    CHECK_EQ(cfg.entries.size(), static_cast<size_t>(1));
    CHECK_EQ(static_cast<int>(cfg.MaskOf(good)), (1 << 2) | (1 << 4) | (1 << 5));
    CHECK(cfg.TouchesRealFlags(good));
    CHECK_EQ(static_cast<int>(cfg.RealFlagsOf(good, fuel)), static_cast<int>(wood));   // Fuel out, Wood in
    CHECK_EQ(static_cast<int>(cfg.RealFlagsOf(good, fuel | wood)), static_cast<int>(wood));
}

UNIT_TEST(ext_flag_delta_and_list_path_from_a_compiled_object) {
    using Ext::ExtraFlags::FlagDelta;
    using Ext::ExtraFlags::ParseFlagDelta;
    FlagDelta d;
    CHECK(ParseFlagDelta("-Fuel,-WoodFuel,Custom14", d));
    CHECK_EQ(static_cast<int>(d.side), 1 << 4);
    CHECK(d.removeReal != 0 && d.addReal == 0);
    CHECK(ParseFlagDelta("Edible, Custom30,Custom10", d));
    CHECK_EQ(static_cast<int>(d.side), (1 << 20) | 1);
    CHECK(d.addReal != 0 && d.removeReal == 0);
    CHECK(!ParseFlagDelta("", d));
    CHECK(!ParseFlagDelta("Nonsense", d));
    CHECK(!ParseFlagDelta("-Nonsense", d));
    CHECK(!ParseFlagDelta("Fuel,-Fuel", d));               // added and removed
    std::string list, member;
    int index = -1;
    CHECK(Ext::ObjectEntries::SplitListPath("_merchants[3]._sellFlags", list, index, member));
    CHECK(list == "_merchants" && index == 3 && member == "_sellFlags");
    CHECK(Ext::ObjectEntries::SplitListPath("_fillType[12]._flags", list, index, member));
    CHECK(list == "_fillType" && index == 12 && member == "_flags");
    CHECK(!Ext::ObjectEntries::SplitListPath("_flags", list, index, member));
    CHECK(!Ext::ObjectEntries::SplitListPath("_merchants[x]._sellFlags", list, index, member));
    CHECK(!Ext::ObjectEntries::SplitListPath("_merchants[1]", list, index, member));
    CHECK(!Ext::ObjectEntries::SplitListPath("_a[1]._b._c", list, index, member));   // one level only
}

UNIT_TEST(ext_object_entries_split_an_entry) {
    std::string field, text;
    CHECK(Ext::ObjectEntries::SplitEntry("@openba|_flags|-Stone,Custom20", field, text));
    CHECK(field == "_flags");
    CHECK(text == "-Stone,Custom20");
    CHECK(Ext::ObjectEntries::SplitEntry("@openba|_storageFlags| Custom14 ", field, text));
    CHECK(field == "_storageFlags");
    CHECK(text == "Custom14");
    // a field inside a list item
    CHECK(Ext::ObjectEntries::SplitEntry("@openba|_products[1]._resourceLimit|Custom13", field, text));
    CHECK(field == "_products[1]._resourceLimit");
    CHECK(text == "Custom13");
    CHECK(!Ext::ObjectEntries::SplitEntry("Template\\Foo.rsc", field, text));   // an ordinary dependency
    CHECK(!Ext::ObjectEntries::SplitEntry("@openba|_flags|", field, text));     // no text
    CHECK(!Ext::ObjectEntries::SplitEntry("@openba|_flags", field, text));      // no second bar
    CHECK(!Ext::ObjectEntries::SplitEntry("@openba||Custom12", field, text));   // no field
    CHECK(!Ext::ObjectEntries::SplitEntry("", field, text));
}

