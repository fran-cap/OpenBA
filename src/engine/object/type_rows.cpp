// ============================================================================
// src/engine/object/type_rows.cpp -- the resource rows by type (NOT RETAIL, exact)
//   The argument is in type_rows.h.
// ============================================================================

#include "object/type_rows.h"

#include <algorithm>
#include <cstring>

namespace RtObject {

namespace {

// Sorting K rows costs about K log K compares of cached strings; walking N rows misses
// on every node and object. Above one row in kSortShare the walk is taken: measured at 376,420
// rows, sorting a third of them took twice as long as the walk.
constexpr size_t kSortShare = 8;

// `a` and `b` hold the same characters, null equal to nothing.
bool SameChars(const char* a, const char* b) {
    if (a == nullptr || b == nullptr)
        return false;
    return a == b || std::strcmp(a, b) == 0;
}

}  // namespace

void TypeRows::Insert(const ResourceSet* set, Node* node) {
    // Type() before the lock: nothing foreign runs under it.
    const ::Object::External* const external = node != nullptr ? node->element.external : nullptr;
    const uint32_t type = external != nullptr ? external->Type() : 0;

    Sys::MutexLock guard(_lock);
    _lists.clear();
    if (external == nullptr) {
        _broken = true;   // no node (its allocation failed) or no object: retail's walk faults there
        return;
    }
    if (_set == nullptr)
        _set = set;
    if (_set != set) {
        _broken = true;
        return;
    }
    Settle();   // the allocator may hand an erased node's address out again
    const auto at = _bucketOf.emplace(type, _buckets.size());
    if (at.second) {
        _types.push_back(type);
        _buckets.emplace_back();
    }
    _buckets[at.first->second].push_back(node);
    ++_count;
}

void TypeRows::Erase(const ResourceSet* set, Node* node) {
    Sys::MutexLock guard(_lock);
    if (set != _set)
        return;
    _lists.clear();
    _erased.push_back(node);
}

void TypeRows::Clear(const ResourceSet* set) {
    Sys::MutexLock guard(_lock);
    if (set != _set && _set != nullptr)
        return;
    _set = nullptr;
    _bucketOf.clear();
    _types.clear();
    _buckets.clear();
    _erased.clear();
    _count = 0;
    _lists.clear();
    _broken = false;
}

// Takes the erased rows out of the buckets. Clean erases in one burst, so one pass over the
// buckets serves all of them; the rows left keep their order.
void TypeRows::Settle() {
    if (_erased.empty())
        return;
    std::sort(_erased.begin(), _erased.end());
    size_t left = 0;
    for (std::vector<Node*>& bucket : _buckets) {
        const auto gone = [this](Node* n) REQUIRES(_lock) {
            return std::binary_search(_erased.begin(), _erased.end(), n);
        };
        bucket.erase(std::remove_if(bucket.begin(), bucket.end(), gone), bucket.end());
        left += bucket.size();
    }
    if (left + _erased.size() != _count)
        _broken = true;   // an erase of a row that was never inserted here
    _count = left;
    _erased.clear();
}

TypeRows::List* TypeRows::FindList(uint32_t typeId) {
    for (List& list : _lists) {
        if (list.typeId == typeId)
            return &list;
    }
    return nullptr;
}

TypeRows::List* TypeRows::Build(const ResourceSet* set, uint32_t typeId, KinFn kin) {
    Settle();
    if (_broken)
        return nullptr;

    std::vector<uint32_t> matching;   // the exact types that answer the query
    size_t wanted = 0;
    for (size_t i = 0; i < _buckets.size(); ++i) {
        if (_buckets[i].empty())
            continue;
        const Kin k = kin(_types[i], typeId);
        if (k == Kin::Unknown)
            return nullptr;
        if (k == Kin::Yes) {
            matching.push_back(_types[i]);
            wanted += _buckets[i].size();
        }
    }

    List list;
    list.typeId = typeId;
    list.rows.reserve(wanted);
    if (wanted * kSortShare <= _count) {
        for (const uint32_t type : matching) {
            for (const Node* node : _buckets[_bucketOf.find(type)->second]) {
                if (node->element.path._data == nullptr)
                    return nullptr;
                list.rows.push_back({node, node->element.external});
            }
        }
        std::sort(list.rows.begin(), list.rows.end(), [](const Row& a, const Row& b) {
            return ::Object::detail::FilenameLess(a.node->element.path._data, b.node->element.path._data);
        });
    } else {
        uint32_t lastType = 0;
        bool lastMatches = false;
        bool haveLast = false;
        const Node* node = set->_root != nullptr ? ::Object::detail::ResourceLeftmost(set->_root) : nullptr;
        while (node != nullptr) {
            const ::Object::External* const external = node->element.external;
            const uint32_t type = external->Type();
            if (!haveLast || type != lastType) {
                haveLast = true;
                lastType = type;
                lastMatches = std::find(matching.begin(), matching.end(), type) != matching.end();
            }
            if (lastMatches)
                list.rows.push_back({node, external});
            node = ::Object::detail::ResourceSuccessor(const_cast<Node*>(node));   // CAST-OK: read-only walk
        }
        if (list.rows.size() != wanted)
            return nullptr;
    }
    _lists.push_back(std::move(list));
    return &_lists.back();
}

bool TypeRows::Next(const ResourceSet* set, uint32_t typeId, const ::Object::External* prev, KinFn kin,
                    const ::Object::External** out) {
    Sys::MutexLock guard(_lock);
    if (_broken || set != _set || set->_count < 0)
        return false;
    if (_count - _erased.size() != static_cast<size_t>(set->_count))
        return false;

    List* list = FindList(typeId);
    size_t next = 0;
    if (prev == nullptr) {
        if (list == nullptr)
            list = Build(set, typeId, kin);
        if (list == nullptr)
            return false;
    } else {
        if (list == nullptr)
            return false;
        const std::vector<Row>& rows = list->rows;
        const char* const path = prev->_path._data;
        size_t at = list->cursor;
        if (at >= rows.size() || rows[at].external != prev) {
            // Another enumeration of this type moved the cursor: find the row by its key.
            if (path == nullptr)
                return false;
            const auto it = std::lower_bound(rows.begin(), rows.end(), path, [](const Row& r, const char* key) {
                return ::Object::detail::FilenameLess(r.node->element.path._data, key);
            });
            at = static_cast<size_t>(it - rows.begin());
        }
        // Retail finds `prev`'s row by its path, so the path decides, not the pointer.
        if (at >= rows.size() || !SameChars(rows[at].node->element.path._data, path))
            return false;
        next = at + 1;
    }
    list->cursor = static_cast<uint32_t>(next);
    *out = next < list->rows.size() ? list->rows[next].external : nullptr;
    return true;
}

// Never destroyed, for the reason expand_memo.cpp gives (a loader thread at exit).
TypeRows& ResourceTypeRows() {
    static TypeRows* const rows = new TypeRows();
    return *rows;
}

}  // namespace RtObject
