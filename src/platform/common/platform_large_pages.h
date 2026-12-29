#pragma once
// ============================================================================
// src/platform/common/platform_large_pages.h -- 2 MB pages under the engine heap
// ============================================================================
// NOT RETAIL (ext.large_pages, docs/extensions/handins/LARGEPAGES.md). The bodies sit in each
// platform's allocator twin, beside the seam table they replace:
//   Windows  src/platform/win/allocator_win.cpp: the first 192 MB of the heap's first range, when the
//            account already holds SeLockMemoryPrivilege. The right is never asked for or granted.
//   POSIX    src/platform/posix/allocator_posix.cpp (Linux and Android): madvise(MADV_HUGEPAGE) over
//            the heap's ranges, where the kernel has transparent huge pages and 4 KB base pages.
//   macOS    src/platform/darwin/allocator_darwin.cpp: not supported.
// Without a Request the allocator's seam table is the plain one and nothing here runs. With one, no
// block, tag, offset or byte the allocator hands out changes.
// D4_RULES C1: namespace `Platform`, free functions, NO OS header here.
// ============================================================================

#include <cstdint>

namespace Platform {
namespace LargePages {

enum class State : uint8_t {
    Off,           // not requested in this run
    Active,        // the heap has large pages now
    NoPermission,  // the account does not hold the right they need (Windows)
    Unsupported,   // this system or kernel has none, or has them switched off
    NoneFree,      // supported and allowed, but the system gave none
};

// Ask for large pages under the engine heap. After RtSystemAllocatorInstallPlatform and before the
// allocator's Startup reserves the first range (Game::RunGameMain, before Engine::Startup). A system
// that refuses leaves the heap on ordinary pages.
void Request();

// What the heap has. Final once the first range is in use. POSIX reads /proc/self/smaps on each call:
// for a dialog or a log line, not for a frame.
State HeapState();

// "off", "active", "no-permission", "unsupported", "none-free": the log line's word.
constexpr const char* StateName(State s) {
    switch (s) {
    case State::Off:
        return "off";
    case State::Active:
        return "active";
    case State::NoPermission:
        return "no-permission";
    case State::Unsupported:
        return "unsupported";
    case State::NoneFree:
        return "none-free";
    }
    return "?";
}

}  // namespace LargePages
}  // namespace Platform
