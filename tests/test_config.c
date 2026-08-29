#include <windows.h>

#include "../src/config/config.h"
#include "../src/util/utf8.h"
#include "test.h"

#include <stdio.h>
#include <string.h>

// config.c is linked in rather than included: every function these tests need
// is already part of its public interface.

// ---------------------------------------------------------------------------
// Temporary directories
//
// LoadConfig and SaveConfig derive config.json from the executable path and go
// through the filesystem, so these tests need a real directory. Each case gets
// its own, named after the case and the process id so a parallel or
// interrupted run cannot collide with it.
// ---------------------------------------------------------------------------

typedef struct {
    wchar_t directory[MAX_PATH];
    char exePath[UTF8_PATH_SIZE];  // UTF-8, the form LoadConfig expects
} TestDir;

static void PathInDirectory(const TestDir* dir, const wchar_t* name, wchar_t* out) {
    swprintf(out, MAX_PATH, L"%ls\\%ls", dir->directory, name);
}

static void RemoveTestDir(TestDir* dir) {
    wchar_t path[MAX_PATH];
    PathInDirectory(dir, L"config.json", path);
    DeleteFileW(path);
    PathInDirectory(dir, L"config.json.tmp", path);
    DeleteFileW(path);
    RemoveDirectoryW(dir->directory);
}

// `label` becomes part of the directory name, so it may be non-ASCII: that is
// how the tests reach the wide-path handling in OpenUtf8Path.
static int MakeTestDir(TestDir* dir, const wchar_t* label) {
    wchar_t tempRoot[MAX_PATH];
    DWORD length = GetTempPathW(MAX_PATH, tempRoot);
    if (length == 0 || length >= MAX_PATH) return 0;

    swprintf(dir->directory, MAX_PATH, L"%lsbrowserselector-test-%ls-%lu",
             tempRoot, label, GetCurrentProcessId());

    RemoveTestDir(dir);  // leftovers from a run that was interrupted
    if (!CreateDirectoryW(dir->directory, NULL)) return 0;

    wchar_t exePathWide[MAX_PATH];
    PathInDirectory(dir, L"BrowserSelector.exe", exePathWide);
    return WideToUtf8(exePathWide, dir->exePath, UTF8_PATH_SIZE) > 0;
}

static int WriteConfigFile(const TestDir* dir, const char* json) {
    wchar_t path[MAX_PATH];
    PathInDirectory(dir, L"config.json", path);

    FILE* file = _wfopen(path, L"wb");
    if (!file) return 0;
    int written = fputs(json, file) >= 0;
    return fclose(file) == 0 && written;
}

static int FileExistsInDir(const TestDir* dir, const wchar_t* name) {
    wchar_t path[MAX_PATH];
    PathInDirectory(dir, name, path);
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

// ---------------------------------------------------------------------------
// GetConfigPath
// ---------------------------------------------------------------------------

static void ConfigSitsBesideTheExecutable(void) {
    char path[UTF8_PATH_SIZE];

    GetConfigPath("C:\\apps\\BrowserSelector\\BrowserSelector.exe", path);
    CHECK_STR(path, "C:\\apps\\BrowserSelector\\config.json");

    GetConfigPath("C:\\BrowserSelector.exe", path);
    CHECK_STR(path, "C:\\config.json");
}

static void BareExecutableNameYieldsBareConfigName(void) {
    char path[UTF8_PATH_SIZE];
    // No directory separator: only a relative name can be produced, and the
    // program is launched by Windows with a full path in practice.
    GetConfigPath("BrowserSelector.exe", path);
    CHECK_STR(path, "config.json");

    // Only backslashes count as separators, which is what Windows hands over.
    GetConfigPath("C:/apps/BrowserSelector.exe", path);
    CHECK_STR(path, "config.json");
}

static void NonAsciiDirectoriesArePreservedByteForByte(void) {
    char path[UTF8_PATH_SIZE];
    // "C:\" followed by U+043F U+0430 U+043F U+043A U+0430 and the executable.
    GetConfigPath("C:\\\xD0\xBF\xD0\xB0\xD0\xBF\xD0\xBA\xD0\xB0\\app.exe", path);
    CHECK_STR(path, "C:\\\xD0\xBF\xD0\xB0\xD0\xBF\xD0\xBA\xD0\xB0\\config.json");
}

static void OverlongExecutablePathIsTruncatedNotOverflowed(void) {
    // A path longer than the destination used to be copied with strcpy/strcat.
    // The result now has to stay inside UTF8_PATH_SIZE and leave the bytes
    // after it alone.
    char exePath[UTF8_PATH_SIZE * 2];
    memset(exePath, 'a', sizeof(exePath));
    exePath[0] = 'C';
    exePath[1] = ':';
    exePath[2] = '\\';
    // The last nine bytes: a separator, a name, and the terminator.
    memcpy(exePath + sizeof(exePath) - 9, "\\app.exe", 9);

    struct {
        char path[UTF8_PATH_SIZE];
        char canary[16];
    } destination;
    memset(destination.canary, 'Z', sizeof(destination.canary));

    GetConfigPath(exePath, destination.path);

    CHECK(strlen(destination.path) < UTF8_PATH_SIZE);
    for (size_t i = 0; i < sizeof(destination.canary); i++) {
        CHECK_INT(destination.canary[i], 'Z');
    }
}

// ---------------------------------------------------------------------------
// Defaults
// ---------------------------------------------------------------------------

static void MissingConfigIsCreatedFromDefaults(void) {
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"defaults"))) return;

    Configuration config;
    // A missing file is not an error: it is created and read back.
    CHECK_INT(LoadConfig(dir.exePath, &config), CONFIG_OK);
    CHECK(FileExistsInDir(&dir, L"config.json"));

    // These are the defaults README.md documents; changing one means changing
    // the documentation in the same commit.
    CHECK_INT(config.commandCount, 4);
    CHECK_INT(config.settings.waitTime, 10);
    CHECK_INT(config.settings.defaultCommandIndex, 3);

    if (config.commandCount == 4) {
        CHECK_STR(config.commands[0].name, "Copy to Clipboard");
        // No space before the pipe: echo would copy it along with the URL.
        CHECK_STR(config.commands[0].command, "echo {url}| clip");
        CHECK_STR(config.commands[1].command, "chrome.exe --incognito {url}");
        CHECK_STR(config.commands[2].command, "firefox.exe -P default {url}");
        CHECK_STR(config.commands[3].name, "Helium");
    }

    RemoveTestDir(&dir);
}

// ---------------------------------------------------------------------------
// Parsing failures
// ---------------------------------------------------------------------------

static void MalformedJsonIsReportedNotGuessedAt(void) {
    // The distinction matters: main.c offers to rewrite the file only for a
    // parse error, so a corrupt config must not read as an empty one.
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"malformed"))) return;

    Configuration config;

    CHECK(WriteConfigFile(&dir, "{ this is not json"));
    CHECK_INT(LoadConfig(dir.exePath, &config), CONFIG_PARSE_ERROR);

    CHECK(WriteConfigFile(&dir, ""));
    CHECK_INT(LoadConfig(dir.exePath, &config), CONFIG_PARSE_ERROR);

    RemoveTestDir(&dir);
}

// ---------------------------------------------------------------------------
// Validation of values read from the file
// ---------------------------------------------------------------------------

static int LoadFromJson(TestDir* dir, const char* json, Configuration* config) {
    if (!WriteConfigFile(dir, json)) return CONFIG_READ_ERROR;
    return LoadConfig(dir->exePath, config);
}

static const char* kTwoCommands =
    "{\"settings\":{\"defaultCommandIndex\":%d,\"waitTime\":%d},"
    "\"commands\":["
    "{\"name\":\"One\",\"command\":\"one.exe {url}\"},"
    "{\"name\":\"Two\",\"command\":\"two.exe {url}\"}]}";

static void OutOfRangeDefaultIndexFallsBackToTheFirstCommand(void) {
    // config.json is a plain text file the user may edit, so the index it
    // holds is used to subscript an array and cannot be trusted.
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"index"))) return;

    Configuration config;
    char json[512];

    snprintf(json, sizeof(json), kTwoCommands, -1, 10);
    CHECK_INT(LoadFromJson(&dir, json, &config), CONFIG_OK);
    CHECK_INT(config.settings.defaultCommandIndex, 0);

    snprintf(json, sizeof(json), kTwoCommands, 2, 10);  // one past the last
    CHECK_INT(LoadFromJson(&dir, json, &config), CONFIG_OK);
    CHECK_INT(config.settings.defaultCommandIndex, 0);

    snprintf(json, sizeof(json), kTwoCommands, 1, 10);  // in range, kept
    CHECK_INT(LoadFromJson(&dir, json, &config), CONFIG_OK);
    CHECK_INT(config.settings.defaultCommandIndex, 1);

    RemoveTestDir(&dir);
}

// config.json is a plain text file the user may edit, and the 1-10 second
// range is otherwise enforced only by the settings dialog, so a value from
// the file reaches the auto-open timer.
static void OutOfRangeWaitTimeIsClampedToTheOfferedRange(void) {
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"waittime"))) return;

    Configuration config;
    char json[512];

    snprintf(json, sizeof(json), kTwoCommands, 0, 3600);
    CHECK_INT(LoadFromJson(&dir, json, &config), CONFIG_OK);
    CHECK_INT(config.settings.waitTime, 10);

    snprintf(json, sizeof(json), kTwoCommands, 0, 0);  // no countdown at all
    CHECK_INT(LoadFromJson(&dir, json, &config), CONFIG_OK);
    CHECK_INT(config.settings.waitTime, 1);

    snprintf(json, sizeof(json), kTwoCommands, 0, -5);
    CHECK_INT(LoadFromJson(&dir, json, &config), CONFIG_OK);
    CHECK_INT(config.settings.waitTime, 1);

    snprintf(json, sizeof(json), kTwoCommands, 0, 4);  // in range, kept
    CHECK_INT(LoadFromJson(&dir, json, &config), CONFIG_OK);
    CHECK_INT(config.settings.waitTime, 4);

    RemoveTestDir(&dir);
}

static void MissingSettingsFallBackToDefaults(void) {
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"nosettings"))) return;

    Configuration config;
    CHECK_INT(LoadFromJson(&dir,
        "{\"commands\":[{\"name\":\"One\",\"command\":\"one.exe {url}\"}]}",
        &config), CONFIG_OK);
    CHECK_INT(config.settings.waitTime, 10);
    CHECK_INT(config.settings.defaultCommandIndex, 0);
    CHECK_INT(config.commandCount, 1);

    RemoveTestDir(&dir);
}

static void IncompleteCommandEntriesAreSkipped(void) {
    // An entry has to carry both strings to be usable; anything else would
    // reach the list as an empty row.
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"entries"))) return;

    Configuration config;
    CHECK_INT(LoadFromJson(&dir,
        "{\"commands\":["
        "{\"name\":\"No command\"},"
        "{\"command\":\"no-name.exe {url}\"},"
        "{\"name\":42,\"command\":\"not-a-string.exe\"},"
        "{\"name\":\"Good\",\"command\":\"good.exe {url}\"}]}",
        &config), CONFIG_OK);

    CHECK_INT(config.commandCount, 1);
    if (config.commandCount == 1) {
        CHECK_STR(config.commands[0].name, "Good");
    }

    RemoveTestDir(&dir);
}

static void CommandCountIsCappedAtMaxCommands(void) {
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"maxcommands"))) return;

    // Ten more entries than the fixed-size array can hold.
    char json[8192];
    int used = snprintf(json, sizeof(json), "{\"commands\":[");
    for (int i = 0; i < MAX_COMMANDS + 10; i++) {
        used += snprintf(json + used, sizeof(json) - (size_t)used,
                         "%s{\"name\":\"C%d\",\"command\":\"c%d.exe {url}\"}",
                         i ? "," : "", i, i);
    }
    snprintf(json + used, sizeof(json) - (size_t)used, "]}");

    Configuration config;
    CHECK_INT(LoadFromJson(&dir, json, &config), CONFIG_OK);
    CHECK_INT(config.commandCount, MAX_COMMANDS);

    RemoveTestDir(&dir);
}

static void OverlongStringsAreTruncatedAndTerminated(void) {
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"overlong"))) return;

    char json[2048];
    int used = snprintf(json, sizeof(json), "{\"commands\":[{\"name\":\"");
    for (int i = 0; i < MAX_NAME_LENGTH + 50; i++) json[used++] = 'n';
    used += snprintf(json + used, sizeof(json) - (size_t)used, "\",\"command\":\"");
    for (int i = 0; i < MAX_COMMAND_LENGTH + 50; i++) json[used++] = 'c';
    snprintf(json + used, sizeof(json) - (size_t)used, "\"}]}");

    Configuration config;
    CHECK_INT(LoadFromJson(&dir, json, &config), CONFIG_OK);
    CHECK_INT(config.commandCount, 1);
    if (config.commandCount == 1) {
        CHECK_INT(strlen(config.commands[0].name), MAX_NAME_LENGTH - 1);
        CHECK_INT(strlen(config.commands[0].command), MAX_COMMAND_LENGTH - 1);
    }

    RemoveTestDir(&dir);
}

// ---------------------------------------------------------------------------
// Saving
// ---------------------------------------------------------------------------

static void SavedConfigurationReadsBackUnchanged(void) {
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"roundtrip"))) return;

    Configuration saved;
    saved.settings.defaultCommandIndex = 1;
    saved.settings.waitTime = 7;
    saved.commandCount = 2;
    strcpy(saved.commands[0].name, "Plain");
    strcpy(saved.commands[0].command, "plain.exe \"{url}\"");
    // U+041F U+0435 U+0440 U+0435 U+043A U+043B U+0430 U+0434 as UTF-8: a
    // command name outside any single-byte code page.
    strcpy(saved.commands[1].name,
           "\xD0\x9F\xD0\xB5\xD1\x80\xD0\xB5\xD0\xBA\xD0\xBB\xD0\xB0\xD0\xB4");
    strcpy(saved.commands[1].command, "echo {url}| clip");

    CHECK(SaveConfig(dir.exePath, &saved));

    Configuration loaded;
    CHECK_INT(LoadConfig(dir.exePath, &loaded), CONFIG_OK);
    CHECK_INT(loaded.settings.defaultCommandIndex, 1);
    CHECK_INT(loaded.settings.waitTime, 7);
    CHECK_INT(loaded.commandCount, 2);
    if (loaded.commandCount == 2) {
        CHECK_STR(loaded.commands[0].name, saved.commands[0].name);
        CHECK_STR(loaded.commands[0].command, saved.commands[0].command);
        CHECK_STR(loaded.commands[1].name, saved.commands[1].name);
        CHECK_STR(loaded.commands[1].command, saved.commands[1].command);
    }

    RemoveTestDir(&dir);
}

static void SavingLeavesNoTemporaryFileBehind(void) {
    // The write goes to config.json.tmp and is renamed over the target, so a
    // failure mid-write cannot destroy the existing file. A successful save
    // must not leave the temporary copy in the user's folder.
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"atomic"))) return;

    Configuration config;
    CHECK_INT(LoadConfig(dir.exePath, &config), CONFIG_OK);
    CHECK(SaveConfig(dir.exePath, &config));

    CHECK(FileExistsInDir(&dir, L"config.json"));
    CHECK(!FileExistsInDir(&dir, L"config.json.tmp"));

    RemoveTestDir(&dir);
}

static void NonAsciiInstallationPathIsUsable(void) {
    // fopen would take this path through the system code page and fail on any
    // machine whose code page does not cover it; config.c goes through _wfopen.
    // The directory name is U+043F U+0430 U+043F U+043A U+0430.
    TestDir dir;
    if (!CHECK(MakeTestDir(&dir, L"\u043F\u0430\u043F\u043A\u0430"))) return;

    Configuration config;
    CHECK_INT(LoadConfig(dir.exePath, &config), CONFIG_OK);
    CHECK_INT(config.commandCount, 4);
    CHECK(FileExistsInDir(&dir, L"config.json"));

    config.settings.waitTime = 5;
    CHECK(SaveConfig(dir.exePath, &config));
    CHECK_INT(LoadConfig(dir.exePath, &config), CONFIG_OK);
    CHECK_INT(config.settings.waitTime, 5);

    RemoveTestDir(&dir);
}

void RunConfigTests(void) {
    printf("-- config\n");
    ConfigSitsBesideTheExecutable();
    BareExecutableNameYieldsBareConfigName();
    NonAsciiDirectoriesArePreservedByteForByte();
    OverlongExecutablePathIsTruncatedNotOverflowed();
    MissingConfigIsCreatedFromDefaults();
    MalformedJsonIsReportedNotGuessedAt();
    OutOfRangeDefaultIndexFallsBackToTheFirstCommand();
    OutOfRangeWaitTimeIsClampedToTheOfferedRange();
    MissingSettingsFallBackToDefaults();
    IncompleteCommandEntriesAreSkipped();
    CommandCountIsCappedAtMaxCommands();
    OverlongStringsAreTruncatedAndTerminated();
    SavedConfigurationReadsBackUnchanged();
    SavingLeavesNoTemporaryFileBehind();
    NonAsciiInstallationPathIsUsable();
}
