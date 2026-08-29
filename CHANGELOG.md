# Change Log

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Security
- **URLs are escaped before reaching `cmd.exe`.** The URL was previously substituted into the command line verbatim, so a crafted link such as `http://example.com/&calc.exe` executed arbitrary commands — reachable from any link clicked while BrowserSelector is the default browser. Characters invalid in URLs are now percent-encoded, shell separators that are valid in URLs (`&`, `|`, parentheses) are escaped, and a stray `%` is encoded so environment variables cannot be expanded.
- **Only `http://` and `https://` links are opened.** BrowserSelector is registered as a system-wide protocol handler, so the link it is handed is untrusted input, and `file://`, `javascript:` and its own `browserselector:` scheme previously reached the configured command unchecked. A link with any other scheme is now refused with a message naming it

### Fixed
- A `waitTime` outside the 1-10 seconds the settings window offers is brought back into range when `config.json` is read. The range was enforced by that window alone, so a hand-edited file could hand the auto-open timer a countdown of an hour, or a zero that kept it from ever starting. `defaultCommandIndex` from the same file was already validated on read
- The settings list showed only the first letter of the command marked as default (`H [` in place of `Helium [default]`), and the delete confirmation asked about that one-letter name. The project builds with `-std=c11`, where mingw follows ISO C and `%s` in a wide `swprintf` means a *narrow* string, so a wide argument printed as its first character. Every format string that takes a wide argument now uses `%ls`, including the launch-failure message, which named the command the same way
- `Utf8ToWide` and `WideToUtf8` no longer write past the end of a destination that has room for only the terminator. Asked for a zero-length output, `MultiByteToWideChar` and `WideCharToMultiByte` report the size the result would need instead of converting, and that count was used as the length actually written — so a one-unit buffer had its terminator stored several units beyond its end, and the caller was told the full string had been converted. No caller passes a buffer that small today; the guard keeps the helpers safe for ones that might
- A settings change that cannot be written to `config.json` now shows an error message instead of failing silently. Previously the change looked successful and was quietly lost on restart — reachable in practice whenever BrowserSelector sits in a folder the user cannot write to, such as `Program Files`
- A command template that wraps the placeholder in quotes — `chrome.exe "{url}"` — no longer receives a stray `^` in the URL. Caret escaping only works outside double quotes, so escaping is now chosen by where the `{url}` placeholder sits in the template; inside quotes the shell separators are already inert and are left alone
- URLs containing `&` — that is, nearly every query string — are no longer cut off at the first `&`
- Non-ASCII text survives end to end. URLs, command names and installation paths are carried as UTF-8 and converted to UTF-16 only at Windows API boundaries; previously anything outside the system code page (Cyrillic URLs, localized command names, a user folder with non-Latin characters) was mangled
- `config.json` is written atomically, so an interrupted save can no longer destroy an existing configuration
- A long command combined with a long URL is no longer silently truncated
- A negative `defaultCommandIndex` in `config.json` is rejected instead of being used as an index
- Possible crash when a key reached a button before the window finished initializing
- The default "Copy to Clipboard" command no longer copies a trailing space along with the URL (`echo {url}| clip`). Existing `config.json` files are left untouched — edit the command by hand to pick this up
- `README.md` matches the shipped program again: the clipboard command is documented as `echo {url}| clip` (with a note on why there is no space before the pipe), the example configuration shows the `defaultCommandIndex` the program actually writes, and the command-line section no longer offers a `file://` URL as an example — that scheme is now refused

### Changed
- The wait-time field in the settings window reads and writes its edit box through the wide (`W`) window-text API. The two `GetWindowTextA`/`SetWindowTextA` calls it used were the last A-variant Win32 calls in the source; the box holds digits, so nothing was ever mangled, but the project keeps to W-variants without exception so that a search for A-variant calls stays a reliable check
- Browser registration reads and writes the registry entirely through the wide (`W`) Win32 API. The two reads that decide whether BrowserSelector is the current default browser went through `RegQueryValueExA`, which is not required to NUL-terminate the data it returns and whose value type went unchecked — a `ProgId` that exactly filled the buffer would have been compared past its end. The value is now terminated at the size the registry reports and rejected unless it really is a `REG_SZ` string
- "Set as default browser" goes straight to the Windows default-apps settings page. It previously first tried an undocumented shell32 export, which on current Windows reports success without changing anything — and the code took that at its word, so the button could appear to do nothing at all
- Keyboard handling for the list and the two buttons uses the comctl32 v6 `SetWindowSubclass` API, which keeps the original window procedure per window instead of in file-scope globals
- Build: header dependencies are tracked, so editing a header rebuilds every file that includes it; `release` and `debug` are safe under `make -j`; the debug build is statically linked again
- `AGENTS.MD` trimmed from 44 KB to 12 KB. It had been a pre-implementation specification whose pasted sample code no longer matched the program — in places it showed the URL handling as it was before the injection fix — and is now a guide to the conventions and invariants that are not evident from the code itself
- CI actions moved to the Node 24 runtime (`actions/checkout` v7, `actions/upload-artifact` v7, `softprops/action-gh-release` v3)

### Removed
- `I18n_GetStringA` and the `CONFIG_FILE_NOT_FOUND` result code, neither of which had any caller. `I18n_GetStringA` converted through the current code page, which is the mangling the UTF-8 work removed

### Added
- A unit test suite, run by `make test` and by CI ahead of the release build. It covers the logic behind the defects fixed in this round: URL escaping and placeholder substitution, the UTF-8 conversion helpers, and configuration paths, parsing and validation — including regression cases for the command injection, the caret that leaked into a quoted placeholder, and the query strings cut off at the first `&`
- The executable is built on every push and pull request to `develop`/`main` and kept as a CI artifact, instead of only on release tags

## [0.2.0] - 2026-01-24

### Changed
- **BREAKING**: Simplified configuration format - removed `arguments` field, now command and arguments are combined in single `command` field
  - Old format: `{"name": "Chrome", "command": "chrome.exe", "arguments": "{url}"}`
  - New format: `{"name": "Chrome", "command": "chrome.exe {url}"}`
- Commands are now executed via `cmd.exe /c` which enables shell features like pipes and redirects
- **Updated default commands**:
  1. Copy to Clipboard - `echo {url} | clip`
  2. Chrome Incognito - `chrome.exe --incognito {url}`
  3. Firefox Profile - `firefox.exe -P default {url}`
  4. Helium - `helium.exe {url}`
- **Improved config error handling**: If config file exists but is corrupted/invalid, user is now asked whether to create new default config or exit. If config file doesn't exist, default config is created silently.

### Added
- "Copy to Clipboard" as the first command (`echo {url} | clip`)

## [0.1.2] - 2025-12-22

### Added
- Scoop package manager support and publishing guide

### Fixed
- Removed unused static variables and window class constants to eliminate compiler warnings

## [0.1.1] - 2025-12-22

### Added
- Accessibility features including keyboard navigation and screen reader support
- Auto-open timer with countdown display functionality
- Comprehensive i18n support for English, Ukrainian, German, French, Spanish, Italian, Polish, Dutch, Portuguese

### Changed
- Improved documentation clarity
- Added project logo to README

### Fixed
- Registry warning by casting GetProcAddress return value to uintptr_t
- Focus handling after window activation

## [0.1.0] - 2024-12-20

### Added
- Initial implementation of browser selector application with Windows GUI

---

## Development Notes

### Key Features Implemented
- **Accessibility**: Full keyboard navigation, screen reader support, Tab focus handling
- **Internationalization**: Support for 9 languages (English, Ukrainian, German, French, Spanish, Italian, Polish, Dutch, Portuguese)
- **Auto-open Timer**: Configurable wait time (1-10 seconds) with countdown display
- **Smart Registration**: Automatic detection of current default browser status
- **Security**: Safe string operations, proper memory management
- **Portability**: Single executable file with embedded resources
