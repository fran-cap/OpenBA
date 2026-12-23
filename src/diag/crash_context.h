// ============================================================================
// src/diag/crash_context.h -- the build, and one line of game state, for the crash log
// ============================================================================
// NOT RETAIL. A crash log names the code that faulted, not the building or object it was working
// on. Code that sees a faithful, unguarded read is about to fault writes what it was looking at
// here, then lets the read fault; the crash handlers print it as the "Context:" line.
//
// The text is formatted by the caller, in ordinary code, so that the handler only copies finished
// bytes. Call Note on the path that is about to fault and nowhere else: the text stays until the
// next Note, and a note left by code that went on would be printed with an unrelated crash.
//
// The line goes into the report a player can send (docs/reference/crash_reports.md): templates,
// cells and component types only, never a citizen's or a town's name.
// ============================================================================
#pragma once

#include <cstddef>

namespace CrashContext {

constexpr size_t kCapacity = 768;   // under the handlers' 1024-byte line buffer

// The "OpenBA:" line: version, commit, build date. A literal, set at boot by
// CrashReport::CaptureLastRun, so that a handler does not need the generated build-info header.
inline const char* g_build = "unknown build";

inline char g_text[kCapacity] = {};

// Replaces the text; a longer one is cut at the buffer's end.
inline void Note(const char* text) {
    size_t n = 0;
    while (n < kCapacity - 1 && text[n] != '\0') {
        g_text[n] = text[n];
        ++n;
    }
    g_text[n] = '\0';
}

inline bool Has() {
    return g_text[0] != '\0';
}

inline const char* Text() {
    return g_text;
}

}  // namespace CrashContext
