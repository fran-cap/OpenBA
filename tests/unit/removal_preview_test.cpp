// ============================================================================
// tests/unit/removal_preview_test.cpp -- RemovalTool::Draw's per-entity answers (removal_preview.h)
// ============================================================================
// The order of Draw's tests over random maps, with each entity question asked every time (retail) and
// through EntityMemo: the same red / green tiles. Entities come as single cells (trees) and as
// rectangles (buildings), more of them than the memo has slots. The questions are stand-ins
// here: removal_field_test.cpp tests the field's real bodies, and COMPPROF=4 compares all of them in
// game ("RemovalField", "RemovalEntity").
// docs/extensions/handins/CACHE_DIALOGS.md
// ============================================================================
#include "unit.h"
#include "Player/removal_preview.h"

#include <cstdint>
#include <random>
#include <vector>

namespace {

using RemovalPreview::EntityMemo;
using RemovalPreview::Question;

struct Entity {
    alignas(16) uint8_t answers;   // bit = Question
};

struct Cell {
    const Entity* entity;
    bool passes;   // Map::TestPlacement
    bool road;     // the road tests
};

int g_asked = 0;

bool Answer(const Entity* entity, Question question) {
    ++g_asked;
    return ((entity->answers >> static_cast<int>(question)) & 1) != 0;
}

// Draw's chain for one cell; `ask(entity, question)` answers for a non-null entity.
template <class Ask>
bool Removable(const Cell& cell, Ask ask) {
    if (cell.entity != nullptr && ask(cell.entity, Question::FieldTarget) && cell.passes) return true;
    if (cell.road) return true;
    if (cell.entity == nullptr) return false;
    return ask(cell.entity, Question::Road) || ask(cell.entity, Question::Building) ||
           ask(cell.entity, Question::WorkPosted);
}

}  // namespace

UNIT_TEST(removal_preview_memo_gives_the_same_tiles) {
    std::mt19937 rng(260);
    long long retailAsked = 0, asked = 0;
    for (int round = 0; round < 300; ++round) {
        const int width = 1 + static_cast<int>(rng() % 40);
        const int height = 1 + static_cast<int>(rng() % 40);
        std::vector<Entity> entities(400);
        for (Entity& entity : entities) entity.answers = static_cast<uint8_t>(rng() % 16 & rng());
        std::vector<Cell> cells(static_cast<size_t>(width) * height);
        for (Cell& cell : cells) cell = Cell{ nullptr, rng() % 2 == 0, rng() % 8 == 0 };
        for (const Entity& entity : entities) {
            const int side = rng() % 3 == 0 ? 1 + static_cast<int>(rng() % 6) : 1;
            const int x0 = static_cast<int>(rng() % width);
            const int y0 = static_cast<int>(rng() % height);
            for (int y = y0; y < y0 + side && y < height; ++y)
                for (int x = x0; x < x0 + side && x < width; ++x) cells[y * width + x].entity = &entity;
        }
        EntityMemo memo;
        int wrong = 0;
        for (const Cell& cell : cells) {
            g_asked = 0;
            const bool want = Removable(cell, &Answer);
            retailAsked += g_asked;
            g_asked = 0;
            const bool got = Removable(cell, [&](const Entity* entity, Question question) {
                return memo.Get(entity, question, [&] { return Answer(entity, question); });
            });
            asked += g_asked;
            if (want != got) ++wrong;
        }
        CHECK_EQ(wrong, 0);
    }
    CHECK(asked < retailAsked);
}
