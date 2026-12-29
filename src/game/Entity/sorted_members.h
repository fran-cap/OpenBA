// src/game/Entity/sorted_members.h -- a pointer set's in-order sequence kept as a flat array (NOT RETAIL: faithful perf)
//
// docs/extensions/handins/CACHE_SCHED.md section 4. Standard C++ with no game types, so the unit tests build it
// (tests/unit/sorted_members_test.cpp). Its user is EntityList's post-update tree (entitylist.cpp), a
// Set<ComponentEntity*> ordered by the pointer, compared unsigned.
//
// The tree gains and loses up to hundreds of members a frame, all in one pass over a staging array, and is walked
// once. So the array is not rebuilt from the tree, which costs the walk it is there to save: the pass's changes are
// sorted and merged in, one sequential run over the array.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace SortedMembers {

// One step of the pass: `item` is a member afterwards, or is not. As with a set's insert and erase, a step that
// changes nothing is fine, and the last step for an item is the one that counts.
template <class T>
struct Change {
    T*       item;
    uint32_t order;    // its place in the pass
    bool     member;
};

// `members` ascending without repeats, before and after. `changes` is sorted in place, `scratch` is reused memory.
template <class T>
void Apply(std::vector<T*>& members, std::vector<Change<T>>& changes, std::vector<T*>& scratch) {
    if (changes.empty()) {
        return;
    }
    const std::less<T*> before;   // a total order over any pointers, by address
    std::sort(changes.begin(), changes.end(), [before](const Change<T>& a, const Change<T>& b) {
        return a.item == b.item ? a.order < b.order : before(a.item, b.item);
    });
    scratch.clear();
    scratch.reserve(members.size() + changes.size());
    size_t m = 0;
    for (size_t c = 0; c < changes.size(); ++c) {
        T* const item = changes[c].item;
        if (c + 1 < changes.size() && changes[c + 1].item == item) {
            continue;   // a later step for the same item decides
        }
        while (m < members.size() && before(members[m], item)) {
            scratch.push_back(members[m]);
            ++m;
        }
        if (m < members.size() && members[m] == item) {
            ++m;
        }
        if (changes[c].member) {
            scratch.push_back(item);
        }
    }
    scratch.insert(scratch.end(), members.begin() + static_cast<std::ptrdiff_t>(m), members.end());
    members.swap(scratch);
}

// One erase outside a pass.
template <class T>
void Remove(std::vector<T*>& members, T* item) {
    const auto at = std::lower_bound(members.begin(), members.end(), item, std::less<T*>());
    if (at != members.end() && *at == item) {
        members.erase(at);
    }
}

}  // namespace SortedMembers
