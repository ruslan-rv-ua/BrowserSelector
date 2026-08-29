# Code Audit

Findings from a review of the codebase, ordered from most to least critical.
Reviewed at commit `58c2280` (develop) on 2026-08-29.

There are no open findings. Each finding records where the problem is, why it
matters, and a suggested direction; fixed items move to the table below so they
are not re-investigated.

---

## Already fixed

Recorded so these are not re-reported. All are on `develop`, each in its own
branch merged with `--no-ff`; user-visible entries are also in
[`CHANGELOG.md`](CHANGELOG.md) under `[Unreleased]`.

| Finding | Commit |
|---|---|
| The wait-time field read and wrote its edit box through the ANSI window-text API | `4f53b12` |
| `waitTime` was read from `config.json` without the 1-10 range check the settings window applies | `514df02` |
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
