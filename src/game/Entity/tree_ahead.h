// src/game/Entity/tree_ahead.h -- an in-order tree walk with a scout a few nodes ahead (NOT RETAIL: faithful perf)
//
// docs/extensions/handins/CACHE_SCHED.md section 4. Standard C++ with no game types, so the unit tests build it
// (tests/unit/tree_ahead_test.cpp). Its user is EntityList::PostUpdate.
//
// Retail's walk finds a node's successor after it has visited the node, one dependent load at a time, with the
// entity's own chain of loads between. Here a scout takes the same successor steps, each once, a few nodes early, and
// hands each coming element to `ahead`, which may prefetch and nothing else. The visits and their order are the
// plain walk's as long as no visit changes the tree.
#pragma once

#include <cstdint>

namespace TreeAhead {

constexpr int kStages = 4;

// `first` is the leftmost node (null: nothing), next(node) its in-order successor. ahead(element, stage) runs
// for stage 0 four visits before the element's, for stage 3 one visit before; the first few
// elements of the walk start at stage 0 whatever their distance.
template <class Node, class Next, class Visit, class Ahead>
[[gnu::always_inline]] inline void InOrder(Node* first, Next next, Visit visit, Ahead ahead) {
    using Element = decltype(first->element);
    constexpr uint32_t kRing = 8;
    static_assert(kStages < static_cast<int>(kRing), "the ring holds the visit and the elements ahead of it");
    Element ring[kRing];
    uint32_t head = 0;   // the next visit
    uint32_t tail = 0;   // the scout's next place
    Node* scout = first;
    while (scout != nullptr && tail < kStages) {
        ring[tail] = scout->element;
        ahead(ring[tail], 0);
        ++tail;
        scout = next(scout);
    }
    while (scout != nullptr || head != tail) {
        if (scout != nullptr) {
            ring[tail % kRing] = scout->element;
            ++tail;
            scout = next(scout);
        }
        for (uint32_t stage = 0; stage < kStages; ++stage) {
            const uint32_t at = head + kStages - stage;
            if (static_cast<int32_t>(tail - at) > 0) {
                ahead(ring[at % kRing], static_cast<int>(stage));
            }
        }
        visit(ring[head % kRing]);
        ++head;
    }
}

}  // namespace TreeAhead
