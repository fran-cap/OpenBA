// ============================================================================
// tests/bench/heap_probe.cpp -- huge pages under the engine heap, without the game
// ============================================================================
// Linked against the real allocator (src/engine/system/allocator.cpp) and ONE POSIX platform file:
// heap_probe_base has origin/main's, heap_probe_thp the one of perf/placement-thp-posix (bench.cmake).
// Builds a heap with the game's measured shape, hashes every block as it is handed out, then times a
// tick-like walk. One process, one arm; tests/bench/heap_ab.py interleaves them.
//
// usage: heap_probe_x [--layout clustered|scattered] [--nohuge 1] [--chain 1] [--passes n] [--entities n]
// Prints one line of key=value pairs.
// ============================================================================
#include "bench.h"
#include "system/MemoryAllocator.h"

#include <cinttypes>
#include <cstring>
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

extern "C" void RtSystemAllocatorInstallPlatform();
extern rt::system::RtSysMemPlatform g_plat;
namespace rtalloc {
void Construct(System::MemoryAllocator* self);
}

namespace {

using System::MemoryAllocator;

struct Options {
    bool scattered = false;
    bool noHuge = false;
    bool chain = false;
    int  passes = 150;
    int  entities = 3600;
};

// ---- the control arm: the same platform file, its range refused huge pages ---------------------
void* (*g_reserve)(void*, uint64_t) = nullptr;

void* ReserveNoHuge(void* at, uint64_t bytes) {
    void* const p = g_reserve(at, bytes);
    if (p != nullptr && madvise(p, bytes, MADV_NOHUGEPAGE) != 0) {
        std::perror("MADV_NOHUGEPAGE");
    }
    return p;
}

// ---- the heap --------------------------------------------------------------------------------
constexpr int kMaxComponents = 6;
constexpr uint64_t kEntityBytes = 144;
constexpr uint64_t kFarBytes = 256;

struct Entity {   // what the walk reads of an entity block; the rest of the block is payload
    uint64_t state;
    uint64_t pad[7];
    uint8_t* components[kMaxComponents];
    uint32_t count;
    uint32_t bytes[kMaxComponents];
};
static_assert(sizeof(Entity) <= kEntityBytes);

struct Heap {
    MemoryAllocator*     allocator = nullptr;
    const uint8_t*       base = nullptr;
    uint64_t             hash = 0xcbf29ce484222325ull;
    int                  handedOut = 0;
    std::vector<Entity*> entities;   // in address order once built
    std::vector<int64_t> componentDistance;
    std::vector<int64_t> farDistance;
};

// Allocates, folds (offset, size, the bytes as handed out) into the hash, then fills the block with a pattern
// that depends only on its place in the sequence, so that a reused block's old bytes are the same in every arm.
uint8_t* Take(Heap& heap, uint64_t bytes) {
    uint8_t* const p = static_cast<uint8_t*>(heap.allocator->Allocate(bytes, 8));
    if (heap.base == nullptr) {
        heap.base = heap.allocator->ranges[0].base;
    }
    heap.hash = bench::Mix(heap.hash, static_cast<uint64_t>(p - heap.base));
    heap.hash = bench::Mix(heap.hash, bytes);
    for (uint64_t i = 0; i + 8 <= bytes; i += 8) {
        uint64_t word;
        std::memcpy(&word, p + i, 8);
        heap.hash = bench::Mix(heap.hash, word);
    }
    std::memset(p, heap.handedOut & 0xff, bytes);
    ++heap.handedOut;
    return p;
}

int ComponentSize(std::mt19937& rng) {
    static const int kSizes[8] = { 48, 80, 128, 208, 320, 480, 800, 1216 };
    return kSizes[rng() % 8];
}

struct Plan {   // what each entity is made of, the same in both layouts
    int              count;
    std::vector<int> bytes;
};

void Build(Heap& heap, const Options& options) {
    std::mt19937 rng(936);
    std::vector<Plan> plans(static_cast<size_t>(options.entities));
    for (Plan& plan : plans) {
        plan.count = 3 + static_cast<int>(rng() % 4);
        for (int k = 0; k < plan.count; ++k) {
            plan.bytes.push_back(ComponentSize(rng));
        }
    }
    // Everything the walk does not read (meshes, arrays, strings) lies between the entities. About 126 MB in all.
    const int      kFillers = 1640;
    const uint64_t kFillerBytes = 60000;

    const size_t n = plans.size();
    std::vector<uint8_t*> entityAt(n);
    std::vector<std::vector<uint8_t*>> componentAt(n);
    std::vector<uint8_t*> farAt(n);
    for (size_t i = 0; i < n; ++i) {
        componentAt[i].resize(static_cast<size_t>(plans[i].count));
    }

    // The order of the allocations. Clustered: an entity and its components one after the other; the far blocks
    // of a quarter-heap of entities in the next quarter. Scattered: all of them in random order.
    struct Request {
        int    kind;   // 0 entity, 1 component, 2 far, 3 filler
        size_t entity;
        size_t component;
    };
    std::vector<Request> requests;
    std::vector<uint8_t*> fillers;
    const int kHalves = 2;
    const int fillersPerPart = kFillers / (kHalves * 2);
    for (int half = 0; half < kHalves; ++half) {
        const size_t from = n * static_cast<size_t>(half) / kHalves;
        const size_t to = n * static_cast<size_t>(half + 1) / kHalves;
        std::vector<size_t> order(to - from);
        std::iota(order.begin(), order.end(), from);
        for (int part = 0; part < 2; ++part) {
            const size_t every = std::max<size_t>(1, order.size() / static_cast<size_t>(fillersPerPart));
            for (size_t i = 0; i < order.size(); ++i) {
                if (part == 0) {
                    requests.push_back({ 0, order[i], 0 });
                    for (int k = 0; k < plans[order[i]].count; ++k) {
                        requests.push_back({ 1, order[i], static_cast<size_t>(k) });
                    }
                } else {
                    requests.push_back({ 2, order[i], 0 });
                }
                if (i % every == 0) {
                    requests.push_back({ 3, 0, 0 });
                }
            }
            std::shuffle(order.begin(), order.end(), rng);   // the action objects: in no order of their owners
        }
    }
    if (options.scattered) {
        std::shuffle(requests.begin(), requests.end(), rng);
    }

    // Some churn first and during the build: holes, reuse, and a tail that is given back and taken again.
    std::vector<uint8_t*> early;
    for (int i = 0; i < 2000; ++i) {
        early.push_back(Take(heap, 64 + rng() % 4000));
    }
    std::vector<uint8_t*> tail;
    for (int i = 0; i < 20; ++i) {
        tail.push_back(Take(heap, 700000));
    }
    while (!tail.empty()) {
        heap.allocator->Free(tail.back());
        tail.pop_back();
    }
    for (size_t i = 0; i < early.size(); i += 2) {
        heap.allocator->Free(early[i]);
    }
    for (const Request& r : requests) {
        if (r.kind == 0) {
            entityAt[r.entity] = Take(heap, kEntityBytes);
        } else if (r.kind == 1) {
            componentAt[r.entity][r.component] = Take(heap, static_cast<uint64_t>(plans[r.entity].bytes[r.component]));
        } else if (r.kind == 2) {
            farAt[r.entity] = Take(heap, kFarBytes);
        } else {
            fillers.push_back(Take(heap, kFillerBytes + rng() % 20000));
        }
    }

    // The links, after the last block was hashed: pointers differ between runs.
    for (size_t i = 0; i < n; ++i) {
        Entity* const e = reinterpret_cast<Entity*>(entityAt[i]);
        std::memset(static_cast<void*>(e), 0, kEntityBytes);
        e->count = static_cast<uint32_t>(plans[i].count);
        for (int k = 0; k < plans[i].count; ++k) {
            e->components[k] = componentAt[i][static_cast<size_t>(k)];
            e->bytes[k] = static_cast<uint32_t>(plans[i].bytes[static_cast<size_t>(k)]);
            heap.componentDistance.push_back(std::abs(e->components[k] - entityAt[i]));
        }
        std::memcpy(e->components[0], &farAt[i], sizeof(uint8_t*));   // the character's current action
        heap.farDistance.push_back(std::abs(farAt[i] - entityAt[i]));
        heap.entities.push_back(e);
    }
    std::sort(heap.entities.begin(), heap.entities.end());
}

// ---- the walk ----------------------------------------------------------------------------------
uint64_t Load(const uint8_t* p) {
    uint64_t v;
    std::memcpy(&v, p, 8);
    return v;
}

// Zero, but the compiler cannot know it and the processor waits for `value`: added to an address, it makes the next
// load start after the last one has answered.
uint64_t After(uint64_t value) {
    static const volatile uint64_t s_zero = 0;
    static const uint64_t zero = s_zero;
    return value & zero;
}

// One visit: two lines of the entity, up to four of each component, the action object behind the first component.
// kChain: every load waits for the one before it (no two misses overlap); else the processor overlaps what it can.
// A real tick is between the two.
template <bool kChain>
uint64_t Tick(const std::vector<Entity*>& entities) {
    uint64_t sum = 0;
    const auto wait = [&sum] { return kChain ? After(sum) : 0; };
    for (Entity* entity : entities) {
        Entity* const e = entity + wait();
        sum += e->state;
        for (uint32_t k = 0; k < e->count; ++k) {
            uint8_t* const c = e->components[k + wait()];
            const uint32_t bytes = e->bytes[k];
            sum += Load(c + 16 + wait());
            for (uint32_t at = 128; at + 16 <= bytes && at <= 768; at *= 2) {
                sum = bench::Mix(sum, Load(c + at + wait()));
            }
            c[40] = static_cast<uint8_t>(sum);
        }
        uint8_t* far;
        std::memcpy(&far, e->components[0] + wait(), sizeof far);
        sum += Load(far);
        sum = bench::Mix(sum, Load(far + 128 + wait()));
        far[64] = static_cast<uint8_t>(sum);
        e->state = sum & 0xff;
    }
    return sum;
}

// ---- what the kernel gave ------------------------------------------------------------------------
// AnonHugePages and Rss of the mappings inside [base, base + bytes), in kB.
void ReadSmaps(const uint8_t* base, uint64_t bytes, int64_t* huge, int64_t* rss) {
    *huge = 0;
    *rss = 0;
    std::FILE* const f = std::fopen("/proc/self/smaps", "r");
    if (f == nullptr) {
        return;
    }
    const uintptr_t low = reinterpret_cast<uintptr_t>(base);
    char line[512];
    bool inside = false;
    while (std::fgets(line, sizeof line, f) != nullptr) {
        uintptr_t from;
        uintptr_t to;
        int64_t kb;
        if (std::sscanf(line, "%" SCNxPTR "-%" SCNxPTR " ", &from, &to) == 2) {
            inside = from >= low && to <= low + bytes;
        } else if (inside && std::sscanf(line, "AnonHugePages: %" SCNd64 " kB", &kb) == 1) {
            *huge += kb;
        } else if (inside && std::sscanf(line, "Rss: %" SCNd64 " kB", &kb) == 1) {
            *rss += kb;
        }
    }
    std::fclose(f);
}

// The dTLB load miss counter of this thread, or -1 where the machine has none.
int OpenTlbCounter() {
    perf_event_attr attr;
    std::memset(&attr, 0, sizeof attr);
    attr.size = sizeof attr;
    attr.type = PERF_TYPE_HW_CACHE;
    attr.config = PERF_COUNT_HW_CACHE_DTLB | (PERF_COUNT_HW_CACHE_OP_READ << 8) | (PERF_COUNT_HW_CACHE_RESULT_MISS << 16);
    attr.exclude_kernel = 1;
    attr.exclude_hv = 1;
    return static_cast<int>(syscall(SYS_perf_event_open, &attr, 0, -1, -1, 0));
}

double Median(const std::vector<int64_t>& v) {
    return bench::Quantile(std::vector<double>(v.begin(), v.end()), 0.5);
}

}  // namespace

int main(int argc, char** argv) {
    Options options;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (std::strcmp(argv[i], "--layout") == 0) {
            options.scattered = std::strcmp(argv[i + 1], "scattered") == 0;
        } else if (std::strcmp(argv[i], "--nohuge") == 0) {
            options.noHuge = std::atoi(argv[i + 1]) != 0;
        } else if (std::strcmp(argv[i], "--chain") == 0) {
            options.chain = std::atoi(argv[i + 1]) != 0;
        } else if (std::strcmp(argv[i], "--passes") == 0) {
            options.passes = std::atoi(argv[i + 1]);
        } else if (std::strcmp(argv[i], "--entities") == 0) {
            options.entities = std::atoi(argv[i + 1]);
        } else {
            std::printf("unknown argument %s\n", argv[i]);
            return 2;
        }
    }
    RtSystemAllocatorInstallPlatform();
    if (options.noHuge) {
        g_reserve = g_plat.reserve;
        g_plat.reserve = &ReserveNoHuge;
    }
    static MemoryAllocator allocator;
    rtalloc::Construct(&allocator);
    if (!allocator.Startup(512, 0)) {
        std::printf("Startup failed\n");
        return 1;
    }
    Heap heap;
    heap.allocator = &allocator;
    Build(heap, options);

    const int counter = OpenTlbCounter();
    uint64_t sink = 0;
    const auto tick = options.chain ? &Tick<true> : &Tick<false>;
    for (int i = 0; i < 20; ++i) {
        sink += tick(heap.entities);
    }
    if (counter >= 0) {
        ioctl(counter, PERF_EVENT_IOC_RESET, 0);
        ioctl(counter, PERF_EVENT_IOC_ENABLE, 0);
    }
    std::vector<double> perVisit;
    for (int pass = 0; pass < options.passes; ++pass) {
        const uint64_t start = bench::Now();
        sink += tick(heap.entities);
        perVisit.push_back(static_cast<double>(bench::Now() - start) / static_cast<double>(heap.entities.size()));
    }
    int64_t misses = -1;
    if (counter >= 0) {
        ioctl(counter, PERF_EVENT_IOC_DISABLE, 0);
        if (read(counter, &misses, sizeof misses) != static_cast<ssize_t>(sizeof misses)) {
            misses = -1;
        }
    }
    int64_t huge = 0;
    int64_t rss = 0;
    ReadSmaps(heap.base, 512ull << 20, &huge, &rss);
    std::printf("ns=%.2f q1=%.2f q3=%.2f live_mb=%.1f blocks=%d ranges=%d rss_kb=%" PRId64 " huge_kb=%" PRId64 " hash=%016" PRIx64
                " comp_dist=%.0f far_dist_mb=%.1f dtlb_per_visit=%.3f base_align_2m=%d sink=%d\n",
                bench::Quantile(perVisit, 0.5), bench::Quantile(perVisit, 0.25), bench::Quantile(perVisit, 0.75),
                static_cast<double>(allocator.GetAllocatedSize()) / 1048576.0, allocator.allocCount, allocator.rangeCount,
                rss, huge, heap.hash, Median(heap.componentDistance), Median(heap.farDistance) / 1048576.0,
                misses < 0 ? -1.0
                           : static_cast<double>(misses) / (static_cast<double>(options.passes) *
                                                            static_cast<double>(heap.entities.size())),
                (reinterpret_cast<uintptr_t>(heap.base) & 0x1fffff) == 0, static_cast<int>(sink & 1));
    return 0;
}
