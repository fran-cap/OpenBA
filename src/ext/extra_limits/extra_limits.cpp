// src/ext/extra_limits/extra_limits.cpp -- ext.extra_flags_limits' limit names and the town's limits,
// declared in extra_limits.h
//
// NOT RETAIL. Standard C++ (the unit tests link it with save_state.cpp).

#include "ext/extra_limits/extra_limits.h"


#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace Ext {
namespace ExtraLimits {

bool g_ready = false;

namespace {

Limits s_limits;
std::vector<int32_t> s_history[kCategories];   // stock samples, index = retail's sample index

}  // namespace

int CategoryFromName(const std::string& name) {
    static const char kPrefix[] = "Custom";
    const size_t n = sizeof(kPrefix) - 1;
    if (name.size() <= n || name.compare(0, n, kPrefix) != 0) {
        return -1;
    }
    int value = 0;
    for (size_t i = n; i < name.size(); ++i) {
        const char c = name[i];
        if (c < '0' || c > '9') {
            return -1;
        }
        value = value * 10 + (c - '0');
        if (value > 99) {
            return -1;
        }
    }
    // "Custom010" is not a name the vocabulary has.
    if (name[n] == '0') {
        return -1;
    }
    return value >= kFirstName && value < kFirstName + kCategories ? value - kFirstName : -1;
}

int LimitOrdinalFromName(const std::string& name) {
    static const char* const kRetail[] = {"Log", "Stone", "Iron", "Fuel", "Tools", "Food", "Herbs",
        "Clothing", "Alcohol", "Coal", "Textile"};
    for (int i = 0; i < static_cast<int>(sizeof(kRetail) / sizeof(kRetail[0])); ++i) {
        if (name == kRetail[i]) {
            return i;
        }
    }
    if (name.size() == 7 && name.compare(0, 6, "Custom") == 0 && name[6] >= '0' && name[6] <= '9') {
        return kFirstRealOrdinal + (name[6] - '0');
    }
    const int category = CategoryFromName(name);
    return category >= 0 ? kFirstOrdinal + category : -1;
}

std::string CategoryName(int category) {
    if (category < 0 || category >= kCategories) {
        return std::string();
    }
    return "Custom" + std::to_string(category + kFirstName);
}

int CategoryOfSideMask(uint32_t mask) {
    for (int b = 0; b < kCategories; ++b)
        if ((mask >> b) & 1u) {
            return b;
        }
    return -1;
}

int CommonCategory(const int* categories, int n) {
    if (categories == nullptr || n <= 0 || categories[0] < 0) {
        return -1;
    }
    for (int i = 1; i < n; ++i) {
        if (categories[i] != categories[0]) {
            return -1;
        }
    }
    return categories[0];
}

int OrdinalOfRowName(const std::string& name) {
    const size_t colon = name.find_last_of(':');
    std::string row = colon == std::string::npos ? name : name.substr(colon + 1);
    // paths compare case-insensitively
    for (char& c : row) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    static const char kHead[] = "resourcelimitconfigcustom";
    const size_t n = sizeof(kHead) - 1;
    if (row.size() <= n || row.size() > n + 2 || row.compare(0, n, kHead) != 0) {
        return -1;
    }
    if (row[n] == '0') {
        return -1;
    }
    int value = 0;
    for (size_t i = n; i < row.size(); ++i) {
        if (row[i] < '0' || row[i] > '9') {
            return -1;
        }
        value = value * 10 + (row[i] - '0');
    }
    return value >= kFirstName && value < kFirstName + kCategories ? kFirstOrdinal + value - kFirstName : -1;
}

const Limits& Current() {
    return s_limits;
}

void Apply(const Limits& limits) {
    s_limits = limits;
    for (int32_t& l : s_limits.limit) {
        l = std::min(std::max(l, 0), kMaxLimit);
    }
}

int HistorySize() {
    return static_cast<int>(s_history[0].size());
}

int32_t HistoryAt(int category, int sample) {
    if (category < 0 || category >= kCategories || sample < 0
            || sample >= static_cast<int>(s_history[category].size())) {
        return 0;
    }
    return s_history[category][static_cast<size_t>(sample)];
}

void RecordHistory(int sample, const int32_t stock[kCategories]) {
    if (sample < 0 || sample >= kMaxHistory) {
        return;
    }
    for (int c = 0; c < kCategories; ++c) {
        // not recorded before: 0 (a larger one is cut back to this sample)
        s_history[c].resize(static_cast<size_t>(sample), 0);
        s_history[c].push_back(stock[c]);
    }
}

void SetHistory(const std::vector<std::vector<int32_t>>& series) {
    if (static_cast<int>(series.size()) != kCategories) {
        return;
    }
    size_t n = series[0].size();
    for (const auto& s : series) {
        if (s.size() != n) {
            return;
        }
    }
    if (n > static_cast<size_t>(kMaxHistory)) {
        return;
    }
    for (int c = 0; c < kCategories; ++c) {
        s_history[c] = series[static_cast<size_t>(c)];
    }
}

const std::vector<int32_t>& HistoryOf(int category) {
    return s_history[category];
}

void ResetHistory() {
    for (auto& v : s_history) {
        std::vector<int32_t>().swap(v);
    }
}

void Reset() {
    ResetHistory();
    s_limits = Limits();
    g_ready = false;   // the ledger belongs to the game that ended: BeginFrame decides again for the next
}

bool SetLimit(int category, int32_t value) {
    if (category < 0 || category >= kCategories) {
        return false;
    }
    value = std::min(std::max(value, static_cast<int32_t>(0)), kMaxLimit);
    if (s_limits.limit[category] == value) {
        return false;
    }
    s_limits.limit[category] = value;
    return true;
}

}  // namespace ExtraLimits
}  // namespace Ext
