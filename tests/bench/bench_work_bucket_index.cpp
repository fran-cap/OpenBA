// tests/bench/bench_work_bucket_index.cpp -- CACHE_SCHED 1: idle citizens searching a profession's jobs
#include "../unit/work_bucket_index_test.cpp"

#include "bench.h"

namespace {

using JobTree = std::map<int32_t, FakeJob*>;

struct Bucket {
    bench::Arena<FakeJob> jobs;
    JobTree tree;
    Index   index;
    int32_t step = 1;
    int32_t nextId = 1;
    int     oldest = 0;

    Bucket(int count, bool shuffled) : jobs(count, 0x100, shuffled, 11) {
        for (int i = 0; i < count; ++i) {
            File(jobs.At(i));
        }
    }
    void File(FakeJob* j) {
        j->id = nextId;
        j->cost = nextId;
        j->owner = &g_owners[0];
        j->stamp = 0;
        ++nextId;
        tree[j->id] = j;
        index.NoteInsert(&tree, j);
    }
    // A step: five jobs are done and five are posted.
    void NextStep() {
        ++step;
        for (int i = 0; i < 5; ++i) {
            FakeJob* const j = jobs.At(oldest);
            oldest = (oldest + 1) % jobs.Size();
            index.NoteRemove(&tree, j);
            tree.erase(j->id);
            File(j);
        }
    }
};

}  // namespace

// Ten searches in a step, every job rejected by the first of them (Execute is not in it).
BENCH(work_bucket_index) {
    const int count = 250 * shape.scale;
    Bucket old(count, shape.shuffled);
    Bucket kept(count, shape.shuffled);
    bench::Compare(
        "work_bucket_index: 10 searches", shape,
        [&] {
            old.NextStep();
            uint64_t visits = 0;
            for (int search = 0; search < 10; ++search) {
                Candidates list;
                for (const auto& [id, j] : old.tree) {
                    list.Stage(j, j->cost);
                }
                list.Commit();
                for (size_t i = 0; i < list.Size(); ++i) {
                    FakeJob* const j = list.At(i).item;
                    if (j->stamp != old.step) {
                        visits = bench::Mix(visits, static_cast<uint64_t>(j->id));
                        j->stamp = old.step;
                    }
                }
            }
            return visits;
        },
        [&] {
            kept.NextStep();
            uint64_t visits = 0;
            for (int search = 0; search < 10; ++search) {
                const Index::ListRef list =
                    kept.index.Acquire(&kept.tree, static_cast<int32_t>(kept.tree.size()), [&](auto push) {
                        for (const auto& [id, j] : kept.tree) {
                            push(j);
                        }
                    });
                kept.index.Walk(
                    *list, nullptr, [&] { return kept.step; },
                    [&](FakeJob* j) {
                        visits = bench::Mix(visits, static_cast<uint64_t>(j->id));
                        return 1;
                    });
            }
            return visits;
        });
}
