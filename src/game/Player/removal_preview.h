#pragma once
// ============================================================================
// src/game/Player/removal_preview.h -- RemovalTool::Draw's per-cell tests, asked once per entity
// ============================================================================
// While a removal rectangle is dragged, RemovalTool::Draw (0x140104050) tests every cell of it each
// frame, with no size limit. Two parts of those tests do not depend on the cell:
//
//  * the drag description CanRemoveField looks for in the remover template (one search a frame);
//  * the answers that depend on the entity alone. A building covers many cells, so they are kept per
//    entity in EntityMemo.
// Nothing outlives one Draw, and Draw writes no entity, component, description or cell, so there is
// no writer to follow. The cell's own tests (Map::TestPlacement, the road tests) still run per cell.
// The members CanRemoveField / Road / Building stay as retail's: CalcPath calls them, and COMPPROF=4
// compares with them. docs/extensions/handins/CACHE_DIALOGS.md
// ============================================================================

#include <cstdint>

class ComponentEntity;
class CreateDragDescription;
class CreateRemovalDescription;

namespace RemovalPreview {

enum class Question : uint8_t { FieldTarget, Road, Building, WorkPosted };

// ask() at the first question about an entity; the kept answer while it holds its slot. The answer
// must not change during the memo's life. `entity` is not null.
class EntityMemo {
public:
    template <class Ask>
    bool Get(const void* entity, Question question, Ask ask) {
        Entry& entry = _entries[SlotOf(entity)];
        if (entry.entity != entity) entry = Entry{ entity, 0, 0 };
        const uint8_t bit = static_cast<uint8_t>(1u << static_cast<uint8_t>(question));
        if ((entry.known & bit) == 0) {
            if (ask()) entry.yes |= bit;
            entry.known |= bit;
        }
        return (entry.yes & bit) != 0;
    }

private:
    static constexpr int kBits = 6;
    struct Entry {
        const void* entity = nullptr;
        uint8_t     known  = 0;
        uint8_t     yes    = 0;
    };
    static uint32_t SlotOf(const void* entity) {
        const uint32_t bits = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(entity) >> 4);   // CAST-OK: hash
        return (bits * 0x9E3779B1u) >> (32 - kBits);
    }

    Entry _entries[1 << kBits];
};

// CanRemoveField's parts (tool_base_path.cpp): the template's drag description, null when the tool
// removes no resources or the template has none; and whether the entity is a resource it removes.
const CreateDragDescription* FieldDrag(const CreateRemovalDescription* removal);
bool IsFieldTarget(const CreateRemovalDescription* removal, const ComponentEntity* entity);
// The cell's test: retail's Map::TestPlacement call.
bool FieldCellPasses(const CreateDragDescription* drag, int col, int row);

}  // namespace RemovalPreview
