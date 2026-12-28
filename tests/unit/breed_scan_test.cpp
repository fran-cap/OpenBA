// ============================================================================
// tests/unit/breed_scan_test.cpp -- PastureComponent::Reproduce walks only after an event
// ============================================================================
// Two copies of a town of pastures run the same events: animals become ready, move,
// die, are born, pastures are torn down and rebuilt at an old address, a save is loaded.
// One copy walks every animal on every tick (Reproduce, 0x140127370), the other asks
// src/game/Component/breed_scan.h first. The births, their order and every flag must be
// the same. docs/extensions/handins/CACHE_COMPS.md
// ============================================================================
#include "unit.h"
#include "Component/breed_scan.h"

#include <memory>
#include <random>
#include <vector>

namespace {

struct Animal {
    int  id = 0;
    bool ready = false;   // _flags bit 21
};

struct Pasture {
    std::vector<Animal> animals;
};

struct Town {
    explicit Town(bool useLedger) : ledgerOn(useLedger), pastures(kPastures) {}

    static constexpr int kPastures = 300;   // more than the ledger has slots: some collide

    void Note() {
        if (!dropNotes) ledger->Note();
    }
    void Join(int pasture, Animal animal) {
        pastures[pasture].animals.push_back(animal);
        Note();
    }
    void Reproduce(int index) {
        Pasture& pasture = pastures[index];
        if (ledgerOn && ledger->NothingNew(&pasture)) {
            ++skips;
            return;
        }
        const uint64_t before = ledger->Count();
        const size_t limit = 12 + 3;
        for (size_t i = 0; i < pasture.animals.size(); ++i) {
            if (!pasture.animals[i].ready) continue;
            pasture.animals[i].ready = false;
            if (pasture.animals.size() < limit) {
                births.push_back(pasture.animals[i].id);
                Join(index, Animal{ nextId++, false });
            }
        }
        ledger->Passed(&pasture, before);
        ++walks;
    }

    bool ledgerOn;
    bool dropNotes = false;
    std::unique_ptr<BreedScan::Ledger> ledger{ new BreedScan::Ledger() };
    std::vector<Pasture> pastures;
    std::vector<int> births;
    int nextId = 1;
    int skips = 0;
    int walks = 0;
};

void Step(Town& town, uint32_t event, uint32_t a, uint32_t b) {
    const int p = static_cast<int>(a % Town::kPastures);
    const int q = static_cast<int>(b % Town::kPastures);
    std::vector<Animal>& animals = town.pastures[p].animals;
    switch (event % 40) {
    case 0:   // an offspring timer runs out
        if (!animals.empty()) {
            animals[b % animals.size()].ready = true;
            town.Note();
        }
        break;
    case 1:   // a new animal, now and then with the bit already set
        if (animals.size() < 12) town.Join(p, Animal{ town.nextId++, b % 4 == 0 });
        break;
    case 2:   // moved to another pasture, with its bit
        if (!animals.empty() && p != q) {
            const Animal moved = animals.back();
            animals.pop_back();
            town.Join(q, moved);
        }
        break;
    case 3:   // dead: leaving is no event
        if (!animals.empty()) animals.erase(animals.begin() + b % animals.size());
        break;
    case 4:   // the pasture goes, a new one stands at the same address
        if (b % 8 == 0) animals.clear();
        break;
    default:
        town.Reproduce(p);
        break;
    }
}

bool Same(const Town& x, const Town& y) {
    if (x.births != y.births || x.nextId != y.nextId) return false;
    for (int p = 0; p < Town::kPastures; ++p) {
        const std::vector<Animal>& m = x.pastures[p].animals;
        const std::vector<Animal>& n = y.pastures[p].animals;
        if (m.size() != n.size()) return false;
        for (size_t i = 0; i < m.size(); ++i) {
            if (m[i].id != n[i].id || m[i].ready != n[i].ready) return false;
        }
    }
    return true;
}

// Events in bursts with quiet rounds between them, as an offspring term is long.
void Run(Town& retail, Town& fast, uint32_t seed) {
    std::mt19937 rng(seed);
    for (int round = 0; round < 400; ++round) {
        for (int i = 0; i < 200; ++i) {
            const uint32_t event = rng();
            const uint32_t a = rng();
            const uint32_t b = rng();
            Step(retail, event, a, b);
            Step(fast, event, a, b);
        }
        for (int pass = 0; pass < 3; ++pass) {
            for (int p = 0; p < Town::kPastures; ++p) {
                retail.Reproduce(p);
                fast.Reproduce(p);
            }
        }
        if (round % 50 == 49) {   // a load: every flag comes from the file
            for (int p = 0; p < Town::kPastures; ++p) {
                const bool ready = rng() % 3 == 0;
                for (Animal& animal : retail.pastures[p].animals) animal.ready = ready;
                for (Animal& animal : fast.pastures[p].animals) animal.ready = ready;
                retail.Note();
                fast.Note();
            }
        }
    }
}

}  // namespace

UNIT_TEST(breed_scan_same_births_as_a_walk_on_every_tick) {
    for (uint32_t seed = 1; seed <= 4; ++seed) {
        Town retail(false);
        Town fast(true);
        Run(retail, fast, seed);
        CHECK(Same(retail, fast));
        CHECK(retail.births.size() > 1000);
        CHECK(fast.skips > fast.walks / 4);
    }
}

UNIT_TEST(breed_scan_test_sees_a_missing_note) {
    Town retail(false);
    Town fast(true);
    fast.dropNotes = true;
    Run(retail, fast, 1);
    CHECK(!Same(retail, fast));
}
