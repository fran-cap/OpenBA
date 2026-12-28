// ============================================================================
// tests/unit/key_order_cursor_test.cpp -- the reference table's search in key order
//   (src/engine/object/key_order_cursor.h) lands where retail's descent lands (CACHE_OBJECT.md, C28)
// ============================================================================
// A plain search tree of real ResourceSet nodes; the search is the read arm of
// SerializeReferenceTable (the cursor, then the hash index) against Object::detail::ResourceFind,
// the descent retail runs per row.
// ============================================================================
#include "unit.h"

#include "collection/fold_index.h"
#include "object/External.h"
#include "object/key_order_cursor.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <memory>
#include <random>
#include <string>
#include <vector>

namespace {

using Node = Object::ResourceSet::Node;
using RtObject::KeyOrderCursor;

const char* KeyOf(const void* node) {
    return static_cast<const Node*>(node)->element.path._data;
}

struct Tree {
    struct alignas(Node) Raw {
        unsigned char bytes[sizeof(Node)] = {};
    };
    Node* root = nullptr;
    std::vector<std::unique_ptr<Raw>> nodes;
    std::vector<std::unique_ptr<std::string>> keys;
    Collection::FoldIndex index{&KeyOf};

    bool Insert(const std::string& key) {
        Node* parent = nullptr;
        Node** link = &root;
        while (*link != nullptr) {
            parent = *link;
            if (Object::detail::FilenameLess(key.c_str(), KeyOf(parent)))
                link = &parent->left;
            else if (Object::detail::FilenameLess(KeyOf(parent), key.c_str()))
                link = &parent->right;
            else
                return false;
        }
        keys.push_back(std::make_unique<std::string>(key));
        nodes.push_back(std::make_unique<Raw>());
        Node* const node = reinterpret_cast<Node*>(nodes.back()->bytes);   // CAST-OK: raw storage
        node->element.path._data = keys.back()->data();   // never released: the string owns it
        node->parent = parent;
        *link = node;
        index.Insert(this, node);
        return true;
    }

    Node* Search(KeyOrderCursor& cursor, const char* key, int* byCursor) {
        Node* quick = cursor.Try(key);
        if (quick != nullptr) {
            ++*byCursor;
            return quick;
        }
        const void* found = nullptr;
        if (!index.Find(this, static_cast<int64_t>(nodes.size()), key, &found))
            return Object::detail::ResourceFind(root, key);
        quick = const_cast<Node*>(static_cast<const Node*>(found));   // CAST-OK: test
        if (quick != nullptr)
            cursor.LandedOn(quick);
        return quick;
    }
};

std::string RandomKey(std::mt19937& rng) {
    std::string s = rng() % 2 ? "Models/" : "models/A";
    const int n = 1 + static_cast<int>(rng() % 3);
    for (int i = 0; i < n; ++i)
        s += "aAbBzZ_[\xe4"[rng() % 9];
    return s;
}

std::string FlipCase(std::string s, std::mt19937& rng) {
    for (char& c : s) {
        if (rng() % 2 == 0 && std::isalpha(static_cast<unsigned char>(c)))
            c = static_cast<char>(c ^ 0x20);
    }
    return s;
}

}  // namespace

UNIT_TEST(key_order_cursor_lands_where_the_descent_lands) {
    std::mt19937 rng(28);
    int differ = 0;
    int byCursor = 0;
    int searches = 0;
    for (int round = 0; round < 1500; ++round) {
        Tree t;
        std::vector<std::string> table;   // the save's rows
        const int n = static_cast<int>(rng() % 80);
        for (int i = 0; i < n; ++i) {
            const std::string key = RandomKey(rng);
            if (rng() % 5 != 0)
                t.Insert(key);            // else: a row of the save that is not loaded
            if (rng() % 5 != 0)
                table.push_back(FlipCase(key, rng));   // else: a loaded row the save does not know
        }
        std::sort(table.begin(), table.end(), [](const std::string& a, const std::string& b) {
            return Object::detail::FilenameLess(a.c_str(), b.c_str());
        });
        if (rng() % 4 == 0)
            std::shuffle(table.begin(), table.end(), rng);   // order is a hint, never a condition
        KeyOrderCursor cursor(t.root);
        for (const std::string& key : table) {
            ++searches;
            if (t.Search(cursor, key.c_str(), &byCursor) != Object::detail::ResourceFind(t.root, key.c_str()))
                ++differ;
        }
        CHECK(cursor.Try(nullptr) == nullptr);
    }
    CHECK_EQ(differ, 0);
    CHECK(byCursor * 4 > searches);   // the cursor did answer
}
