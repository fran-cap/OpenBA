#pragma once
// src/diag/addr_probe.h -- "could this be a user-space data address?", for the diagnostics that
// look at a raw pointer before reading through it (scene_watch, citizen_vitals, the stress
// harness). Not for game or engine code: a faithful body reads what retail reads.
//
// The test is a range, so it must hold on every target the game ships on (issue #364):
//   - Windows x64 and Linux x64: user space ends below 2^47 (0x7FFF'FFFF'FFFF).
//   - arm64 (Android, macOS, Linux): the kernel's VA size is 39, 48 or 52 bits, and an mmap
//     address on a 48-bit kernel sits above 2^47. Android's heap also tags pointers in the top
//     byte (Top Byte Ignore), so the top byte is not part of the address there.
// The Win64 constant alone rejected every engine allocation on a 48-bit arm64 phone.
//
// This is a plausibility screen, not a readability proof: a value that passes can still be
// unmapped. Probes that must not fault use the platform's region query or the crash handler's
// pipe test as well.

#include <cstdint>

namespace Diag {

// Below this nothing is ever mapped on any of the targets (Windows reserves the first 64 KiB,
// Linux's mmap_min_addr is 4 KiB-64 KiB); small integers read as pointers land here.
inline constexpr uint64_t kAddrFloor = 0x10000;

// The bits the user half of the address space can use on this ABI, and whether the top byte
// is a tag the hardware ignores.
#if defined(__aarch64__)
inline constexpr unsigned kAddrVaBits = 52;   // the widest arm64 user VA (LVA); 39 and 48 fit
inline constexpr bool     kAddrTopByteTag = true;
#else
inline constexpr unsigned kAddrVaBits = 47;   // x86-64 user half (4-level paging)
inline constexpr bool     kAddrTopByteTag = false;
#endif

// The core, with the ABI's parameters spelled out (the unit test drives each target's).
// `align` is a power of two; 1 accepts any alignment.
constexpr bool AddrPlausibleFor(uint64_t a, unsigned vaBits, bool topByteTag, uint64_t align) {
    if (topByteTag) a &= 0x00FFFFFFFFFFFFFFull;
    if (a < kAddrFloor) return false;
    if ((a >> vaBits) != 0) return false;
    return (a & (align - 1)) == 0;
}

// This build's target.
inline bool AddrPlausible(const void* p, uint64_t align = 1) {
    const uint64_t a = reinterpret_cast<uintptr_t>(p);  // CAST-OK: ptr_int (the probe is on the address)
    return AddrPlausibleFor(a, kAddrVaBits, kAddrTopByteTag, align);
}

}  // namespace Diag
