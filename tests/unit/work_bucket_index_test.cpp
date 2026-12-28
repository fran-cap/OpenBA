// ============================================================================
// tests/unit/work_bucket_index_test.cpp -- the profession buckets' kept job lists (faithful perf work)
// ============================================================================
// src/game/Component/WorkBucketIndex.h without the game (docs/extensions/handins/CACHE_SCHED.md section 1). Two
// copies of one small scheduler get the same events: jobs posted, finished, moved between buckets, put first,
// stamped from outside, steps, searches. One copy searches as retail does: the bucket's id tree in order into
// a list sorted by (cost, id), built for this search (0x1400f8000; WorkCandidateList.h's own test covers its
// descent), then the walk of 0x1400f7b60 with the job's own stamp. The other searches through BucketIndex the way
// Helper_sub_79b0_Kept does. Checked: every visit, its order, every stamp, every answer. A visit can change
// the buckets and can start a search inside the search, as a job's Execute can.
// Finished jobs stay in memory: retail's snapshot still walks them. A stranded job (deleted while a bucket's id tree
// keeps its node) gives its memory to a later post, as the game's allocator does.
// ============================================================================
#include "unit.h"
#include "Component/WorkBucketIndex.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace {

struct FakeJob {
    int32_t id = -1;
    int32_t cost = 0;
    const void* owner = nullptr;
    int32_t stamp = 0;
    int serial = 0;    // the same job in both copies
    int bucket = -1;   // -1: finished
};

struct FakeAccess {
    static int32_t     Id(const FakeJob* j) { return j->id; }
    static int32_t     Cost(const FakeJob* j) { return j->cost; }
    static const void* Owner(const FakeJob* j) { return j->owner; }
    static int32_t&    Stamp(FakeJob* j) { return j->stamp; }
};

struct FakeIdOf {
    int32_t operator()(const FakeJob* j) const { return j->id; }
};

using Index = WorkCandidates::BucketIndex<FakeJob, FakeAccess>;
using Candidates = WorkCandidates::CandidateList<FakeJob, FakeIdOf>;

constexpr int kBuckets = 3;
constexpr int kOwners = 3;
const char g_owners[kOwners] = {};

uint32_t Mix(uint32_t a, uint32_t b, uint32_t c) {
    uint64_t h = 0x9E3779B97F4A7C15ull ^ a;
    h = (h ^ (h >> 29)) * 0xBF58476D1CE4E5B9ull + b;
    h = (h ^ (h >> 27)) * 0x94D049BB133111EBull + c;
    return static_cast<uint32_t>(h ^ (h >> 31));
}

// One copy of the scheduler. kKept: the searches go through the index.
class Town {
public:
    explicit Town(bool kept) : kept_(kept) {}

    int Post(int bucket, int owner, bool atOldPlace, int32_t cost) {
        return PostJob(NewJob(), bucket, owner, atOldPlace, cost);
    }

    // The job dies and its bucket's tree keeps the node (WorkScheduler::TaskCleanup after GetTarget moved on).
    void Strand(int serial) {
        FakeJob* j = jobs_[static_cast<size_t>(serial)].get();
        if (j->bucket >= 0) {
            index_.NoteStranded(&buckets_[j->bucket]);
            j->bucket = -1;
            freed_.push_back(j);
        }
    }

    // A post whose Work gets the memory of the last stranded one.
    void PostInFreed(int bucket, int owner) {
        if (freed_.empty()) {
            return;
        }
        FakeJob* j = freed_.back();
        freed_.pop_back();
        j->stamp = 0;
        PostJob(j, bucket, owner, false, 0);
    }

    FakeJob* NewJob() {
        auto job = std::make_unique<FakeJob>();
        FakeJob* j = job.get();
        j->serial = static_cast<int>(jobs_.size());
        jobs_.push_back(std::move(job));
        return j;
    }

    int PostJob(FakeJob* j, int bucket, int owner, bool atOldPlace, int32_t cost) {
        j->owner = &g_owners[owner];
        j->id = nextId_++;
        if (atOldPlace) {
            while (CostTaken(cost)) {
                --cost;   // WorkScheduler::Insert's rule
            }
            j->cost = cost;
        } else {
            j->cost = nextOrder_++;
        }
        File(bucket, j);
        return j->serial;
    }

    void Finish(int serial) {
        FakeJob* j = jobs_[static_cast<size_t>(serial)].get();
        if (j->bucket >= 0) {
            Unfile(j);
        }
    }

    void Move(int serial, int bucket) {
        FakeJob* j = jobs_[static_cast<size_t>(serial)].get();
        if (j->bucket >= 0) {
            Unfile(j);
            File(bucket, j);
        }
    }

    void PutFirst(int serial) {   // WorkScheduler::PrioritizeWork
        FakeJob* j = jobs_[static_cast<size_t>(serial)].get();
        if (j->bucket < 0) {
            return;
        }
        int32_t lowest = 0;
        bool any = false;
        for (const auto& other : jobs_) {
            if (other->bucket >= 0 && (!any || other->cost < lowest)) {
                lowest = other->cost;
                any = true;
            }
        }
        j->cost = lowest - 1;
        index_.InvalidateAll();
    }

    void StampFromOutside(int serial) {   // WorkScheduler::TryAssignWorkplace
        jobs_[static_cast<size_t>(serial)]->stamp = step_;
    }

    void Step() { ++step_; }

    // World teardown and load: other buckets at the same addresses.
    void Reload() {
        for (auto& bucket : buckets_) {
            for (auto& [id, j] : bucket) {
                j->bucket = -1;
            }
            bucket.clear();
        }
        index_.DropAll();
        freed_.clear();
        step_ = 1;
        for (auto& j : jobs_) {
            j->stamp = 0;
        }
    }

    // 79b0 for a plain-cost bucket: the owner's pass, then the whole bucket's.
    bool Search(int bucket, const void* gate, bool transient, uint32_t seed, int depth) {
        log_.push_back(-1000 - bucket);
        const bool hit = kept_ ? SearchKept(bucket, gate, transient, seed, depth)
                               : SearchRetail(bucket, gate, transient, seed, depth);
        log_.push_back(hit ? -2 : -3);
        return hit;
    }

    int Jobs() const { return static_cast<int>(jobs_.size()); }
    const std::vector<int>& Log() const { return log_; }
    uint64_t Rebuilds() const { return index_.Rebuilds(); }

    bool SameState(const Town& o) const {
        if (jobs_.size() != o.jobs_.size() || log_ != o.log_) {
            return false;
        }
        for (size_t i = 0; i < jobs_.size(); ++i) {
            const FakeJob& a = *jobs_[i];
            const FakeJob& b = *o.jobs_[i];
            if (a.stamp != b.stamp || a.cost != b.cost || a.id != b.id || a.bucket != b.bucket) {
                return false;
            }
        }
        return true;
    }

private:
    using IdTree = std::map<int32_t, FakeJob*>;   // in id order, as the bucket's AVL

    bool CostTaken(int32_t cost) const {
        for (const auto& j : jobs_) {
            if (j->bucket >= 0 && j->cost == cost) {
                return true;
            }
        }
        return false;
    }

    void File(int bucket, FakeJob* j) {
        j->bucket = bucket;
        IdTree& tree = buckets_[bucket];
        tree[j->id] = j;
        index_.NoteInsert(&tree, j);
    }

    void Unfile(FakeJob* j) {
        IdTree& tree = buckets_[j->bucket];
        index_.NoteRemove(&tree, j);
        tree.erase(j->id);
        j->bucket = -1;
    }

    // A job's Validate + Execute: 0, 1 or 2, sometimes changing the scheduler, by the seed alone.
    int Visit(FakeJob* j, uint32_t seed, int depth) {
        log_.push_back(j->serial);
        const uint32_t h = Mix(seed, static_cast<uint32_t>(j->serial), static_cast<uint32_t>(log_.size()));
        const uint32_t act = (h >> 8) % 24;
        const int other = static_cast<int>((h >> 13) % jobs_.size());
        const int bucket = static_cast<int>((h >> 21) % kBuckets);
        if (act == 0) {
            Finish(other);
        } else if (act == 1) {
            Post(bucket, static_cast<int>((h >> 24) % kOwners), false, 0);
        } else if (act == 2) {
            Move(other, bucket);
        } else if (act == 3) {
            PutFirst(other);
        } else if (act == 4) {
            Finish(j->serial);
        } else if (act == 5 && depth < 2) {
            Search(bucket, (h & 0x40000000u) != 0 ? &g_owners[0] : nullptr, true, h, depth + 1);
        } else if (act == 6) {
            StampFromOutside(other);
        }
        const uint32_t r = h % 16;
        return r == 0 ? 2 : (r < 4 ? 0 : 1);
    }

    void Build(Candidates& list, const void* owner, const IdTree& tree) {
        for (const auto& [id, j] : tree) {
            if (owner == nullptr || j->owner == owner) {
                list.Stage(j, j->cost);
            }
        }
        list.Commit();
    }

    bool WalkRetail(const Candidates& list, uint32_t seed, int depth) {
        for (size_t i = 0; i < list.Size(); ++i) {
            FakeJob* j = list.At(i).item;
            if (j->stamp != step_) {
                const int r = Visit(j, seed, depth);
                if (r == 2) {
                    return true;
                }
                if (r == 1) {
                    j->stamp = step_;
                }
            }
        }
        return false;
    }

    bool SearchRetail(int bucket, const void* gate, bool transient, uint32_t seed, int depth) {
        Candidates list;
        if (gate != nullptr) {
            Build(list, gate, buckets_[bucket]);
            if (WalkRetail(list, seed, depth)) {
                return true;
            }
        }
        if (transient) {
            Build(list, nullptr, buckets_[bucket]);
            return WalkRetail(list, seed, depth);
        }
        return false;
    }

    // Helper_sub_79b0_Kept, line for line.
    bool SearchKept(int bucket, const void* gate, bool transient, uint32_t seed, int depth) {
        if (gate == nullptr && !transient) {
            return false;
        }
        const IdTree& tree = buckets_[bucket];
        auto step = [this] { return step_; };
        auto visit = [this, seed, depth](FakeJob* j) { return Visit(j, seed, depth); };
        const Index::ListRef kept = index_.Acquire(&tree, static_cast<int32_t>(tree.size()), [&tree](auto push) {
            for (const auto& [id, j] : tree) {
                push(j);
            }
        });
        const uint64_t version = index_.Version();
        bool hit = false;
        if (gate != nullptr) {
            hit = index_.Walk(*kept, gate, step, visit);
        }
        if (!hit && transient) {
            if (index_.Version() == version) {
                hit = index_.Walk(*kept, nullptr, step, visit);
            } else {
                Candidates list;
                for (const Index::Entry& e : *kept) {
                    if (e.item != nullptr && (gate == nullptr || e.owner == gate)) {
                        list.Stage(e.item, Index::CostOf(e));
                    }
                }
                list.Commit();
                Build(list, nullptr, tree);
                hit = WalkRetail(list, seed, depth);
            }
        }
        return hit;
    }

    bool kept_;
    std::vector<std::unique_ptr<FakeJob>> jobs_;
    std::vector<FakeJob*> freed_;
    IdTree buckets_[kBuckets];
    Index index_;
    std::vector<int> log_;
    int32_t step_ = 1;
    int32_t nextId_ = 1;
    int32_t nextOrder_ = 1;
};

// The jobs a walk of the list would visit.
size_t LiveJobs(const Index::List& list) {
    size_t n = 0;
    for (const Index::Entry& e : list) {
        n += e.item != nullptr ? 1 : 0;
    }
    return n;
}

struct Rng {
    uint64_t s;
    uint32_t Next() {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<uint32_t>(s >> 33);
    }
};

}  // namespace

// 400 random histories of 300 events each, both copies compared after every history.
UNIT_TEST(work_bucket_index_random_histories_search_as_retail) {
    int bad = 0;
    uint64_t visits = 0;
    for (uint32_t round = 0; round < 400; ++round) {
        Rng rng{round * 7919u + 1u};
        Town retail(false);
        Town kept(true);
        for (int e = 0; e < 300; ++e) {
            const uint32_t op = rng.Next() % 20;
            const uint32_t a = rng.Next();
            const uint32_t b = rng.Next();
            for (Town* t : {&retail, &kept}) {
                const int jobs = t->Jobs();
                if (op < 5 || jobs == 0) {
                    t->Post(static_cast<int>(a % kBuckets), static_cast<int>(b % kOwners), op == 0,
                            static_cast<int32_t>((b >> 8) % 40) - 5);
                } else if (op < 8) {
                    t->Finish(static_cast<int>(a % static_cast<uint32_t>(jobs)));
                } else if (op == 8) {
                    t->Move(static_cast<int>(a % static_cast<uint32_t>(jobs)), static_cast<int>(b % kBuckets));
                } else if (op == 9) {
                    t->PutFirst(static_cast<int>(a % static_cast<uint32_t>(jobs)));
                } else if (op == 10) {
                    t->StampFromOutside(static_cast<int>(a % static_cast<uint32_t>(jobs)));
                } else if (op < 13) {
                    t->Step();
                } else if (op == 13 && a % 16 == 0) {
                    t->Reload();
                } else {
                    const void* gate = b % 3 == 0 ? &g_owners[(b >> 4) % kOwners] : nullptr;
                    t->Search(static_cast<int>(a % kBuckets), gate, (b >> 10) % 4 != 0, a ^ b, 0);
                }
            }
        }
        visits += retail.Log().size();
        if (!retail.SameState(kept)) {
            ++bad;
        }
    }
    CHECK_EQ(bad, 0);
    CHECK(visits > 100000);   // the histories do search
}

// Every history of 5 events from 9 (59,049), over one busy bucket.
UNIT_TEST(work_bucket_index_all_short_histories_search_as_retail) {
    constexpr int kOps = 9;
    int bad = 0;
    for (int code = 0; code < kOps * kOps * kOps * kOps * kOps; ++code) {
        Town retail(false);
        Town kept(true);
        for (Town* t : {&retail, &kept}) {
            t->Post(0, 0, false, 0);
            t->Post(0, 1, false, 0);
            t->Post(1, 0, false, 0);
            int rest = code;
            for (int k = 0; k < 5; ++k) {
                const int op = rest % kOps;
                rest /= kOps;
                const uint32_t seed = static_cast<uint32_t>(code * 5 + k);
                switch (op) {
                case 0: t->Post(0, k % 2, false, 0); break;
                case 1: t->Post(0, 1, true, 1); break;
                case 2: t->Finish(1); break;
                case 3: t->Move(k % 3, 1 - (k & 1)); break;
                case 4: t->PutFirst(1); break;
                case 5: t->Step(); break;
                case 6: t->Search(0, nullptr, true, seed, 0); break;
                case 7: t->Search(0, &g_owners[0], true, seed, 0); break;
                default: t->Search(0, &g_owners[1], false, seed, 0); break;
                }
            }
        }
        if (!retail.SameState(kept)) {
            ++bad;
        }
    }
    CHECK_EQ(bad, 0);
}

// Histories in which jobs are stranded and their memory is posted again, in the same bucket or another one.
UNIT_TEST(work_bucket_index_stranded_jobs_search_as_retail) {
    int bad = 0;
    int searches = 0;
    for (uint32_t round = 0; round < 400; ++round) {
        Rng rng{round * 104729u + 3u};
        Town retail(false);
        Town kept(true);
        for (int e = 0; e < 120; ++e) {
            const uint32_t op = rng.Next() % 12;
            const uint32_t a = rng.Next();
            const uint32_t b = rng.Next();
            for (Town* t : {&retail, &kept}) {
                const int jobs = t->Jobs();
                if (op < 3 || jobs == 0) {
                    t->Post(static_cast<int>(a % kBuckets), static_cast<int>(b % kOwners), false, 0);
                } else if (op == 3) {
                    t->Strand(static_cast<int>(a % static_cast<uint32_t>(jobs)));
                } else if (op < 6) {
                    t->PostInFreed(static_cast<int>(a % kBuckets), static_cast<int>(b % kOwners));
                } else if (op == 6) {
                    t->Finish(static_cast<int>(a % static_cast<uint32_t>(jobs)));
                } else if (op == 7) {
                    t->Step();
                } else if (op == 8 && a % 32 == 0) {
                    t->Reload();
                } else {
                    // depth 9: the visits post and finish too, but the freed memory is only used between searches
                    t->Search(static_cast<int>(a % kBuckets), b % 3 == 0 ? &g_owners[(b >> 4) % kOwners] : nullptr,
                              true, a ^ b, 9);
                    ++searches;
                }
            }
        }
        bad += retail.SameState(kept) ? 0 : 1;
    }
    CHECK_EQ(bad, 0);
    CHECK(searches > 10000);
}

// Posting and finishing jobs keeps the list: it is built once, not once per search.
UNIT_TEST(work_bucket_index_posts_and_finishes_do_not_rebuild) {
    Town kept(true);
    for (int i = 0; i < 50; ++i) {
        kept.Post(0, 0, false, 0);
    }
    kept.Search(0, nullptr, false, 1, 9);   // no pass: nothing is built
    CHECK_EQ(kept.Rebuilds(), static_cast<uint64_t>(0));

    Index index;
    std::map<int32_t, FakeJob*> tree;
    std::vector<std::unique_ptr<FakeJob>> jobs;
    for (int i = 0; i < 200; ++i) {
        jobs.push_back(std::make_unique<FakeJob>());
        FakeJob* j = jobs.back().get();
        j->id = i + 1;
        j->cost = i + 1;
        tree[j->id] = j;
        index.NoteInsert(&tree, j);
        if (i % 3 == 2) {
            FakeJob* gone = tree.begin()->second;
            index.NoteRemove(&tree, gone);
            tree.erase(gone->id);
        }
        const Index::ListRef list = index.Acquire(&tree, static_cast<int32_t>(tree.size()), [&tree](auto push) {
            for (const auto& [id, job] : tree) {
                push(job);
            }
        });
        CHECK_EQ(LiveJobs(*list), tree.size());
        CHECK(list->size() <= tree.size() + tree.size() / 2 + 17);   // the finished ones are taken out in time
    }
    CHECK_EQ(index.Rebuilds(), static_cast<uint64_t>(1));
}

// A job filed twice (two ids in the tree, one Work): retail's build drops the repeat, and the list is not kept.
UNIT_TEST(work_bucket_index_a_repeat_is_never_kept) {
    Index index;
    FakeJob a;
    a.id = 4;
    a.cost = 2;
    FakeJob b;
    b.id = 9;
    b.cost = 1;
    const FakeJob* tree = &a;
    auto feed = [&a, &b](auto push) {
        push(&a);
        push(&a);
        push(&b);
    };
    for (int i = 0; i < 3; ++i) {
        const Index::ListRef list = index.Acquire(tree, 3, feed);
        CHECK_EQ(list->size(), static_cast<size_t>(2));
        CHECK(list->size() == 2 && (*list)[0].item == &b && (*list)[1].item == &a);
    }
    CHECK_EQ(index.Rebuilds(), static_cast<uint64_t>(3));
}

// The key's cost half reads back for every sign.
UNIT_TEST(work_bucket_index_cost_of_key) {
    const int32_t values[] = {INT32_MIN, INT32_MIN + 1, -7, -1, 0, 1, 7, INT32_MAX - 1, INT32_MAX};
    for (int32_t cost : values) {
        for (int32_t id : values) {
            Index::Entry e{};
            e.key = WorkCandidates::Key(cost, id);
            CHECK_EQ(Index::CostOf(e), cost);
        }
    }
}
