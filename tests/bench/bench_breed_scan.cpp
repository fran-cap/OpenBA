// tests/bench/bench_breed_scan.cpp -- CACHE_COMPS C25: the pastures' reproduction walk against the event count
#include "../unit/breed_scan_test.cpp"

#include "bench.h"

// 300 pastures (the test's town) of 11 animals, asked once each; an animal becomes ready before every eighth call.
// A pasture's animals lie in one array here; in the game each is a chain of scattered objects, so the old side is
// too fast. The size of the town does not change with the scale.
BENCH(breed_scan) {
    if (shape.shuffled || shape.scale != 1) {
        return;
    }
    Town retail(false);
    Town fast(true);
    for (int p = 0; p < Town::kPastures; ++p) {
        for (int i = 0; i < 15; ++i) {   // full: a ready animal's bit is cleared and nothing is born
            retail.Join(p, Animal{ i, false });
            fast.Join(p, Animal{ i, false });
        }
    }
    int calls[2] = {};
    const auto pass = [&calls](Town& town, int side) {
        if (++calls[side] % 8 == 0) {
            town.pastures[static_cast<size_t>(calls[side] % Town::kPastures)].animals[3].ready = true;
            town.Note();
        }
        for (int p = 0; p < Town::kPastures; ++p) {
            town.Reproduce(p);
        }
        return static_cast<uint64_t>(town.births.size());
    };
    bench::Compare(
        "breed_scan: 300 pastures", shape, [&] { return pass(retail, 0); }, [&] { return pass(fast, 1); });
}
