// tests/bench/bench_town_roster.cpp -- CACHE_CITIZENS: the five town scans against the roster's bytes
#include "../unit/town_roster_test.cpp"

#include "bench.h"

namespace {

// A settled town: every adult has a home of one household, so each walk runs to its end.
struct SettledTown {
    static constexpr size_t kCitizenStride = 0x290;   // sizeof(CitizenComponent)
    static constexpr size_t kHomeStride    = 0x200;

    bench::Arena<Citizen> citizens;
    bench::Arena<Home>    homes;
    ListOf<Citizen*>      list;
    ListOf<Home*>         residences;
    CitizenRoster         roster;
    HomeRoster            homeRoster;

    explicit SettledTown(const bench::Shape& shape)
        : citizens(shape.citizens, kCitizenStride, shape.shuffled, 1),
          homes(shape.buildings, kHomeStride, shape.shuffled, 2) {
        std::mt19937 rng(3);
        for (int i = 0; i < homes.Size(); ++i) {
            homes.At(i)->families = { 3 };
            residences.Append(homes.At(i));
        }
        for (int i = 0; i < citizens.Size(); ++i) {
            Citizen* const c = citizens.At(i);
            c->home   = homes.At(i % homes.Size());
            c->gender = static_cast<int>(rng() % 2);
            const bool child = rng() % 4 == 0;
            c->age = child ? static_cast<float>(rng() % 10) : 16.0f + static_cast<float>(rng() % 50);
            c->spouse = !child && rng() % 8 != 0 ? citizens.At(static_cast<int>(rng() % citizens.Size())) : nullptr;
            list.Append(c);
        }
        roster.Sync(list, CitizenFlagsOf);
        homeRoster.Sync(residences, HomeFlagsOf);
    }
};

uint64_t RetailBirthCounts(const ListOf<Citizen*>& list) {
    int counts = 0;
    for (int i = 0; i < list._size; ++i) {
        counts += BirthCounts(list._data[i]);
    }
    return static_cast<uint64_t>(counts);
}

uint64_t RosterBirthCounts(CitizenRoster& roster, const ListOf<Citizen*>& list) {
    roster.Sync(list, CitizenFlagsOf);
    int counts = 0;
    for (int i = roster.Next(0, kUnmarried); i < list._size; i = roster.Next(i + 1, kUnmarried)) {
        counts += BirthCounts(list._data[i]);
    }
    return static_cast<uint64_t>(counts);
}

uint64_t RetailAnySick(const ListOf<Citizen*>& list) {
    for (int i = 0; i < list._size; ++i) {
        if (list._data[i]->sick) return 1;
    }
    return 0;
}

uint64_t RetailHomeScan(const ListOf<Home*>& list) {
    uint64_t hash = 0;
    for (int i = 0; i < list._size; ++i) {
        if (RetailVisits(list._data[i], false)) hash = bench::Mix(hash, static_cast<uint64_t>(i) + 1);
    }
    return hash;
}

uint64_t RosterHomeScan(HomeRoster& roster, const ListOf<Home*>& list) {
    roster.Sync(list, HomeFlagsOf);
    uint64_t hash = 0;
    for (int i = roster.Next(0, kOpenSingle); i < list._size; i = roster.Next(i + 1, kOpenSingle)) {
        hash = bench::Mix(hash, static_cast<uint64_t>(i) + 1);
    }
    return hash;
}

}  // namespace

BENCH(town_roster) {
    SettledTown town(shape);
    Citizen self{ 20.0f, 10.0f, false, town.residences._data[0] };
    Citizen seeker{ 200.0f, 10.0f, false, nullptr, 0 };   // nobody is near this age: the walk finds no one
    bench::Compare(
        "town_roster: FindHome prescan", shape,
        [&] { return static_cast<uint64_t>(RetailPrescan(town.list, &self)); },
        [&] { return static_cast<uint64_t>(RosterPrescan(town.roster, town.list, &self)); });
    bench::Compare(
        "town_roster: residence scan", shape, [&] { return RetailHomeScan(town.residences); },
        [&] { return RosterHomeScan(town.homeRoster, town.residences); });
    bench::Compare(
        "town_roster: FindSpouse, nobody", shape,
        [&] { return static_cast<uint64_t>(RetailSpouse(town.list, &seeker) != nullptr); },
        [&] { return static_cast<uint64_t>(RosterSpouse(town.roster, town.list, &seeker, kMarriageable) != nullptr); });
    bench::Compare(
        "town_roster: birth counts", shape, [&] { return RetailBirthCounts(town.list); },
        [&] { return RosterBirthCounts(town.roster, town.list); });
    bench::Compare(
        "town_roster: anyone sick", shape, [&] { return RetailAnySick(town.list); },
        [&] {
            town.roster.Sync(town.list, CitizenFlagsOf);
            return static_cast<uint64_t>(town.roster.Count(kSick) != 0);
        });
}
