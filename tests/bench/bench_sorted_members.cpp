// tests/bench/bench_sorted_members.cpp -- CACHE_SCHED 4: the post-update pass, tree walk against flat copy
#include "../unit/sorted_members_test.cpp"

#include "bench.h"

namespace {

constexpr int kAhead = 4;   // entitylist.cpp's look-ahead

struct Step {
    int  thing;
    bool member;
};

}  // namespace

// One frame: 5% of the members change, then every member is visited. Both sides keep the tree, as the game does.
BENCH(sorted_members) {
    const int count = 2000 * shape.scale;
    bench::Arena<Thing> things(count * 2, 0x100, shape.shuffled, 6);
    Set before;
    Pair after;
    std::mt19937 rng(99);
    std::vector<bool> member(static_cast<size_t>(things.Size()));
    for (int i = 0; i < things.Size(); ++i) {
        things.At(i)->x = i;
        member[static_cast<size_t>(i)] = i % 2 == 0;
        if (i % 2 == 0) {
            before.insert(things.At(i));
            after.Stage(things.At(i), true);
        }
    }
    after.EndPass();
    // Frame k of either side: one of 64 sets of changes, then in frame k + 1 the same ones undone.
    std::vector<std::vector<Step>> frames(64);
    for (std::vector<Step>& steps : frames) {
        for (int i = 0; i < count / 20; ++i) {
            const int thing = static_cast<int>(rng() % static_cast<uint32_t>(things.Size()));
            steps.push_back({ thing, !member[static_cast<size_t>(thing)] });
        }
    }
    const auto flag = [&](const Step& s, bool undo) {
        return undo ? static_cast<bool>(member[static_cast<size_t>(s.thing)]) : s.member;
    };
    size_t oldFrame = 0;
    size_t newFrame = 0;
    bench::Compare(
        "sorted_members: a PostUpdate frame", shape,
        [&] {
            const bool undo = oldFrame % 2 == 1;
            for (const Step& s : frames[oldFrame / 2 % frames.size()]) {
                if (flag(s, undo)) {
                    before.insert(things.At(s.thing));
                } else {
                    before.erase(things.At(s.thing));
                }
            }
            ++oldFrame;
            uint64_t sum = 0;
            for (const Thing* t : before) {
                sum += static_cast<uint64_t>(t->x);
            }
            return sum;
        },
        [&] {
            const bool undo = newFrame % 2 == 1;
            for (const Step& s : frames[newFrame / 2 % frames.size()]) {
                after.Stage(things.At(s.thing), flag(s, undo));
            }
            ++newFrame;
            SortedMembers::Apply(after.array, after.changes, after.scratch);
            after.changes.clear();
            uint64_t sum = 0;
            const size_t n = after.array.size();
            for (size_t i = 0; i < n; ++i) {
                if (i + kAhead < n) {
                    __builtin_prefetch(after.array[i + kAhead]);
                }
                sum += static_cast<uint64_t>(after.array[i]->x);
            }
            return sum;
        });
}
