// src/ext/object_entries_game.cpp -- the entries of a loaded object (object_entries.h; NOT RETAIL; exe only)

// The runtime type headers first (moddialog.cpp's note: Volume.h's Rectangle).
#include "object/External.h"
#include "system/Filename.h"
#include "system/String.h"

#include "ext/object_entries.h"

#include <cstdint>
#include <string>

namespace Ext {
namespace ObjectEntries {

void Of(const ::Object::External* e, std::vector<std::pair<std::string, std::string>>& out) {
    if (e == nullptr) {
        return;
    }
    for (int32_t i = 0; i < e->_refs._size; ++i) {
        const char* raw = e->_refs._data[i].owned._data;
        std::string field;
        std::string text;
        if (raw != nullptr && SplitEntry(raw, field, text)) {
            out.emplace_back(field, text);
        }
    }
}

}  // namespace ObjectEntries
}  // namespace Ext
