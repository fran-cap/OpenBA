# LARGEPAGES hand-in: ext.large_pages

The engine heap on 2 MB pages, where the system gives them. Class A, next start, **default OFF**, Optional tab.
Base `a5c339de3`. It joins two experiments: `perf/placement-arena-2mb` (Windows) and `perf/placement-thp-posix`.

**Why a row and not platform code (the user's ruling).** Whether the pages can be had depends on the system, and
on Windows they cost the player memory. **Why class A.** No block, tag, offset within the heap or byte handed out
changes, so there is no sim effect and nothing is saved (DESIGN.md section 2). Addresses themselves differ from run
to run already.

## 1. What each platform answers

| platform | what it does | when it is not in effect |
|---|---|---|
| Windows | the first 192 MB of the heap's 512 MB range on 2 MB pages, committed at boot, not pageable; the rest as before | `no-permission`: the account lacks `SeLockMemoryPrivilege`; `unsupported`: no `VirtualAlloc2` (before Windows 10 1803); `none-free`: no contiguous memory |
| Linux | each heap range on a 2 MB boundary with `madvise(MADV_HUGEPAGE)`, committed in 2 MB steps | `unsupported`: the kernel setting is `never`, or base pages are not 4 KB, or `madvise` refuses; `none-free`: asked, but the kernel's count is 0 |
| Android | the Linux code | the same; many kernels are built without transparent huge pages, or have 16 KB pages |
| macOS | nothing | always `unsupported` |

On Linux and Android "in effect" is what the kernel counts (`AnonHugePages` of the heap's mapping in
`/proc/self/smaps`), not that the request was accepted.

On Windows the game switches on a right the account already holds, for the length of one call, and switches it off
again. It never asks for elevation and never grants the right.

## 2. How the switch reaches the allocator

1. `Engine::Startup`'s first statement reserves the heap, before there is a command line map or a settings map. So
   `Game::RunGameMain` calls `Ext::LargePages::Boot(cmdLine)` just before it.
2. `Boot` reads settings.cfg with `IO::SettingsStore` (no engine allocator needed; `sys.cpu_limit` is read the same way)
   and resolves it with `Ext::Resolve`: the command line's `/profile`, then `profile`, then `ext.large_pages`.
3. Row on: `Platform::LargePages::Request` installs a second seam table over `g_plat`. **Row off: nothing is
   installed.** The plain table and its functions are main's, unedited; the only new work is one read of settings.cfg.
4. `Ext::InitFromSettings` prints one line, `[LargePages] requested: active` (or the reason), when the row is on.

A `/profile` inside `<root>cmd.txt` is not seen by `Boot`: the engine reads that file later, from the heap.

## 3. What the player sees

Row "Large memory pages". Its state line, in place of Enabled / Disabled:

| check box | heap now | state line |
|---|---|---|
| on | not asked for | Enabled from the next start |
| on | large pages | Enabled, in effect |
| on | refused | Not in effect: no permission / not supported / none available |
| off | large pages | Disabled from the next start |
| off | anything else | Disabled |

For a refusal the check box's tool tip says why.

## 4. Measured, on the two experiments

Not measured again on this branch: the page code is the same, moved behind the hook.

- Windows, stress town, 50x: update -3.2%, the sim identical in every mode. Cost: 192 MB not pageable, about 55 ms of boot.
- Linux 6.18 cloud VM, no game data: the heap got huge pages for all of it; a tick-like walk was 3% faster when loads
  overlap and 9% faster when each waits for the last. Hand-in: `CLOUD_LINUX_20261229.md` on `perf2/cloud-linux`.
- **The cause is not confirmed.** Fewer DTLB misses is the expectation; no counter run has shown it.

## 5. Exactness

`ext_large_pages_every_handed_byte_is_the_same`: the real allocator over the game's 512 MB range, a seeded script that
crosses the 192 MB boundary. Offset and content hash of every block, and the final commit mark, equal the plain
table's, with the row alone and with `ext.heap_slack`. On the build machine the state was `active`, so this ran on
real 2 MB pages.

## 6. Windows Defender

A stripped test exe with the Windows change was quarantined as `Trojan:Win32/Bearfoos.A!ml`, a machine-learning verdict. A
sibling that differed only in the privilege's name string was not flagged. That the `SeLockMemoryPrivilege` /
`AdjustTokenPrivileges` pattern is the trigger is a guess, not proven. Nothing here hides the strings. The code is in
the exe whether the row is on or off, so a verdict would reach every player. The scan of this branch's perf exe:

| file | `MpCmdRun -Scan -ScanType 3 -DisableRemediation`, engine 1.1.26110.12, signatures 1.469.15.0 |
|---|---|
| `build/cmake-perf/OpenBA.exe` as built | found no threats |
| the same exe stripped | found no threats |

That is one build on one signature version: another build's bytes can get another verdict.

## 7. Open

- The game was not started on this branch: the dialog row, the state line and the tool tip need a look, and the gate and
  the resave check have to run.
- The Linux and Android code was compiled (NDK clang) but not run in this form; the macOS stub was not compiled. CI covers both.
- A release exe has to be scanned before it ships.
