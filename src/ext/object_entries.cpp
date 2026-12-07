// src/ext/object_entries.cpp -- the text side of the entries a compiled object carries (object_entries.h)
//
// NOT RETAIL. Standard C++ (the unit tests link it with the parsers).

#include "ext/object_entries.h"

#include <cctype>

namespace Ext {
namespace ObjectEntries {

std::string Trim(const std::string& s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) {
        ++a;
    }
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) {
        --b;
    }
    return s.substr(a, b - a);
}

std::string NormalizePath(const std::string& path) {
    std::string out = Trim(path);
    for (char& c : out) {
        if (c == '/') {
            c = '\\';
        } else {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return out;
}

bool SplitEntry(const std::string& entry, std::string& field, std::string& text) {
    static const char kPrefix[] = "@openba|";
    const size_t n = sizeof(kPrefix) - 1;
    if (entry.compare(0, n, kPrefix) != 0) {
        return false;
    }
    const size_t bar = entry.find('|', n);
    if (bar == std::string::npos) {
        return false;
    }
    field = entry.substr(n, bar - n);
    text = Trim(entry.substr(bar + 1));
    return !field.empty() && !text.empty();
}

bool SplitListPath(const std::string& field, std::string& list, int& index, std::string& member) {
    const size_t open = field.find('[');
    if (open == std::string::npos || open == 0) {
        return false;
    }
    const size_t close = field.find(']', open);
    if (close == std::string::npos || close == open + 1 || close + 2 >= field.size()
            || field[close + 1] != '.') {
        return false;
    }
    int value = 0;
    for (size_t i = open + 1; i < close; ++i) {
        if (field[i] < '0' || field[i] > '9' || value > 100000) {
            return false;
        }
        value = value * 10 + (field[i] - '0');
    }
    member = field.substr(close + 2);
    if (member.find_first_of(".[]") != std::string::npos) {
        return false;   // one level only
    }
    list = field.substr(0, open);
    index = value;
    return true;
}

}  // namespace ObjectEntries
}  // namespace Ext
