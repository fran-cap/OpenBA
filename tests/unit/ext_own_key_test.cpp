// tests/unit/ext_own_key_test.cpp -- the keys an extension may have on the map (src/ext/ui/own_key.h), and
// ext.remove_tool_key in settings.cfg
#include "unit.h"

#include "ext/registry.h"
#include "ext/ui/own_key.h"

using Ext::OwnKey::Allowed;

UNIT_TEST(ext_own_key_allowed) {
    CHECK(Allowed(0));                        // none
    CHECK(Allowed('X') && Allowed('0') && Allowed(0x70) && Allowed(0x7b));
    CHECK(!Allowed(0x1b));                    // Esc
    CHECK(!Allowed(0x01) && !Allowed(0x10) && !Allowed(0x20) && !Allowed(0x7c));
}

UNIT_TEST(ext_remove_tool_key_value) {
    const Ext::ValueKey* key = Ext::FindValueKey("remove_tool_key");
    CHECK(key != nullptr);
    CHECK_STREQ(key->owner, "remove_tool");
    CHECK_EQ(key->minValue, 0);
    CHECK_EQ(key->maxValue, 123);
    CHECK_EQ(key->defaultValue, 'X');
    bool ok = false;
    CHECK_EQ(Ext::ParseValue(*key, "0", ok), 0);
    CHECK_EQ(Ext::ParseValue(*key, "-3", ok), 0);
    CHECK_EQ(Ext::ParseValue(*key, "500", ok), 123);
    CHECK_EQ(Ext::ParseValue(*key, "X", ok), 'X');
    // a number in the range that is no such key stays in the settings and is never pressed (OwnKey::PressedNow)
    CHECK_EQ(Ext::ParseValue(*key, "27", ok), 27);
    CHECK(!Allowed(27));
    CHECK(Allowed(key->minValue) && Allowed(key->maxValue) && Allowed(key->defaultValue));
}

UNIT_TEST(ext_own_key_rows_are_registered) {
    for (const char* id : Ext::OwnKey::kValueKeys) CHECK(Ext::FindValueKey(id) != nullptr);
}
