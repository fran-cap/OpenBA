// src/ext/large_pages/large_pages.cpp -- ext.large_pages (class A, next start, default OFF)
//
// NOT RETAIL (docs/extensions/handins/LARGEPAGES.md). large_pages.h has the contract. No engine header:
// Boot runs before the engine heap exists, and the unit tests link this file.

#include "ext/large_pages/large_pages.h"

#include <cstdio>
#include <cstring>

#include "ext/registry.h"
#include "io/settings_store.h"

namespace Ext { namespace LargePages {

namespace {

using Platform::LargePages::State;

bool IsBlank(char c) {
    return c == ' ' || c == '\t';
}

// Ext::Lookup over the file's entries. The last occurrence of a key wins, as in ReadSettings.
bool EntriesLookup(void* ctx, const char* key, std::string& value) {
    const IO::SettingsFile::Entries& entries = *static_cast<const IO::SettingsFile::Entries*>(ctx);
    bool found = false;
    for (const IO::SettingsFile::Entry& e : entries) {
        if (e.key != key) continue;
        value = e.value;
        found = true;
    }
    return found;
}

}  // namespace

std::string ProfileOf(const char* cmdLine) {
    const char* p = cmdLine != nullptr ? cmdLine : "";
    while ((p = std::strchr(p, '/')) != nullptr) {
        ++p;
        while (IsBlank(*p)) ++p;
        const char* key = p;
        while (*p != '\0' && *p != ' ' && *p != ':') ++p;
        const std::string name(key, p);
        if (name.empty()) break;   // SetCommandLine stops at an empty key
        if (*p != '\0') ++p;
        while (IsBlank(*p)) ++p;
        const char* value = p;
        while (*p != '\0' && !IsBlank(*p)) ++p;
        if (name == "profile") return std::string(value, p);
    }
    return std::string();
}

bool WantedBy(const IO::SettingsFile::Entries& entries, const char* cmdLine) {
    IO::SettingsFile::Entries copy = entries;   // Lookup's context is not const
    const Ext::State s = Resolve(&EntriesLookup, &copy, ProfileOf(cmdLine).c_str(), nullptr);
    return s.ext.large_pages;
}

void Boot(const char* cmdLine) {
    // The file alone, as sys.cpu_limit's read: a retail registry import never held an ext.* key. No file
    // is an empty list, so the table's default (or a /profile) decides.
    std::string path;
    IO::SettingsFile::Entries entries;
    if (IO::SettingsStore::DefaultPath(path)) IO::SettingsStore::Load(path, entries, nullptr);
    if (WantedBy(entries, cmdLine)) Platform::LargePages::Request();
}

void Report() {
    const State s = Platform::LargePages::HeapState();
    if (s == State::Off) return;
    std::fprintf(stderr, "[LargePages] requested: %s\n", Platform::LargePages::StateName(s));
}

RowText TextFor(State now, bool on) {
    constexpr const char* kToggleTip = "ExtensionsToggleTip";
    if (!on) {
        if (now == State::Active) return { "LargePagesStateOffNext", kToggleTip };
        return { "ExtensionsStateDisabled", kToggleTip };
    }
    switch (now) {
    case State::Off:
        return { "LargePagesStateOnNext", kToggleTip };
    case State::Active:
        return { "LargePagesStateActive", kToggleTip };
    case State::NoPermission:
        return { "LargePagesStateNoPermission", "LargePagesTipNoPermission" };
    case State::Unsupported:
        return { "LargePagesStateUnsupported", "LargePagesTipUnsupported" };
    case State::NoneFree:
        return { "LargePagesStateNoneFree", "LargePagesTipNoneFree" };
    }
    return { "ExtensionsStateEnabled", kToggleTip };
}

bool RowTextOf(const char* id, bool on, RowText& text) {
    if (std::strcmp(id, "large_pages") != 0) return false;
    text = TextFor(Platform::LargePages::HeapState(), on);
    return true;
}

}}  // namespace Ext::LargePages
