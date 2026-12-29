// ============================================================================
// tests/unit/town_roster_test.cpp -- CACHE_CITIZENS: the town roster
// ============================================================================
// src/game/Game/town_roster_core.h against plain transcriptions of the retail walks it answers
// for: FindHome's prescan and its residence scan (0x140110e70), FindSpouse (0x14010fe40), the
// counts of GiveBirth (0x140111b90) and the sick test (0x1400893c0). The town here is a model:
// the fields those walks read, in lists shaped like Collection::Array.
// docs/extensions/handins/CACHE_CITIZENS.md
// ============================================================================
#include "unit.h"
#include "Game/town_roster_core.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <random>
#include <vector>

namespace {

using namespace TownRoster;

template <class T>
struct ListOf {
    std::vector<T> items;
    T*             _data = nullptr;
    int            _size = 0;

    void Refresh() {
        _data = items.data();
        _size = static_cast<int>(items.size());
    }
    void Append(T value) {
        items.push_back(value);
        Refresh();
    }
    void Remove(T value) {   // Array::Remove 0x140002cc0: every equal entry, the order kept
        items.erase(std::remove(items.begin(), items.end(), value), items.end());
        Refresh();
    }
};

struct Home {
    bool             hasStore = true;
    std::vector<int> families;   // the member count of each household slot
};

struct Citizen {
    float age      = 0.0f;
    float adultAge = 10.0f;
    bool  inSchool = false;
    Home* home     = nullptr;
    int   gender   = 0;
    bool  sick     = false;
    Citizen* spouse = nullptr;
};

constexpr float kMarriageAge   = 14.0f;   // CitizenDescription::marriageAge / marriageRange
constexpr float kMarriageRange = 6.0f;

uint8_t CitizenFlagsOf(Citizen* const& c) {
    auto homeSlots = [c]() -> int {
        return c->home->hasStore ? static_cast<int>(c->home->families.size()) : kNoResidenceComponent;
    };
    const uint8_t adult = AdultFlags(c->age, c->adultAge, c->inSchool, c->home != nullptr, homeSlots);
    return adult | SingleFlags(c->spouse != nullptr, c->age, kMarriageAge) | (c->sick ? kSick : 0);
}

uint8_t HomeFlagsOf(Home* const& h) {
    const bool anyFree = std::any_of(h->families.begin(), h->families.end(), [](int n) { return n < 1; });
    return OpenFlag(static_cast<int>(h->families.size()), anyFree);
}

enum class Prescan { No, Bails, Faults };

// 0x140110e70, the loop over the citizen list.
Prescan RetailPrescan(const ListOf<Citizen*>& list, const Citizen* self) {
    for (int i = 0; i < list._size; ++i) {
        const Citizen* other = list._data[i];
        if (other == self) continue;
        if (other->adultAge <= other->age && !other->inSchool) {
            if (other->home == nullptr) return Prescan::Bails;
            if (self->home->families.size() == 1) {
                if (!other->home->hasStore) return Prescan::Faults;
                if (other->home->families.size() > 1) return Prescan::Bails;
            }
        }
    }
    return Prescan::No;
}

using CitizenRoster = FlagList<ListOf<Citizen*>, Citizen*>;
using HomeRoster    = FlagList<ListOf<Home*>, Home*>;

// CitizenComponent::FindHome's rosterBails.
Prescan RosterPrescan(CitizenRoster& roster, const ListOf<Citizen*>& list, const Citizen* self) {
    roster.Sync(list, CitizenFlagsOf);
    if (roster.Count(kNoStore) != 0) return RetailPrescan(list, self);
    if (roster.Count(kHomeless) != 0) return Prescan::Bails;
    return self->home->families.size() == 1 && roster.Count(kShared) != 0 ? Prescan::Bails : Prescan::No;
}

// 0x14010fe40, one candidate.
bool IsMatch(const Citizen* self, const Citizen* cand) {
    if (cand->gender == self->gender || cand->spouse != nullptr) return false;
    if (!(kMarriageAge <= cand->age && cand->age != kMarriageAge)) return false;
    return static_cast<float>(std::fabs(static_cast<double>(cand->age - self->age))) <= kMarriageRange;
}

const Citizen* RetailSpouse(const ListOf<Citizen*>& list, const Citizen* self) {
    for (int i = 0; i < list._size; ++i)
        if (IsMatch(self, list._data[i])) return list._data[i];
    return nullptr;
}

const Citizen* RosterSpouse(CitizenRoster& roster, const ListOf<Citizen*>& list, const Citizen* self,
                            uint8_t mask) {
    roster.Sync(list, CitizenFlagsOf);
    for (int i = roster.Next(0, mask); i < list._size; i = roster.Next(i + 1, mask))
        if (IsMatch(self, list._data[i])) return list._data[i];
    return nullptr;
}

// 0x140111b90's two counts, `eligible` in the high half.
int BirthCounts(const Citizen* cand) {
    if (cand->spouse != nullptr || !(cand->age <= kMarriageRange)) return 0;
    return 0x10000 + (cand->gender == 1 ? 1 : 0);
}

bool SinglesAgree(CitizenRoster& roster, const ListOf<Citizen*>& list, const Citizen* self) {
    const Citizen* const retail = RetailSpouse(list, self);
    if (RosterSpouse(roster, list, self, kMarriageable) != retail) return false;
    if (RosterSpouse(roster, list, self, kUnmarried) != retail) return false;
    int  retailCounts = 0, counts = 0;
    bool anySick = false;
    for (int i = 0; i < list._size; ++i) {
        retailCounts += BirthCounts(list._data[i]);
        anySick = anySick || list._data[i]->sick;
    }
    for (int i = roster.Next(0, kUnmarried); i < list._size; i = roster.Next(i + 1, kUnmarried))
        counts += BirthCounts(list._data[i]);
    return counts == retailCounts && anySick == (roster.Count(kSick) != 0);
}

bool RetailVisits(const Home* h, bool anyHousehold) {
    if (!anyHousehold && !(h->families.size() < 2)) return false;
    for (int members : h->families)
        if (members < 1) return true;
    return false;
}

bool HomeScanAgrees(HomeRoster& roster, const ListOf<Home*>& list, bool anyHousehold) {
    const uint8_t mask = anyHousehold ? kOpenSingle | kOpenShared : kOpenSingle;
    roster.Sync(list, HomeFlagsOf);
    int next = roster.Next(0, mask);
    for (int i = 0; i < list._size; ++i) {
        if (!RetailVisits(list._data[i], anyHousehold)) continue;
        if (next != i) return false;
        next = roster.Next(i + 1, mask);
    }
    return next == list._size;
}

}  // namespace

// Every town of up to three other citizens, each in one of six states, asked by a citizen of a
// one-slot home and by one of a two-slot home.
UNIT_TEST(town_roster_prescan_equals_retail_on_every_small_town) {
    Home single, shared, bare;
    single.families = { 1 };
    shared.families = { 1, 1 };
    bare.hasStore   = false;
    const Citizen states[] = {
        { 3.0f, 10.0f, false, nullptr },    // a child
        { 12.0f, 10.0f, true, nullptr },    // a student
        { 10.0f, 10.0f, false, nullptr },   // an adult without a home
        { 12.0f, 10.0f, false, &single }, { 12.0f, 10.0f, false, &shared }, { 12.0f, 10.0f, false, &bare },
    };
    int wrong = 0;
    for (Home* own : { &single, &shared }) {
        for (int count = 0; count <= 3; ++count) {
            const int towns = count == 0 ? 1 : count == 1 ? 6 : count == 2 ? 36 : 216;
            for (int town = 0; town < towns; ++town) {
                Citizen self{ 20.0f, 10.0f, false, own };
                Citizen others[3];
                for (int at = 0; at <= count; ++at) {   // the asker's place in the list
                    ListOf<Citizen*> list;
                    int code = town;
                    for (int i = 0; i < count; ++i, code /= 6) {
                        others[i] = states[code % 6];
                        if (i == at) list.Append(&self);
                        list.Append(&others[i]);
                    }
                    if (at == count) list.Append(&self);
                    CitizenRoster roster;
                    if (RosterPrescan(roster, list, &self) != RetailPrescan(list, &self)) ++wrong;
                }
            }
        }
    }
    CHECK_EQ(wrong, 0);
}

// Random towns under random events, each noted the way the game's writers note it.
UNIT_TEST(town_roster_equals_retail_through_random_events) {
    std::mt19937 rng(511);
    auto pick = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    int wrong = 0;
    int no = 0, bails = 0, spouses = 0, noSpouse = 0;
    for (int run = 0; run < 60; ++run) {
        std::vector<std::unique_ptr<Citizen>> citizens;
        std::vector<std::unique_ptr<Home>>    homes;
        ListOf<Citizen*> list;
        ListOf<Home*>    residences;
        CitizenRoster roster;
        HomeRoster    homeRoster;
        const bool sharedHomes = run % 3 != 0;
        const int  homeless    = run % 4 == 0 ? 3 : 200;   // one move in this many ends without a home

        auto addHome = [&] {
            homes.push_back(std::make_unique<Home>());
            Home* h = homes.back().get();
            h->families.resize(static_cast<size_t>(sharedHomes && pick(9) == 0 ? 2 + pick(3) : 1));
            for (int& members : h->families) members = pick(3);
            residences.Append(h);
            homeRoster.Added(residences, h, HomeFlagsOf);
        };
        auto addCitizen = [&] {
            citizens.push_back(std::make_unique<Citizen>());
            Citizen* c = citizens.back().get();
            c->age    = static_cast<float>(pick(30));
            c->gender = pick(2);
            c->home = homes[static_cast<size_t>(pick(static_cast<int>(homes.size())))].get();
            list.Append(c);
            roster.Added(list, c, CitizenFlagsOf);
        };
        for (int i = 0; i < 8; ++i) addHome();
        for (int i = 0; i < 40; ++i) addCitizen();

        for (int step = 0; step < 600; ++step) {
            Citizen* c = list._size > 0 ? list._data[pick(list._size)] : nullptr;
            Home*    h = residences._data[pick(residences._size)];
            switch (pick(11)) {
            case 0:
            case 1: {   // Update's aging step
                if (c == nullptr) break;
                const float old = c->age;
                c->age = old + 0.5f * static_cast<float>(pick(8));
                if (AgeStepNoted(c->adultAge, kMarriageAge, old, c->age))
                    roster.Note(list, c, CitizenFlagsOf);
                break;
            }
            case 2:
                if (c == nullptr) break;
                c->inSchool = !c->inSchool;
                roster.Note(list, c, CitizenFlagsOf);
                break;
            case 3:
                if (c == nullptr) break;
                c->home = pick(homeless) == 0 ? nullptr : h;
                roster.Note(list, c, CitizenFlagsOf);
                break;
            case 4:
                addCitizen();
                break;
            case 5:
                if (c == nullptr) break;
                if (Citizen* const widow = c->spouse) {
                    widow->spouse = c->spouse = nullptr;
                    roster.Note(list, widow, CitizenFlagsOf);
                    roster.Note(list, c, CitizenFlagsOf);
                }
                roster.Leaving(list, c);
                list.Remove(c);
                break;
            case 9: {   // a marriage, by retail's own search
                if (c == nullptr || c->spouse != nullptr || c->age < kMarriageAge) break;
                Citizen* const partner = const_cast<Citizen*>(RetailSpouse(list, c));
                if (partner == nullptr) break;
                c->spouse = partner;
                partner->spouse = c;
                roster.Note(list, c, CitizenFlagsOf);
                roster.Note(list, partner, CitizenFlagsOf);
                break;
            }
            case 10:
                if (c == nullptr) break;
                c->sick = pick(4) == 0;
                roster.Note(list, c, CitizenFlagsOf);
                break;
            case 6:   // AddResident / RemoveResident
                h->families[static_cast<size_t>(pick(static_cast<int>(h->families.size())))] = pick(3);
                homeRoster.Note(residences, h, HomeFlagsOf);
                break;
            case 7:   // SetFamilyCount
                if (pick(10) != 0 || !sharedHomes) break;
                h->families.resize(static_cast<size_t>(1 + pick(3)));
                roster.Invalidate();
                homeRoster.Invalidate();
                break;
            default:
                if (pick(2) == 0) {
                    addHome();
                } else if (residences._size > 1) {
                    homeRoster.Leaving(residences, h);
                    residences.Remove(h);
                }
                break;
            }
            if (pick(3) == 0) continue;   // events between two questions
            Citizen self{ 20.0f, 10.0f, false, residences._data[0] };
            const Prescan retail = RetailPrescan(list, &self);
            (retail == Prescan::No ? no : bails)++;
            if (RosterPrescan(roster, list, &self) != retail) ++wrong;
            Citizen seeker{ static_cast<float>(14 + pick(20)), 10.0f, false, nullptr, pick(2) };
            (RetailSpouse(list, &seeker) == nullptr ? noSpouse : spouses)++;
            if (!SinglesAgree(roster, list, &seeker)) ++wrong;
            if (!HomeScanAgrees(homeRoster, residences, false)) ++wrong;
            if (!HomeScanAgrees(homeRoster, residences, true)) ++wrong;
        }
    }
    CHECK_EQ(wrong, 0);
    CHECK(no > 1000);
    CHECK(bails > 1000);
    CHECK(spouses > 1000);
    CHECK(noSpouse > 1000);
}

// Every town of up to four citizens in eight states: a boy and a girl too young for the count at a
// birth, a youth at the marriage age exactly, and older ones, single, married or sick.
UNIT_TEST(town_roster_singles_equal_retail_on_every_small_town) {
    Citizen someone;
    const Citizen states[] = {
        { 5.0f, 10.0f, false, nullptr, 1 },  { 6.0f, 10.0f, false, nullptr, 0 },
        { 14.0f, 10.0f, true, nullptr, 1 },  { 15.0f, 10.0f, false, nullptr, 1 },
        { 16.0f, 10.0f, false, nullptr, 0 }, { 21.0f, 10.0f, false, nullptr, 1, true },
        { 22.5f, 10.0f, false, nullptr, 1 }, { 16.0f, 10.0f, false, nullptr, 1, false, &someone },
    };
    int wrong = 0;
    for (int count = 0; count <= 4; ++count) {
        for (int town = 0; town < 1 << (3 * count); ++town) {
            Citizen others[4];
            ListOf<Citizen*> list;
            for (int i = 0; i < count; ++i) {
                others[i] = states[(town >> (3 * i)) & 7];
                list.Append(&others[i]);
            }
            for (int gender : { 0, 1 }) {
                Citizen seeker{ 16.5f, 10.0f, false, nullptr, gender };
                CitizenRoster roster;
                if (!SinglesAgree(roster, list, &seeker)) ++wrong;
            }
        }
    }
    CHECK_EQ(wrong, 0);
}

// A list holding one entry twice, another list at a new address, a list changed without a note
// of the append, and the first / last entry of every eight-byte word.
// The employ cascade shuffles the residence list in place (0x1400896a0): same list, same length,
// another order. The bytes are kept by position, so they stay trusted and wrong until the roster is
// told; ResidencesReordered is that call in the game.
UNIT_TEST(town_roster_residences_reordered) {
    Home open, full, shared;
    open.families   = { 0 };
    full.families   = { 3 };
    shared.families = { 2, 0 };
    ListOf<Home*> residences;
    for (Home* h : { &full, &open, &shared, &full }) residences.Append(h);
    HomeRoster roster;
    CHECK(HomeScanAgrees(roster, residences, false));
    CHECK(HomeScanAgrees(roster, residences, true));

    std::swap(residences.items[0], residences.items[1]);   // the shuffle: open, full, shared, full
    CHECK(roster.Trusted(residences));                      // nothing it tests has changed
    CHECK(!HomeScanAgrees(roster, residences, false));      // and the bytes are the old order's
    roster.Invalidate();
    CHECK(HomeScanAgrees(roster, residences, false));
    CHECK(HomeScanAgrees(roster, residences, true));
}

UNIT_TEST(town_roster_list_edges) {
    Citizen a{ 20.0f }, b{ 1.0f }, c{ 1.0f };
    ListOf<Citizen*> list;
    for (Citizen* p : { &b, &a, &c, &a }) list.Append(p);
    CitizenRoster roster;
    roster.Sync(list, CitizenFlagsOf);
    CHECK_EQ(roster.Count(kHomeless), 2);
    a.age = 1.0f;
    roster.Note(list, &a, CitizenFlagsOf);
    CHECK_EQ(roster.Count(kHomeless), 0);
    a.age = 20.0f;
    c.age = 20.0f;
    roster.Note(list, &a, CitizenFlagsOf);
    roster.Note(list, &c, CitizenFlagsOf);
    roster.Leaving(list, &a);
    list.Remove(&a);
    CHECK(roster.Trusted(list));
    CHECK_EQ(roster.Count(kHomeless), 1);
    CHECK_EQ(roster.Next(0, kHomeless), 1);

    list.Append(&a);
    CHECK(!roster.Trusted(list));   // nobody told it
    roster.Added(list, &a, CitizenFlagsOf);
    CHECK(roster.Trusted(list));
    ListOf<Citizen*> other;
    other.Append(&b);
    CHECK(!roster.Trusted(other));

    for (int size = 0; size <= 40; ++size) {
        for (int at = 0; at < size; ++at) {
            std::vector<Citizen> town(static_cast<size_t>(size), b);
            town[static_cast<size_t>(at)].age = 20.0f;
            ListOf<Citizen*> all;
            for (Citizen& one : town) all.Append(&one);
            CitizenRoster fresh;
            fresh.Sync(all, CitizenFlagsOf);
            for (int from = 0; from <= size; ++from)
                CHECK_EQ(fresh.Next(from, kHomeless), from <= at ? at : size);
        }
    }
}
