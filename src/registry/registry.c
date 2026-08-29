#include "registry.h"
#include "../i18n/i18n.h"
#include "../config/config.h"
#include "../util/utf8.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <shlobj.h>
#include <windows.h>

#define APP_NAME "BrowserSelector"
#define APP_DESC "Browser Selector"

// Wide spelling of a narrow literal, so a key or value name below keeps a
// single definition while the W registry API still gets the UTF-16 it expects.
#define AS_WIDE_(s) L##s
#define AS_WIDE(s) AS_WIDE_(s)

// subKey/valueName are ASCII constants; value may contain the exe path,
// which is UTF-8 — write through the wide API so non-ASCII paths land in
// the registry intact.
static BOOL SetRegistryValue(HKEY hKey, const char* subKey, const char* valueName, const char* value) {
    wchar_t wideSubKey[256];
    wchar_t wideValueName[64];
    wchar_t wideValue[MAX_PATH + 64];

    if (!Utf8ToWide(subKey, wideSubKey, 256)) {
        return FALSE;
    }
    if (valueName && *valueName) {
        if (!Utf8ToWide(valueName, wideValueName, 64)) {
            return FALSE;
        }
    }
    Utf8ToWide(value, wideValue, MAX_PATH + 64);  // value may legitimately be ""

    HKEY hSubKey;
    LONG result = RegCreateKeyExW(hKey, wideSubKey, 0, NULL,
                                   REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hSubKey, NULL);
    if (result != ERROR_SUCCESS) {
        return FALSE;
    }

    result = RegSetValueExW(hSubKey, (valueName && *valueName) ? wideValueName : NULL,
                            0, REG_SZ, (const BYTE*)wideValue,
                            (DWORD)((wcslen(wideValue) + 1) * sizeof(wchar_t)));
    RegCloseKey(hSubKey);

    return result == ERROR_SUCCESS;
}

static BOOL DeleteRegistryKey(HKEY hKey, const char* subKey) {
    wchar_t wideSubKey[256];

    if (!Utf8ToWide(subKey, wideSubKey, 256)) {
        return FALSE;
    }

    return RegDeleteTreeW(hKey, wideSubKey) == ERROR_SUCCESS;
}

// Read a REG_SZ value as UTF-8. RegQueryValueExW does not promise the data it
// returns is NUL-terminated, so terminate it at the size the registry reports,
// and refuse a value stored under any other type.
static BOOL ReadRegistryString(HKEY hKey, const wchar_t* subKey, const wchar_t* valueName,
                               char* out, int outBytes) {
    HKEY hSubKey;
    if (RegOpenKeyExW(hKey, subKey, 0, KEY_READ, &hSubKey) != ERROR_SUCCESS) {
        return FALSE;
    }

    wchar_t wideValue[256];
    DWORD type = 0;
    DWORD size = sizeof(wideValue);
    LONG result = RegQueryValueExW(hSubKey, valueName, NULL, &type,
                                   (LPBYTE)wideValue, &size);
    RegCloseKey(hSubKey);

    if (result != ERROR_SUCCESS || type != REG_SZ) {
        return FALSE;
    }

    // Terminate at the end of what the registry returned, keeping the index
    // inside the buffer in case the value filled it without a terminator.
    DWORD chars = size / sizeof(wchar_t);
    if (chars >= ARRAYSIZE(wideValue)) {
        chars = ARRAYSIZE(wideValue) - 1;
    }
    wideValue[chars] = L'\0';

    return WideToUtf8(wideValue, out, outBytes) > 0;
}

BOOL RegisterAsBrowser(const char* exePath) {
    char command[UTF8_PATH_SIZE + 16];
    snprintf(command, sizeof(command), "\"%s\" \"%%1\"", exePath);
    
    // Register URL protocol handler
    // HKEY_CURRENT_USER\Software\Classes\BrowserSelector
    char keyPath[256];
    
    // Create main key
    snprintf(keyPath, sizeof(keyPath), "Software\\Classes\\%s", APP_NAME);
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, NULL, "URL:" APP_DESC)) {
        return FALSE;
    }
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, "URL Protocol", "")) {
        return FALSE;
    }
    
    // Create shell\open\command
    snprintf(keyPath, sizeof(keyPath), "Software\\Classes\\%s\\shell\\open\\command", APP_NAME);
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, NULL, command)) {
        return FALSE;
    }
    
    // Register for http protocol
    if (!SetRegistryValue(HKEY_CURRENT_USER, "Software\\Classes\\http\\shell\\" APP_NAME, NULL, "Open with " APP_DESC)) {
        return FALSE;
    }
    snprintf(keyPath, sizeof(keyPath), "Software\\Classes\\http\\shell\\%s\\command", APP_NAME);
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, NULL, command)) {
        return FALSE;
    }
    
    // Register for https protocol
    if (!SetRegistryValue(HKEY_CURRENT_USER, "Software\\Classes\\https\\shell\\" APP_NAME, NULL, "Open with " APP_DESC)) {
        return FALSE;
    }
    snprintf(keyPath, sizeof(keyPath), "Software\\Classes\\https\\shell\\%s\\command", APP_NAME);
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, NULL, command)) {
        return FALSE;
    }
    
    // Register application in Registered Applications
    if (!SetRegistryValue(HKEY_CURRENT_USER, 
                         "Software\\RegisteredApplications", 
                         APP_NAME, 
                         "Software\\Clients\\StartMenuInternet\\" APP_NAME "\\Capabilities")) {
        return FALSE;
    }
    
    // Register as StartMenuInternet client
    snprintf(keyPath, sizeof(keyPath), "Software\\Clients\\StartMenuInternet\\%s", APP_NAME);
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, NULL, APP_DESC)) {
        return FALSE;
    }
    
    // Capabilities
    snprintf(keyPath, sizeof(keyPath), "Software\\Clients\\StartMenuInternet\\%s\\Capabilities", APP_NAME);
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, "ApplicationName", APP_DESC)) {
        return FALSE;
    }
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, "ApplicationDescription", "Select which browser to use for opening URLs")) {
        return FALSE;
    }
    
    // URL Associations
    snprintf(keyPath, sizeof(keyPath), "Software\\Clients\\StartMenuInternet\\%s\\Capabilities\\URLAssociations", APP_NAME);
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, "http", APP_NAME)) {
        return FALSE;
    }
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, "https", APP_NAME)) {
        return FALSE;
    }
    
    // Shell open command
    snprintf(keyPath, sizeof(keyPath), "Software\\Clients\\StartMenuInternet\\%s\\shell\\open\\command", APP_NAME);
    if (!SetRegistryValue(HKEY_CURRENT_USER, keyPath, NULL, command)) {
        return FALSE;
    }
    
    // Notify shell of changes
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    
    return TRUE;
}

BOOL UnregisterAsBrowser(void) {
    char keyPath[256];
    
    // Delete main class registration
    snprintf(keyPath, sizeof(keyPath), "Software\\Classes\\%s", APP_NAME);
    DeleteRegistryKey(HKEY_CURRENT_USER, keyPath);
    
    // Delete http handler
    snprintf(keyPath, sizeof(keyPath), "Software\\Classes\\http\\shell\\%s", APP_NAME);
    DeleteRegistryKey(HKEY_CURRENT_USER, keyPath);
    
    // Delete https handler
    snprintf(keyPath, sizeof(keyPath), "Software\\Classes\\https\\shell\\%s", APP_NAME);
    DeleteRegistryKey(HKEY_CURRENT_USER, keyPath);
    
    // Delete from RegisteredApplications
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", 0, KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, AS_WIDE(APP_NAME));
        RegCloseKey(hKey);
    }
    
    // Delete StartMenuInternet client
    snprintf(keyPath, sizeof(keyPath), "Software\\Clients\\StartMenuInternet\\%s", APP_NAME);
    DeleteRegistryKey(HKEY_CURRENT_USER, keyPath);
    
    // Notify shell of changes
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    
    return TRUE;
}

BOOL IsRegisteredAsBrowser(void) {
    HKEY hKey;

    LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\" AS_WIDE(APP_NAME),
                                0, KEY_READ, &hKey);

    if (result == ERROR_SUCCESS) {
        RegCloseKey(hKey);
        return TRUE;
    }

    return FALSE;
}

// The user has to have picked BrowserSelector for both http and https for it to
// be the default browser.
BOOL IsDefaultBrowser(void) {
    static const wchar_t httpUserChoice[] =
        L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\http\\UserChoice";
    static const wchar_t httpsUserChoice[] =
        L"Software\\Microsoft\\Windows\\Shell\\Associations\\UrlAssociations\\https\\UserChoice";

    char progId[256];

    if (!ReadRegistryString(HKEY_CURRENT_USER, httpUserChoice, L"ProgId", progId, sizeof(progId))
        || strcmp(progId, APP_NAME) != 0) {
        return FALSE;
    }

    if (!ReadRegistryString(HKEY_CURRENT_USER, httpsUserChoice, L"ProgId", progId, sizeof(progId))
        || strcmp(progId, APP_NAME) != 0) {
        return FALSE;
    }

    return TRUE;
}

void SetAsDefaultBrowser(void) {
    // Windows does not let an application make itself the default browser --
    // the user has to confirm the change -- so point them at the Settings page
    // that does it.
    //
    // A shell32 export at ordinal 144 used to open a smaller per-protocol
    // dialog and was tried first. It is undocumented and may be withdrawn
    // without notice, and when it returned success without the default
    // actually changing this function returned early, leaving the button
    // apparently doing nothing. Going straight to Settings is the reliable
    // path.
    MessageBoxW(NULL,
        I18n_GetStringW(IDS_SET_DEFAULT_MSG),
        I18n_GetStringW(IDS_SET_DEFAULT_TITLE),
        MB_OK | MB_ICONINFORMATION);

    ShellExecuteW(NULL, L"open", L"ms-settings:defaultapps", NULL, NULL, SW_SHOW);
}
