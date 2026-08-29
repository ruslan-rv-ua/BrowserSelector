#ifndef UTF8_H
#define UTF8_H

#include <windows.h>
#include <string.h>

// Conversion helpers for the app's string convention: every internal char*
// string (config values, URLs, paths) is UTF-8; UTF-16 is used only at Win32
// API boundaries. Both helpers always NUL-terminate and, when the destination
// is too small, truncate rather than fail.
//
// A destination of exactly one unit is handled before the conversion call:
// asked for a zero-length output, MultiByteToWideChar and WideCharToMultiByte
// report the size the result *would* need instead of converting, and taking
// that count for a written length would place the terminator past the end of
// the buffer.

// Convert NUL-terminated UTF-8 to UTF-16. Returns the length in wide
// characters (0 on empty input or conversion failure).
static inline int Utf8ToWide(const char* utf8, wchar_t* out, int outChars) {
    if (outChars <= 0) return 0;
    out[0] = L'\0';
    if (outChars == 1) return 0;  // room for the terminator only

    int len = (int)strlen(utf8);
    while (len > 0) {
        int n = MultiByteToWideChar(CP_UTF8, 0, utf8, len, out, outChars - 1);
        if (n > 0) {
            out[n] = L'\0';
            return n;
        }
        len--;  // destination too small: retry with a shorter prefix
    }
    return 0;
}

// Convert NUL-terminated UTF-16 to UTF-8. Returns the length in bytes
// (0 on empty input or conversion failure).
static inline int WideToUtf8(const wchar_t* wide, char* out, int outBytes) {
    if (outBytes <= 0) return 0;
    out[0] = '\0';
    if (outBytes == 1) return 0;  // room for the terminator only

    int len = (int)wcslen(wide);
    while (len > 0) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wide, len, out, outBytes - 1, NULL, NULL);
        if (n > 0) {
            out[n] = '\0';
            return n;
        }
        len--;  // destination too small: retry with a shorter prefix
    }
    return 0;
}

#endif // UTF8_H
