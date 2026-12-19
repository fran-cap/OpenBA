// ============================================================================
// src/diag/crash_report_rules.h -- the crash report's pure rules
// ============================================================================
// NOT RETAIL. Everything crash_report.cpp decides without the world, header-only so that
// tests/unit/crash_report_test.cpp links it alone: whether a log left by the last run holds a crash
// or a hang, the user names taken out of its paths, and the report's text.
//
// THE REPORT is what the player reads in the prompt and what is sent, byte for byte:
//
//   OpenBA-Report: 1
//   Kind: crash                  crash | hang
//   Version: 1.0.9               the run that crashed (its standalone_run_info.txt)
//   Commit: 34684bc4d
//   Built: 2026-12-19
//   Platform: win-x64
//                                a blank line, then the scrubbed log
//   === STANDALONE CRASH ===
//   ...
//
// tools/crash_report_worker/src/worker.js reads the header (Kind, Version and Platform are
// required) and groups reports by the first "<module> + 0x<offset>" frames.
// ============================================================================
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace CrashReport {

enum class Kind { None, Crash, Hang };

// What standalone_crash.log holds. A healthy run leaves it empty; the first-chance fail-fast and
// the data-breakpoint notes are written by runs that went on, so they alone are not a crash.
inline bool HoldsCrash(const std::string& log) {
    return log.find("=== STANDALONE CRASH") != std::string::npos
        || log.find("=== STANDALONE PURE-VIRTUAL CALL") != std::string::npos
        || log.find("=== STANDALONE std::terminate()") != std::string::npos;
}

// What standalone_hang.log holds (the watchdog writes it only when it sees a hang).
inline bool HoldsHang(const std::string& log) {
    return log.find("=== STANDALONE HANG") != std::string::npos;
}

inline Kind KindOf(const std::string& crashLog, const std::string& hangLog) {
    if (HoldsCrash(crashLog)) return Kind::Crash;
    if (HoldsHang(hangLog)) return Kind::Hang;
    return Kind::None;
}

inline const char* KindName(Kind kind) {
    switch (kind) {
    case Kind::Crash:
        return "crash";
    case Kind::Hang:
        return "hang";
    case Kind::None:
        break;
    }
    return "none";
}

namespace Detail {

inline char Lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

inline bool IsSeparator(char c) {
    return c == '\\' || c == '/';
}

inline bool IsWord(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// Whether `text` has the folder `name` (lower case) at `at`, any case, with a separator after it.
inline bool FolderAt(const std::string& text, size_t at, const char* name, size_t length) {
    if (at + length >= text.size()) return false;
    for (size_t i = 0; i < length; ++i) {
        if (Lower(text[at + i]) != name[i]) return false;
    }
    return IsSeparator(text[at + length]);
}

// The length of the folder that holds user profiles when one starts at `at` (just after a
// separator), without its closing separator; 0 otherwise.
inline size_t ProfilesFolderAt(const std::string& text, size_t at) {
    if (FolderAt(text, at, "users", 5)) return 5;
    if (FolderAt(text, at, "home", 4)) return 4;
    if (FolderAt(text, at, "documents and settings", 22)) return 22;
    return 0;
}

}  // namespace Detail

constexpr const char* kUserPlaceholder = "<user>";

// The user's name taken out of every path: the folder after "\Users\", "/Users/", "/home/" or
// "\Documents and Settings\" becomes "<user>", and so does the same name wherever else it stands
// as a whole word, when it is four characters or longer (a shorter one would cut into ordinary
// words). The report promises it does not identify the player; a log line mangled by a user
// called "Render" is the price.
inline std::string ScrubUserNames(const std::string& text) {
    std::vector<std::string> names;
    std::string out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        const char c = text[i];
        out += c;
        ++i;
        if (!Detail::IsSeparator(c)) continue;
        const size_t folder = Detail::ProfilesFolderAt(text, i);
        if (folder == 0) continue;
        const size_t nameStart = i + folder + 1;
        size_t nameEnd = nameStart;
        while (nameEnd < text.size()) {
            const char n = text[nameEnd];
            if (Detail::IsSeparator(n) || n == '\n' || n == '\r' || n == '"' || n == '\'' || n == '\t') break;
            ++nameEnd;
        }
        if (nameEnd == nameStart) continue;
        out.append(text, i, folder + 1);
        out += kUserPlaceholder;
        names.push_back(text.substr(nameStart, nameEnd - nameStart));
        i = nameEnd;
    }

    for (const std::string& name : names) {
        if (name.size() < 4) continue;
        size_t at = 0;
        while ((at = out.find(name, at)) != std::string::npos) {
            const bool wordBefore = at > 0 && Detail::IsWord(out[at - 1]);
            const size_t after = at + name.size();
            const bool wordAfter = after < out.size() && Detail::IsWord(out[after]);
            if (wordBefore || wordAfter) {
                at = after;
                continue;
            }
            out.replace(at, name.size(), kUserPlaceholder);
            at += std::char_traits<char>::length(kUserPlaceholder);
        }
    }
    return out;
}

// A text cut to `maxBytes`: its head (three quarters) and its tail, a note between them.
inline std::string Fitted(const std::string& text, size_t maxBytes) {
    static const char kCut[] = "\n\n[... cut ...]\n\n";
    const size_t cut = sizeof(kCut) - 1;
    if (text.size() <= maxBytes) return text;
    if (maxBytes <= cut) return text.substr(0, maxBytes);
    const size_t keep = maxBytes - cut;
    const size_t head = keep - keep / 4;
    const size_t tail = keep - head;
    return text.substr(0, head) + kCut + text.substr(text.size() - tail);
}

// The lines a run writes about itself at boot (standalone_run_info.txt): the next start reads them
// as the header of a report about that run.
inline std::string RunInfo(const char* version, const char* commit, const char* built, const char* platform) {
    std::string info;
    info += "Version: ";
    info += version;
    info += "\nCommit: ";
    info += commit;
    info += "\nBuilt: ";
    info += built;
    info += "\nPlatform: ";
    info += platform;
    info += "\n";
    return info;
}

// A run-info text as a report header may carry it: "Key: value" lines only, at most 16 of them and
// 160 characters each, a Version among them. Anything else (a missing or damaged file) is refused
// and the caller uses its own.
inline bool UsableRunInfo(const std::string& info) {
    if (info.empty() || info.find("Version: ") == std::string::npos) return false;
    int lines = 0;
    size_t start = 0;
    while (start < info.size()) {
        size_t end = info.find('\n', start);
        if (end == std::string::npos) end = info.size();
        const size_t length = end - start;
        if (length == 0 || length > 160) return false;
        const size_t colon = info.find(':', start);
        if (colon == std::string::npos || colon >= end || colon == start) return false;
        if (++lines > 16) return false;
        start = end + 1;
    }
    return true;
}

// The report (the banner): its header, a blank line, the scrubbed log cut to `maxLogBytes`.
inline std::string Compose(Kind kind, const std::string& runInfo, const std::string& log, size_t maxLogBytes) {
    std::string report = "OpenBA-Report: 1\nKind: ";
    report += KindName(kind);
    report += "\n";
    report += ScrubUserNames(runInfo);
    if (!runInfo.empty() && runInfo.back() != '\n') report += "\n";
    report += "\n";
    report += Fitted(ScrubUserNames(log), maxLogBytes);
    if (report.back() != '\n') report += "\n";
    return report;
}

// ---- a report the player sent that did not arrive (no network, a timeout, the receiver down) ----
// It is tried again by later starts, without asking again: the player already said Send for this
// very text. The wait grows with each failed try, and after kMaxSendTries the report is dropped.

constexpr int kMaxSendTries = 6;

// How long after failed try number `tries` (1 = the first) the next one may run: 1 hour, 4 hours,
// 1 day, 3 days, then a week.
inline long long RetryDelaySeconds(int tries) {
    switch (tries) {
    case 0:
        return 0;
    case 1:
        return 60LL * 60;
    case 2:
        return 4LL * 60 * 60;
    case 3:
        return 24LL * 60 * 60;
    case 4:
        return 3LL * 24 * 60 * 60;
    default:
        return 7LL * 24 * 60 * 60;
    }
}

inline bool GiveUpSending(int tries) {
    return tries >= kMaxSendTries;
}

// Whether a start at `now` may try again, `lastTry` being when try number `tries` failed (both in
// seconds since 1970). A clock set back to before the last try does not hold the report for ever.
inline bool DueForRetry(int tries, long long lastTry, long long now) {
    if (now < lastTry) return true;
    return now - lastTry >= RetryDelaySeconds(tries);
}

// The try state as kept beside the unsent report: "<tries> <lastTry>\n".
inline std::string RetryStateText(int tries, long long lastTry) {
    return std::to_string(tries) + " " + std::to_string(lastTry) + "\n";
}

// Reads RetryStateText back. A missing or damaged state is "never tried": false, with both zero.
inline bool ParseRetryState(const std::string& text, int& tries, long long& lastTry) {
    tries = 0;
    lastTry = 0;
    size_t i = 0;
    long long first = 0;
    long long second = 0;
    size_t digits = 0;
    while (i < text.size() && text[i] >= '0' && text[i] <= '9' && digits < 4) {
        first = first * 10 + (text[i] - '0');
        ++i;
        ++digits;
    }
    if (digits == 0 || i >= text.size() || text[i] != ' ') return false;
    ++i;
    digits = 0;
    while (i < text.size() && text[i] >= '0' && text[i] <= '9' && digits < 18) {
        second = second * 10 + (text[i] - '0');
        ++i;
        ++digits;
    }
    if (digits == 0) return false;
    tries = static_cast<int>(first);
    lastTry = second;
    return true;
}

// The report's lines for the prompt's list, at most `maxLines`; a longer report ends with a line
// saying how many were left out (they are sent all the same). Tabs become spaces and a carriage
// return is dropped; an empty line is one blank so that its row keeps a height.
inline std::vector<std::string> DisplayLines(const std::string& report, size_t maxLines) {
    std::vector<std::string> lines;
    size_t total = 0;
    size_t start = 0;
    while (start < report.size()) {
        size_t end = report.find('\n', start);
        if (end == std::string::npos) end = report.size();
        ++total;
        if (lines.size() < maxLines) {
            std::string line;
            for (size_t i = start; i < end; ++i) {
                const char c = report[i];
                if (c == '\r') continue;
                line += c == '\t' ? ' ' : c;
            }
            if (line.empty()) line = " ";
            lines.push_back(line);
        }
        start = end + 1;
    }
    if (total > lines.size()) {
        lines.push_back("[... " + std::to_string(total - lines.size()) + " more lines, sent with the report ...]");
    }
    return lines;
}

}  // namespace CrashReport
