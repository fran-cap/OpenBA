#pragma once
// ============================================================================
// src/engine/object/type_rows.h -- the resource rows by type, for
//   ExternalFactory::FindNext (NOT RETAIL, exact; docs/extensions/handins/CACHE_OBJECT.md)
// ============================================================================
//
// WHY. `FindNext(typeId, prev)` enumerates the resources of one type by walking the
// whole `_resources` tree in key order: a node, the External's vptr, a virtual
// Type() and a type-tree descent for every row, of which a few hundred are wanted.
// A storage panel, a town hall or a trading post runs one to three of those walks
// each time it opens.
//
// WHAT. The rows bucketed by exact type as they are inserted, and, per asked type, the
// list of its rows in key order, made on the first `FindNext(typeId, nullptr)` after
// the table changed. The next call then reads the next entry.
//
// WHY THE ANSWER IS THE SAME. Retail returns the first row after `prev`'s (or from the
// leftmost) in in-order sequence whose type is `typeId` or derives from it. A row's type
// is its object's class, fixed at construction (the in-place reloads rebuild the same
// class), and the type tree is final after Factory::Startup, so the matching rows are the
// buckets whose type matches. The tree never holds two fold-equal keys (fold_index.h), so
// sorting those rows with the tree's comparator is the in-order sequence filtered.
// When many rows match, the list is made by the in-order walk itself.
//
// WHEN IT DECLINES (false: the caller runs retail's walk):
//   * the table changed since the list was made and `prev` is not null: the enumeration
//     goes on as retail's, so a loop that loads resources never rebuilds per step;
//   * `prev`'s path is not, character for character, the key of a row in the list;
//   * the tree's count is not the count of rows seen here, a row has no object, no key, or
//     a type the type tree does not hold, or a second tree appeared.
//
// WRITERS. A row is linked only by rtresset::InsertCore and unlinked only by
// rtresset::Erase; ~ExternalFactory frees them all. Each calls in here beside the
// two hash indexes (external_set.cpp). `Erase` does not read the object: Clean has
// already deleted it.
//
// THREADS. The loader thread inserts while the main thread may enumerate. Everything here
// is under one leaf lock, so a list never sees a half-written bucket; the tree itself has
// the exclusion it always had.
// ============================================================================

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "object/External.h"
#include "system/annotated_mutex.h"

namespace RtObject {

class TypeRows {
public:
    using Node = ResourceSet::Node;

    // Is `actual` the type `wanted`, or derived from it? Unknown: the type tree does not
    // hold `actual`, where retail's walk faults.
    enum class Kin { No, Yes, Unknown };
    using KinFn = Kin (*)(uint32_t actual, uint32_t wanted);

    TypeRows() = default;
    TypeRows(const TypeRows&) = delete;
    TypeRows& operator=(const TypeRows&) = delete;

    // `node` was linked into `set`. The first insert binds the index to `set`.
    void Insert(const ResourceSet* set, Node* node);
    // `node` is about to be unlinked from `set`. Its object may already be gone.
    void Erase(const ResourceSet* set, Node* node);
    // Every node of `set` was freed. Unbinds the index.
    void Clear(const ResourceSet* set);

    // FindNext(typeId, prev). True: `*out` is retail's answer. False: walk.
    bool Next(const ResourceSet* set, uint32_t typeId, const ::Object::External* prev, KinFn kin,
              const ::Object::External** out);

private:
    struct Row {
        const Node*               node;
        const ::Object::External* external;
    };
    struct List {
        uint32_t         typeId = 0;
        uint32_t         cursor = 0;   // the row the last call returned
        std::vector<Row> rows;         // in key order
    };

    void  Settle() REQUIRES(_lock);
    List* FindList(uint32_t typeId) REQUIRES(_lock);
    List* Build(const ResourceSet* set, uint32_t typeId, KinFn kin) REQUIRES(_lock);

    Sys::Mutex                          _lock;
    const ResourceSet*                  _set GUARDED_BY(_lock) = nullptr;
    std::unordered_map<uint32_t, size_t> _bucketOf GUARDED_BY(_lock);   // type id -> index below
    std::vector<uint32_t>               _types GUARDED_BY(_lock);
    std::vector<std::vector<Node*>>     _buckets GUARDED_BY(_lock);     // rows by exact type
    std::vector<Node*>                  _erased GUARDED_BY(_lock);      // unlinked, still in a bucket
    size_t                              _count GUARDED_BY(_lock) = 0;   // rows in the buckets
    std::vector<List>                   _lists GUARDED_BY(_lock);       // valid for the current rows
    bool                                _broken GUARDED_BY(_lock) = false;
};

// The index of `ExternalFactory::_resources`.
TypeRows& ResourceTypeRows();

}  // namespace RtObject
