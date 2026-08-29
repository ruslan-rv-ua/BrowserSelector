# Code Audit

Findings from a review of the codebase, ordered from most to least critical.
Reviewed at commit `58c2280` (develop) on 2026-08-29.

Each finding records where the problem is, why it matters, and a suggested
direction. Items already fixed are listed at the end so they are not
re-investigated.

---

## 1. Configuration save failures are silent — HIGH

**Where:** [`src/ui/settings.c`](src/ui/settings.c) — all eight `SaveConfig` call
sites (lines 207, 226, 249, 261, 294, 309, 321, 333) discard the return value.

`SaveConfig` reports success or failure, but no caller looks. Writing is now
atomic, so a failed write can no longer corrupt an existing `config.json` — but
when the write cannot happen at all the user is told nothing and only discovers
the loss after a restart.

This is reachable in practice: the configuration lives next to the executable, so
installing into `Program Files` (or any directory the user cannot write) makes
every settings change silently ineffective.

**Direction:** check the result and surface a message. Longer term, decide the
storage policy deliberately — either keep the portable layout and fail loudly
when the directory is not writable, or fall back to `%APPDATA%` when it is not.

---

## 2. URL scheme is never validated — HIGH

**Where:** [`src/main.c:16`](src/main.c#L16) (`GetUrlArgument`), consumed by
[`src/executor/executor.c:116`](src/executor/executor.c#L116)

The first command-line argument is accepted as-is. Nothing checks that it is an
`http` or `https` URL, so `file://`, `javascript:` and the application's own
`browserselector:` scheme all flow through to the configured command.

Escaping (already in place) removes the command-injection consequence, which
is why this is hardening rather than an active vulnerability. But a defence in
depth belongs here: this program is registered as a system-wide protocol handler,
so the argument is attacker-influenced by design.

**Direction:** validate the scheme before use and reject anything that is not
`http://` or `https://`, with a visible message rather than a silent exit.

---

## 3. README no longer matches the code — MEDIUM

**Where:** [`README.md:160`](README.md#L160) and [`README.md:188`](README.md#L188)

Both still document the clipboard command as `echo {url} | clip`. The space before
the pipe was removed from the default configuration because `echo` copied it into
the clipboard along with the URL; the current default is `echo {url}| clip`.

**Direction:** update both occurrences, and re-check the surrounding examples
against the shipped `config.json` while there. The
`powershell -Command "Write-Output {url}"` example on
[`README.md:191`](README.md#L191) is correct again now that escaping is
quote-aware.

---

## 4. Unsafe registry read in `IsDefaultBrowser` — MEDIUM

**Where:** [`src/registry/registry.c:194`](src/registry/registry.c#L194) and
[`src/registry/registry.c:206`](src/registry/registry.c#L206)

`RegQueryValueExA` is not required to NUL-terminate the data it returns for a
`REG_SZ` value, and the returned type is not checked. If the stored `ProgId` ever
filled `currentDefault[256]` exactly, the following `strcmp` would read past the
buffer.

The probability is low — `ProgId` values are short and Windows writes them — but
the guarantee is missing rather than merely unlikely.

These two reads are also the last ANSI registry calls left: writes were moved to
the wide API when UTF-8 handling landed, so the module is now inconsistent.

**Direction:** move both reads to `RegQueryValueExW`, verify the returned type is
`REG_SZ`, and terminate the buffer explicitly using the returned size.

---

## 5. No automated tests — MEDIUM

There are no tests in the repository. Every defect fixed in this round lived in
pure, GUI-free logic that is straightforward to test directly:

- `EscapeUrlForCmd` and `ReplaceUrlPlaceholder` ([`src/executor/executor.c`](src/executor/executor.c))
- `Utf8ToWide` / `WideToUtf8` ([`src/util/utf8.h`](src/util/utf8.h))
- `GetConfigPath`, and configuration parsing and validation ([`src/config/config.c`](src/config/config.c))

Tests covering exactly these cases were written and run while fixing the bugs, but
they lived outside the repository and are gone — including the ones that caught the
quoted-placeholder escaping regression, which is exactly the kind of defect a
committed suite would stop from recurring.

**Direction:** add a small test executable built by a `make test` target and run by
the existing CI workflow. No framework is needed — a `main` that asserts and
returns non-zero is enough for logic at this scale.

---

## 6. Minor items — LOW

- **Window subclassing via global `WNDPROC` pointers**
  ([`src/ui/mainwindow.c:20-22`](src/ui/mainwindow.c#L20-L22)). The comctl32 v6
  `SetWindowSubclass` / `RemoveWindowSubclass` pair carries per-window state and
  removes the need for file-scope globals.
- **Dead declarations**: `I18n_GetStringA` ([`src/i18n/i18n.h:107`](src/i18n/i18n.h#L107))
  has no callers, and `CONFIG_FILE_NOT_FOUND` ([`src/config/config.h:14`](src/config/config.h#L14))
  is never returned — a missing file is created silently instead.
- **Undocumented shell32 ordinal 144**
  ([`src/registry/registry.c:231`](src/registry/registry.c#L231)) is used to open
  the default-application dialog. It is unsupported and may disappear; the
  `ms-settings:defaultapps` fallback below it is the reliable path.
- **`AGENTS.MD` is 44 KB**, which is a large amount of context to load for every
  agent session. Worth trimming to what is still accurate and load-bearing.
- **`debug_executor.log`** sits in the working tree. It is covered by
  `.gitignore`, so it is untracked, but it serves no purpose.

---

## Already fixed

Recorded so these are not re-reported. All are on `develop`, each in its own
branch merged with `--no-ff`; user-visible entries are also in
[`CHANGELOG.md`](CHANGELOG.md) under `[Unreleased]`.

| Finding | Commit |
|---|---|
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
