#pragma once
// ============================================================================
// src/platform/common/thp_text.h -- the two kernel texts about transparent huge pages
// ============================================================================
// NOT RETAIL (ext.large_pages). Pure parsing for src/platform/posix/allocator_posix.cpp, apart from it so
// that tests/unit/ext_large_pages_test.cpp runs it on every platform. Nothing here allocates.
// ============================================================================

#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace Platform {
namespace LargePages {

// /sys/kernel/mm/transparent_hugepage/enabled, "always [madvise] never": true when the chosen word
// lets a range that asked have huge pages.
inline bool ThpAllowsRequests(const char* enabledText) {
    return std::strstr(enabledText, "[always]") != nullptr || std::strstr(enabledText, "[madvise]") != nullptr;
}

// One pass over /proc/self/smaps, line by line, for the mapping that holds one address.
struct SmapsScan {
    uint64_t address = 0;
    bool inside = false;     // the lines now read describe that mapping
    uint64_t hugeKb = 0;     // its AnonHugePages

    void Line(const char* line) {
        // A mapping's header is "<start>-<end> perms ..." in hexadecimal; every other line is "Name: ...".
        char* dash = nullptr;
        const uint64_t start = std::strtoull(line, &dash, 16);
        if (dash != line && *dash == '-') {
            char* after = nullptr;
            const uint64_t end = std::strtoull(dash + 1, &after, 16);
            inside = after != dash + 1 && *after == ' ' && start <= address && address < end;
            return;
        }
        constexpr char kField[] = "AnonHugePages:";
        if (inside && std::strncmp(line, kField, sizeof(kField) - 1) == 0)
            hugeKb = std::strtoull(line + sizeof(kField) - 1, nullptr, 10);
    }
};

}  // namespace LargePages
}  // namespace Platform
