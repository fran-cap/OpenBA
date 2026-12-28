#pragma once
// ============================================================================
// src/engine/object/key_order_cursor.h -- finds resource rows that are asked for in about
//   key order (NOT RETAIL, exact; docs/extensions/handins/CACHE_OBJECT.md)
// ============================================================================
// A save's reference table holds one row per loaded resource in key order, and the load looks
// each row's path up in `_resources`: the row after the one found last is usually the one
// wanted. The tree holds no two fold-equal keys (collection/fold_index.h), so a node whose key
// is fold-equal to the search key is the node every descent for that key ends on.
//
// The tree must not lose a row while a cursor is in use. A row added meanwhile is at worst
// stepped over: `Try` then answers null and the caller searches.
// ============================================================================

#include "collection/fold_index.h"
#include "object/External.h"

namespace RtObject {

class KeyOrderCursor {
public:
    using Node = ResourceSet::Node;

    explicit KeyOrderCursor(Node* root)
        : _next(root != nullptr ? ::Object::detail::ResourceLeftmost(root) : nullptr) {}

    // The row for `key` when it is the next in key order, else null.
    Node* Try(const char* key) {
        Node* const node = _next;
        if (node == nullptr || key == nullptr)
            return nullptr;
        const char* const nodeKey = node->element.path._data;
        if (nodeKey == nullptr || !Collection::FoldIndex::FoldEqual(nodeKey, key))
            return nullptr;
        LandedOn(node);
        return node;
    }

    // Another search found this row: go on from it.
    void LandedOn(Node* node) { _next = ::Object::detail::ResourceSuccessor(node); }

private:
    Node* _next;
};

}  // namespace RtObject
