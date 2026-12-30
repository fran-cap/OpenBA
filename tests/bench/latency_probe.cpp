// ============================================================================
// tests/bench/latency_probe.cpp -- the time of one dependent load against the size of the data
// ============================================================================
// A random ring of cache lines in huge pages (where the kernel gives them), so what shows is the caches and not
// the TLB. Says how much of a shared last level cache this machine really has. No arguments.
// ============================================================================
#include "bench.h"

#include <sys/mman.h>

int main() {
    constexpr size_t kLine = 64;
    constexpr size_t kLargest = 512ull << 20;
    uint8_t* const bytes = static_cast<uint8_t*>(::operator new(kLargest, std::align_val_t(2 << 20)));
    madvise(bytes, kLargest, MADV_HUGEPAGE);
    std::mt19937 rng(1);
    std::printf("| data | ns per load, median of 7 | lowest | highest |\n|---|---|---|---|\n");
    for (size_t kb = 32; kb * 1024 <= kLargest; kb *= 2) {
        const size_t lines = kb * 1024 / kLine;
        std::vector<uint32_t> order(lines);
        std::iota(order.begin(), order.end(), 0u);
        std::shuffle(order.begin(), order.end(), rng);
        for (size_t i = 0; i < lines; ++i) {
            void* const next = bytes + order[(i + 1) % lines] * kLine;
            ::new (static_cast<void*>(bytes + order[i] * kLine)) void*(next);
        }
        void* at = bytes + order[0] * kLine;
        const size_t loads = std::max<size_t>(1000000, 1);
        std::vector<double> times;
        for (int round = 0; round < 8; ++round) {
            const uint64_t start = bench::Now();
            for (size_t i = 0; i < loads; ++i) {
                at = *static_cast<void**>(at);
            }
            if (round != 0) {
                times.push_back(static_cast<double>(bench::Now() - start) / static_cast<double>(loads));
            }
        }
        [[maybe_unused]] static void* volatile sink;
        sink = at;
        std::printf("| %zu KB | %.1f | %.1f | %.1f |\n", kb, bench::Quantile(times, 0.5), bench::Quantile(times, 0.0),
                    bench::Quantile(times, 1.0));
        std::fflush(stdout);
    }
    return 0;
}
