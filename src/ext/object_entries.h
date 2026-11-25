#pragma once
// ============================================================================
// src/ext/object_entries.h -- the entries a compiled object carries for ext.extra_flags_limits (NOT RETAIL)
// ============================================================================
// A mod compiled with bacc's `/extraflags` carries the Custom10..30 names its author wrote as dependency
// entries of its objects, in the form "@openba|<field path>|<text>", for example
// "@openba|_flags|-Fuel,-WoodFuel,Custom14": the text is a flag list ("Custom12" adds a side flag, "-Name"
// removes a real flag, a bare real name adds one) or a limit name. The retail game reads an object's
// dependency list and never uses it, so the entries cost retail players nothing.
//
// This is the text side (standard C++, unit-tested with the extension's parsers) and the one place a loaded
// object's entries are read (object_entries_game.cpp, exe only).
// ============================================================================
#include <string>
#include <utility>
#include <vector>

namespace Object {
    class External;
}

namespace Ext {
namespace ObjectEntries {

std::string Trim(const std::string& s);

// The form a resource path takes as a key: trimmed, '/' turned into '\\', lower case (the game compares
// paths without regard to case).
std::string NormalizePath(const std::string& path);

// "@openba|<field>|<text>" -> the field and the trimmed text. False for anything else (an ordinary dependency
// path, no second bar, an empty field or text).
bool SplitEntry(const std::string& entry, std::string& field, std::string& text);

// "_merchants[3]._sellFlags" -> list "_merchants", index 3, member "_sellFlags" (a member of one item of a
// list field). False for any other shape.
bool SplitListPath(const std::string& field, std::string& list, int& index, std::string& member);

// Every entry of a loaded object as (field, text). Exe only (object_entries_game.cpp).
void Of(const ::Object::External* e, std::vector<std::pair<std::string, std::string>>& out);

}  // namespace ObjectEntries
}  // namespace Ext
