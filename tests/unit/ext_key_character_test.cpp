// ============================================================================
// tests/unit/ext_key_character_test.cpp -- src/ext/ui/key_character.h: the letter a key types in the player's layout
// ============================================================================
#include "unit.h"

#include "ext/ui/key_character.h"

UNIT_TEST(ext_key_character_follows_the_layout) {
    CHECK_EQ(Ext::KeyState::Character('y', 'z'), 'y');            // the US Z key on a Hungarian keyboard
    CHECK_EQ(Ext::KeyState::Character('m', ';'), 'm');            // the US ; key on a French one
    CHECK_EQ(Ext::KeyState::Character(0xE1, '\''), '\0');         // a letter the box does not take
    CHECK_EQ(Ext::KeyState::Character(0x44F, 'z'), 'z');          // a Russian keyboard: the letter of the place
    CHECK_EQ(Ext::KeyState::Character(0, '-'), '-');              // the system does not say: the number pad
    CHECK_EQ(Ext::KeyState::Character(0, '\0'), '\0');
}
