#include "test.h"

#include <stdarg.h>
#include <stdio.h>

int g_checks = 0;
int g_failures = 0;

int TestReport(int passed, const char* file, int line, const char* format, ...) {
    g_checks++;
    if (passed) return 1;

    g_failures++;
    printf("FAIL %s:%d: ", file, line);

    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);

    printf("\n");
    return 0;
}

// Print a wide string as ASCII where it is ASCII and as an escape elsewhere.
// The console code page and the C locale would otherwise decide what a
// non-ASCII character looks like -- or drop it -- which is no use in a CI log.
static void PrintWide(const wchar_t* string) {
    if (!string) {
        printf("(null)");
        return;
    }
    putchar('"');
    for (const wchar_t* p = string; *p; p++) {
        if (*p >= 0x20 && *p < 0x7f) {
            putchar((char)*p);
        } else {
            printf("\\u%04X", (unsigned)*p);
        }
    }
    putchar('"');
}

int TestReportWide(const wchar_t* actual, const wchar_t* expected,
                   const char* expression, const char* file, int line) {
    g_checks++;
    if (actual && wcscmp(actual, expected) == 0) return 1;

    g_failures++;
    printf("FAIL %s:%d: %s -- expected ", file, line, expression);
    PrintWide(expected);
    printf(", got ");
    PrintWide(actual);
    printf("\n");
    return 0;
}

int main(void) {
    RunUtf8Tests();
    RunExecutorTests();
    RunConfigTests();

    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
