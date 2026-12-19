// ============================================================================
// src/diag/crash_report.h -- "the last run crashed: send the report?"
// ============================================================================
// NOT RETAIL, and not an extension row (maintainer ruling 2026-12-19): plain diagnostics code. A
// crash or a hang used to end with the player finding standalone_crash.log and sending it by hand.
// Now the NEXT start offers to send it:
//
//   boot      CaptureLastRun (src/app/main.cpp, before CrashHandler_OpenLog truncates the log):
//             a crash or hang log left by the last run becomes standalone_report_pending.txt, the
//             report (crash_report_rules.h has its text). Then this run's own
//             standalone_run_info.txt is written, the header of a report about THIS run.
//   the menu  CrashReportDialog (src/game/Dialog/crashreportdialog.cpp) shows the report and asks:
//             Send, Don't send, Never ask again, Reset settings.
//   Send      one HTTPS POST of exactly the text shown (Platform::Net::HttpsPost) on a detached
//             thread, to the project's receiver (tools/crash_report_worker/), which files it in a
//             private issue tracker. The report moves to standalone_report_outbox.txt first and is
//             deleted once the receiver has it. Not sent (no network, a timeout): the player is
//             not told and not asked again; later starts try again by themselves, further apart
//             each time (RetryUnsent), and give the report up after six failed tries.
//
// NOTHING IS SENT WITHOUT THE PLAYER PRESSING SEND, each time. The report holds no name, no
// address and no machine id: the user's name is taken out of every path (ScrubUserNames), and the
// request carries the report and "OpenBA/<version>" as its User-Agent, nothing else.
//
// WHAT IS KEPT (settings.cfg):
//   CrashReportNever   true after "Never ask again": no prompt, no capture. Delete the line (or set
//                      it to false) to be asked again.
//
// AN UNATTENDED RUN (the gate, the stress town, any harness: Unattended below) neither captures
// nor prompts: a modal prompt would block it, and its crashes are read from the logs.
// ============================================================================
#pragma once

#include <string>

namespace CrashReport {

// src/app/main.cpp, main thread, after OptionsInit and before CrashHandler_OpenLog: the banner's
// "boot" step. Plain C file calls only (no engine yet).
void CaptureLastRun();

// A line added to this run's standalone_run_info.txt once it is known ("Renderer", "vulkan").
void NoteRunDetail(const char* key, const char* value);

// Whether the main menu should show the prompt: a report is pending, the run is attended, the
// player has not said "never" and the prompt was not already shown in this process.
bool ShouldPrompt();
// The prompt opened (or could not be built): not again in this process.
void MarkPrompted();

// The pending report's text, "" when there is none.
const std::string& Text();

// The main menu, once per process, in an attended run: a report the player sent earlier that did
// not arrive is tried again when its wait is over (crash_report_rules.h: 1 hour, 4 hours, 1 day,
// 3 days, a week; dropped after 6 failed tries). Silent: no prompt, no message either way.
void RetryUnsent();

// The player's answers.
void Send();              // the report moves to the outbox and the POST starts
void Discard();           // "Don't send": the file is deleted
void NeverAskAgain();     // CrashReportNever = true, and the file is deleted
// "Reset settings": the launcher's own one-shot (Launcher ResetSettings, engine_platform.cpp), so
// the next start rebuilds the video, sound and input settings from their defaults.
void RequestSettingsReset();

}  // namespace CrashReport
