// ============================================================================
// tests/unit/sorted_members_test.cpp -- the post-update tree's flat copy (faithful perf work)
// ============================================================================
// SortedMembers (src/game/Entity/sorted_members.h, docs/extensions/handins/CACHE_SCHED.md section 4) against
// EntityList::PostUpdateStaging (0x1400c3ab0) on a real ordered set: each staged entity in turn, inserted when its
// flag is set, erased when it is not. The array must be the set's in-order sequence after every pass.
// ============================================================================
#include "unit.h"

#include "Entity/sorted_members.h"

#include <cstdint>
#include <functional>
#include <set>
#include <vector>

namespace {

struct Thing {
    int x;
};
using Set = std::set<Thing*, std::less<Thing*>>;
using Change = SortedMembers::Change<Thing>;

struct Pair {
    Set set;
    std::vector<Thing*> array;
    std::vector<Change> changes;
    std::vector<Thing*> scratch;

    void Stage(Thing* item, bool member) {
        if (member) {
            set.insert(item);
        } else {
            set.erase(item);
        }
        changes.push_back({item, static_cast<uint32_t>(changes.size()), member});
    }
    bool EndPass() {
        SortedMembers::Apply(array, changes, scratch);
        changes.clear();
        return Same();
    }
    bool Same() const { return array == std::vector<Thing*>(set.begin(), set.end()); }
};

}  // namespace

// Every pass of up to 4 steps over 4 things (each step: which thing, in or out) from every one of the 16 start sets.
UNIT_TEST(sorted_members_every_short_pass) {
    Thing things[4] = {};
    int bad = 0;
    for (int start = 0; start < 16; ++start) {
        for (int steps = 0; steps <= 4; ++steps) {
            for (int code = 0; code < (1 << (3 * steps)); ++code) {
                Pair p;
                for (int t = 0; t < 4; ++t) {
                    if ((start >> t) & 1) {
                        p.Stage(&things[t], true);
                    }
                }
                bool ok = p.EndPass();
                for (int s = 0; s < steps; ++s) {
                    const int step = (code >> (3 * s)) & 7;
                    p.Stage(&things[step & 3], (step & 4) != 0);
                }
                ok = ok && p.EndPass();
                bad += ok ? 0 : 1;
            }
        }
    }
    CHECK_EQ(bad, 0);
}

// Long random runs of passes, with single removals between them.
UNIT_TEST(sorted_members_random_passes) {
    std::vector<Thing> things(500);
    uint64_t s = 99;
    auto next = [&s] {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<uint32_t>(s >> 33);
    };
    Pair p;
    int bad = 0;
    for (int round = 0; round < 2000; ++round) {
        const uint32_t steps = next() % 40;
        for (uint32_t i = 0; i < steps; ++i) {
            const uint32_t r = next();
            p.Stage(&things[r % things.size()], (r >> 16) % 5 < 2 + static_cast<uint32_t>(round / 500 % 3));
        }
        bad += p.EndPass() ? 0 : 1;
        Thing* gone = &things[next() % things.size()];
        SortedMembers::Remove(p.array, gone);
        p.set.erase(gone);
        bad += p.Same() ? 0 : 1;
    }
    CHECK_EQ(bad, 0);
    CHECK(p.array.size() > 20);
}
