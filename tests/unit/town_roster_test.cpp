// ============================================================================
// tests/unit/town_roster_test.cpp -- CACHE_CITIZENS: the town roster
// ============================================================================
// src/game/Game/town_roster_core.h against plain transcriptions of the retail walks it answers
// for: FindHome's prescan and its residence scan (0x140110e70). The town here is a model: the
// fields those walks read, in lists shaped like Collection::Array.
// docs/extensions/handins/CACHE_CITIZENS.md
// ============================================================================
#include "unit.h"
#include "Game/town_roster_core.h"

#include <algorithm>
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
};

uint8_t CitizenFlagsOf(Citizen* const& c) {
    auto homeSlots = [c]() -> int {
        return c->home->hasStore ? static_cast<int>(c->home->families.size()) : kNoResidenceComponent;
    };
    return AdultFlags(c->age, c->adultAge, c->inSchool, c->home != nullptr, homeSlots);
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
    int no = 0, bails = 0;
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
            c->age  = static_cast<float>(pick(30));
            c->home = homes[static_cast<size_t>(pick(static_cast<int>(homes.size())))].get();
            list.Append(c);
            roster.Added(list, c, CitizenFlagsOf);
        };
        for (int i = 0; i < 8; ++i) addHome();
        for (int i = 0; i < 40; ++i) addCitizen();

        for (int step = 0; step < 600; ++step) {
            Citizen* c = list._size > 0 ? list._data[pick(list._size)] : nullptr;
            Home*    h = residences._data[pick(residences._size)];
            switch (pick(9)) {
            case 0:
            case 1: {   // Update's aging step
                if (c == nullptr) break;
                const float old = c->age;
                c->age = old + 0.5f * static_cast<float>(pick(8));
                if ((c->adultAge <= old) != (c->adultAge <= c->age)) roster.Note(list, c, CitizenFlagsOf);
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
                roster.Leaving(list, c);
                list.Remove(c);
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
            if (!HomeScanAgrees(homeRoster, residences, false)) ++wrong;
            if (!HomeScanAgrees(homeRoster, residences, true)) ++wrong;
        }
    }
    CHECK_EQ(wrong, 0);
    CHECK(no > 1000);
    CHECK(bails > 1000);
}

// A list holding one entry twice, another list at a new address, a list changed without a note
// of the append, and the first / last entry of every eight-byte word.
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
