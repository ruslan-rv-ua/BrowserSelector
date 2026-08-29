#include "executor.h"
#include "../i18n/i18n.h"
#include "../util/utf8.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <windows.h>

// cmd.exe keeps a single quoting state while parsing a command line: every
// double quote toggles it. Report whether the {url} placeholder that
// ReplaceUrlPlaceholder substitutes -- the first one -- sits inside a quoted
// region, because that decides how the URL has to be escaped.
static int PlaceholderIsQuoted(const char* command) {
    int inQuotes = 0;
    for (const char* p = command; *p; p++) {
        if (strncmp(p, "{url}", 5) == 0) return inQuotes;
        // outside quotes a caret escapes the next character, so a quote
        // following it does not toggle the state
        if (*p == '^' && !inQuotes && p[1]) {
            p++;
            continue;
        }
        if (*p == '"') inQuotes = !inQuotes;
    }
    return 0;  // no placeholder; the caller substitutes nothing
}

// The URL comes from whatever link the user clicked, so it is untrusted input
// that gets substituted into a cmd.exe command line. Neutralize it:
//  - characters that are invalid in a URL anyway ( " < > ^ ` { } space, controls)
//    are percent-encoded, which does not change the URL's meaning;
//  - cmd separators that ARE valid URL characters (& | ( )) are caret-escaped so
//    cmd.exe passes them through literally -- but only when the placeholder sits
//    outside double quotes. Inside quotes those characters are already inert and
//    a caret is an ordinary character, so a caret there would reach the launched
//    program as part of the URL;
//  - a stray % that is not part of a %XX sequence becomes %25 so cmd.exe cannot
//    expand environment variables embedded in the URL (e.g. %USERNAME%).
// Percent-encoding the double quote is what makes the quoted case safe: the URL
// cannot close the quoted region it was substituted into.
static char* EscapeUrlForCmd(const char* url, int insideQuotes) {
    size_t len = strlen(url);
    char* result = (char*)malloc(len * 3 + 1);  // worst case: every char -> %XX
    if (!result) return NULL;

    char* out = result;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)url[i];

        if (c < 0x20 || c == 0x7f) {
            continue;
        }

        switch (c) {
            case ' ': case '"': case '<': case '>':
            case '^': case '`': case '{': case '}':
                out += sprintf(out, "%%%02X", c);
                break;

            case '&': case '|': case '(': case ')':
                if (!insideQuotes) *out++ = '^';
                *out++ = (char)c;
                break;

            case '%':
                if (isxdigit((unsigned char)url[i + 1]) &&
                    isxdigit((unsigned char)url[i + 2])) {
                    *out++ = '%';  // part of a valid %XX escape, keep as-is
                } else {
                    out += sprintf(out, "%%25");
                }
                break;

            default:
                *out++ = (char)c;
                break;
        }
    }
    *out = '\0';
    return result;
}

static char* ReplaceUrlPlaceholder(const char* command, const char* url) {
    if (!url) url = "";
    
    // Find {url} placeholder
    const char* pos = strstr(command, "{url}");
    if (!pos) {
        return _strdup(command);
    }
    
    // Calculate result size
    size_t urlLen = strlen(url);
    size_t cmdLen = strlen(command);
    size_t resultSize = cmdLen - 5 + urlLen + 1;
    
    char* result = (char*)malloc(resultSize);
    if (!result) return NULL;
    
    // Copy part before {url}
    size_t prefixLen = pos - command;
    strncpy(result, command, prefixLen);
    result[prefixLen] = '\0';
    
    // Add URL
    strcat(result, url);
    
    // Add part after {url}
    strcat(result, pos + 5);
    
    return result;
}

int ExecuteCommand(const Command* command, const char* url) {
    char* safeUrl = NULL;
    if (url) {
        safeUrl = EscapeUrlForCmd(url, PlaceholderIsQuoted(command->command));
        if (!safeUrl) {
            MessageBoxW(NULL, I18n_GetStringW(IDS_MEMORY_ERROR),
                       I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
            return 0;
        }
    }

    // Replace {url} placeholder in the command string
    char* cmdLine = ReplaceUrlPlaceholder(command->command, safeUrl);
    free(safeUrl);
    if (!cmdLine) {
        MessageBoxW(NULL, I18n_GetStringW(IDS_MEMORY_ERROR),
                   I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
        return 0;
    }

    // Launch process using cmd.exe /c to support shell commands and pipes
    static const char prefix[] = "cmd.exe /c ";
    size_t fullSize = sizeof(prefix) + strlen(cmdLine);  // sizeof includes the NUL
    char* fullCmd = (char*)malloc(fullSize);
    if (!fullCmd) {
        free(cmdLine);
        MessageBoxW(NULL, I18n_GetStringW(IDS_MEMORY_ERROR),
                   I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
        return 0;
    }
    snprintf(fullCmd, fullSize, "%s%s", prefix, cmdLine);

    // The command line is UTF-8 (config strings come from cJSON, the URL from
    // the wide command line); convert it and launch via the wide API so
    // non-ASCII characters survive on any system code page.
    wchar_t* wideFullCmd = (wchar_t*)malloc(fullSize * sizeof(wchar_t));
    if (!wideFullCmd || !Utf8ToWide(fullCmd, wideFullCmd, (int)fullSize)) {
        free(wideFullCmd);
        free(fullCmd);
        free(cmdLine);
        MessageBoxW(NULL, I18n_GetStringW(IDS_MEMORY_ERROR),
                   I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
        return 0;
    }

    // Launch process
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    ZeroMemory(&pi, sizeof(pi));
    si.cb = sizeof(si);

    BOOL success = CreateProcessW(
        NULL,           // lpApplicationName
        wideFullCmd,    // lpCommandLine
        NULL,           // lpProcessAttributes
        NULL,           // lpThreadAttributes
        FALSE,          // bInheritHandles
        CREATE_NO_WINDOW,  // dwCreationFlags - hide console window
        NULL,           // lpEnvironment
        NULL,           // lpCurrentDirectory
        &si,            // lpStartupInfo
        &pi             // lpProcessInformation
    );
    DWORD lastError = GetLastError();

    if (success) {
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    } else {
        wchar_t error[1024];
        wchar_t wideCmd[MAX_COMMAND_LENGTH];
        Utf8ToWide(command->command, wideCmd, MAX_COMMAND_LENGTH);

        swprintf(error, 1024, I18n_GetStringW(IDS_LAUNCH_FAILED), wideCmd, lastError);
        MessageBoxW(NULL, error, I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
    }

    free(wideFullCmd);
    free(fullCmd);
    free(cmdLine);

    return success ? 1 : 0;
}
