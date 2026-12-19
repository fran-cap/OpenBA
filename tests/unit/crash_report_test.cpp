// ============================================================================
// tests/unit/crash_report_test.cpp -- the crash report's pure rules
// ============================================================================
// src/diag/crash_report_rules.h without the world: which logs of the last run make a report, the
// user names taken out of paths, the report's text and its lines for the prompt.
// ============================================================================
#include "unit.h"

#include "crash_report_rules.h"

#include <string>
#include <vector>

using CrashReport::Compose;
using CrashReport::DisplayLines;
using CrashReport::Fitted;
using CrashReport::HoldsCrash;
using CrashReport::HoldsHang;
using CrashReport::Kind;
using CrashReport::KindOf;
using CrashReport::RunInfo;
using CrashReport::ScrubUserNames;
using CrashReport::UsableRunInfo;

UNIT_TEST(crash_report_a_healthy_run_leaves_nothing_to_report) {
    CHECK(KindOf("", "") == Kind::None);
    // Written by runs that went on: not a crash by themselves.
    CHECK(!HoldsCrash("\n=== STANDALONE FAIL-FAST (first-chance) ===\nfoo\n"));
    CHECK(!HoldsCrash("\n=== HWWATCH HIT (data breakpoint) ===\n"));
    CHECK(KindOf("\n=== HWWATCH HIT (data breakpoint) ===\n", "") == Kind::None);
}

UNIT_TEST(crash_report_every_fatal_banner_is_a_crash) {
    CHECK(HoldsCrash("\n=== STANDALONE CRASH ===\nException: 0xC0000005\n"));
    CHECK(HoldsCrash("\n=== STANDALONE CRASH (ARM64) ===\n"));
    CHECK(HoldsCrash("\n=== STANDALONE PURE-VIRTUAL CALL ===\n"));
    CHECK(HoldsCrash("\n=== STANDALONE std::terminate() ===\n"));
    CHECK(HoldsHang("=== STANDALONE HANG ===\nPhase: RUNNING\n"));
    CHECK(!HoldsHang("=== STANDALONE CRASH ===\n"));
}

UNIT_TEST(crash_report_a_crash_wins_over_a_hang) {
    const std::string crash = "\n=== STANDALONE CRASH ===\n";
    const std::string hang = "=== STANDALONE HANG ===\n";
    CHECK(KindOf(crash, hang) == Kind::Crash);
    CHECK(KindOf("", hang) == Kind::Hang);
    CHECK(KindOf(crash, "") == Kind::Crash);
}

UNIT_TEST(crash_report_scrub_takes_the_user_folder_out_of_paths) {
    CHECK(ScrubUserNames("C:\\Users\\Francis\\Documents\\Banished\\settings.cfg")
          == "C:\\Users\\<user>\\Documents\\Banished\\settings.cfg");
    CHECK(ScrubUserNames("c:/users/Francis/x") == "c:/users/<user>/x");
    CHECK(ScrubUserNames("/home/maria/.local/share/Banished") == "/home/<user>/.local/share/Banished");
    CHECK(ScrubUserNames("/Users/Maria Lopez/Documents") == "/Users/<user>/Documents");
    CHECK(ScrubUserNames("C:\\Documents and Settings\\Old Name\\a") == "C:\\Documents and Settings\\<user>\\a");
    // The name ends the line, or a quoted path.
    CHECK(ScrubUserNames("dir=/home/maria\nnext") == "dir=/home/<user>\nnext");
    CHECK(ScrubUserNames("\"/home/maria\"") == "\"/home/<user>\"");
}

UNIT_TEST(crash_report_scrub_leaves_other_text_alone) {
    const std::string log = "Module:    OpenBA.exe + 0x225C60  (base=0000000140000000)\n"
                            "C:\\GOG Games\\Banished\\WinData\n/data/user/0/org.openba.game/files\n";
    CHECK(ScrubUserNames(log) == log);
    // "home" and "users" as ordinary words, or as the last folder.
    CHECK(ScrubUserNames("the home/ of users/") == "the home/ of users/");
    CHECK(ScrubUserNames("/home/") == "/home/");
    CHECK(ScrubUserNames("") == "");
}

UNIT_TEST(crash_report_scrub_takes_the_same_name_out_elsewhere) {
    // Four characters or longer, as a whole word.
    CHECK(ScrubUserNames("C:\\Users\\Francis\\a owner=Francis pc=FrancisPC")
          == "C:\\Users\\<user>\\a owner=<user> pc=FrancisPC");
    // A short name stays outside its path: "Bo" would cut into ordinary words.
    CHECK(ScrubUserNames("/home/Bo/x Bo Body") == "/home/<user>/x Bo Body");
    // Two users in one log.
    CHECK(ScrubUserNames("/home/maria/a /home/pedro/b pedro maria") == "/home/<user>/a /home/<user>/b <user> <user>");
}

UNIT_TEST(crash_report_fitted_keeps_the_head_and_the_tail) {
    CHECK(Fitted("short", 100) == "short");
    const std::string text = std::string(600, 'a') + std::string(600, 'z');
    const std::string cut = Fitted(text, 400);
    CHECK(cut.size() == 400);
    CHECK(cut[0] == 'a');
    CHECK(cut[cut.size() - 1] == 'z');
    CHECK(cut.find("[... cut ...]") != std::string::npos);
    CHECK(Fitted(text, 4).size() == 4);
}

UNIT_TEST(crash_report_run_info_is_a_usable_header) {
    const std::string info = RunInfo("1.0.9", "34684bc4d", "2026-12-19", "win-x64");
    CHECK(info == "Version: 1.0.9\nCommit: 34684bc4d\nBuilt: 2026-12-19\nPlatform: win-x64\n");
    CHECK(UsableRunInfo(info));
    CHECK(UsableRunInfo(info + "Renderer: vulkan\n"));
    CHECK(!UsableRunInfo(""));
    CHECK(!UsableRunInfo("Commit: x\n"));
    CHECK(!UsableRunInfo("Version: 1.0.9\nnot a header line\n"));
    CHECK(!UsableRunInfo("Version: 1.0.9\n\nCommit: x\n"));
    CHECK(!UsableRunInfo("Version: " + std::string(200, '9') + "\n"));
}

UNIT_TEST(crash_report_compose_is_the_header_a_blank_line_and_the_scrubbed_log) {
    const std::string info = RunInfo("1.0.9", "34684bc4d", "2026-12-19", "win-x64");
    const std::string report =
        Compose(Kind::Crash, info, "\n=== STANDALONE CRASH ===\nC:\\Users\\Francis\\x\n", 1024);
    CHECK(report == "OpenBA-Report: 1\nKind: crash\nVersion: 1.0.9\nCommit: 34684bc4d\nBuilt: 2026-12-19\n"
                    "Platform: win-x64\n\n\n=== STANDALONE CRASH ===\nC:\\Users\\<user>\\x\n");
    CHECK(Compose(Kind::Hang, info, "=== STANDALONE HANG ===", 1024).find("Kind: hang\n") != std::string::npos);
    // A long log is cut; the header is not.
    const std::string longReport = Compose(Kind::Crash, info, std::string(5000, 'x'), 1000);
    CHECK(longReport.find("Platform: win-x64\n\n") != std::string::npos);
    CHECK(longReport.size() < 1200);
}

UNIT_TEST(crash_report_display_lines_are_capped_and_say_so) {
    const std::vector<std::string> all = DisplayLines("a\n\n\tb\r\nc", 10);
    CHECK(all.size() == 4);
    CHECK(all[0] == "a");
    CHECK(all[1] == " ");
    CHECK(all[2] == " b");
    CHECK(all[3] == "c");
    const std::vector<std::string> some = DisplayLines("1\n2\n3\n4\n5\n", 2);
    CHECK(some.size() == 3);
    CHECK(some[1] == "2");
    CHECK(some[2] == "[... 3 more lines, sent with the report ...]");
    CHECK(DisplayLines("", 5).empty());
}

UNIT_TEST(crash_report_retry_waits_longer_after_each_failed_try) {
    using CrashReport::DueForRetry;
    using CrashReport::GiveUpSending;
    using CrashReport::RetryDelaySeconds;
    const long long hour = 3600;
    CHECK(RetryDelaySeconds(0) == 0);
    CHECK(RetryDelaySeconds(1) == hour);
    CHECK(RetryDelaySeconds(2) == 4 * hour);
    CHECK(RetryDelaySeconds(3) == 24 * hour);
    CHECK(RetryDelaySeconds(4) == 72 * hour);
    CHECK(RetryDelaySeconds(5) == 168 * hour);
    // Never tried: due at once.
    CHECK(DueForRetry(0, 0, 1000));
    // One failed try at t: not within the hour, due at the hour.
    CHECK(!DueForRetry(1, 1000, 1000 + hour - 1));
    CHECK(DueForRetry(1, 1000, 1000 + hour));
    CHECK(!DueForRetry(3, 1000, 1000 + 23 * hour));
    // A clock set back does not hold the report.
    CHECK(DueForRetry(4, 1000000, 500));
    CHECK(!GiveUpSending(5));
    CHECK(GiveUpSending(6));
    CHECK(GiveUpSending(7));
}

UNIT_TEST(crash_report_retry_state_round_trips_and_refuses_damage) {
    using CrashReport::ParseRetryState;
    using CrashReport::RetryStateText;
    int tries = -1;
    long long lastTry = -1;
    CHECK(RetryStateText(3, 1797700000) == "3 1797700000\n");
    CHECK(ParseRetryState("3 1797700000\n", tries, lastTry));
    CHECK(tries == 3);
    CHECK(lastTry == 1797700000);
    // Missing or damaged: never tried.
    CHECK(!ParseRetryState("", tries, lastTry));
    CHECK(tries == 0);
    CHECK(lastTry == 0);
    CHECK(!ParseRetryState("x 5\n", tries, lastTry));
    CHECK(!ParseRetryState("3\n", tries, lastTry));
    CHECK(!ParseRetryState("3 \n", tries, lastTry));
    CHECK(!ParseRetryState("3 abc", tries, lastTry));
    CHECK(tries == 0);
}
