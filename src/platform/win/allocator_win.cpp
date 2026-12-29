// ============================================================================
// src/platform/win/allocator_win.cpp — the Win32 half of System::MemoryAllocator
// ============================================================================
//
// PLAN.md §4.1 requires Win32 to stay behind a platform seam, and the original
// authors already drew that seam themselves: the class has six exported
// `Platform*` members and every VirtualAlloc/GetSystemInfo/CRITICAL_SECTION call
// in the allocator is either one of them or an inlined copy of one. So this file
// is not a wrapper we invented — it is the retail `_win` translation unit,
// reconstructed. A `_posix`/`_darwin` twin implements the same entry point:
//
//     RtSystemAllocatorInstallPlatform()
//
// src/engine/system/allocator.cpp — the portable half — never sees an OS header.
//
// Retail addresses:
//   0x1800c7b30  ?PlatformConstruct@MemoryAllocator@System@@AEAAXXZ
//   0x1800c7b50  ?PlatformDestruct@MemoryAllocator@System@@AEAAXXZ
//   0x1800c7b60  ?PlatformAllocate@MemoryAllocator@System@@AEAAPEAX_KPEAX_N@Z
//   0x1800c7bb0  ?PlatformFree@MemoryAllocator@System@@AEAAXPEAX_K@Z
//   0x1800c7c40  ?PlatformStartup@MemoryAllocator@System@@AEAA_NXZ
//   0x1800c7c70  ?PlatformShutdown@MemoryAllocator@System@@AEAAXXZ
//
// PlatformDestruct and PlatformShutdown are `ret` in retail. They are not stubs
// we left unfinished; the DLL genuinely does nothing there.
// ============================================================================

#include <windows.h>
#include <cstdint>
#include <cstring>

#include "system/MemoryAllocator.h"
#include "platform_large_pages.h"   // Platform::LargePages (ext.large_pages)
#include "platform_sync.h"      // Platform::MutexInit: the +0x640 lock

using rt::system::MemoryAllocator;
using rt::system::RtSysMemPlatform;

// The seam table, defined in the portable half (src/engine/system/allocator.cpp) and filled
// from kWin32 by RtSystemAllocatorInstallPlatform below.
extern RtSysMemPlatform g_plat;

// The one Win32 fact the OBJECT LAYOUT depends on (the critical section at +0x640
// and _pageSize at +0x668, so exactly 0x28 bytes) is asserted where the lock is
// built: src/platform/win/sync_win.cpp, sizeof(CRITICAL_SECTION) == LockStorage.

namespace {

void*    Reserve(void* a, uint64_t n)       { return VirtualAlloc(a, (SIZE_T)n, MEM_RESERVE, PAGE_READWRITE); }
void*    ReserveCommit(void* a, uint64_t n) { return VirtualAlloc(a, (SIZE_T)n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); }
void*    Commit(void* a, uint64_t n)        { return VirtualAlloc(a, (SIZE_T)n, MEM_COMMIT, PAGE_READWRITE); }
void     Decommit(void* a, uint64_t n)      { VirtualFree(a, (SIZE_T)n, MEM_DECOMMIT); }
void     Release(void* a)                   { VirtualFree(a, 0, MEM_RELEASE); }

uint64_t PageSize() { SYSTEM_INFO si; GetSystemInfo(&si); return si.dwPageSize; }

// The ctor's own sequence: InitializeCriticalSection then a 5000 spin count.
// Built in place in the +0x640 bytes: the allocator's lock never allocates.
// Enter / Leave / Delete are the primitives themselves (EnterCriticalSection /
// LeaveCriticalSection / DeleteCriticalSection), one call deep as before.
void LockInit(Platform::LockStorage* cs) { Platform::MutexInit(cs, Platform::kLockSpinCount); }

const RtSysMemPlatform kWin32 = {
    &Reserve, &ReserveCommit, &Commit, &Decommit, &Release, &PageSize,
    &LockInit, &Platform::MutexLock, &Platform::MutexUnlock, &Platform::MutexDestroy
};

// ---- ext.large_pages (NOT RETAIL, platform_large_pages.h) ---------------------------------------
// A second seam table, installed by Platform::LargePages::Request alone; without it kWin32 above is
// the table and nothing below runs. The first kLargeBudget bytes of the first range sit on 2 MB pages
// when the account holds SeLockMemoryPrivilege; the rest of the range stays on 4 KB pages, reserved
// and committed as above. Large pages are committed whole at the reserve and cannot be decommitted, so
// LargeCommit has nothing to do there and LargeDecommit zeroes the span, which is what the caller reads
// after a decommit and a recommit. No block, tag or relative address changes.
constexpr uint64_t kLargeBudget = 192ull << 20;

using LargeState = Platform::LargePages::State;

uint8_t*   g_largeBase = nullptr;             // the large part; null while there is none
LargeState g_largeRefusal = LargeState::Off;  // why there is none

// VirtualAlloc2 (Windows 10 1803) is resolved at run time: older systems start without it.
using VirtualAlloc2Fn = PVOID(WINAPI*)(HANDLE, PVOID, SIZE_T, ULONG, ULONG, MEM_EXTENDED_PARAMETER*, ULONG);

VirtualAlloc2Fn FindVirtualAlloc2() {
    const HMODULE kernel = GetModuleHandleW(L"kernelbase.dll");
    if (kernel == nullptr) return nullptr;
    return reinterpret_cast<VirtualAlloc2Fn>(
        reinterpret_cast<void*>(GetProcAddress(kernel, "VirtualAlloc2")));
}

// Switch on (or off again) a right the account already holds. False when it does not hold it: nothing
// here grants a right or asks for elevation.
bool SetLockMemoryPrivilege(bool enable) {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) return false;
    TOKEN_PRIVILEGES tp = {};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = enable ? SE_PRIVILEGE_ENABLED : 0;
    // AdjustTokenPrivileges succeeds with ERROR_NOT_ALL_ASSIGNED when the account lacks the right.
    const bool ok = LookupPrivilegeValueW(nullptr, L"SeLockMemoryPrivilege", &tp.Privileges[0].Luid) &&
                    AdjustTokenPrivileges(token, FALSE, &tp, 0, nullptr, nullptr) &&
                    GetLastError() == ERROR_SUCCESS;
    CloseHandle(token);
    return ok;
}

// One placeholder over the whole range, split at the budget: the head becomes committed 2 MB pages,
// the tail an ordinary reservation. Null, with nothing left reserved, when any step is refused.
uint8_t* ReserveLargeHead(VirtualAlloc2Fn alloc2, uint64_t n) {
    MEM_ADDRESS_REQUIREMENTS align = {};
    align.Alignment = GetLargePageMinimum();
    MEM_EXTENDED_PARAMETER param = {};
    param.Type = MemExtendedParameterAddressRequirements;
    param.Pointer = &align;
    uint8_t* base = static_cast<uint8_t*>(alloc2(nullptr, nullptr, (SIZE_T)n,
                                                 MEM_RESERVE | MEM_RESERVE_PLACEHOLDER, PAGE_NOACCESS, &param, 1));
    if (base == nullptr) return nullptr;
    if (!VirtualFree(base, (SIZE_T)kLargeBudget, MEM_RELEASE | MEM_PRESERVE_PLACEHOLDER)) {
        VirtualFree(base, 0, MEM_RELEASE);
        return nullptr;
    }
    uint8_t* tail = base + kLargeBudget;
    const bool ok = alloc2(nullptr, tail, (SIZE_T)(n - kLargeBudget), MEM_RESERVE | MEM_REPLACE_PLACEHOLDER,
                           PAGE_READWRITE, nullptr, 0) != nullptr &&
                    alloc2(nullptr, base, (SIZE_T)kLargeBudget,
                           MEM_RESERVE | MEM_COMMIT | MEM_REPLACE_PLACEHOLDER | MEM_LARGE_PAGES,
                           PAGE_READWRITE, nullptr, 0) != nullptr;
    if (!ok) {
        VirtualFree(tail, 0, MEM_RELEASE);
        VirtualFree(base, 0, MEM_RELEASE);
        return nullptr;
    }
    return base;
}

// How many bytes of [a, a + n) lie in the large part (always a leading run of the span).
uint64_t LargeBytes(const void* a, uint64_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(a);
    if (g_largeBase == nullptr || p < g_largeBase || p >= g_largeBase + kLargeBudget) return 0;
    const uint64_t left = static_cast<uint64_t>(g_largeBase + kLargeBudget - p);
    return n < left ? n : left;
}

void* LargeReserve(void* a, uint64_t n) {
    if (a == nullptr && g_largeBase == nullptr && n > kLargeBudget) {
        if (SetLockMemoryPrivilege(true)) {
            g_largeBase = ReserveLargeHead(FindVirtualAlloc2(), n);
            SetLockMemoryPrivilege(false);
            if (g_largeBase != nullptr) return g_largeBase;
            g_largeRefusal = LargeState::NoneFree;
        } else {
            g_largeRefusal = LargeState::NoPermission;
        }
    }
    return Reserve(a, n);
}

void* LargeCommit(void* a, uint64_t n) {
    const uint64_t head = LargeBytes(a, n);
    if (head == n) return a;
    if (Commit(static_cast<uint8_t*>(a) + head, n - head) == nullptr) return nullptr;
    return a;
}

void LargeDecommit(void* a, uint64_t n) {
    const uint64_t head = LargeBytes(a, n);
    if (head != 0) std::memset(a, 0, static_cast<size_t>(head));
    if (head != n) Decommit(static_cast<uint8_t*>(a) + head, n - head);
}

void LargeRelease(void* a) {
    if (a != nullptr && a == g_largeBase) {
        Release(g_largeBase + kLargeBudget);
        g_largeBase = nullptr;
        g_largeRefusal = LargeState::NoneFree;
    }
    Release(a);
}

const RtSysMemPlatform kWin32LargePages = {
    &LargeReserve, &ReserveCommit, &LargeCommit, &LargeDecommit, &LargeRelease, &PageSize,
    &LockInit, &Platform::MutexLock, &Platform::MutexUnlock, &Platform::MutexDestroy
};

}  // namespace

void Platform::LargePages::Request() {
    const uint64_t large = GetLargePageMinimum();
    if (large == 0 || kLargeBudget % large != 0 || FindVirtualAlloc2() == nullptr) {
        g_largeRefusal = State::Unsupported;
        return;
    }
    g_largeRefusal = State::NoneFree;   // until the first range is reserved
    RtSysMemPlatformInstall(&kWin32LargePages);
}

Platform::LargePages::State Platform::LargePages::HeapState() {
    return g_largeBase != nullptr ? State::Active : g_largeRefusal;
}

// ---------------------------------------------------------------------------
// The six exported Platform* members, byte-faithful (B3R W0-A0: members of
// System::MemoryAllocator; they were free functions with `self` explicit).
// ---------------------------------------------------------------------------

// 0x1800c7b30 — the ctor inlines exactly this one store.
void MemoryAllocator::PlatformConstruct() { pageSize = 0; }

// 0x1800c7b50 / 0x1800c7c70 — `ret`.
void MemoryAllocator::PlatformDestruct() {}
void MemoryAllocator::PlatformShutdown() {}

// 0x1800c7c40 — Startup inlines exactly this.
bool MemoryAllocator::PlatformStartup() {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    pageSize = si.dwPageSize;
    return true;
}

// 0x1800c7b60 — VirtualAlloc(at, roundUpToPage(bytes),
//                            MEM_RESERVE | (commitToo ? MEM_COMMIT : 0),
//                            PAGE_READWRITE)
// The flag word in the listing is `-(uint)commitToo & 0x1000 | 0x2000`, i.e.
// MEM_RESERVE always and MEM_COMMIT only when the bool is set.
void* MemoryAllocator::PlatformAllocate(uint64_t bytes, void* at, bool commitToo) {
    uint64_t page = pageSize;
    uint64_t n = ((bytes - 1 + page) / page) * page;
    return VirtualAlloc(at, (SIZE_T)n,
                        (commitToo ? MEM_COMMIT : 0u) | MEM_RESERVE,
                        PAGE_READWRITE);
}

// 0x1800c7bb0 — VirtualFree(p, 0, MEM_RELEASE). The size argument is ignored,
// which is correct for MEM_RELEASE and is what retail passes.
void MemoryAllocator::PlatformFree(void* p, uint64_t /*bytes*/) {
    VirtualFree(p, 0, MEM_RELEASE);
}

// ---------------------------------------------------------------------------
// Entry points the portable half calls.
// ---------------------------------------------------------------------------
extern "C" void RtSystemAllocatorInstallPlatform() {
    RtSysMemPlatformInstall(&kWin32);
}
