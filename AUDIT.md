# Code Audit

Findings from a review of the codebase, ordered from most to least critical.
Reviewed at commit `58c2280` (develop) on 2026-08-29; the two open findings
below were added on 2026-08-29 while writing the test suite.

Each finding records where the problem is, why it matters, and a suggested
direction. Items already fixed are listed at the end so they are not
re-investigated.

---

## 1. `waitTime` is used unvalidated when read — LOW

`LoadConfig` ([`src/config/config.c`](src/config/config.c)) validates
`defaultCommandIndex` on the stated grounds that "a config edited by hand may
hold anything", but takes `waitTime` from the same file as-is. The 1–10 second
range is enforced only by the settings window
([`src/ui/settings.c`](src/ui/settings.c)), so a hand-edited `waitTime` reaches
the auto-open timer in [`src/ui/mainwindow.c`](src/ui/mainwindow.c) unchecked.

The consequence is mild — a countdown of an hour, or one that never starts —
and there is no memory-safety angle the way there is with an array index. But
the inconsistency is the kind that invites a later reader to assume the value
was already checked. `tests/test_config.c` pins the current behaviour in
`WaitTimeIsReadWithoutValidation` so a deliberate change shows up as a failing
test rather than a silent one.

**Direction:** clamp to 1–10 in `LoadConfig` next to the `defaultCommandIndex`
check, and update that test along with the `waitTime` note in `AGENTS.MD`.

## 2. The wait-time field uses the ANSI window-text API — LOW

Three calls in [`src/ui/settings.c`](src/ui/settings.c) — `GetWindowTextA` at
line 202 and `SetWindowTextA` at 208 and 213 — are the only A-variant Win32
calls left in `src/`. They read and write the wait-time edit box, whose
contents are digits, so nothing is mangled in practice and this is not a
user-visible defect.

It is still worth closing: the "W-variants only" rule in `AGENTS.MD` is easy to
follow when there are no exceptions and easy to erode once there are, and a
grep for `*A(` is how that rule gets enforced.

**Direction:** switch to `GetWindowTextW`/`SetWindowTextW` with a `wchar_t`
buffer and `_wtoi`, or read the value from the up-down control with `UDM_GETPOS`
and drop the text parsing entirely.

## Already fixed

Recorded so these are not re-reported. All are on `develop`, each in its own
branch merged with `--no-ff`; user-visible entries are also in
[`CHANGELOG.md`](CHANGELOG.md) under `[Unreleased]`.

| Finding | Commit |
|---|---|
| No automated tests in the repository | `aa857c7` |
| `Utf8ToWide`/`WideToUtf8` wrote the terminator past a destination sized for it alone | `310e568` |
| Two `IsDefaultBrowser` registry reads assumed `RegQueryValueExA` returned NUL-terminated `REG_SZ` data | `39099ad` |
| README documented a clipboard command, default index and `file://` example the program no longer uses | `862f931` |
| Wide arguments printed as a single character (`%s` in `swprintf`) | `c19b5f2` |
| URL scheme never validated; non-web links reached the command | `1753fd8` |
| Configuration save failures were silent in the settings window | `7cb25ef` |
| Window subclassing through file-scope `WNDPROC` globals | `9585cd3` |
| Dead `I18n_GetStringA` and `CONFIG_FILE_NOT_FOUND` declarations | `5543755` |
| Undocumented shell32 ordinal 144 in `SetAsDefaultBrowser` | `6333b31` |
| `AGENTS.MD` grown to 44 KB of stale specification | `07098bf` |
| Stray `debug_executor.log` in the working tree | removed, untracked |
| Caret escaping leaked into the URL when `{url}` was wrapped in quotes | `dd7ba93` |
| Command injection via URL, and silent truncation of long command lines | `298a903` |
| URLs truncated at the first `&` (every query string) | `298a903` |
| NULL dereference in the button subclass procedure | `393ee1c` |
| Unbounded `strcpy`/`strcat` in `GetConfigPath` | `7fed898` |
| Non-atomic `config.json` write; unchecked serialization and write results | `7fed898` |
| Negative `defaultCommandIndex` accepted from the configuration | `7fed898` |
| Trailing space copied by the default clipboard command | `7fed898` |
| Non-ASCII URLs, command names and paths mangled by the ANSI code path | `ba6e13d` |
| Command string truncated into a `MAX_PATH` buffer in the launch-failure message | `ba6e13d` |
| No CI build outside release tags | `9ab18d2` |
| Makefile: no header dependency tracking, racy `-j`, non-static debug build | `773c446` |
| GitHub Actions still on the deprecated Node 20 runtime | `2e5e239` |
