#pragma once
// ============================================================================
// src/ext/music_controls/music_rules.h -- the rules of ext.music_controls' Music page (standard C++)
// ============================================================================
// NOT RETAIL (docs/extensions/handins/MUSICCONTROLS.md). What the page says about the game's music, and which
// track Previous and Next lead to. No engine header here, so tests/unit/ext_music_controls_test.cpp runs it.

#include <string>

namespace Ext {
namespace MusicControls {

// What the music channel is doing.
enum class Status {
    NoMusic,    // no music player in this game, or its track list is empty
    Between,    // a track ended and the game has not started the next one yet
    Playing,    // a track is playing
    Paused,     // the music channel is paused
};

// The state from what the page reads of the game: how many tracks its list holds, whether the channel's
// effect is still live, and the channel's pause flag. A paused channel keeps its effect, so the pause flag
// is read first.
constexpr Status StatusOf(int trackCount, bool effectLive, bool paused) {
    if (trackCount < 1) return Status::NoMusic;
    if (paused) return Status::Paused;
    return effectLive ? Status::Playing : Status::Between;
}

// The track `delta` places after `current` in the game's list, wrapping at both ends (-1 for an empty list).
// `current` outside the list (no track has played yet, or the last one is not in this list): forward gives
// the first track and backward the last.
constexpr int StepIndex(int current, int count, int delta) {
    if (count < 1) return -1;
    if (current < 0 || current >= count) return delta < 0 ? count - 1 : 0;
    const int next = (current + delta) % count;
    return next < 0 ? next + count : next;
}

// The length in seconds of a streamed xWMA track. The last entry of its seek table is the number of decoded
// bytes of the whole track (16-bit PCM: rate * channels * 2 bytes a second). 0 when the table or the format
// is missing.
constexpr float LengthSeconds(unsigned lastEntry, unsigned rate, unsigned channels) {
    if (rate == 0 || channels == 0) return 0.0f;
    const float bytesPerSecond = static_cast<float>(rate) * static_cast<float>(channels) * 2.0f;
    return static_cast<float>(lastEntry) / bytesPerSecond;
}

// Whole seconds of a time, for the clock the page shows ("1:23"); a negative or NaN time reads 0.
constexpr int WholeSeconds(float seconds) {
    return seconds > 0.0f ? static_cast<int>(seconds) : 0;
}

// How far along a track is, 0 to 1: 0 when the length is unknown.
constexpr float Fraction(float elapsed, float length) {
    if (!(length > 0.0f) || !(elapsed > 0.0f)) return 0.0f;
    return elapsed >= length ? 1.0f : elapsed / length;
}

// The Win32 virtual key codes of F1 and F12 (the ones in between are consecutive).
constexpr int kVkF1 = 0x70;
constexpr int kVkF12 = 0x7B;

// A key the player window's hotkey may be: a letter, a digit, F1-F12. (Esc cancels; the rest are the game's.)
constexpr bool HotkeyAllowed(int vk) {
    return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || (vk >= kVkF1 && vk <= kVkF12);
}

// "M", "7", "F5"; "?" for a key that is not allowed.
inline std::string HotkeyName(int vk) {
    if (vk >= kVkF1 && vk <= kVkF12) return "F" + std::to_string(vk - kVkF1 + 1);
    if (HotkeyAllowed(vk)) return std::string(1, static_cast<char>(vk));
    return "?";
}

}  // namespace MusicControls
}  // namespace Ext
