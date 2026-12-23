// ============================================================================
// src/diag/crash_context.h -- one line of game state for the crash log
// ============================================================================
// NOT RETAIL. A crash log names the code that faulted, not the building or object it was working
// on. Code that sees a faithful, unguarded read is about to fault writes what it was looking at
// here, then lets the read fault; the crash handlers print it as the "Context:" line.
//
// The text is formatted at the call, in ordinary code, so that the handler only copies finished
// bytes. Call Note on the path that is about to fault and nowhere else: the text stays until the
// next Note, and a note left by code that went on would be printed with an unrelated crash.
//
// The line goes into the report a player can send (docs/reference/crash_reports.md): templates,
// cells and component types only, never a citizen's or a town's name.
// ============================================================================
#pragma once

#include <cstdarg>
#include <cstdio>

namespace CrashContext {

constexpr int kCapacity = 768;   // under the handlers' 1024-byte line buffer

inline char g_text[kCapacity] = {};

// Replaces the text; a longer one is cut at the buffer's end.
__attribute__((format(printf, 1, 2)))
inline void Note(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (std::vsnprintf(g_text, sizeof(g_text), fmt, ap) < 0) g_text[0] = '\0';
    va_end(ap);
}

inline bool Has() {
    return g_text[0] != '\0';
}

inline const char* Text() {
    return g_text;
}

}  // namespace CrashContext
