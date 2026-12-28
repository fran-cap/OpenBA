// src/game/Game/town_roster_core.h -- [NON-RETAIL data structure, IDENTICAL answers]
// The pure half of town_roster.h: one byte of flags per entry of a retail list, in list order,
// with a count per flag. No game type is named here, so the unit tests run this code itself
// (tests/unit/town_roster_test.cpp). docs/extensions/handins/CACHE_CITIZENS.md
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace TownRoster {

// What the town scans ask of a citizen. An "adult" is retail's test at 0x140110e70:
// `adultAge <= age && school == nullptr`.
enum CitizenFlag : uint8_t {
    kHomeless     = 0x01,   // an adult with no home
    kShared       = 0x02,   // an adult whose home has more than one household slot
    kNoStore      = 0x04,   // an adult whose home has no ResidenceComponent (retail faults on it)
    kUnmarried    = 0x08,   // no spouse, at any age
    kMarriageable = 0x10,   // no spouse, and older than the marriage age the flags are kept for
    kSick         = 0x20,   // has a disease
};

// What FindHome's house scan asks of a residence.
enum ResidenceFlag : uint8_t {
    kOpenSingle = 0x01,   // a free household slot, and fewer than two slots
    kOpenShared = 0x02,   // a free household slot, and two slots or more
};

constexpr int kNoResidenceComponent = -1;

// `homeSlots(home)` is asked for an adult with a home only: retail reads no other home.
template <class HomeSlots>
uint8_t AdultFlags(float age, float adultAge, bool inSchool, bool hasHome, HomeSlots homeSlots) {
    const bool adult = adultAge <= age && !inSchool;   // false for a NaN, as in retail
    if (!adult) return 0;
    if (!hasHome) return kHomeless;
    const int slots = homeSlots();
    if (slots == kNoResidenceComponent) return kNoStore;
    return slots > 1 ? kShared : 0;
}

inline uint8_t SingleFlags(bool hasSpouse, float age, float marriageAge) {
    if (hasSpouse) return 0;
    return age > marriageAge ? kUnmarried | kMarriageable : kUnmarried;
}

// Whether an aging step changes either answer above: the citizen came of age, or passed the
// marriage age.
inline bool AgeStepNoted(float adultAge, float marriageAge, float oldAge, float newAge) {
    const bool cameOfAge = (adultAge <= oldAge) != (adultAge <= newAge);
    const bool mayMarry  = (oldAge > marriageAge) != (newAge > marriageAge);
    return cameOfAge || mayMarry;
}

inline uint8_t OpenFlag(int slots, bool anyFree) {
    if (!anyFree) return 0;
    return slots < 2 ? kOpenSingle : kOpenShared;
}

// The flags of one retail list. `List` has `_data` and `_size` (Collection::Array); an entry's
// flags come from `Flags(element)`. The bytes are trusted only while they belong to this list
// and have its length; Sync() makes them again otherwise.
template <class List, class Element>
class FlagList {
public:
    void Invalidate() { _list = nullptr; }

    bool Trusted(const List& list) const { return _list == &list && _size == list._size; }

    template <class Flags>
    void Sync(const List& list, Flags flags) {
        if (Trusted(list)) return;
        _list = &list;
        _size = 0;
        std::memset(_counts, 0, sizeof(_counts));
        std::fill(_bytes.begin(), _bytes.end(), uint8_t{0});
        for (int i = 0; i < list._size; ++i) Append(flags(list._data[i]));
    }

    // `element` changed. A list may hold it more than once, and every copy is noted.
    template <class Flags>
    void Note(const List& list, const Element& element, Flags flags) {
        if (!Trusted(list)) return;
        for (int i = 0; i < _size; ++i) {
            if (list._data[i] == element) Set(i, flags(list._data[i]));
        }
    }

    // AFTER the list grew by `element` at its end.
    template <class Flags>
    void Added(const List& list, const Element& element, Flags flags) {
        if (_list == &list && _size + 1 == list._size) {
            Append(flags(element));
        } else {
            Invalidate();
        }
    }

    // BEFORE Array::Remove(element), which takes out every equal entry and keeps the order.
    void Leaving(const List& list, const Element& element) {
        if (!Trusted(list)) return;
        int kept = 0;
        for (int i = 0; i < _size; ++i) {
            const uint8_t flags = _bytes[static_cast<size_t>(i)];
            Set(i, 0);
            if (list._data[i] == element) continue;
            Set(kept, flags);
            ++kept;
        }
        _size = kept;
    }

    int Count(uint8_t flag) const { return _counts[__builtin_ctz(flag)]; }

    // The first entry at or after `from` with any flag of `mask`; the list's length when none.
    int Next(int from, uint8_t mask) const {
        const uint64_t wanted = 0x0101010101010101ull * mask;
        for (int i = from; i < _size; i += 8) {
            uint64_t word;
            std::memcpy(&word, _bytes.data() + i, sizeof(word));   // kPad bytes follow the last entry
            word &= wanted;
            if (word != 0) return i + (__builtin_ctzll(word) >> 3);   // little-endian, as every target is
        }
        return _size;
    }

private:
    static constexpr size_t kPad = 8;   // zero bytes past the last entry, read by Next

    void Append(uint8_t flags) {
        const size_t need = static_cast<size_t>(_size) + 1 + kPad;
        if (_bytes.size() < need) _bytes.resize(need * 2, 0);
        ++_size;
        Set(_size - 1, flags);
    }

    void Set(int index, uint8_t flags) {
        uint8_t& slot = _bytes[static_cast<size_t>(index)];
        for (unsigned diff = slot ^ flags; diff != 0; diff &= diff - 1) {
            const int bit = __builtin_ctz(diff);
            _counts[bit] += ((flags >> bit) & 1) != 0 ? 1 : -1;
        }
        slot = flags;
    }

    const List*          _list = nullptr;
    int                  _size = 0;
    int                  _counts[8] = {};
    std::vector<uint8_t> _bytes;
};

}  // namespace TownRoster
