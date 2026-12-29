#pragma once
// ============================================================================
// src/engine/object/reference_slots.h -- `ExternalFactory::_references` by id
//   (NOT RETAIL, exact; docs/extensions/handins/CACHE_OBJECT.md)
// ============================================================================
// A save numbers its resources 1, 2, 3 .. without gaps, so the node GetPathForReferenceId
// descends to is an array entry. A node's id and path are written once, an insert of an id the
// tree holds returns that id's node, and rotations move links only, so the entry is the node
// the descent ends on until the tree is freed.
//
// Only ids that arrive in that order are kept: the first one out of it, and every id after a
// gap, is left to the tree, so a damaged save cannot size the array.
//
// WRITERS. SerializeReferenceTable frees the tree and inserts every row; ~ExternalFactory frees
// it. The tree's one inserter and both frees call in here.
// ============================================================================

#include <cstdint>
#include <vector>

#include "object/External.h"

namespace RtObject {

class ReferenceSlots {
public:
    using Node = ReferenceSet::Node;

    // Every node of the tree was freed.
    void Clear() { _byId.clear(); }

    // `node` is what the tree's insert of `id` returned.
    void Insert(uint32_t id, const Node* node) {
        if (node != nullptr && id == _byId.size() + 1)
            _byId.push_back(node);
    }

    // The node of `id`, or null: ask the tree.
    const Node* Find(uint32_t id) const {
        const uint32_t at = id - 1;   // id 0 wraps past every size
        return at < _byId.size() ? _byId[at] : nullptr;
    }

private:
    std::vector<const Node*> _byId;
};

// The slots of the one ExternalFactory (external_reftable.cpp). Written where `_references` is
// written and read where it is read: the save load's thread.
ReferenceSlots& ExternalReferenceSlots();

}  // namespace RtObject
