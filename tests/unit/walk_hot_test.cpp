// ============================================================================
// tests/unit/walk_hot_test.cpp -- WALKHOT: a walker's tick from its record is the tick from
// its stack and its MoveTo
// ============================================================================
// src/game/Action/walk_hot.h is templated on the game types; these tests drive it with plain
// structs of the same shape (actionStack.{current,actions}, _status, _next, character, the
// MoveTo fields). Two copies of one scripted world run side by side: one always runs the full
// executor (pop, precheck, the walking branch over the live MoveTo), the other takes the
// record when it is live, exactly as WalkHot::RunStack does. Between ticks the script does what
// the game's writers do: a push over a walker, a pop, a Clear, a collapse abort that bypasses
// Clear, a chain link, a follow flag, a new path, an index handed to another character at the
// same address. Each writer drops, as the real ones do. Every live record is checked against
// the live objects before it is used (the COMPPROF=4 shadow's Diff). The last test omits each
// writer's Drop in turn and requires the lookup or the shadow to notice.
// ============================================================================
#include "unit.h"
#include "Action/walk_hot.h"
#include "ext/walk_batch/walk_batch_rules.h"   // WorldToCell: the cells RunStack's hit uses

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace {

struct MChar;

struct MNode {
    bool isMoveTo = false;
    bool _status = false;
    struct {
        MNode* p = nullptr;
        MNode* Get() const { return p; }
    } _next;
};

struct MDesc {
    float fast = 1.5f;
    float slow = 0.5f;
};

struct MMove : MNode {
    struct {
        MChar* p = nullptr;
        MChar* Get() const { return p; }
    } character;
    const MDesc* description = nullptr;
    struct {
        float x = 0.0f, y = 0.0f;
    } destination;
    int32_t pathIndex = -1;
    int32_t pathCount = 0;
    int32_t path[0x100] = {};
    bool isFollowing = false;
    float speedMultiplier = 1.0f;
};

struct MSlot {
    MNode* p = nullptr;
    MNode* Get() const { return p; }
};

struct MChar {
    int32_t characterIndex = -1;
    float moveSpeedScale = 0.0f;
    int32_t heading = 0;   // stands for UpdateFacing: the cell last turned to
    float x = 0.0f, y = 0.0f;
    struct {
        std::array<MSlot, 8> actions;
        int32_t current = -1;
    } actionStack;
};

constexpr int kMap = 64;
using Table = WalkHot::TableOf<MChar, MMove, MDesc>;

MMove* Lone(const MChar* c) {
    return WalkHot::LoneMove<MMove>(c, [](const MNode* n) { return n->isMoveTo; });
}
int CellOf(float x, float y) { return Ext::WalkBatch::WorldToCell(kMap, x, y); }
float Centre(int axisCell) { return static_cast<float>(axisCell) + 0.5f - static_cast<float>(kMap / 2); }

struct Lcg {
    uint64_t s;
    uint32_t Next() {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<uint32_t>(s >> 33);
    }
    int Below(int n) { return static_cast<int>(Next() % static_cast<uint32_t>(n)); }
};

// One copy of the world. `hot` takes the records; the other always runs the executor.
struct World {
    bool hot;
    Table table;
    MDesc desc;
    std::vector<MChar> chars;
    std::vector<std::unique_ptr<MNode>> others;
    std::vector<std::unique_ptr<MMove>> moves;
    long long hits = 0;
    long long wrong = 0;

    World(bool takeRecords, int count) : hot(takeRecords), chars(static_cast<size_t>(count)) {
        for (int i = 0; i < count; ++i) {
            chars[static_cast<size_t>(i)].characterIndex = i;
            chars[static_cast<size_t>(i)].x = Centre(i % kMap);
            chars[static_cast<size_t>(i)].y = Centre((i * 7) % kMap);
        }
    }

    void Drop(const MChar& c) { table.Drop(c.characterIndex); }

    // ActionStackPush: walk-clear the old top, store at ++current.
    void Push(MChar& c, MNode* node) {
        Drop(c);
        if (c.actionStack.current >= 0) {
            for (MNode* n = c.actionStack.actions[static_cast<size_t>(c.actionStack.current)].p; n; n = n->_next.p)
                n->_status = false;
        }
        ++c.actionStack.current;
        c.actionStack.actions[static_cast<size_t>(c.actionStack.current)].p = node;
    }
    // ActionStack::Clear, and the collapse abort, which does the same without calling it.
    void Clear(MChar& c) {
        Drop(c);
        for (MSlot& s : c.actionStack.actions) s.p = nullptr;
        c.actionStack.current = -1;
    }
    MNode* NewOther() {
        others.push_back(std::make_unique<MNode>());
        return others.back().get();
    }
    // A MoveTo whose path walks x, then y, from where the character stands.
    MMove* NewMove(MChar& c, int toX, int toY) {
        moves.push_back(std::make_unique<MMove>());
        MMove* m = moves.back().get();
        m->isMoveTo = true;
        m->character.p = &c;
        m->description = &desc;
        m->destination.x = Centre(toX);
        m->destination.y = Centre(toY);
        const int from = CellOf(c.x, c.y);
        int x = from % kMap, y = from / kMap;
        m->path[m->pathCount++] = from;
        while (x != toX) {
            x += x < toX ? 1 : -1;
            m->path[m->pathCount++] = y * kMap + x;
        }
        while (y != toY) {
            y += y < toY ? 1 : -1;
            m->path[m->pathCount++] = y * kMap + x;
        }
        m->pathIndex = m->pathCount > 1 ? 1 : 0;
        m->speedMultiplier = 1.0f + static_cast<float>(toX) * 0.01f;
        return m;
    }

    // MoveTo::Execute case 2 over the live MoveTo: 0 arrived, 1 moving.
    static int Execute(MMove* m) {
        MChar& c = *m->character.p;
        const int cur = CellOf(c.x, c.y);
        if (m->pathIndex < 0 || cur == CellOf(m->destination.x, m->destination.y)) return 0;
        if (m->pathCount < 2) return 1;
        if (m->pathIndex >= m->pathCount) {
            m->pathIndex = -1;
            return 1;
        }
        c.moveSpeedScale = (m->isFollowing ? m->description->slow : m->description->fast) * m->speedMultiplier;
        if (cur != m->path[m->pathIndex]) return 1;
        m->pathIndex = m->pathIndex + 1;
        c.heading = m->path[m->pathIndex];
        return 1;
    }
    static bool Hit(Table& table, MChar& c, Table::Record* r) {
        const int cur = CellOf(c.x, c.y);
        if (cur == CellOf(r->destX, r->destY)) return false;
        c.moveSpeedScale = (r->isFollowing ? r->description->slow : r->description->fast) * r->speedMultiplier;
        if (cur == r->waypoint) {
            MMove* m = r->node;
            m->pathIndex = m->pathIndex + 1;
            table.Advance(r);
            c.heading = m->path[m->pathIndex];
        }
        return true;
    }

    void RunStack(MChar& c) {
        if (hot) {
            if (table.Live(c.characterIndex) && table.Diff(&c, Lone(&c)) != 0) ++wrong;
            Table::Record* r = table.Find(&c);
            if (r != nullptr && Hit(table, c, r)) {
                ++hits;
                return;
            }
        }
        Drop(c);   // ActionStack::Execute
        MNode* top = c.actionStack.actions[static_cast<size_t>(c.actionStack.current)].p;
        if (top == nullptr) {
            --c.actionStack.current;
            return;
        }
        bool arrived = false;
        for (MNode* n = top; n; n = n->_next.p) {
            n->_status = true;
            if (n->isMoveTo) arrived = Execute(static_cast<MMove*>(n)) == 0;
        }
        if (arrived) {
            for (MNode* n = top; n; n = n->_next.p) n->_status = false;
            c.actionStack.actions[static_cast<size_t>(c.actionStack.current)].p = nullptr;
            --c.actionStack.current;
        }
        MMove* lone = Lone(&c);
        if (hot && lone != nullptr) table.Build(&c, lone);
    }

    void Tick() {
        for (MChar& c : chars) {
            if (c.actionStack.current >= 0) RunStack(c);
            const int from = CellOf(c.x, c.y);
            if (c.actionStack.current < 0 || c.heading == from) continue;
            const float step = 0.08f * c.moveSpeedScale;
            const float dx = Centre(c.heading % kMap) - c.x;
            const float dy = Centre(c.heading / kMap) - c.y;
            c.x += dx > step ? step : (dx < -step ? -step : dx);
            c.y += dy > step ? step : (dy < -step ? -step : dy);
        }
    }

    // One scripted write on one character, the same in both worlds.
    void Script(int what, int who, int a, int b) {
        MChar& c = chars[static_cast<size_t>(who)];
        MMove* lone = Lone(&c);
        switch (what) {
        case 0:   // new work: Clear, a stand-in action, then the walk on top
            Clear(c);
            Push(c, NewOther());
            Push(c, NewMove(c, a, b));
            c.heading = CellOf(c.x, c.y);
            break;
        case 1:
            Clear(c);
            break;
        case 2:   // a push over a walker; the walk is entered again when it is popped
            if (c.actionStack.current >= 0 && c.actionStack.current < 6) Push(c, NewMove(c, a, b));
            break;
        case 3:   // MoveTo::Enter
            if (lone != nullptr) {
                Drop(c);
                lone->isFollowing = (a & 1) != 0;
            }
            break;
        case 4:   // the hunt's chain link
            if (lone != nullptr) {
                lone->_next.p = NewOther();
                Drop(c);
            }
            break;
        case 5:   // PathSetup, then the new path
            if (lone != nullptr) {
                Drop(c);
                MMove* fresh = NewMove(c, a, b);
                lone->pathIndex = fresh->pathIndex;
                lone->pathCount = fresh->pathCount;
                lone->destination = fresh->destination;
                for (int i = 0; i < 0x100; ++i) lone->path[i] = fresh->path[i];
            }
            break;
        case 6: {   // Release + Register: two characters swap their indices
            MChar& o = chars[static_cast<size_t>((who + 1) % static_cast<int>(chars.size()))];
            Drop(c);
            Drop(o);
            const int32_t t = c.characterIndex;
            c.characterIndex = o.characterIndex;
            o.characterIndex = t;
            break;
        }
        default:   // a teleport: no mirrored field changes
            c.x = Centre(a);
            c.y = Centre(b);
            break;
        }
    }
};

// One walker with a live record, for the single-rule tests.
struct OneWalker {
    World w{ true, 2 };
    MChar& c = w.chars[0];
    MMove* move = nullptr;
    OneWalker() {
        w.Script(0, 0, 20, 30);
        w.Tick();
        move = Lone(&c);
        CHECK(move != nullptr);
        CHECK(w.table.Find(&c) != nullptr);
        CHECK_EQ(w.table.Diff(&c, move), 0LL);
    }
    // What RunStack would do with a stale record: the lookup refuses it, or the shadow reports it.
    bool Noticed() { return w.table.Find(&c) == nullptr || w.table.Diff(&c, Lone(&c)) != 0; }
};

}  // namespace

UNIT_TEST(walk_hot_two_worlds) {
    const int kChars = 150;
    World ref(false, kChars), hot(true, kChars);
    Lcg rng{ 77 };
    for (int i = 0; i < kChars; ++i) {
        const int a = rng.Below(kMap), b = rng.Below(kMap);
        ref.Script(0, i, a, b);
        hot.Script(0, i, a, b);
    }
    for (int tick = 0; tick < 6000; ++tick) {
        ref.Tick();
        hot.Tick();
        for (int i = 0; i < kChars; ++i) {
            const MChar& r = ref.chars[static_cast<size_t>(i)];
            const MChar& h = hot.chars[static_cast<size_t>(i)];
            const MMove* rm = Lone(&r);
            const MMove* hm = Lone(&h);
            const bool same = r.x == h.x && r.y == h.y && r.moveSpeedScale == h.moveSpeedScale &&
                              r.heading == h.heading && r.actionStack.current == h.actionStack.current &&
                              (rm == nullptr) == (hm == nullptr) &&
                              (rm == nullptr || rm->pathIndex == hm->pathIndex);
            CHECK(same);
            if (!same) return;
        }
        for (int n = 0; n < 2; ++n) {
            const int what = rng.Below(9), who = rng.Below(kChars), a = rng.Below(kMap), b = rng.Below(kMap);
            ref.Script(what == 8 ? 0 : what, who, a, b);
            hot.Script(what == 8 ? 0 : what, who, a, b);
        }
    }
    CHECK_EQ(hot.wrong, 0LL);
    CHECK_EQ(ref.hits, 0LL);
    CHECK(hot.hits > 50000);
}

UNIT_TEST(walk_hot_build_only_for_a_walk) {
    OneWalker o;
    Table t;
    CHECK(!t.Live(-1));
    CHECK(!t.Live(0));
    t.Drop(-1);
    t.Drop(5000);
    const int32_t at = o.move->pathIndex, count = o.move->pathCount;
    o.move->pathIndex = -1;
    t.Build(&o.c, o.move);
    o.move->pathIndex = count;
    t.Build(&o.c, o.move);
    o.move->pathIndex = 0;
    o.move->pathCount = 1;
    t.Build(&o.c, o.move);
    CHECK(!t.Live(0));
    o.move->pathIndex = at;
    o.move->pathCount = count;
    o.c.characterIndex = -1;
    t.Build(&o.c, o.move);
    CHECK(!t.Live(0));
    o.c.characterIndex = 1000;   // growth
    t.Build(&o.c, o.move);
    CHECK(t.Live(1000));
    CHECK(!t.Live(999));
    CHECK(t.Find(&o.c) != nullptr);
    CHECK_EQ(reinterpret_cast<uintptr_t>(t.At(1000)) % 64, uintptr_t{0});
    t.DropAll();
    CHECK(t.Find(&o.c) == nullptr);
}

UNIT_TEST(walk_hot_advance) {
    OneWalker o;
    Table::Record* r = o.w.table.Find(&o.c);
    o.move->pathIndex += 1;
    o.w.table.Advance(r);
    CHECK_EQ(r->waypoint, o.move->path[o.move->pathIndex]);
    CHECK_EQ(o.w.table.Diff(&o.c, o.move), 0LL);
    o.move->pathIndex = o.move->pathCount;   // past the last waypoint: the full path's stop
    o.w.table.Advance(r);
    CHECK(o.w.table.Find(&o.c) == nullptr);
}

// Each writer without its Drop.
UNIT_TEST(walk_hot_omitted_hook_is_noticed) {
    { OneWalker o; CHECK(!o.Noticed()); }
    { OneWalker o; o.c.actionStack.current = -1; CHECK(o.Noticed()); }                        // an abort
    { OneWalker o; ++o.c.actionStack.current; CHECK(o.Noticed()); }                           // a push
    {   // Clear then as many pushes: the same `current`, another node
        OneWalker o;
        MMove* other = o.w.NewMove(o.c, 20, 30);
        other->_status = true;
        o.c.actionStack.actions[static_cast<size_t>(o.c.actionStack.current)].p = other;
        CHECK_EQ(o.w.table.Diff(&o.c, Lone(&o.c)) & 8, 8LL);
    }
    { OneWalker o; o.c.actionStack.actions[static_cast<size_t>(o.c.actionStack.current)].p = nullptr; CHECK(o.Noticed()); }
    { OneWalker o; o.move->_status = false; CHECK(o.Noticed()); }
    { OneWalker o; o.move->_next.p = o.w.NewOther(); CHECK(o.Noticed()); }
    { OneWalker o; o.move->character.p = &o.w.chars[1]; CHECK(o.Noticed()); }
    { OneWalker o; o.move->isFollowing = true; CHECK(o.Noticed()); }
    { OneWalker o; o.move->pathIndex = -1; CHECK(o.Noticed()); }
    { OneWalker o; o.move->pathIndex += 1; CHECK(o.Noticed()); }                              // no Advance
    { OneWalker o; o.move->path[o.move->pathIndex] += 1; CHECK(o.Noticed()); }
    { OneWalker o; o.move->destination.y += 1.0f; CHECK(o.Noticed()); }
    { OneWalker o; o.move->speedMultiplier = 3.0f; CHECK(o.Noticed()); }
    { OneWalker o; o.move->description = nullptr; CHECK(o.Noticed()); }
    { OneWalker o; o.w.chars[1].characterIndex = 0; CHECK(o.w.table.Find(&o.w.chars[1]) == nullptr); }   // the index recycled
}
