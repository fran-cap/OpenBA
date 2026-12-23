// ============================================================================
// src/diag/crash_report.cpp -- the last run's crash or hang, kept for the menu's prompt and sent
// ============================================================================
// NOT RETAIL. The rules are in crash_report.h; the pure ones in crash_report_rules.h.
// ============================================================================

#include "crash_report.h"
#include "crash_report_rules.h"
#include "crash_context.h"   // CrashContext::g_build

#include <cstdio>
#include <ctime>
#include <string>
#include <thread>

#include "ext/registry.h"   // Ext::PersistSettings (Persistence::WriteSettings)
#include "io/Persistence.h"
#include "openba_build_info.h"   // OPENBA_GIT_HASH, OPENBA_BUILD_DATE (generated)
#include "options.h"
#include "platform_net.h"

namespace CrashReport {

namespace {

// The receiver (tools/crash_report_worker/README.md).
constexpr const char* kHost = "openba-crash-report.crash-report-worker.workers.dev";
constexpr const char* kPath = "/v1/report";
constexpr const char* kUserAgent = "OpenBA/" OPENBA_VERSION;
constexpr const char* kContentType = "text/plain; charset=utf-8";
constexpr int kTimeoutMs = 20000;
constexpr size_t kMaxAnswerBytes = 1024;

// In the run directory, beside the logs they are made from.
constexpr const char* kCrashLog = "standalone_crash.log";
constexpr const char* kHangLog = "standalone_hang.log";
constexpr const char* kRunInfo = "standalone_run_info.txt";
constexpr const char* kPending = "standalone_report_pending.txt";
constexpr const char* kOutbox = "standalone_report_outbox.txt";         // Send was pressed; not arrived yet
constexpr const char* kOutboxState = "standalone_report_outbox.state";  // "<tries> <lastTry>"

// The receiver refuses a body over 256 KB; the log's share leaves room for the header.
constexpr size_t kMaxLogBytes = 200 * 1024;
constexpr size_t kMaxReadBytes = 4 * 1024 * 1024;

constexpr const char* kSection = "CrashReport";
constexpr const char* kKeyNever = "Never";

// The platform this exe was built for, as the report's header names it.
#if defined(_WIN32)
#define OPENBA_REPORT_OS "win"
#elif defined(__ANDROID__)
#define OPENBA_REPORT_OS "android"
#elif defined(__APPLE__)
#define OPENBA_REPORT_OS "mac"
#else
#define OPENBA_REPORT_OS "linux"
#endif
#if defined(__aarch64__)
#define OPENBA_REPORT_ARCH "arm64"
#else
#define OPENBA_REPORT_ARCH "x64"
#endif
constexpr const char* kPlatform = OPENBA_REPORT_OS "-" OPENBA_REPORT_ARCH;

// Main thread only.
bool g_loaded = false;      // Text() read the pending file
bool g_prompted = false;
bool g_retried = false;     // this process started (or ruled out) its one send of the outbox
std::string g_text;

// The gate, the stress town and every harness route: nobody is there to answer.
bool Unattended() {
    const Options& o = Opt();
    return o.unattendedBoot || o.modalAnswer || o.modalDriver || o.toolHarness != nullptr;
}

// The file's first kMaxReadBytes bytes; "" when it is missing or empty.
std::string ReadFile(const char* path) {
    std::string text;
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr) return text;
    char chunk[16384];
    size_t got = 0;
    while (text.size() < kMaxReadBytes && (got = std::fread(chunk, 1, sizeof(chunk), file)) > 0) {
        text.append(chunk, got);
    }
    std::fclose(file);
    return text;
}

bool WriteFile(const char* path, const std::string& text) {
    std::FILE* file = std::fopen(path, "wb");
    if (file == nullptr) return false;
    const size_t put = std::fwrite(text.data(), 1, text.size(), file);
    const bool closed = std::fclose(file) == 0;
    return put == text.size() && closed;
}

std::string OwnRunInfo() {
    return RunInfo(OPENBA_VERSION, OPENBA_GIT_HASH, OPENBA_BUILD_DATE, kPlatform);
}

bool Never() {
    bool never = false;
    if (const ::IO::Persistence* p = ::IO::Persistence::_singleton) p->Get(kSection, kKeyNever, never);
    return never;
}

void DropOutbox() {
    std::remove(kOutbox);
    std::remove(kOutboxState);
}

// The detached sender: the outbox's report, `tries` failed tries behind it. It owns its copy of the
// report and touches no global, only the two outbox files.
void SendWorker(std::string report, int tries) {
    std::string answer;
    const int status =
        Platform::Net::HttpsPost(kHost, kPath, kUserAgent, kContentType, report, kTimeoutMs, kMaxAnswerBytes, answer);
    if (status >= 200 && status < 300) {
        DropOutbox();
        std::fprintf(stderr, "[CrashReport] sent (%d)\n", status);
        return;
    }
    // 4xx: the receiver refused this report, and would again.
    if (status >= 400 && status < 500 && status != 429) {
        DropOutbox();
        std::fprintf(stderr, "[CrashReport] refused (%d); the report is dropped\n", status);
        return;
    }
    ++tries;
    if (GiveUpSending(tries)) {
        DropOutbox();
        std::fprintf(stderr, "[CrashReport] not sent (%d) after %d tries; the report is dropped\n", status, tries);
        return;
    }
    WriteFile(kOutboxState, RetryStateText(tries, static_cast<long long>(std::time(nullptr))));
    std::fprintf(stderr, "[CrashReport] not sent (%d), try %d; a later start tries again\n", status, tries);
}

}  // namespace

void CaptureLastRun() {
    // The crash log's own "OpenBA:" line, before CrashHandler_OpenLog.
    CrashContext::g_build = OPENBA_VERSION " (" OPENBA_GIT_HASH ", " OPENBA_BUILD_DATE ")";
    if (!Unattended()) {
        const std::string crashLog = ReadFile(kCrashLog);
        const std::string hangLog = ReadFile(kHangLog);
        const Kind kind = KindOf(crashLog, hangLog);
        if (kind != Kind::None) {
            // The header is the run that crashed, which may be an older exe than this one.
            std::string info = ReadFile(kRunInfo);
            if (!UsableRunInfo(info)) info = OwnRunInfo() + "Note: the run's own info was missing\n";
            const std::string report = Compose(kind, info, kind == Kind::Crash ? crashLog : hangLog, kMaxLogBytes);
            const bool kept = WriteFile(kPending, report);
            std::fprintf(stderr, "[CrashReport] the last run left a %s log: %s\n", KindName(kind),
                         kept ? "kept for the menu's prompt" : "the pending report could not be written");
        }
        // The watchdog only writes its log when it sees a hang, so an old one would be reported at
        // every start. The crash log is truncated by CrashHandler_OpenLog right after this.
        if (!hangLog.empty()) std::remove(kHangLog);
    }
    if (!WriteFile(kRunInfo, OwnRunInfo())) {
        std::fprintf(stderr, "[CrashReport] %s could not be written\n", kRunInfo);
    }
}

void NoteRunDetail(const char* key, const char* value) {
    if (key == nullptr || value == nullptr) return;
    std::FILE* file = std::fopen(kRunInfo, "ab");
    if (file == nullptr) return;
    std::fprintf(file, "%s: %s\n", key, value);
    std::fclose(file);
}

const std::string& Text() {
    if (!g_loaded) {
        g_loaded = true;
        g_text = ReadFile(kPending);
    }
    return g_text;
}

bool ShouldPrompt() {
    if (g_prompted || Unattended()) return false;
    if (Text().empty()) return false;
    if (Never()) {
        // Said once, kept: the report made before the setting was read goes unseen.
        Discard();
        return false;
    }
    if (!Platform::Net::CanHttpsGet()) {
        // A Send that can never work is not offered (Linux without the system's libcurl). The
        // report stays in its file, to be sent by hand.
        g_prompted = true;
        std::fprintf(stderr, "[CrashReport] no HTTPS on this platform: no prompt; the report is in %s\n", kPending);
        return false;
    }
    return true;
}

void MarkPrompted() {
    g_prompted = true;
}

void Send() {
    const std::string report = Text();
    if (report.empty()) return;
    if (!Platform::Net::CanHttpsGet()) {
        std::fprintf(stderr, "[CrashReport] no HTTPS on this platform; the report stays in %s\n", kPending);
        return;
    }
    // From "asked about" to "to be sent": the outbox holds it until the receiver has it, so the
    // prompt does not come back for this report whatever the network does.
    if (!WriteFile(kOutbox, report)) {
        std::fprintf(stderr, "[CrashReport] %s could not be written; the report stays pending\n", kOutbox);
        return;
    }
    std::remove(kOutboxState);
    Discard();
    g_retried = true;
    std::thread(SendWorker, report, 0).detach();
}

void RetryUnsent() {
    if (g_retried || Unattended()) return;
    g_retried = true;
    const std::string report = ReadFile(kOutbox);
    if (report.empty()) return;
    int tries = 0;
    long long lastTry = 0;
    ParseRetryState(ReadFile(kOutboxState), tries, lastTry);
    if (!DueForRetry(tries, lastTry, static_cast<long long>(std::time(nullptr)))) return;
    if (!Platform::Net::CanHttpsGet()) return;
    std::thread(SendWorker, report, tries).detach();
}

void Discard() {
    std::remove(kPending);
    g_text.clear();
    g_loaded = true;
}

void NeverAskAgain() {
    if (::IO::Persistence* p = ::IO::Persistence::_singleton) {
        p->Set(kSection, kKeyNever, true);
        Ext::PersistSettings();
    }
    Discard();
}

void RequestSettingsReset() {
    if (::IO::Persistence* p = ::IO::Persistence::_singleton) {
        p->Set("Launcher", "ResetSettings", true);
        Ext::PersistSettings();
        std::fprintf(stderr, "[CrashReport] settings reset asked for: applied at the next start\n");
    }
}

}  // namespace CrashReport
