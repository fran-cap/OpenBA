// ============================================================================
// tests/unit/ext_extra_limits_test.cpp -- ext.extra_flags_limits, the limits half
// ============================================================================
// src/ext/extra_limits/extra_limits.{h,cpp}, save_state.cpp without the game: the registry row (class C, off
// by default), the category names and the ledger rows a limit name gives, the town's limits (clamped, reset),
// the save-tail codec (round trip, defaults, damaged payloads) and the state travelling in the tail. The
// ledger, the lookup of loaded resources and the recipe patch are runtime.cpp (exe only), looked at in a run.
// ============================================================================
#include "unit.h"
#include "ext/extra_limits/extra_limits.h"
#include "ext/registry.h"
#include "ext/rescan_stamp.h"
#include "ext/savetail.h"
#include "io/settings_file.h"

#include <string>
#include <vector>

namespace {

using IO::SettingsFile::Entries;
using namespace Ext::ExtraLimits;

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

void InstallText(const char* text) {
    Ext::Install(ResolveText(text), Ext::Profile::PerEntry, false);
}

std::vector<uint8_t> Payload() {
    std::vector<uint8_t> p;
    Codec().encode(p);
    return p;
}

}  // namespace

UNIT_TEST(ext_extra_flags_limits_registry_row) {
    const Ext::Entry* e = Ext::FindEntry("extra_flags_limits");
    CHECK(e != nullptr);
    if (!e) {
        return;
    }
    CHECK(e->tier == Ext::Tier::Extension);
    CHECK(e->cls == Ext::Class::C);  // the limits are the town's state: recorded in the save
    CHECK(!e->defaultOn);
    CHECK(e->formatVersion == 2);
    CHECK(Ext::SettingsKey(*e) == "ext.extra_flags_limits");
    CHECK(!ResolveText("").ext.extra_flags_limits);
    CHECK(ResolveText("ext.extra_flags_limits=1\n").ext.extra_flags_limits);
    CHECK(!ResolveText("profile=faithful\n").ext.extra_flags_limits);  // the faithful profile turns it off
    CHECK(Ext::SaveTail::FindCodec("extra_flags_limits") != nullptr);
}

UNIT_TEST(ext_extra_limits_category_names) {
    CHECK_EQ(CategoryFromName("Custom10"), 0);
    CHECK_EQ(CategoryFromName("Custom16"), 6);
    CHECK_EQ(CategoryFromName("Custom30"), 20);
    CHECK_EQ(CategoryFromName("Custom31"), -1);                // the vocabulary stops at 21
    CHECK_EQ(CategoryFromName("Custom9"), -1);
    CHECK_EQ(CategoryFromName("Custom010"), -1);
    CHECK_EQ(CategoryFromName("Custom"), -1);
    CHECK_EQ(CategoryFromName("extracategory1"), -1);  // case-sensitive, as the hook's names were
    CHECK_EQ(CategoryFromName("Custom0"), -1);
    CHECK_EQ(CategoryFromName(""), -1);
    CHECK(CategoryName(0) == "Custom10");
    CHECK(CategoryName(20) == "Custom30");
    CHECK(CategoryName(21).empty() && CategoryName(-1).empty());
    for (int c = 0; c < kCategories; ++c) {
        CHECK_EQ(CategoryFromName(CategoryName(c)), c);
    }
    CHECK_EQ(kLedgerSize, 42);
    CHECK_EQ(kFirstOrdinal, 21);                                      // retail's ledger is 0..20
}

UNIT_TEST(ext_extra_limits_limits_are_clamped_and_reset) {
    Reset();
    for (int c = 0; c < kCategories; ++c) {
        CHECK_EQ(Current().limit[c], kDefaultLimit);
    }
    CHECK(SetLimit(2, 5000));
    CHECK_EQ(Current().limit[2], 5000);
    CHECK(!SetLimit(2, 5000));                                        // no change
    CHECK(SetLimit(2, -50));
    CHECK_EQ(Current().limit[2], 0);                                  // not below zero
    CHECK(SetLimit(2, 5000000));
    CHECK_EQ(Current().limit[2], kMaxLimit);                          // the retail spinner's ceiling
    CHECK(!SetLimit(-1, 10) && !SetLimit(kCategories, 10));
    Limits l;
    l.limit[0] = -5;
    l.limit[1] = 2000000;
    Apply(l);
    CHECK_EQ(Current().limit[0], 0);
    CHECK_EQ(Current().limit[1], kMaxLimit);
    Reset();
    CHECK(Current() == Limits());
    CHECK(!g_ready);  // Reset also ends the ready state of a finished game
}

UNIT_TEST(ext_extra_limits_state_codec_round_trip) {
    Reset();
    SetLimit(0, 250);
    SetLimit(6, 0);
    SetLimit(20, kMaxLimit);
    const Limits want = Current();
    const std::vector<uint8_t> p = Payload();
    Reset();
    CHECK(Current() == Limits());
    CHECK(Codec().decode(p.data(), p.size(), 2));
    CHECK(Current() == want);
    CHECK(Payload() == p);                                            // stable
    Reset();
}

UNIT_TEST(ext_extra_limits_state_codec_default_state_is_still_a_valid_record) {
    Reset();
    const std::vector<uint8_t> p = Payload();
    CHECK(!p.empty());  // the record exists even with default limits
    SetLimit(3, 7);
    CHECK(Codec().decode(p.data(), p.size(), 2));
    CHECK(Current() == Limits());                                     // and a decode replaces what was there
    Reset();
}

UNIT_TEST(ext_extra_limits_state_codec_refuses_a_damaged_payload) {
    Reset();
    SetLimit(1, 321);
    const Limits before = Current();
    const std::vector<uint8_t> good = Payload();
    CHECK(!Codec().decode(good.data(), good.size(), 3));              // a layout this build does not know
    CHECK(!Codec().decode(good.data(), good.size(), 0));
    for (size_t cut = 0; cut < good.size(); cut += 7)                 // cut short anywhere
        CHECK(!Codec().decode(good.data(), cut, 2));
    std::vector<uint8_t> longer = good;
    longer.push_back(0);
    CHECK(!Codec().decode(longer.data(), longer.size(), 2));          // bytes left over
    std::vector<uint8_t> count = good;
    count[0] = 20;
    CHECK(!Codec().decode(count.data(), count.size(), 2));            // another category count
    std::vector<uint8_t> name = good;
    name[4 + 4 + 7] = '2';  // "Custom10" -> "Custom11" in the first entry
    CHECK(!Codec().decode(name.data(), name.size(), 2));              // a name that is not the category's own
    std::vector<uint8_t> neg = good;
    neg[4 + 4 + 8 + 3] = 0x80;                                       // the first limit's high byte: negative
    CHECK(!Codec().decode(neg.data(), neg.size(), 2));
    std::vector<uint8_t> huge = good;
    huge[4 + 4 + 14 + 2] = 0x10;                                      // 0x00100000 + ...: over kMaxLimit
    huge[4 + 4 + 14 + 3] = 0;
    CHECK(!Codec().decode(huge.data(), huge.size(), 2));
    CHECK(Current() == before);  // a refused payload leaves nothing half-applied
    Reset();
}

UNIT_TEST(ext_extra_limits_history_pads_and_overwrites) {
    Reset();
    CHECK_EQ(HistorySize(), 0);
    int32_t stock[kCategories];
    for (int c = 0; c < kCategories; ++c) {
        stock[c] = 10 + c;
    }
    RecordHistory(3, stock);                                          // samples 0..2 were not recorded: 0
    CHECK_EQ(HistorySize(), 4);
    CHECK_EQ(HistoryAt(0, 0), 0);
    CHECK_EQ(HistoryAt(0, 3), 10);
    CHECK_EQ(HistoryAt(20, 3), 30);
    for (int c = 0; c < kCategories; ++c) {
        stock[c] = 100 + c;
    }
    RecordHistory(4, stock);                                          // the next sample appends
    CHECK_EQ(HistorySize(), 5);
    CHECK_EQ(HistoryAt(5, 4), 105);
    CHECK_EQ(HistoryAt(5, 3), 15);
    RecordHistory(2, stock);  // an earlier index cuts back to it (a load of a shorter history)
    CHECK_EQ(HistorySize(), 3);
    CHECK_EQ(HistoryAt(0, 2), 100);
    CHECK_EQ(HistoryAt(0, 3), 0);                                     // outside what is held: 0
    CHECK_EQ(HistoryAt(-1, 0), 0);
    CHECK_EQ(HistoryAt(kCategories, 0), 0);
    RecordHistory(-1, stock);
    RecordHistory(kMaxHistory, stock);
    CHECK_EQ(HistorySize(), 3);                                       // out-of-range samples are ignored
    Reset();
    CHECK_EQ(HistorySize(), 0);                                       // Reset (a new game) drops the history
}

UNIT_TEST(ext_extra_limits_history_travels_in_the_record) {
    Reset();
    SetLimit(2, 55);
    int32_t stock[kCategories];
    for (int s = 0; s < 6; ++s) {
        for (int c = 0; c < kCategories; ++c) {
            stock[c] = s * 100 + c;
        }
        RecordHistory(s, stock);
    }
    const std::vector<uint8_t> p = Payload();
    const Limits want = Current();
    Reset();
    CHECK(Codec().decode(p.data(), p.size(), 2));
    CHECK(Current() == want);
    CHECK_EQ(HistorySize(), 6);
    CHECK_EQ(HistoryAt(4, 5), 504);
    CHECK_EQ(HistoryAt(20, 0), 20);
    CHECK(Payload() == p);                                            // stable
    Reset();
}

UNIT_TEST(ext_extra_limits_a_history_of_zeros_is_not_written) {
    Reset();
    int32_t stock[kCategories] = {};
    for (int s = 0; s < 50; ++s) {
        RecordHistory(s, stock);
    }
    const std::vector<uint8_t> p = Payload();
    Reset();
    CHECK(p == Payload());  // the same bytes as with no history at all
    CHECK(Codec().decode(p.data(), p.size(), 2));
    CHECK_EQ(HistorySize(), 0);
    Reset();
}

UNIT_TEST(ext_extra_limits_a_v1_record_loads_without_history) {
    Reset();
    SetLimit(7, 1234);
    int32_t stock[kCategories];
    for (int c = 0; c < kCategories; ++c) {
        stock[c] = 9;
    }
    RecordHistory(0, stock);
    std::vector<uint8_t> v1 = Payload();
    // v2 = v1 + u32 samples + 21 x i32 (one sample): cut back to v1
    v1.resize(v1.size() - 4 - 4 * kCategories);
    const Limits want = Current();
    Reset();
    CHECK(Codec().decode(v1.data(), v1.size(), 1));
    CHECK(Current() == want);
    CHECK_EQ(HistorySize(), 0);
    std::vector<uint8_t> extra = v1;
    extra.push_back(0);
    CHECK(!Codec().decode(extra.data(), extra.size(), 1));            // v1 has nothing after the limits
    Reset();
}

UNIT_TEST(ext_extra_limits_refuses_a_damaged_history) {
    Reset();
    int32_t stock[kCategories];
    for (int c = 0; c < kCategories; ++c) {
        stock[c] = c + 1;
    }
    RecordHistory(0, stock);
    RecordHistory(1, stock);
    const std::vector<uint8_t> good = Payload();
    const size_t samplesAt = good.size() - 4 - 4 * kCategories * 2;   // where the u32 sample count sits
    Reset();
    SetLimit(0, 5);
    const Limits before = Current();
    std::vector<uint8_t> bigger = good;                               // a count the payload cannot hold
    bigger[samplesAt] = 3;
    CHECK(!Codec().decode(bigger.data(), bigger.size(), 2));
    std::vector<uint8_t> huge = good;                                 // over kMaxHistory
    huge[samplesAt + 3] = 0x7f;
    CHECK(!Codec().decode(huge.data(), huge.size(), 2));
    for (size_t cut = samplesAt; cut < good.size(); cut += 5)         // cut short anywhere in the history
        CHECK(!Codec().decode(good.data(), cut, 2));
    CHECK(Current() == before);                                       // nothing half-applied
    CHECK_EQ(HistorySize(), 0);
    Reset();
}

UNIT_TEST(ext_extra_limits_state_travels_in_the_tail) {
    Reset();
    SetLimit(4, 777);
    Ext::State s = ResolveText("ext.extra_flags_limits=1\n");
    Ext::Install(s, Ext::Profile::PerEntry, false);
    Ext::LockForGame(&s);
    std::vector<Ext::SaveTail::Record> recs = Ext::SaveTail::ActiveRecords();
    bool found = false;
    for (const Ext::SaveTail::Record& r : recs)
        if (r.id == "extra_flags_limits") {
            found = true;
            CHECK(!r.payload.empty() && r.formatVersion == 2);
        }
    CHECK(found);
    const std::vector<uint8_t> tail = Ext::SaveTail::Encode(recs);
    Reset();
    std::vector<Ext::SaveTail::Record> back;
    CHECK(Ext::SaveTail::Decode(tail.data(), tail.size(), back) == Ext::SaveTail::Status::Ok);
    std::string offending;
    CHECK(Ext::SaveTail::Validate(back, &offending) == Ext::SaveTail::Status::Ok);
    CHECK(Ext::SaveTail::ApplyState(back, &offending));
    CHECK_EQ(Current().limit[4], 777);  // the town's limit came back with the save
    Ext::UnlockForGame(&s);
    Ext::SaveTail::ResetAllState();
    CHECK(Current() == Limits());                                     // and went with the game
    InstallText("");
}

UNIT_TEST(ext_extra_limits_the_reset_follows_the_lock_owner) {
    // A reload can lock the new loop before the old one is destroyed. The old loop's unlock must not wipe
    // the limits the new town just decoded.
    Reset();
    int oldGame = 0;
    int newGame = 0;
    Ext::State s = ResolveText("ext.extra_flags_limits=1\n");
    Ext::Install(s, Ext::Profile::PerEntry, false);
    Ext::LockForGame(&oldGame);
    Ext::LockForGame(&newGame);
    SetLimit(4, 777);
    const std::vector<uint8_t> payload = Payload();
    Reset();
    CHECK(Codec().decode(payload.data(), payload.size(), 2));
    CHECK_EQ(Current().limit[4], 777);
    Ext::UnlockForGame(&oldGame);                                     // not the owner: ignored
    CHECK_EQ(Current().limit[4], 777);
    Ext::UnlockForGame(&newGame);                                     // the owner: the town is over
    CHECK(Current() == Limits());
    InstallText("");
}

UNIT_TEST(ext_extra_limits_row_names_give_ledger_slots) {
    using namespace Ext::ExtraLimits;
    CHECK_EQ(OrdinalOfRowName("Dialog/TownHall.rsc:resourceLimitConfigCustom10"), kFirstOrdinal);
    CHECK_EQ(OrdinalOfRowName("Dialog\CCCTownHall.rsc:resourceLimitConfigCustom30"), kFirstOrdinal + 20);
    CHECK_EQ(OrdinalOfRowName("resourceLimitConfigCustom16"), kFirstOrdinal + 6);
    // as the loader spells it
    CHECK_EQ(OrdinalOfRowName("dialog\\townhall.rsc:resourcelimitconfigcustom11"), kFirstOrdinal + 1);
    CHECK_EQ(OrdinalOfRowName("Dialog/TownHall.rsc:resourceLimitConfigCustom31"), -1);
    CHECK_EQ(OrdinalOfRowName("Dialog/TownHall.rsc:resourceLimitConfigCustom9"), -1);
    CHECK_EQ(OrdinalOfRowName("Dialog/TownHall.rsc:resourceLimitConfigCustom012"), -1);
    CHECK_EQ(OrdinalOfRowName("Dialog/TownHall.rsc:resourceLimitConfigCustom3"), -1);
    CHECK_EQ(OrdinalOfRowName("Dialog/TownHall.rsc:resourceLimitConfigCustom"), -1);
    CHECK_EQ(OrdinalOfRowName(""), -1);
}

UNIT_TEST(ext_extra_limits_side_flag_counts_as_the_category_of_the_same_name) {
    using namespace Ext::ExtraLimits;
    CHECK_EQ(CategoryOfSideMask(0), -1);
    CHECK_EQ(CategoryOfSideMask(1u << 0), CategoryFromName("Custom10"));
    CHECK_EQ(CategoryOfSideMask(1u << 1), CategoryFromName("Custom11"));
    CHECK_EQ(CategoryOfSideMask(1u << 20), CategoryFromName("Custom30"));
    CHECK_EQ(CategoryOfSideMask((1u << 3) | (1u << 7)), 3);          // more than one flag: the lowest
    CHECK_EQ(CategoryOfSideMask(1u << 21), -1);                      // beyond Custom30
}

UNIT_TEST(ext_rescan_stamp_walks_only_when_the_loaded_resources_changed) {
    Ext::ResourceStamp stamp;
    CHECK(stamp.Changed(0, 0));            // nothing taken yet: the first walk happens
    stamp.Take(100, 3);
    CHECK(!stamp.Changed(100, 3));         // nothing loaded since: no walk
    CHECK(stamp.Changed(101, 3));          // a resource loaded
    CHECK(stamp.Changed(100, 4));          // a clean sweep dropped some
    stamp.Take(101, 3);
    CHECK(!stamp.Changed(101, 3));
    stamp.Reset();                          // a new game or load
    CHECK(stamp.Changed(101, 3));
}

UNIT_TEST(ext_extra_limits_a_building_follows_its_goods_only_when_they_share_one_category) {
    using namespace Ext::ExtraLimits;
    const int c11 = CategoryFromName("Custom11");
    const int c12 = CategoryFromName("Custom12");
    const int one[] = {c11};
    const int same[] = {c11, c11, c11};
    const int mixed[] = {c11, c12};
    const int unflagged[] = {-1};
    const int partly[] = {c11, -1};
    CHECK_EQ(CommonCategory(one, 1), c11);          // a forester's one tree good
    CHECK_EQ(CommonCategory(same, 3), c11);         // a herbalist whose herbs all count alike
    CHECK_EQ(CommonCategory(mixed, 2), -1);         // goods in different categories: keep the compiled limit
    CHECK_EQ(CommonCategory(unflagged, 1), -1);     // a vanilla good has no side flag: nothing changes
    CHECK_EQ(CommonCategory(partly, 2), -1);        // one flagged and one not: keep the compiled limit
    CHECK_EQ(CommonCategory(one, 0), -1);           // no goods
    CHECK_EQ(CommonCategory(nullptr, 3), -1);
}

UNIT_TEST(ext_extra_limits_limit_names_are_ledger_rows) {
    using Ext::ExtraLimits::LimitOrdinalFromName;
    CHECK_EQ(LimitOrdinalFromName("Log"), 0);
    CHECK_EQ(LimitOrdinalFromName("Fuel"), 3);
    CHECK_EQ(LimitOrdinalFromName("Herbs"), 6);
    CHECK_EQ(LimitOrdinalFromName("Textile"), 10);
    CHECK_EQ(LimitOrdinalFromName("Custom0"), 11);    // retail's ten open limits
    CHECK_EQ(LimitOrdinalFromName("Custom9"), 20);
    CHECK_EQ(LimitOrdinalFromName("Custom10"), 21);   // the extension's first
    CHECK_EQ(LimitOrdinalFromName("Custom14"), 25);
    CHECK_EQ(LimitOrdinalFromName("Custom30"), 41);
    CHECK_EQ(LimitOrdinalFromName("Custom31"), -1);
    CHECK_EQ(LimitOrdinalFromName("Custom"), -1);
    CHECK_EQ(LimitOrdinalFromName("custom14"), -1);   // case-sensitive
    CHECK_EQ(LimitOrdinalFromName("Wood"), -1);       // a flag name, not a limit
    CHECK_EQ(LimitOrdinalFromName(""), -1);
}
