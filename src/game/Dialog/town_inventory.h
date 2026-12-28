#pragma once
// ============================================================================
// src/game/Dialog/town_inventory.h -- TownHallUI::UpdateAll's lookups, once per building and per material
// ============================================================================
// While the town hall window is open, UpdateAll adds up every storage building, market, house and
// trading post each frame. Nothing here outlives one call, so there is no writer to follow:
//
//  * FindParts(): retail's three component finds (storage, residence, then trade when there is no
//    residence) as one pass over the component array, each the first of its type.
//  * NodeMemo: the inventory tree's node of a material. The tree does not change while the buildings
//    are added up (only the nodes' counts do), and each building stores a few of the same few dozen
//    materials.
//  * PrefetchParts(): a few buildings ahead. Hints only.
// docs/extensions/handins/CACHE_DIALOGS.md
// ============================================================================

#include <cstdint>

namespace TownInventory {

// The first index of each type, -1 for none. `trade` is known only when `residence` is -1 (retail
// asks for it only then).
struct Parts {
    int storage   = -1;
    int residence = -1;
    int trade     = -1;
};

// `typeAt(i)` is component i's type id.
template <class TypeAt>
inline Parts FindParts(int count, uint32_t storageType, uint32_t residenceType, uint32_t tradeType, TypeAt typeAt) {
    Parts parts;
    for (int i = 0; i < count; ++i) {
        const uint32_t type = typeAt(i);
        if (parts.storage < 0 && type == storageType) parts.storage = i;
        if (parts.residence < 0 && type == residenceType) parts.residence = i;
        if (parts.trade < 0 && type == tradeType) parts.trade = i;
        if (parts.storage >= 0 && parts.residence >= 0) break;
    }
    return parts;
}

// key -> find(key), kept for as long as the memo lives. `find` must answer the same throughout.
template <class Key, class Node>
class NodeMemo {
public:
    NodeMemo() {
        for (Entry& entry : _entries) entry = Entry{ this, nullptr };   // this: an address no key has
    }

    template <class Find>
    Node* Get(const Key* key, Find find) {
        Entry& entry = _entries[SlotOf(key)];
        if (entry.key != key) {
            entry.node = find(key);
            entry.key = key;
        }
        return entry.node;
    }

private:
    static constexpr int kBits = 8;
    struct Entry {
        const void* key;
        Node*       node;
    };
    static uint32_t SlotOf(const Key* key) {
        const uint32_t bits = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(key) >> 4);   // CAST-OK: hash
        return (bits * 0x9E3779B1u) >> (32 - kBits);
    }

    Entry _entries[1 << kBits];
};

constexpr int kEntityAhead     = 8;
constexpr int kListAhead       = 4;
constexpr int kComponentsAhead = 2;

// The entity's array header, then the array, then the first line of every component (its vptr, and
// the storage component's slot array), of the buildings ahead of i.
template <class Entity>
inline void PrefetchParts(Entity* const* entities, int i, int count) {
    if (i + kEntityAhead < count) __builtin_prefetch(&entities[i + kEntityAhead]->_components);
    if (i + kListAhead < count) __builtin_prefetch(entities[i + kListAhead]->_components._data);
    if (i + kComponentsAhead < count) {
        const auto& components = entities[i + kComponentsAhead]->_components;
        for (int k = 0; k < components._size; ++k) __builtin_prefetch(components._data[k].Get());
    }
}

}  // namespace TownInventory
