// ============================================================================
// tests/unit/ext_large_pages_test.cpp -- ext.large_pages (docs/extensions/handins/LARGEPAGES.md)
// ============================================================================
// The boot decision (settings.cfg and the command line, before the engine has either), the row's texts,
// the kernel's two texts, and the platform hook: without a request the plain seam table stays, and with
// one the real allocator hands out the same blocks with the same bytes, alone and under ext.heap_slack.
// What the machine grants is not under test: with no right, or a kernel without huge pages, the same
// checks run on ordinary pages, and the state the hook reported is printed.
// ============================================================================
#include "unit.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "ext/heap_slack/heap_slack.h"
#include "ext/large_pages/large_pages.h"
#include "ext/registry.h"
#include "platform_large_pages.h"
#include "system/MemoryAllocator.h"
#include "thp_text.h"

extern rt::system::RtSysMemPlatform g_plat;   // src/engine/system/allocator.cpp

namespace {

using Platform::LargePages::State;

bool Wanted(const char* cfg, const char* cmdLine) {
    return Ext::LargePages::WantedBy(IO::SettingsFile::Parse(cfg, std::strlen(cfg)), cmdLine);
}

uint64_t Fnv(const uint8_t* p, uint64_t n) {
    uint64_t h = 1469598103934665603ull;
    for (uint64_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 1099511628211ull;
    }
    return h;
}

struct Handed {
    uint64_t offset;
    uint64_t hash;
    bool operator==(const Handed& o) const { return offset == o.offset && hash == o.hash; }
};

// A seeded script over the game's one 512 MB range. Its blocks start 4 MB below 192 MB, where the
// Windows half of the hook ends, and grow past it: every block hashed as handed out, then filled.
std::vector<Handed> RunScript(bool largePages, bool heapSlack) {
    RtSystemAllocatorInstallPlatform();
    if (largePages) Platform::LargePages::Request();
    if (heapSlack) {
        Ext::HeapSlack::Reset(Ext::HeapSlack::kBudgetBytes);
        System::MemoryAllocator::_extCommitSeam = Ext::HeapSlack::Seam();
    }
    std::vector<Handed> trace;
    System::MemoryAllocator a{};
    a.minBin = 0xbf;
    CHECK(a.Startup(512, 0));
    const uint8_t* base = a.ranges[0].base;
    a.Allocate(188ull << 20, 8);   // never written: only its tags touch the pages

    std::mt19937 rng(20261229);
    std::vector<uint8_t*> live;
    uint8_t fill = 1;
    for (int step = 0; step < 3000; ++step) {
        if (!live.empty() && (rng() % 100 < 45 || live.size() > 60)) {
            const size_t idx = rng() % 4 == 0 ? rng() % live.size() : live.size() - 1;
            a.Free(live[idx]);
            live.erase(live.begin() + static_cast<std::ptrdiff_t>(idx));
            continue;
        }
        const uint64_t size = rng() % 100 < 70 ? 1 + rng() % 4096 : 1 + rng() % (1u << 20);
        uint8_t* p = static_cast<uint8_t*>(a.Allocate(size, 8));
        trace.push_back(Handed{static_cast<uint64_t>(p - base), Fnv(p, size)});
        std::memset(p, fill, static_cast<size_t>(size));
        fill = static_cast<uint8_t>(fill == 255 ? 1 : fill + 1);
        live.push_back(p);
    }
    CHECK_EQ(a.rangeCount, 1);
    trace.push_back(Handed{a.ranges[0].committed, 0});
    if (largePages) std::printf("  large_pages: this machine: %s\n", StateName(Platform::LargePages::HeapState()));
    a.Shutdown();
    System::MemoryAllocator::_extCommitSeam = nullptr;
    RtSystemAllocatorInstallPlatform();
    return trace;
}

}  // namespace

UNIT_TEST(ext_large_pages_row_is_class_a_off_and_optional) {
    const Ext::Entry* e = Ext::FindEntry("large_pages");
    CHECK(e != nullptr);
    if (e == nullptr) return;
    CHECK(e->tier == Ext::Tier::Extension && e->cls == Ext::Class::A);
    CHECK(!e->defaultOn);
    CHECK(!Ext::Experimental(*e));
    CHECK_EQ(e->formatVersion, 0);
}

UNIT_TEST(ext_large_pages_boot_follows_the_settings_and_the_profile) {
    CHECK(!Wanted("", ""));
    CHECK(!Wanted("", nullptr));
    CHECK(Wanted("ext.large_pages=1\n", ""));
    CHECK(!Wanted("ext.large_pages=0\n", ""));
    CHECK(!Wanted("ext.large_pages=yes\n", ""));   // malformed: the default
    CHECK(!Wanted("ext.large_pages=1\nprofile=faithful\n", ""));
    CHECK(Wanted("profile=all\n", ""));
    // The gate's switch wins over the file.
    CHECK(!Wanted("ext.large_pages=1\n", "/profile:faithful"));
    CHECK(!Wanted("profile=all\n", "/bin:x /profile:faithful"));
}

UNIT_TEST(ext_large_pages_reads_profile_as_the_engine_parses_it) {
    using Ext::LargePages::ProfileOf;
    CHECK_STREQ(ProfileOf(nullptr).c_str(), "");
    CHECK_STREQ(ProfileOf("").c_str(), "");
    CHECK_STREQ(ProfileOf("/").c_str(), "");
    CHECK_STREQ(ProfileOf("/profile").c_str(), "");
    CHECK_STREQ(ProfileOf("/profile:faithful").c_str(), "faithful");
    CHECK_STREQ(ProfileOf("  / profile faithful /x:1").c_str(), "faithful");
    CHECK_STREQ(ProfileOf("/x:1 /profile: all").c_str(), "all");
    CHECK_STREQ(ProfileOf("/profile:all /profile:faithful").c_str(), "all");   // the map keeps the first
    CHECK_STREQ(ProfileOf("/x /profile:faithful").c_str(), "");   // "/profile:faithful" is x's value
    CHECK_STREQ(ProfileOf("/profiles:all").c_str(), "");
}

UNIT_TEST(ext_large_pages_row_text_says_what_is_in_effect) {
    using Ext::LargePages::RowText;
    using Ext::LargePages::TextFor;
    CHECK_STREQ(TextFor(State::Off, false).state, "ExtensionsStateDisabled");
    CHECK_STREQ(TextFor(State::Off, true).state, "LargePagesStateOnNext");
    CHECK_STREQ(TextFor(State::Active, true).state, "LargePagesStateActive");
    CHECK_STREQ(TextFor(State::Active, false).state, "LargePagesStateOffNext");
    CHECK_STREQ(TextFor(State::NoPermission, true).tip, "LargePagesTipNoPermission");
    CHECK_STREQ(TextFor(State::NoPermission, false).state, "ExtensionsStateDisabled");
    RowText text = { nullptr, nullptr };
    CHECK(!Ext::LargePages::RowTextOf("heap_slack", true, text));
    CHECK(text.state == nullptr);
    CHECK(Ext::LargePages::RowTextOf("large_pages", false, text));
    CHECK(text.state != nullptr && text.tip != nullptr);
}

UNIT_TEST(ext_large_pages_reads_the_kernels_texts) {
    using Platform::LargePages::SmapsScan;
    using Platform::LargePages::ThpAllowsRequests;
    CHECK(ThpAllowsRequests("always [madvise] never\n"));
    CHECK(ThpAllowsRequests("[always] madvise never\n"));
    CHECK(!ThpAllowsRequests("always madvise [never]\n"));
    CHECK(!ThpAllowsRequests(""));

    const char* const lines[] = {
        "7f0000000000-7f0000200000 rw-p 00000000 00:00 0 \n",
        "AnonHugePages:      4096 kB\n",
        "7f0000200000-7f0008600000 rw-p 00000000 00:00 0 \n",
        "Size:             135168 kB\n",
        "AnonHugePages:    135168 kB\n",
        "VmFlags: rd wr mr mw me nr hg \n",
        "7f0008600000-7f0020200000 ---p 00000000 00:00 0 \n",
        "AnonHugePages:         0 kB\n",
    };
    SmapsScan scan;
    scan.address = 0x7f0000200000ull;
    for (const char* line : lines) scan.Line(line);
    CHECK_EQ(scan.hugeKb, 135168ull);
    SmapsScan reserved;
    reserved.address = 0x7f0008600000ull;
    for (const char* line : lines) reserved.Line(line);
    CHECK_EQ(reserved.hugeKb, 0ull);
}

UNIT_TEST(ext_large_pages_without_a_request_the_plain_seam_stays) {
    RtSystemAllocatorInstallPlatform();
    const rt::system::RtSysMemPlatform plain = g_plat;
    Platform::LargePages::Request();
    const bool unsupported = Platform::LargePages::HeapState() == State::Unsupported;
    CHECK((g_plat.reserve == plain.reserve) == unsupported);   // a system without them keeps the plain table
    CHECK((g_plat.commit == plain.commit) == unsupported);
    RtSystemAllocatorInstallPlatform();
    CHECK(g_plat.reserve == plain.reserve && g_plat.commit == plain.commit);
    CHECK(g_plat.decommit == plain.decommit && g_plat.release == plain.release);
}

UNIT_TEST(ext_large_pages_every_handed_byte_is_the_same) {
    const std::vector<Handed> reference = RunScript(false, false);
    CHECK(reference.size() > 1000);
    CHECK(reference.back().offset > (193ull << 20));   // the marks did pass the Windows boundary
    CHECK(RunScript(true, false) == reference);
    CHECK(RunScript(true, true) == reference);
}
