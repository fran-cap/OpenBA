// src/game/Component/place_cell.h -- PLACECELL: the (ux, uy) cell coordinates of a character's
// last CharacterGrid::Place [NON-RETAIL side table, IDENTICAL reads].
//
// Place (0x140018660, charmanager.cpp) turns a position into a cell in two steps: the float
// expressions give an integer pair (ux, uy) in [0, 1 << level), then the Morton interleave and
// the level's base offset give the global cell. The second step is a pure function of
// (ux, uy, level) and the grid's constant level table, so a Place whose pair and level are the
// ones its slot's cell was computed from has the same cell: nothing to move. A walker stays in
// one 16-unit cell for hundreds of iterations.
//
// THE RULES
//   * the float expressions always run: the pair is the one retail computes;
//   * a key is stored where Place stores (or confirms) `CharacterGridSlot::cell`, and only there;
//   * Register and Release forget the index's key (the other writers of `cell` are in them:
//     Register's array growth copies every survivor's cell unchanged, so those keys stay true);
//   * the keys are one grid's at a time: a Place in another grid and the grid's destructor forget
//     all of them (a new grid at a freed one's address starts with no slot: every index goes
//     through Register);
//   * Place still tests `slot->cell >= 0` beside the key.
// COMPPROF=4 computes the cell on every skip and compares it (shadow PlaceCell).
// Main thread only, as Place is. Free of game types: tests/unit/place_cell_test.cpp.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace PlaceCell {

// The kill switch: false = Place always computes the cell and no key is stored.
static constexpr bool kPlaceCell = true;

static constexpr uint32_t kNoKey = 0;
static constexpr int kMaxLevel = 12;   // 12 bits an axis (retail has 8 levels, the seed at most 10)

// Equal keys other than kNoKey: equal ux, equal uy and equal level. ux, uy are in [0, 1 << level).
inline uint32_t Key(uint32_t ux, uint32_t uy, int level) {
    if (level < 0 || level > kMaxLevel) return kNoKey;
    return 0x80000000u | (static_cast<uint32_t>(level) << 24) | ((uy & 0xfffu) << 12) | (ux & 0xfffu);
}

class Keys {
public:
    bool Same(const void* grid, int index, uint32_t key) const {
        return grid == _grid && key != kNoKey && static_cast<size_t>(index) < _keys.size() &&
               _keys[static_cast<size_t>(index)] == key;
    }
    void Put(const void* grid, int index, uint32_t key) {
        if (grid != _grid) {
            _keys.assign(_keys.size(), kNoKey);
            _grid = grid;
        }
        const size_t i = static_cast<size_t>(index);
        if (i >= _keys.size()) _keys.resize(i + 256, kNoKey);
        _keys[i] = key;
    }
    void Forget(int index) {
        if (static_cast<size_t>(index) < _keys.size()) _keys[static_cast<size_t>(index)] = kNoKey;
    }
    void ForgetGrid(const void* grid) {
        if (grid != _grid) return;
        _keys.assign(_keys.size(), kNoKey);
        _grid = nullptr;
    }

private:
    std::vector<uint32_t> _keys;   // per character index
    const void* _grid = nullptr;   // the grid the keys are for
};

}  // namespace PlaceCell
