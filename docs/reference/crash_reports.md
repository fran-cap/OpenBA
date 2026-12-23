# Crash reports

Not retail, and not an extension row: plain diagnostics code (`src/diag/crash_report.h`).

## What the player sees

After a run that crashed or hung, the next start's main menu asks "Send a crash report?". The
dialog shows the whole report and offers:

| Control | Effect |
|---|---|
| Send | one HTTPS POST of exactly the text shown; the report is deleted once the receiver took it. If it could not be sent (no network, a timeout) the player is not told and not asked again: later starts try again by themselves after 1 hour, 4 hours, 1 day, 3 days and then a week, and the report is dropped after six failed tries |
| Don't send | the report is deleted; another crash asks again |
| Never ask | the report is deleted and `CrashReportNever=true` goes into `settings.cfg`; removing that line brings the prompt back |
| Reset settings to default (check box) | with any of the three answers: the launcher's own reset (`LauncherResetSettings`), so the next start rebuilds the video, sound and control settings; extensions keep their toggles |

Nothing is sent without Send being pressed, each time.

## What a report holds

The header (kind, OpenBA version, commit, build date, platform, renderer) and the crash or hang log
of the run: the version again (a log is also attached by hand), registers, module + offset frames,
the allocator's dump, and a `Context:` line where the code that faulted left one (`src/diag/crash_context.h`:
the templates, map cells and component types it was looking at). The user's name is taken out
of every path (`<user>`). No name, no machine id, no save, no settings. The request carries the
report and `OpenBA/<version>` as its User-Agent. The receiver uses the sender's address only to
limit the rate and does not store or log it.

## Files (the run directory, beside the logs)

| File | Written | Holds |
|---|---|---|
| `standalone_run_info.txt` | every boot | this run's header lines, read by the next start as the header of a report about this run |
| `standalone_report_pending.txt` | a boot that finds a crash or hang log from the last run | the report, until Send or a decline |
| `standalone_report_outbox.txt`, `.state` | Send | the report until the receiver has it, and the count and time of its failed tries |

An unattended run (the gate, the stress town, any harness flag) neither captures nor prompts.

## Where reports go

`tools/crash_report_worker/` (a Cloudflare Worker, README alongside) files each report in the
private repository named by its `GITHUB_REPO` secret: one issue per fingerprint (kind, version, commit,
platform, the first six frames), a "Seen again" comment for each repeat.

## Reading one

The frames are `OpenBA.exe + 0x<offset>`. The Windows and Linux release packages ship the exe
with its symbol table, so `tools/symbolize.py <the released exe> --log <report>` names them; use
the exe of the version and commit in the report's header.

The Android apk carries a stripped `libmain.so`. The Release workflow keeps the unstripped one as
its `symbols-android` artifact and, with the `SYMBOLS_REPO_TOKEN` secret set, attaches it to a
release of the same tag in the private reports repository (never to the public release);
`docs/android/README.md` has the `addr2line` line for a `libmain.so + 0x<offset>` frame.
