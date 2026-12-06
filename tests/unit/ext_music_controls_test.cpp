// ============================================================================
// tests/unit/ext_music_controls_test.cpp -- ext.music_controls' rules (src/ext/music_controls/music_rules.h)
// ============================================================================
// What the Music page says about the game's music, and which track Previous and Next lead to. The calls into
// the game's music player and audio scene are engine side (music_controls.cpp) and are not run here.
// ============================================================================
#include "unit.h"
#include "ext/music_controls/music_rules.h"

namespace {

using Ext::MusicControls::Status;
using Ext::MusicControls::StatusOf;
using Ext::MusicControls::StepIndex;
using Ext::MusicControls::LengthSeconds;
using Ext::MusicControls::WholeSeconds;
using Ext::MusicControls::Fraction;
using Ext::MusicControls::HotkeyAllowed;
using Ext::MusicControls::HotkeyName;

}  // namespace

UNIT_TEST(ext_music_controls_no_tracks_is_no_music) {
    CHECK(StatusOf(0, true, false) == Status::NoMusic);
    CHECK(StatusOf(0, false, true) == Status::NoMusic);
    CHECK(StatusOf(-1, true, false) == Status::NoMusic);
}

UNIT_TEST(ext_music_controls_state_follows_the_channel) {
    CHECK(StatusOf(15, true, false) == Status::Playing);
    CHECK(StatusOf(15, false, false) == Status::Between);
    // a paused channel keeps its effect: the pause flag decides, whatever the effect says
    CHECK(StatusOf(15, true, true) == Status::Paused);
    CHECK(StatusOf(15, false, true) == Status::Paused);
}

UNIT_TEST(ext_music_controls_step_wraps_at_both_ends) {
    CHECK_EQ(StepIndex(0, 15, 1), 1);
    CHECK_EQ(StepIndex(13, 15, 1), 14);
    CHECK_EQ(StepIndex(14, 15, 1), 0);
    CHECK_EQ(StepIndex(1, 15, -1), 0);
    CHECK_EQ(StepIndex(0, 15, -1), 14);
}

UNIT_TEST(ext_music_controls_step_from_no_track) {
    // nothing played yet, or the last track is not in this list: forward is the first, backward the last
    CHECK_EQ(StepIndex(-1, 15, 1), 0);
    CHECK_EQ(StepIndex(-1, 15, -1), 14);
    CHECK_EQ(StepIndex(15, 15, 1), 0);
    CHECK_EQ(StepIndex(40, 15, -1), 14);
}

UNIT_TEST(ext_music_controls_step_in_small_lists) {
    CHECK_EQ(StepIndex(-1, 0, 1), -1);
    CHECK_EQ(StepIndex(0, 0, -1), -1);
    CHECK_EQ(StepIndex(0, 1, 1), 0);
    CHECK_EQ(StepIndex(0, 1, -1), 0);
    CHECK_EQ(StepIndex(1, 2, 1), 0);
    CHECK_EQ(StepIndex(0, 2, -1), 1);
}

UNIT_TEST(ext_music_controls_step_longer_than_the_list) {
    // a step of more than one list length still lands on a track of the list
    CHECK_EQ(StepIndex(3, 5, 12), 0);
    CHECK_EQ(StepIndex(3, 5, -12), 1);
}

UNIT_TEST(ext_music_controls_length_from_the_seek_table) {
    // 44.1 kHz stereo 16-bit: 176,400 decoded bytes a second
    CHECK_EQ(WholeSeconds(LengthSeconds(176400u * 221u, 44100u, 2u)), 221);
    // 48 kHz stereo
    CHECK_EQ(WholeSeconds(LengthSeconds(192000u * 90u, 48000u, 2u)), 90);
    // mono is half the bytes a second
    CHECK_EQ(WholeSeconds(LengthSeconds(88200u * 10u, 44100u, 1u)), 10);
    // no format: unknown
    CHECK(LengthSeconds(1000u, 0u, 2u) == 0.0f);
    CHECK(LengthSeconds(1000u, 44100u, 0u) == 0.0f);
}

UNIT_TEST(ext_music_controls_whole_seconds) {
    CHECK_EQ(WholeSeconds(0.0f), 0);
    CHECK_EQ(WholeSeconds(83.9f), 83);
    CHECK_EQ(WholeSeconds(-5.0f), 0);
    const float nan = 0.0f / 0.0f;
    CHECK_EQ(WholeSeconds(nan), 0);
}

UNIT_TEST(ext_music_controls_fraction_of_the_track) {
    CHECK(Fraction(50.0f, 200.0f) == 0.25f);
    CHECK(Fraction(0.0f, 200.0f) == 0.0f);
    CHECK(Fraction(250.0f, 200.0f) == 1.0f);   // a little past the end reads full
    CHECK(Fraction(-1.0f, 200.0f) == 0.0f);
    CHECK(Fraction(30.0f, 0.0f) == 0.0f);      // length unknown: empty bar
}

UNIT_TEST(ext_music_controls_hotkey_keys) {
    CHECK(HotkeyAllowed('M') && HotkeyAllowed('A') && HotkeyAllowed('Z'));
    CHECK(HotkeyAllowed('0') && HotkeyAllowed('9'));
    CHECK(HotkeyAllowed(0x70) && HotkeyAllowed(0x7B));    // F1 and F12
    CHECK(!HotkeyAllowed(0x1B));                           // Esc cancels
    CHECK(!HotkeyAllowed(0x6F) && !HotkeyAllowed(0x7C));   // just outside the F keys
    CHECK(!HotkeyAllowed('a'));                            // virtual key codes are upper case
}

UNIT_TEST(ext_music_controls_hotkey_names) {
    CHECK(HotkeyName('M') == "M");
    CHECK(HotkeyName('7') == "7");
    CHECK(HotkeyName(0x70) == "F1");
    CHECK(HotkeyName(0x74) == "F5");
    CHECK(HotkeyName(0x7B) == "F12");
    CHECK(HotkeyName(0x1B) == "?");
}
