// ============================================================================
// tests/bench/bench_main.cpp -- kernel_bench: the driver of the bench_*.cpp files
// ============================================================================
// usage: kernel_bench [--filter text] [--seconds s] [--l2-kb n] [--l3-kb n] [--scale 1|4] [--entities n]
// One line per kernel, size, object order and cache state (tests/bench/README.md).
// ============================================================================
#include "bench.h"

#include <cstring>

namespace bench {

Settings& Config() {
    static Settings settings;
    return settings;
}

Kernel*& Kernels() {
    static Kernel* head = nullptr;
    return head;
}

void Report(const Row& row) {
    std::printf("| %s | x%d | %s | %s | %.0f | %.0f | %.3f | %.3f - %.3f | %d |\n", row.kernel.c_str(),
                row.shape.scale, row.shape.shuffled ? "shuffled" : "in order", row.cache,
                row.oldNs, row.newNs, row.ratio, row.ratioLow, row.ratioHigh, row.samples);
    std::fflush(stdout);
}

void Evict(int kb) {
    static std::vector<uint64_t> other;
    [[maybe_unused]] static volatile uint64_t sink;
    const size_t words = static_cast<size_t>(kb) * 128;
    if (other.size() != words) {
        other.assign(words, 1);
    }
    uint64_t sum = 0;
    for (size_t i = 0; i < words; i += 8) {
        sum += other[i];
    }
    sink = sum;
}

double ClockCost() {
    static double cost = -1.0;
    if (cost < 0.0) {
        std::vector<double> gaps;
        for (int i = 0; i < 20001; ++i) {
            const uint64_t start = Now();
            gaps.push_back(static_cast<double>(Now() - start));
        }
        cost = Quantile(gaps, 0.5);
    }
    return cost;
}

}  // namespace bench

int main(int argc, char** argv) {
    int onlyScale = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (std::strcmp(argv[i], "--filter") == 0) {
            bench::Config().filter = argv[i + 1];
        } else if (std::strcmp(argv[i], "--seconds") == 0) {
            bench::Config().seconds = std::atof(argv[i + 1]);
        } else if (std::strcmp(argv[i], "--l2-kb") == 0) {
            bench::Config().l2Kb = std::atoi(argv[i + 1]);
        } else if (std::strcmp(argv[i], "--l3-kb") == 0) {
            bench::Config().l3Kb = std::atoi(argv[i + 1]);
        } else if (std::strcmp(argv[i], "--entities") == 0) {
            bench::Config().entities = std::atoi(argv[i + 1]);
        } else if (std::strcmp(argv[i], "--scale") == 0) {
            onlyScale = std::atoi(argv[i + 1]);
        } else {
            std::printf("unknown argument %s\n", argv[i]);
            return 2;
        }
    }
    std::vector<bench::Kernel*> kernels;
    for (bench::Kernel* k = bench::Kernels(); k != nullptr; k = k->next) {
        kernels.push_back(k);
    }
    std::sort(kernels.begin(), kernels.end(), [](const bench::Kernel* a, const bench::Kernel* b) {
        return std::strcmp(a->group, b->group) < 0;
    });
    std::printf("| kernel | size | objects | cache | old ns | new ns | new / old | quartiles | samples |\n");
    std::printf("|---|---|---|---|---|---|---|---|---|\n");
    for (const int scale : { 1, 4 }) {
        if (onlyScale != 0 && onlyScale != scale) {
            continue;
        }
        for (const bool shuffled : { false, true }) {
            const int entities = bench::Config().entities != 0 ? bench::Config().entities : 27000 * scale;
            const bench::Shape shape{ scale, shuffled, 900 * scale, entities, 300 * scale, scale == 1 ? 256 : 512 };
            for (const bench::Kernel* k : kernels) {
                k->run(shape);
            }
        }
    }
    return 0;
}
