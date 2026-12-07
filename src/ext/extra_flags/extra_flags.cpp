// src/ext/extra_flags/extra_flags.cpp -- ext.extra_flags_limits' vocabulary and flag config (extra_flags.h)
//
// NOT RETAIL. Standard C++ (the unit tests link it with object_entries.cpp).

#include "ext/extra_flags/extra_flags.h"

#include "ext/real_flags.h"
#include "ext/object_entries.h"

namespace Ext {
namespace ExtraFlags {

bool g_on = false;

int FlagFromName(const std::string& name) {
    static const char kPrefix[] = "Custom";
    const size_t n = sizeof(kPrefix) - 1;
    if (name.size() <= n || name.size() > n + 2 || name.compare(0, n, kPrefix) != 0) {
        return -1;
    }
    // "Custom010" is not a name of the vocabulary
    if (name[n] == '0') {
        return -1;
    }
    int value = 0;
    for (size_t i = n; i < name.size(); ++i) {
        const char c = name[i];
        if (c < '0' || c > '9') {
            return -1;
        }
        value = value * 10 + (c - '0');
    }
    const int bit = value - kFirstFlag;
    return bit >= 0 && bit < kFlags ? bit : -1;
}

std::string FlagName(int bit) {
    if (bit < 0 || bit >= kFlags) {
        return std::string();
    }
    return "Custom" + std::to_string(bit + kFirstFlag);
}

void Config::Add(const std::string& normalisedPath, const FlagDelta& delta) {
    for (Entry& e : entries) {
        if (e.path == normalisedPath) {
            e.mask |= delta.side;
            e.addReal |= delta.addReal;
            e.removeReal |= delta.removeReal;
            return;
        }
    }
    Entry e;
    e.path = normalisedPath;
    e.mask = delta.side;
    e.addReal = delta.addReal;
    e.removeReal = delta.removeReal;
    entries.push_back(e);
}

uint32_t Config::MaskOf(const std::string& normalisedPath) const {
    for (const Entry& e : entries) {
        if (e.path == normalisedPath) {
            return e.mask;
        }
    }
    return 0;
}

uint32_t Config::RealFlagsOf(const std::string& normalisedPath, uint32_t own) const {
    for (const Entry& e : entries) {
        if (e.path == normalisedPath) {
            return (own & ~e.removeReal) | e.addReal;
        }
    }
    return own;
}

bool Config::TouchesRealFlags(const std::string& normalisedPath) const {
    for (const Entry& e : entries) {
        if (e.path == normalisedPath) {
            return e.addReal != 0 || e.removeReal != 0;
        }
    }
    return false;
}

bool ParseFlagDelta(const std::string& text, FlagDelta& out) {
    out = FlagDelta();
    bool any = false;
    size_t from = 0;
    while (from <= text.size()) {
        size_t comma = text.find(',', from);
        if (comma == std::string::npos) {
            comma = text.size();
        }
        const std::string name = ObjectEntries::Trim(text.substr(from, comma - from));
        from = comma + 1;
        if (name.empty()) {
            continue;
        }
        const int bit = FlagFromName(name);
        if (bit >= 0) {
            out.side |= 1u << bit;
            any = true;
            continue;
        }
        if (name[0] == '-') {
            const uint32_t real = RealFlagBit(name.substr(1));
            if (real == 0) {
                return false;
            }
            out.removeReal |= real;
            any = true;
            continue;
        }
        const uint32_t real = RealFlagBit(name);
        if (real == 0) {
            return false;
        }
        out.addReal |= real;
        any = true;
    }
    return any && (out.addReal & out.removeReal) == 0;
}

}  // namespace ExtraFlags
}  // namespace Ext
