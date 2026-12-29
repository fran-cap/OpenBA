// ============================================================================
// tests/unit/type_rows_test.cpp -- FindNext's list per type (src/engine/object/type_rows.h)
//   answers exactly as retail's in-order walk (CACHE_OBJECT.md, C27)
// ============================================================================
// The tree is a plain search tree of real ResourceSet nodes under the engine's own
// comparator: the walk and the list read only the links and the keys, so its shape (balanced
// or not) does not matter. `Retail` is a transcription of FindNext's body.
// ============================================================================
#include "unit.h"

#include "object/External.h"
#include "object/type_rows.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <random>
#include <string>
#include <vector>

namespace {

using RtObject::TypeRows;
using Node = Object::ResourceSet::Node;

// Types 0..9; a type's parent is its number halved, 1 is the root. 0 is not in the tree.
constexpr uint32_t kTypes = 10;

TypeRows::Kin Kin(uint32_t actual, uint32_t wanted) {
    if (actual == wanted)
        return TypeRows::Kin::Yes;
    if (actual == 0)
        return TypeRows::Kin::Unknown;
    for (uint32_t t = actual; t != 0; t /= 2) {
        if (t == wanted)
            return TypeRows::Kin::Yes;
    }
    return TypeRows::Kin::No;
}

class TypedExternal : public Object::External {
public:
    explicit TypedExternal(uint32_t type) : _fakeType(type) {}
    uint32_t          Type() const override { return _fakeType; }
    int32_t           GetFileVersion() const override { return 1; }
    bool              Serialize(IO::Stream&) override { return true; }
    Object::External* Reconstruct() override { return this; }
    void              Destruct() override {}

    uint32_t _fakeType;
};

struct Table {
    // The Set's header only: a `Set` object would run ~Set over these nodes.
    alignas(Object::ResourceSet) unsigned char header[sizeof(Object::ResourceSet)] = {};
    std::vector<Node*> nodes;
    TypeRows rows;

    Object::ResourceSet* Set() { return reinterpret_cast<Object::ResourceSet*>(header); }  // CAST-OK: raw storage

    ~Table() {
        for (Node* n : nodes) {
            delete static_cast<TypedExternal*>(n->element.external);
            Free(n);
        }
    }

    static void Free(Node* n) {
        n->element.path.~Filename();
        ::operator delete(static_cast<void*>(n));
    }

    bool Insert(const std::string& path, uint32_t type) {
        const System::Filename key(path.c_str());
        Node* parent = nullptr;
        Node** link = &Set()->_root;
        while (*link != nullptr) {
            parent = *link;
            if (Object::detail::FilenameLess(key._data, parent->element.path._data))
                link = &parent->left;
            else if (Object::detail::FilenameLess(parent->element.path._data, key._data))
                link = &parent->right;
            else
                return false;
        }
        // Object::Base::operator delete frees with the engine's allocator (std::free in this build) and
        // the class declares no operator new, so a plain `new` would pair operator new with free.
        TypedExternal* const external = ::new (std::malloc(sizeof(TypedExternal))) TypedExternal(type);
        external->_path = key;
        void* const raw = ::operator new(sizeof(Node));
        std::memset(raw, 0, sizeof(Node));
        Node* const node = static_cast<Node*>(raw);
        ::new (static_cast<void*>(&node->element)) Object::ResourceEntry(key, external, 1u, 0u);
        node->parent = parent;
        *link = node;
        Set()->_count += 1;
        nodes.push_back(node);
        rows.Insert(Set(), node);
        return true;
    }

    void Replace(Node* z, Node* by) {
        if (z->parent == nullptr)
            Set()->_root = by;
        else if (z->parent->left == z)
            z->parent->left = by;
        else
            z->parent->right = by;
        if (by != nullptr)
            by->parent = z->parent;
    }

    // As Clean does it: the object goes first, then the row.
    void EraseAt(size_t i) {
        Node* const z = nodes[i];
        nodes[i] = nodes.back();
        nodes.pop_back();
        delete static_cast<TypedExternal*>(z->element.external);
        rows.Erase(Set(), z);
        Set()->_count -= 1;
        if (z->left == nullptr) {
            Replace(z, z->right);
        } else if (z->right == nullptr) {
            Replace(z, z->left);
        } else {
            Node* s = z->left;
            while (s->right != nullptr)
                s = s->right;
            if (s != z->left) {
                Replace(s, s->left);
                s->left = z->left;
                s->left->parent = s;
            }
            Replace(z, s);
            s->right = z->right;
            s->right->parent = s;
        }
        Free(z);
    }

    // 0x1800be9d0.
    const Object::External* Retail(uint32_t typeId, const Object::External* prev) {
        Node* cursor = nullptr;
        if (prev == nullptr) {
            if (Set()->_root != nullptr)
                cursor = Object::detail::ResourceLeftmost(Set()->_root);
        } else {
            Node* const found = Object::detail::ResourceFind(Set()->_root, prev->_path._data);
            if (found != nullptr)
                cursor = Object::detail::ResourceSuccessor(found);
        }
        while (cursor != nullptr) {
            if (Kin(cursor->element.external->Type(), typeId) == TypeRows::Kin::Yes)
                return cursor->element.external;
            cursor = Object::detail::ResourceSuccessor(cursor);
        }
        return nullptr;
    }

    // The exe's FindNext: the list, or the walk. Counts what the list answered.
    const Object::External* Find(uint32_t typeId, const Object::External* prev, int* listed) {
        const Object::External* out = nullptr;
        if (rows.Next(Set(), typeId, prev, &Kin, &out)) {
            ++*listed;
            return out;
        }
        return Retail(typeId, prev);
    }
};

std::string RandomPath(std::mt19937& rng) {
    static const char* const kDirs[] = {"Models/", "models/sub/", "Dialog/", "UI\\", ""};
    std::string s = kDirs[rng() % 5];
    const int n = 1 + static_cast<int>(rng() % 3);
    for (int i = 0; i < n; ++i)
        s += "aAbBzZ_[0"[rng() % 9];
    return s + ".rsc:resource";
}

}  // namespace

UNIT_TEST(type_rows_enumerate_as_retails_walk) {
    std::mt19937 rng(27);
    int listed = 0;
    int differ = 0;
    for (int round = 0; round < 400; ++round) {
        Table t;
        const int steps = 1 + static_cast<int>(rng() % 120);
        // Some tables hold few rows of the asked types (the sort), some many (the walk).
        const bool sparse = rng() % 2 == 0;
        for (int step = 0; step < steps; ++step) {
            for (unsigned k = rng() % 8; k > 0; --k)
                t.Insert(RandomPath(rng), sparse && rng() % 8 != 0 ? 1 : 1 + rng() % (kTypes - 1));
            if (rng() % 4 == 0) {
                for (unsigned k = rng() % 12; k > 0 && !t.nodes.empty(); --k)
                    t.EraseAt(rng() % t.nodes.size());
            }
            const uint32_t type = 1 + rng() % kTypes;   // one id no row has
            const Object::External* prev = nullptr;
            do {
                const Object::External* const want = t.Retail(type, prev);
                if (t.Find(type, prev, &listed) != want)
                    ++differ;
                prev = want;
                // A caller that loads a resource, or enumerates again, inside its loop.
                if (rng() % 16 == 0)
                    t.Insert(RandomPath(rng), 1 + rng() % (kTypes - 1));
                if (rng() % 16 == 0 && t.Find(type, nullptr, &listed) != t.Retail(type, nullptr))
                    ++differ;
            } while (prev != nullptr);
            // `prev` of any type, not only one the list holds.
            if (!t.nodes.empty()) {
                const Object::External* const any = t.nodes[rng() % t.nodes.size()]->element.external;
                if (t.Find(type, any, &listed) != t.Retail(type, any))
                    ++differ;
            }
        }
    }
    CHECK_EQ(differ, 0);
    CHECK(listed > 20000);   // the list did answer
}

UNIT_TEST(type_rows_two_enumerations_of_one_type_interleave) {
    Table t;
    for (int i = 0; i < 60; ++i)
        t.Insert("Dir/f" + std::to_string(i) + ".rsc:resource", 1 + i % 9);
    int listed = 0;
    int calls = 0;
    const Object::External* a = t.Find(2, nullptr, &listed);
    const Object::External* b = t.Find(2, nullptr, &listed);
    calls += 2;
    while (a != nullptr) {
        const Object::External* const nextA = t.Retail(2, a);
        CHECK(t.Find(2, a, &listed) == nextA);
        ++calls;
        if (b != nullptr) {
            b = t.Find(2, b, &listed);
            ++calls;
        }
        if (b != nullptr) {
            const Object::External* const nextB = t.Retail(2, b);
            CHECK(t.Find(2, b, &listed) == nextB);
            b = nextB;
            ++calls;
        }
        a = nextA;
    }
    CHECK_EQ(listed, calls);
}

UNIT_TEST(type_rows_decline_when_they_cannot_answer) {
    int listed = 0;
    {
        // The object's path is no longer its row's key: retail finds by path.
        Table t;
        t.Insert("a.rsc:resource", 2);
        t.Insert("b.rsc:resource", 2);
        t.Insert("c.rsc:resource", 2);
        const Object::External* const first = t.Find(2, nullptr, &listed);
        const_cast<Object::External*>(first)->_path = System::Filename("b.rsc:resource");   // CAST-OK: test
        const Object::External* out = nullptr;
        CHECK(!t.rows.Next(t.Set(), 2, first, &Kin, &out));
        CHECK(t.Find(2, first, &listed) == t.Retail(2, first));
    }
    {
        // A row went in round the hook.
        Table t;
        t.Insert("a.rsc:resource", 2);
        t.Set()->_count += 1;
        const Object::External* out = nullptr;
        CHECK(!t.rows.Next(t.Set(), 2, nullptr, &Kin, &out));
        t.Set()->_count -= 1;
        CHECK(t.rows.Next(t.Set(), 2, nullptr, &Kin, &out));
    }
    {
        // A type the type tree does not hold: retail faults on that row, so the walk must run.
        Table t;
        t.Insert("a.rsc:resource", 2);
        t.Insert("b.rsc:resource", 0);
        const Object::External* out = nullptr;
        CHECK(!t.rows.Next(t.Set(), 2, nullptr, &Kin, &out));
    }
    {
        // A second tree, then a wholesale clear.
        Table t;
        Table other;
        t.Insert("a.rsc:resource", 2);
        other.Insert("a.rsc:resource", 2);
        const Object::External* out = nullptr;
        CHECK(!t.rows.Next(other.Set(), 2, nullptr, &Kin, &out));
        t.rows.Insert(other.Set(), other.nodes[0]);
        CHECK(!t.rows.Next(t.Set(), 2, nullptr, &Kin, &out));
        t.rows.Clear(t.Set());
        t.rows.Insert(t.Set(), t.nodes[0]);
        CHECK(t.rows.Next(t.Set(), 2, nullptr, &Kin, &out));
        CHECK(out == t.nodes[0]->element.external);
    }
}
