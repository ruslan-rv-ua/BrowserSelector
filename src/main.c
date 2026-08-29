#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commctrl.h>
#include "config/config.h"
#include "ui/mainwindow.h"
#include "registry/registry.h"
#include "i18n/i18n.h"
#include "util/utf8.h"

// Extract the URL (first argument) from the command line as UTF-8.
// The ANSI lpCmdLine would mangle non-ASCII URLs, so parse the wide
// command line instead. Returns a malloc'd string or NULL.
static char* GetUrlArgument(void) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        return NULL;
    }

    char* url = NULL;
    if (argc > 1 && argv[1][0] != L'\0') {
        int size = WideCharToMultiByte(CP_UTF8, 0, argv[1], -1, NULL, 0, NULL, NULL);
        if (size > 0) {
            url = (char*)malloc((size_t)size);
            if (url && WideCharToMultiByte(CP_UTF8, 0, argv[1], -1, url, size, NULL, NULL) <= 0) {
                free(url);
                url = NULL;
            }
        }
    }

    LocalFree(argv);
    return url;
}

// Windows hands this program whatever link was clicked, and it is registered as
// a system-wide protocol handler, so the argument is attacker-influenced by
// design. Only web links have any business reaching a browser command line, so
// anything else -- file://, javascript:, the application's own browserselector:
// scheme -- is rejected before it is used.
static int IsWebUrl(const char* url) {
    return _strnicmp(url, "http://", 7) == 0 ||
           _strnicmp(url, "https://", 8) == 0;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;  // Unused
    (void)lpCmdLine;      // Parsed via GetCommandLineW instead

    // Initialize i18n (must be first to load localized strings)
    I18n_Init(hInstance);
    
    // Initialize common controls
    INITCOMMONCONTROLSEX icc;
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icc);
    
    // Get executable path (UTF-8)
    wchar_t exePathW[MAX_PATH];
    GetModuleFileNameW(NULL, exePathW, MAX_PATH);
    char exePath[UTF8_PATH_SIZE];
    WideToUtf8(exePathW, exePath, sizeof(exePath));

    // Parse command line
    char* arg = GetUrlArgument();

    if (arg && !IsWebUrl(arg)) {
        wchar_t wideUrl[256];
        wchar_t message[512];
        Utf8ToWide(arg, wideUrl, 256);  // truncates a long URL rather than failing
        swprintf(message, 512, I18n_GetStringW(IDS_INVALID_URL_MSG), wideUrl);
        MessageBoxW(NULL, message, I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
        free(arg);
        return 1;
    }

    // Load configuration
    Configuration config;
    int loadResult = LoadConfig(exePath, &config);
    
    if (loadResult == CONFIG_PARSE_ERROR) {
        // Config file exists but is corrupted - ask user what to do
        int result = MessageBoxW(NULL, 
            I18n_GetStringW(IDS_CONFIG_CORRUPTED_MSG),
            I18n_GetStringW(IDS_ERROR), 
            MB_YESNO | MB_ICONERROR);
        
        if (result == IDYES) {
            // User chose to create new config
            char configPath[UTF8_PATH_SIZE];
            GetConfigPath(exePath, configPath);
            if (!CreateDefaultConfig(configPath)) {
                MessageBoxW(NULL, I18n_GetStringW(IDS_CONFIG_CREATE_FAILED), 
                           I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
                return 1;
            }
            // Try loading again
            loadResult = LoadConfig(exePath, &config);
            if (loadResult != CONFIG_OK) {
                MessageBoxW(NULL, I18n_GetStringW(IDS_CONFIG_LOAD_RETRY_FAIL), 
                           I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
                return 1;
            }
        } else {
            // User chose to exit
            return 1;
        }
    } else if (loadResult != CONFIG_OK) {
        // Other errors (memory, read error, etc.)
        MessageBoxW(NULL, I18n_GetStringW(IDS_CONFIG_LOAD_FAILED_MSG), 
                   I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
        return 1;
    }
    
    // Check if we have any commands
    if (config.commandCount == 0) {
        MessageBoxW(NULL, 
            I18n_GetStringW(IDS_NO_BROWSERS_MSG),
            I18n_GetStringW(IDS_NO_BROWSERS_TITLE), MB_OK | MB_ICONINFORMATION);
    }
    
    // Create main window (it keeps its own copy of the URL)
    HWND hwnd = CreateMainWindow(hInstance, &config, arg, exePath);
    free(arg);
    if (!hwnd) {
        MessageBoxW(NULL, I18n_GetStringW(IDS_WINDOW_CREATE_FAILED), 
                   I18n_GetStringW(IDS_ERROR), MB_OK | MB_ICONERROR);
        return 1;
    }
    
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);
    
    // Message loop
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    
    return (int)msg.wParam;
}
