#pragma once
// ============================================================================
// tests/bench/bench.h -- timing of a retail walk against the walk that replaced it
// ============================================================================
// Each bench_*.cpp here includes one test file of tests/unit/ and times the two implementations that
// test compares. Never part of `unit` or of the game; tests/bench/README.md has the method.
// ============================================================================
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <numeric>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace bench {

// The size of the town and where its objects lie.
struct Shape {
    int  scale;      // 1 or 4
    bool shuffled;   // list order and address order unrelated; else the same
    int  citizens;
    int  entities;
    int  buildings;
    int  mapSize;    // cells per edge
};

inline uint64_t Now() {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                     std::chrono::steady_clock::now().time_since_epoch())
                                     .count());
}

// `count` objects of T, `stride` bytes apart (0: sizeof), At(i) being the i-th in list order.
template <class T>
class Arena {
public:
    Arena(int count, size_t stride, bool shuffled, uint32_t seed) : _stride(std::max(stride, sizeof(T))) {
        _stride = (_stride + 15) & ~static_cast<size_t>(15);
        _order.resize(static_cast<size_t>(count));
        std::iota(_order.begin(), _order.end(), 0);
        if (shuffled) {
            std::mt19937 rng(seed);
            std::shuffle(_order.begin(), _order.end(), rng);
        }
        _bytes = static_cast<uint8_t*>(::operator new(_stride * _order.size() + 64, std::align_val_t(64)));
        for (size_t i = 0; i < _order.size(); ++i) {
            ::new (static_cast<void*>(At(static_cast<int>(i)))) T();
        }
    }
    ~Arena() {
        for (size_t i = 0; i < _order.size(); ++i) {
            At(static_cast<int>(i))->~T();
        }
        ::operator delete(_bytes, std::align_val_t(64));
    }
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;

    T* At(int i) const {
        return reinterpret_cast<T*>(_bytes + _stride * static_cast<size_t>(_order[static_cast<size_t>(i)]));
    }
    int Size() const { return static_cast<int>(_order.size()); }

private:
    size_t           _stride;
    std::vector<int> _order;
    uint8_t*         _bytes = nullptr;
};

// The settings of a run, from argv (bench_main.cpp).
struct Settings {
    double seconds = 0.12;           // time spent per row and cache state
    int    l2Kb = 4096;              // read before each call of a "cold L2" row: more than L2, less than the L3 share
    int    l3Kb = 65536;             // read before each call of a "cold L3" row
    int    entities = 0;             // 0: the shape's; a small number is the control whose data stays in L1
    std::string filter;
};
Settings& Config();

struct Row {
    std::string kernel;
    Shape       shape;
    const char* cache;
    int         samples;
    double      oldNs;
    double      newNs;
    double      ratio;      // the median of the ratios of neighbouring samples, new / old
    double      ratioLow;   // their quartiles
    double      ratioHigh;
};
void Report(const Row& row);

inline double Quantile(std::vector<double> v, double q) {
    std::sort(v.begin(), v.end());
    const double at = q * static_cast<double>(v.size() - 1);
    const size_t low = static_cast<size_t>(at);
    const size_t high = std::min(low + 1, v.size() - 1);
    return v[low] + (v[high] - v[low]) * (at - static_cast<double>(low));
}

// Reads `kb` of unrelated memory, so what the kernel left in the caches of that size is gone.
void Evict(int kb);
// What two neighbouring Now() calls measure.
double ClockCost();

// A call the optimiser knows nothing about: without it a kernel that only reads is moved out from between the two
// clock reads, or made once for several samples.
template <class Side>
[[gnu::noipa]] uint64_t Opaque(Side& side) {
    return side();
}

// Times one call at a time, in the order old new new old. `prepare()` runs untimed before every call
// and must leave both sides the same question; prepare(side) is told which side is next (0 old, 1 new). Both answers are compared: a difference ends the run.
// `before` / `after` return a uint64_t made from the answer.
template <class Prepare, class Before, class After>
void Compare(const char* kernel, const Shape& shape, Prepare prepare, Before before, After after) {
    if (!Config().filter.empty() && std::string(kernel).find(Config().filter) == std::string::npos) {
        return;
    }
    const double clock = ClockCost();
    static const char* const kCaches[3] = { "warm", "cold L2", "cold L3" };
    for (int cold = 0; cold < 3; ++cold) {
        std::vector<double> olds;
        std::vector<double> news;
        std::vector<double> ratios;
        uint64_t answer[2] = {};
        // A short call is repeated inside one sample; not in a cold row, whose repeats would be warm.
        int repeats = 1;
        const auto sample = [&](int side) {
            double total = 0.0;
            for (int r = 0; r < repeats; ++r) {
                if constexpr (std::is_invocable_v<Prepare, int>) {
                    prepare(side);
                } else {
                    prepare();
                }
                if (cold != 0) {
                    Evict(cold == 1 ? Config().l2Kb : Config().l3Kb);
                }
                const uint64_t start = Now();
                answer[side] = side == 0 ? Opaque(before) : Opaque(after);
                total += static_cast<double>(Now() - start) - clock;
            }
            return std::max(total / repeats, 0.5);
        };
        const double first = std::min(sample(0), sample(1));
        sample(1);
        sample(0);
        if (cold == 0) {
            repeats = static_cast<int>(std::min(2000.0, std::max(1.0, 20000.0 / first)));
        }
        const uint64_t end = Now() + static_cast<uint64_t>(Config().seconds * 1e9);
        while (olds.size() < 2000 && (Now() < end || olds.size() < 16)) {
            const double a = sample(0);
            const uint64_t want = answer[0];
            const double b = sample(1);
            if (answer[1] != want) {
                std::printf("DIFFERENT ANSWERS: %s\n", kernel);
                std::exit(1);
            }
            const double c = sample(1);
            const double d = sample(0);
            olds.push_back((a + d) / 2);
            news.push_back((b + c) / 2);
            ratios.push_back((b + c) / (a + d));
        }
        Report(Row{ kernel, shape, kCaches[cold], static_cast<int>(olds.size()), Quantile(olds, 0.5),
                    Quantile(news, 0.5), Quantile(ratios, 0.5), Quantile(ratios, 0.25), Quantile(ratios, 0.75) });
    }
}

template <class Before, class After>
void Compare(const char* kernel, const Shape& shape, Before before, After after) {
    Compare(kernel, shape, [] {}, before, after);
}

using KernelFn = void (*)(const Shape&);
struct Kernel {
    const char* group;
    KernelFn    run;
    Kernel*     next;
};
Kernel*& Kernels();
struct RegisterKernel {
    explicit RegisterKernel(Kernel* k) {
        k->next = Kernels();
        Kernels() = k;
    }
};

inline uint64_t Mix(uint64_t hash, uint64_t value) {
    return (hash ^ value) * 0x100000001B3ull;
}

// For a side that walks on from where its last call stopped: the two sides are kept half a lap apart, so that
// neither warms the other's next slice, and their answers are not comparable. The value is only kept alive.
inline uint64_t Keep(uint64_t value) {
    [[maybe_unused]] static volatile uint64_t sink;
    sink = value;
    return 0;
}

}  // namespace bench

#define BENCH(Name)                                             \
    static void Name(const bench::Shape& shape);                \
    static bench::Kernel Name##_kernel{ #Name, &Name, nullptr }; \
    static bench::RegisterKernel Name##_register(&Name##_kernel); \
    static void Name(const bench::Shape& shape)
