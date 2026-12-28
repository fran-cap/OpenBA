// ============================================================================
// tests/unit/reference_slots_test.cpp -- the array of `_references` by id
//   (src/engine/object/reference_slots.h) names the node retail's descent ends on (CACHE_OBJECT.md, C29)
// ============================================================================
// A plain search tree of real ReferenceSet nodes under the tree's signed order, filled as the
// save load fills it (an id the tree holds inserts nothing and returns its node), from tables
// in order, damaged ones and empty ones. The lookup is GetPathForReferenceId's: the array, then
// Object::detail::ReferenceFind.
// ============================================================================
#include "unit.h"

#include "object/External.h"
#include "object/reference_slots.h"

#include <cstdint>
#include <memory>
#include <random>
#include <vector>

namespace {

using Node = Object::ReferenceSet::Node;

struct Tree {
    struct alignas(Node) Raw {
        unsigned char bytes[sizeof(Node)] = {};
    };
    Node* root = nullptr;
    std::vector<std::unique_ptr<Raw>> nodes;

    const Node* Insert(uint32_t id) {
        const int32_t key = static_cast<int32_t>(id);
        Node* parent = nullptr;
        Node** link = &root;
        while (*link != nullptr) {
            parent = *link;
            const int32_t at = static_cast<int32_t>(parent->element.id);
            if (key == at)
                return parent;
            link = key < at ? &parent->left : &parent->right;
        }
        nodes.push_back(std::make_unique<Raw>());
        Node* const node = reinterpret_cast<Node*>(nodes.back()->bytes);   // CAST-OK: raw storage
        node->element.id = id;
        node->parent = parent;
        *link = node;
        return node;
    }
};

const Node* Lookup(const RtObject::ReferenceSlots& slots, const Tree& t, uint32_t id) {
    const Node* const slot = slots.Find(id);
    return slot != nullptr ? slot : Object::detail::ReferenceFind(t.root, id);
}

}  // namespace

UNIT_TEST(reference_slots_name_the_descents_node) {
    std::mt19937 rng(29);
    RtObject::ReferenceSlots slots;   // one array for every table, as in the exe
    int differ = 0;
    int bySlot = 0;
    for (int round = 0; round < 2000; ++round) {
        Tree t;
        slots.Clear();
        const int rows = static_cast<int>(rng() % 60);
        const bool damaged = rng() % 2 == 0;
        std::vector<uint32_t> probes = {0u, 1u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu};
        for (int i = 1; i <= rows; ++i) {
            uint32_t id = static_cast<uint32_t>(i);
            if (damaged && rng() % 8 == 0)
                id = rng() % 3 == 0 ? static_cast<uint32_t>(rng()) : rng() % 70;   // a gap, a repeat, 0
            slots.Insert(id, t.Insert(id));
            probes.push_back(id);
        }
        for (uint32_t id = 0; id < 72; ++id)
            probes.push_back(id);
        for (const uint32_t id : probes) {
            bySlot += slots.Find(id) != nullptr;
            if (Lookup(slots, t, id) != Object::detail::ReferenceFind(t.root, id))
                ++differ;
        }
        if (!damaged) {
            for (int i = 1; i <= rows; ++i)
                CHECK(slots.Find(static_cast<uint32_t>(i)) != nullptr);   // a sound table never descends
        }
    }
    CHECK_EQ(differ, 0);
    CHECK(bySlot > 50000);
    slots.Clear();
    CHECK(slots.Find(1) == nullptr);
    slots.Insert(1, nullptr);   // a failed node allocation
    CHECK(slots.Find(1) == nullptr);
}
