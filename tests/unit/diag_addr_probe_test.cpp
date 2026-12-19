// tests/unit/diag_addr_probe_test.cpp -- Diag::AddrPlausible (src/diag/addr_probe.h), the one
// pointer screen of the diagnostics, on every target's address space (issue #364: the Win64
// constant rejected every mmap address of a 48-bit arm64 kernel).
//
// The per-target cases drive the core with each ABI's parameters, so all of them run on every
// host; the last test checks the host's own build against a live heap and stack address.

#include "unit.h"

#include "addr_probe.h"

#include <cstdint>
#include <memory>

namespace {

constexpr unsigned kX64 = 47;     // Windows x64, Linux x64
constexpr unsigned kArm64 = 52;   // the build's arm64 bound (39-, 48- and 52-bit kernels)

bool X64(uint64_t a, uint64_t align = 1) {
    return Diag::AddrPlausibleFor(a, kX64, false, align);
}

bool Arm64(uint64_t a, uint64_t align = 1) {
    return Diag::AddrPlausibleFor(a, kArm64, true, align);
}

}  // namespace

// Null, small integers and the low 64 KiB are never addresses, on any target.
UNIT_TEST(diag_addr_probe_rejects_null_and_small_values) {
    CHECK(!X64(0));
    CHECK(!X64(0xa));
    CHECK(!X64(0xFFFF));
    CHECK(!Arm64(0));
    CHECK(!Arm64(0xa));
    CHECK(!Arm64(0xFFFF));
    CHECK(X64(0x10000));
    CHECK(Arm64(0x10000));
}

// Windows x64: a heap address passes; the top of the user half and above do not, nor do
// the -1 / 0xffffffff........ shapes a torn read leaves.
UNIT_TEST(diag_addr_probe_windows_x64_range) {
    CHECK(X64(0x000001AC12345670ull));
    CHECK(X64(0x00007FFFFFFFFFF8ull));
    CHECK(!X64(0x0000800000000000ull));
    CHECK(!X64(0xFFFFFFFF00008263ull));
    CHECK(!X64(0xFFFFFFFFFFFFFFFFull));
    CHECK(!X64(0xFFFFFFFFFFFFFEF0ull));   // -0x110
}

// arm64 with a 39-bit VA (older Android kernels): mmap lands just below 2^39.
UNIT_TEST(diag_addr_probe_arm64_39_bit_mmap) {
    CHECK(Arm64(0x0000007F12345000ull));
}

// arm64 with a 48-bit VA (the issue's Pixel 6): mmap lands above 2^47, where the Win64
// constant failed it.
UNIT_TEST(diag_addr_probe_arm64_48_bit_mmap_above_the_win64_limit) {
    CHECK(Arm64(0x0000FFFF8A2B4000ull));
    CHECK(Arm64(0x0000B40012345670ull));
    CHECK(!X64(0x0000FFFF8A2B4000ull));
}

// Android's heap tags the top byte (Top Byte Ignore): the tag is not part of the address.
UNIT_TEST(diag_addr_probe_arm64_top_byte_tag) {
    CHECK(Arm64(0xB400007F12345670ull));
    CHECK(Arm64(0xB4000FFF12345670ull));
    CHECK(!Arm64(0xB400000000000A00ull));   // a tagged small value
}

// Past the widest arm64 user VA, and kernel-half addresses, are rejected.
UNIT_TEST(diag_addr_probe_arm64_upper_bound) {
    CHECK(Arm64(0x000FFFFFFFFFFFF8ull));
    CHECK(!Arm64(0x0010000000000000ull));
    CHECK(!Arm64(0x00FFFFFFFFFFFFF8ull));
}

// The alignment argument: a power of two, 1 accepts anything.
UNIT_TEST(diag_addr_probe_alignment) {
    CHECK(X64(0x0000000012345671ull));
    CHECK(!X64(0x0000000012345671ull, 8));
    CHECK(X64(0x0000000012345678ull, 8));
    CHECK(Arm64(0xB40000FF12345678ull, 8));
    CHECK(!Arm64(0xB40000FF1234567Cull, 8));
}

// This build's own target: a live heap block and a stack slot pass, null does not.
UNIT_TEST(diag_addr_probe_host_heap_and_stack) {
    std::unique_ptr<uint64_t> heap(new uint64_t(0));
    uint64_t local = 0;
    CHECK(Diag::AddrPlausible(heap.get(), 8));
    CHECK(Diag::AddrPlausible(&local, 8));
    CHECK(!Diag::AddrPlausible(nullptr));
}
