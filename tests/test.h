#ifndef TEST_H
#define TEST_H

#include <string.h>
#include <wchar.h>

// A deliberately small harness: no framework, no registration, no fixtures.
// Each suite is a function that runs checks and returns; test_main.c calls
// them and exits non-zero if anything failed. A failed check is recorded and
// execution continues, so one broken case does not hide the ones after it.

extern int g_checks;
extern int g_failures;

// Records one check and returns whether it passed, so a test can stop early
// when a precondition fails. On failure prints the source location and the
// formatted explanation.
int TestReport(int passed, const char* file, int line, const char* format, ...);

// Wide strings need their own reporter: printing them portably from a C
// locale is unreliable, so a mismatch is dumped as code units instead.
int TestReportWide(const wchar_t* actual, const wchar_t* expected,
                    const char* expression, const char* file, int line);

#define CHECK(condition) \
    TestReport((condition) != 0, __FILE__, __LINE__, "%s", #condition)

#define CHECK_INT(actual, expected) \
    do { \
        long long checkActual = (long long)(actual); \
        long long checkExpected = (long long)(expected); \
        TestReport(checkActual == checkExpected, __FILE__, __LINE__, \
                   "%s -- expected %lld, got %lld", \
                   #actual, checkExpected, checkActual); \
    } while (0)

#define CHECK_STR(actual, expected) \
    do { \
        const char* checkActual = (actual); \
        const char* checkExpected = (expected); \
        TestReport(checkActual != NULL && strcmp(checkActual, checkExpected) == 0, \
                   __FILE__, __LINE__, "%s -- expected \"%s\", got \"%s\"", \
                   #actual, checkExpected, checkActual ? checkActual : "(null)"); \
    } while (0)

#define CHECK_WSTR(actual, expected) \
    TestReportWide((actual), (expected), #actual, __FILE__, __LINE__)

// Suites, one per area of the code under test.
void RunUtf8Tests(void);
void RunExecutorTests(void);
void RunConfigTests(void);

#endif // TEST_H
