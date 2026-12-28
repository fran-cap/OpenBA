// ============================================================================
// tests/unit/entitylist_ahead_test.cpp -- the bucket round robin with a prefetch look-ahead (faithful perf work)
// ============================================================================
// EntityListBucket::RoundRobinAhead (src/game/Entity/entitylist_bucket.h, docs/extensions/handins/CACHE_SCHED.md
// section 2) must make RoundRobin's visits, in its order, and store its cursor. Its look-ahead must
// name only entries the pass goes on to visit, each once per stage and at the right distance: it reads through the
// entry, and an entry outside the bucket would be a wild read.
// ============================================================================
#include "unit.h"

#include <cstdint>
#include <vector>

#include "Entity/entitylist_bucket.h"

namespace {

struct Event {
    int64_t idx;
    int32_t stage;   // -1: the visit
};

}  // namespace

// Every count up to 9, every cursor from -2 to past the end, every quota up to 12, and a tick that appends.
UNIT_TEST(entitylist_ahead_visits_as_round_robin) {
    int bad = 0;
    for (int32_t count = 1; count <= 9; ++count) {
        for (int32_t cursor = -2; cursor <= count + 2; ++cursor) {
            for (int32_t quota = -1; quota <= 12; ++quota) {
                for (int appendAt = -1; appendAt < count; ++appendAt) {
                    int32_t size = count;
                    std::vector<int64_t> plain;
                    const int32_t next = EntityListBucket::RoundRobin(
                        [&size] { return size; }, cursor, quota, [&](int64_t idx) {
                            plain.push_back(idx);
                            size += idx == appendAt ? 1 : 0;
                        });
                    size = count;
                    std::vector<Event> events;
                    const int32_t nextAhead = EntityListBucket::RoundRobinAhead(
                        [&size] { return size; }, cursor, quota,
                        [&](int64_t idx) {
                            events.push_back({idx, -1});
                            size += idx == appendAt ? 1 : 0;
                        },
                        [&](int64_t idx, int32_t stage) { events.push_back({idx, stage}); });
                    std::vector<int64_t> visited;
                    for (const Event& e : events) {
                        if (e.stage < 0) {
                            visited.push_back(e.idx);
                        }
                    }
                    bool ok = next == nextAhead && visited == plain;
                    // the look-ahead: stage s of a visit comes with the visit 3 - s before it
                    std::vector<int> seen(plain.size() * 3, 0);
                    size_t done = 0;
                    for (const Event& e : events) {
                        if (e.stage < 0) {
                            ++done;
                            continue;
                        }
                        const size_t early = static_cast<size_t>(3 - e.stage);
                        size_t at = done + early;
                        if (at >= plain.size() || plain[at] != e.idx) {
                            at = plain.size();   // the warm-up names the first three at stage 0
                            for (size_t n = 0; done == 0 && e.stage == 0 && n < 3 && n < plain.size(); ++n) {
                                if (plain[n] == e.idx) {
                                    at = n;
                                }
                            }
                        }
                        if (at >= plain.size()) {
                            ok = false;
                            break;
                        }
                        ++seen[at * 3 + static_cast<size_t>(e.stage)];
                    }
                    for (size_t n = 0; ok && n < plain.size(); ++n) {
                        ok = seen[n * 3] == 1 && seen[n * 3 + 1] == (n >= 2 ? 1 : 0) &&
                             seen[n * 3 + 2] == (n >= 1 ? 1 : 0);
                    }
                    bad += ok ? 0 : 1;
                }
            }
        }
    }
    CHECK_EQ(bad, 0);
}
