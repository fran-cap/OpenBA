// ============================================================================
// src/platform/posix/allocator_posix.cpp -- the POSIX half of System::MemoryAllocator
// ============================================================================
// The twin of src/platform/win/allocator_win.cpp (Phase D.4 THREADS E.9, plans/
// THREADS.md A.6): the same entry point, RtSystemAllocatorInstallPlatform(), and the
// six exported Platform* members, over mmap instead of VirtualAlloc.
//
//   VirtualAlloc(MEM_RESERVE)            mmap(PROT_NONE, MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE)
//   VirtualAlloc(MEM_RESERVE|MEM_COMMIT) mmap(PROT_READ|PROT_WRITE, ...)
//   VirtualAlloc(MEM_COMMIT)             mprotect(PROT_READ|PROT_WRITE): the pages keep their
//                                        contents, and a never-touched page reads zero
//   VirtualFree(MEM_DECOMMIT)            madvise(MADV_DONTNEED) + mprotect(PROT_NONE): the
//                                        next commit reads zeros again, as on Windows
//   VirtualFree(MEM_RELEASE)             munmap of the WHOLE reservation
//   GetSystemInfo().dwPageSize           sysconf(_SC_PAGESIZE)
//
// RELEASE CARRIES NO SIZE (the seam's `release(addr)` is VirtualFree(addr, 0,
// MEM_RELEASE)) and munmap needs one, so every reservation is recorded in a fixed
// table here, addr -> size, guarded by a static pthread mutex. Fixed, not a
// container: this file must not allocate (the allocator it serves is the heap).
// Releasing an address the table does not hold (null included: Shutdown releases
// every range's base) does nothing, as VirtualFree fails on it.
//
// A non-null `at` (PlatformAllocate's hint) is VirtualAlloc's exact-address
// reserve: MAP_FIXED_NOREPLACE, failing rather than moving.
//
// THE LOCK at +0x640 is Platform::MutexInit's in-place recursive pthread_mutex_t
// (sync_posix.cpp asserts it fits the 0x28 bytes); the spin count is ignored.
// ============================================================================

#include <sys/mman.h>
#include <pthread.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "system/MemoryAllocator.h"
#include "platform_large_pages.h"   // Platform::LargePages (ext.large_pages)
#include "platform_sync.h"
#include "thp_text.h"

using rt::system::MemoryAllocator;
using rt::system::RtSysMemPlatform;

extern RtSysMemPlatform g_plat;

namespace {

// ---- the reservation table ----------------------------------------------------
struct Reservation {
    uintptr_t base;
    uint64_t bytes;
};
constexpr int kMaxReservations = 8192;
Reservation g_reservations[kMaxReservations];
int g_reservationCount = 0;
pthread_mutex_t g_reservationLock = PTHREAD_MUTEX_INITIALIZER;

uintptr_t Addr(const void* p) { return reinterpret_cast<uintptr_t>(p); }  // CAST-OK: ptr_int
void* Ptr(uintptr_t a) { return reinterpret_cast<void*>(a); }             // CAST-OK: ptr_int

void Record(void* p, uint64_t bytes) {
    pthread_mutex_lock(&g_reservationLock);
    if (g_reservationCount == kMaxReservations) {
        pthread_mutex_unlock(&g_reservationLock);
        std::fprintf(stderr, "[Memory] allocator_posix: more than %d reservations\n", kMaxReservations);
        std::abort();
    }
    g_reservations[g_reservationCount++] = Reservation{Addr(p), bytes};
    pthread_mutex_unlock(&g_reservationLock);
}

// Forget `p`'s reservation; its size, or 0 when the table does not hold it.
uint64_t Forget(void* p) {
    uint64_t bytes = 0;
    pthread_mutex_lock(&g_reservationLock);
    for (int i = 0; i < g_reservationCount; ++i) {
        if (g_reservations[i].base == Addr(p)) {
            bytes = g_reservations[i].bytes;
            g_reservations[i] = g_reservations[--g_reservationCount];
            break;
        }
    }
    pthread_mutex_unlock(&g_reservationLock);
    return bytes;
}

uint64_t PageSize() { return static_cast<uint64_t>(sysconf(_SC_PAGESIZE)); }

// [a, a + n) widened to whole pages, as VirtualAlloc / VirtualFree widen it.
void PageSpan(void* a, uint64_t n, uintptr_t* lo, uint64_t* len) {
    const uint64_t page = PageSize();
    const uintptr_t start = Addr(a) & ~static_cast<uintptr_t>(page - 1);
    const uintptr_t end = (Addr(a) + n + page - 1) & ~static_cast<uintptr_t>(page - 1);
    *lo = start;
    *len = end - start;
}

void* Map(void* at, uint64_t n, bool commit) {
    if (n == 0) return nullptr;   // VirtualAlloc rejects a zero size
    int flags = MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE;
    if (at != nullptr) flags |= MAP_FIXED_NOREPLACE;
    void* p = mmap(at, static_cast<size_t>(n), commit ? (PROT_READ | PROT_WRITE) : PROT_NONE, flags, -1, 0);
    if (p == MAP_FAILED) return nullptr;
    if (at != nullptr && p != at) {   // a kernel without MAP_FIXED_NOREPLACE treats it as a hint
        munmap(p, static_cast<size_t>(n));
        return nullptr;
    }
    Record(p, n);
    return p;
}

void* Reserve(void* a, uint64_t n)       { return Map(a, n, false); }
void* ReserveCommit(void* a, uint64_t n) { return Map(a, n, true); }

void* Commit(void* a, uint64_t n) {
    uintptr_t lo;
    uint64_t len;
    PageSpan(a, n, &lo, &len);
    if (mprotect(Ptr(lo), static_cast<size_t>(len), PROT_READ | PROT_WRITE) != 0) return nullptr;
    return Ptr(lo);   // VirtualAlloc(MEM_COMMIT) returns the page-rounded base
}

void Decommit(void* a, uint64_t n) {
    uintptr_t lo;
    uint64_t len;
    PageSpan(a, n, &lo, &len);
    madvise(Ptr(lo), static_cast<size_t>(len), MADV_DONTNEED);
    mprotect(Ptr(lo), static_cast<size_t>(len), PROT_NONE);
}

void Release(void* a) {
    const uint64_t bytes = Forget(a);
    if (bytes != 0) munmap(a, static_cast<size_t>(bytes));
}

// The ctor's InitializeCriticalSection + 5000 spin, in place in the +0x640 bytes.
void LockInit(Platform::LockStorage* cs) { Platform::MutexInit(cs, Platform::kLockSpinCount); }

const RtSysMemPlatform kPosix = {
    &Reserve, &ReserveCommit, &Commit, &Decommit, &Release, &PageSize,
    &LockInit, &Platform::MutexLock, &Platform::MutexUnlock, &Platform::MutexDestroy
};

// ---- ext.large_pages (NOT RETAIL, platform_large_pages.h) ---------------------------------------
// A second seam table, installed by Platform::LargePages::Request alone; without it kPosix above is the
// table and nothing below runs. A heap range is reserved on a 2 MB boundary and marked MADV_HUGEPAGE, so
// the kernel backs it with 2 MB pages where its transparent_hugepage setting is `madvise` or `always`.
// A 2 MB page is only installed where the whole 2 MB are committed, and a partial decommit splits it, so
// inside such a range:
//   commit    is widened up to the next 2 MB boundary (the extra pages read zero until used), and
//             writes one zero into each new block, so its first fault installs the huge page;
//   decommit  zeroes the partial 2 MB block it starts in by hand and gives back whole blocks only.
// Both rely on what MemoryAllocator and ext.heap_slack do: a range is committed from its base up to
// one mark, and a decommit always runs up to that mark, so everything above the mark reads zero.
// The allocator's lock is held around every call but the boot's first reserve, so the table below has
// no lock of its own.

// The transparent huge page of a 4 KB-page kernel. Larger base pages have far larger ones (32 MB
// at 16 KB), too coarse a commit step: those kernels keep the plain path.
constexpr uint64_t kHugePage = 2ull << 20;

struct HugeRange {
    uintptr_t base;
    uintptr_t end;
};
constexpr int kMaxHugeRanges = 64;   // the game reserves one 512 MB range, a large mod set a few more
HugeRange g_hugeRanges[kMaxHugeRanges];
int g_hugeRangeCount = 0;

using LargeState = Platform::LargePages::State;
LargeState g_hugeRefusal = LargeState::Off;   // what HeapState answers while no range is marked

uintptr_t HugeCeil(uintptr_t a) { return (a + kHugePage - 1) & ~static_cast<uintptr_t>(kHugePage - 1); }

// Reserve `n` bytes on a 2 MB boundary and mark them for huge pages; null when that is not possible.
void* ReserveHuge(uint64_t n) {
    if (n < kHugePage || g_hugeRangeCount == kMaxHugeRanges) return nullptr;
    const uint64_t page = PageSize();
    const uint64_t bytes = (n + page - 1) & ~(page - 1);
    const uint64_t mapped = bytes + kHugePage;
    void* p = mmap(nullptr, static_cast<size_t>(mapped), PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED) return nullptr;
    const uintptr_t base = HugeCeil(Addr(p));
    const uint64_t head = base - Addr(p);
    if (head != 0) munmap(p, static_cast<size_t>(head));
    munmap(Ptr(base + bytes), static_cast<size_t>(kHugePage - head));   // head < 2 MB: never empty
    if (madvise(Ptr(base), static_cast<size_t>(bytes), MADV_HUGEPAGE) != 0) {   // a kernel without them
        munmap(Ptr(base), static_cast<size_t>(bytes));
        g_hugeRefusal = LargeState::Unsupported;
        return nullptr;
    }
    Record(Ptr(base), bytes);
    g_hugeRanges[g_hugeRangeCount++] = HugeRange{base, base + bytes};
    return Ptr(base);
}

// The end of the marked range holding `a`, or 0 when `a` is not in one.
uintptr_t HugeRangeEnd(uintptr_t a) {
    for (int i = 0; i < g_hugeRangeCount; ++i) {
        if (a >= g_hugeRanges[i].base && a < g_hugeRanges[i].end) return g_hugeRanges[i].end;
    }
    return 0;
}

void* HugeReserve(void* a, uint64_t n) {
    if (a == nullptr) {
        void* p = ReserveHuge(n);
        if (p != nullptr) return p;
    }
    return Reserve(a, n);
}

void* HugeCommit(void* a, uint64_t n) {
    uintptr_t lo;
    uint64_t len;
    PageSpan(a, n, &lo, &len);
    const uintptr_t rangeEnd = HugeRangeEnd(lo);
    if (rangeEnd == 0) return Commit(a, n);
    const uintptr_t wide = HugeCeil(lo + len);
    const uintptr_t end = wide < rangeEnd ? wide : rangeEnd;
    if (mprotect(Ptr(lo), static_cast<size_t>(end - lo), PROT_READ | PROT_WRITE) != 0) return nullptr;
    // The first touch of a block must be a write. A read (the allocator reads a tag before it
    // stores it) maps the shared huge zero page, which the next write splits into 4 KB pages.
    // Everything from `lo` up is new and reads zero, so storing zero changes nothing.
    for (uintptr_t block = HugeCeil(lo); block + kHugePage <= end; block += kHugePage)
        *static_cast<volatile char*>(Ptr(block)) = 0;
    return Ptr(lo);
}

void HugeDecommit(void* a, uint64_t n) {
    uintptr_t lo;
    uint64_t len;
    PageSpan(a, n, &lo, &len);
    const uintptr_t rangeEnd = HugeRangeEnd(lo);
    if (rangeEnd == 0) {
        Decommit(a, n);
        return;
    }
    const uintptr_t firstWhole = HugeCeil(lo);
    const uintptr_t zeroEnd = firstWhole < lo + len ? firstWhole : lo + len;
    std::memset(Ptr(lo), 0, static_cast<size_t>(zeroEnd - lo));   // the block below stays whole
    const uintptr_t wide = HugeCeil(lo + len);
    const uintptr_t end = wide < rangeEnd ? wide : rangeEnd;
    if (firstWhole < end) Decommit(Ptr(firstWhole), end - firstWhole);
}

void HugeRelease(void* a) {
    for (int i = 0; i < g_hugeRangeCount; ++i) {
        if (g_hugeRanges[i].base == Addr(a)) {
            g_hugeRanges[i] = g_hugeRanges[--g_hugeRangeCount];
            break;
        }
    }
    Release(a);
}

const RtSysMemPlatform kPosixLargePages = {
    &HugeReserve, &ReserveCommit, &HugeCommit, &HugeDecommit, &HugeRelease, &PageSize,
    &LockInit, &Platform::MutexLock, &Platform::MutexUnlock, &Platform::MutexDestroy
};

// The kernel's own setting. A file that cannot be read (an Android policy may hide it) decides
// nothing: madvise answers for a kernel without huge pages, and HeapState counts what came.
bool KernelSwitchedOff() {
    std::FILE* f = std::fopen("/sys/kernel/mm/transparent_hugepage/enabled", "r");
    if (f == nullptr) return false;
    char text[128] = {};
    const size_t got = std::fread(text, 1, sizeof(text) - 1, f);
    std::fclose(f);
    return got != 0 && !Platform::LargePages::ThpAllowsRequests(text);
}

}  // namespace

void Platform::LargePages::Request() {
    if (PageSize() != 4096 || KernelSwitchedOff()) {
        g_hugeRefusal = State::Unsupported;
        return;
    }
    g_hugeRefusal = State::NoneFree;   // until the first range is reserved
    RtSysMemPlatformInstall(&kPosixLargePages);
}

Platform::LargePages::State Platform::LargePages::HeapState() {
    if (g_hugeRangeCount == 0) return g_hugeRefusal;
    // A marked range is only a request: the kernel's own count says whether it was met.
    std::FILE* f = std::fopen("/proc/self/smaps", "r");
    if (f == nullptr) return State::NoneFree;
    SmapsScan scan;
    scan.address = g_hugeRanges[0].base;
    char line[512];
    while (scan.hugeKb == 0 && std::fgets(line, sizeof(line), f) != nullptr) scan.Line(line);
    std::fclose(f);
    return scan.hugeKb != 0 ? State::Active : State::NoneFree;
}

// ---------------------------------------------------------------------------
// The six exported Platform* members (allocator_win.cpp has the retail notes).
// ---------------------------------------------------------------------------

// 0x1800c7b30
void MemoryAllocator::PlatformConstruct() { pageSize = 0; }

// 0x1800c7b50 / 0x1800c7c70: `ret` in retail.
void MemoryAllocator::PlatformDestruct() {}
void MemoryAllocator::PlatformShutdown() {}

// 0x1800c7c40
bool MemoryAllocator::PlatformStartup() {
    pageSize = PageSize();
    return true;
}

// 0x1800c7b60: reserve (and commit when asked) the page-rounded size at `at`.
void* MemoryAllocator::PlatformAllocate(uint64_t bytes, void* at, bool commitToo) {
    uint64_t page = pageSize;
    uint64_t n = ((bytes - 1 + page) / page) * page;
    return Map(at, n, commitToo);
}

// 0x1800c7bb0: MEM_RELEASE ignores the size; so does this (the table has it).
void MemoryAllocator::PlatformFree(void* p, uint64_t /*bytes*/) {
    Release(p);
}

extern "C" void RtSystemAllocatorInstallPlatform() {
    RtSysMemPlatformInstall(&kPosix);
}
