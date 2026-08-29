#include <windows.h>

#include "../src/util/utf8.h"
#include "test.h"

#include <stdio.h>

// Test data is written as escapes rather than literal characters so the bytes
// under test do not depend on the encoding of this file or on the compiler's
// charset settings.
//
// "search" in Ukrainian, U+043F U+043E U+0448 U+0443 U+043A, five characters
// that occupy two UTF-8 bytes each.
static const char kSearchUtf8[] = "\xD0\xBF\xD0\xBE\xD1\x88\xD1\x83\xD0\xBA";
static const wchar_t kSearchWide[] = L"\u043F\u043E\u0448\u0443\u043A";

// U+1F600, outside the basic multilingual plane: four UTF-8 bytes, and a
// surrogate pair -- two units -- in UTF-16.
static const char kEmojiUtf8[] = "\xF0\x9F\x98\x80";
static const wchar_t kEmojiWide[] = L"\U0001F600";

static void Utf8ToWideConvertsAscii(void) {
    wchar_t wide[16];
    CHECK_INT(Utf8ToWide("hello", wide, 16), 5);
    CHECK_WSTR(wide, L"hello");
}

static void Utf8ToWideConvertsNonAscii(void) {
    wchar_t wide[16];
    // Five characters, not the ten bytes they occupy: the return value counts
    // wide characters.
    CHECK_INT(Utf8ToWide(kSearchUtf8, wide, 16), 5);
    CHECK_WSTR(wide, kSearchWide);

    CHECK_INT(Utf8ToWide(kEmojiUtf8, wide, 16), 2);
    CHECK_WSTR(wide, kEmojiWide);
}

static void WideToUtf8ConvertsNonAscii(void) {
    char utf8[32];
    CHECK_INT(WideToUtf8(kSearchWide, utf8, 32), 10);
    CHECK_STR(utf8, kSearchUtf8);

    CHECK_INT(WideToUtf8(kEmojiWide, utf8, 32), 4);
    CHECK_STR(utf8, kEmojiUtf8);
}

static void ConversionRoundTripsUtf8(void) {
    // A URL of the kind the program is handed: percent signs, a query string
    // and non-Latin characters together.
    const char* url = "https://example.com/\xD0\xBF?q=1&x=%41";
    wchar_t wide[128];
    char back[256];

    CHECK(Utf8ToWide(url, wide, 128) > 0);
    CHECK(WideToUtf8(wide, back, 256) > 0);
    CHECK_STR(back, url);
}

static void EmptyInputYieldsEmptyOutput(void) {
    wchar_t wide[8] = { L'x', L'y', 0 };
    CHECK_INT(Utf8ToWide("", wide, 8), 0);
    CHECK_WSTR(wide, L"");

    char utf8[8] = { 'x', 'y', 0 };
    CHECK_INT(WideToUtf8(L"", utf8, 8), 0);
    CHECK_STR(utf8, "");
}

static void OversizedInputTruncatesInsteadOfFailing(void) {
    // The helpers promise truncation, not failure, when the destination is too
    // small: five characters into a buffer with room for two plus a terminator.
    wchar_t wide[3];
    CHECK_INT(Utf8ToWide("hello", wide, 3), 2);
    CHECK_WSTR(wide, L"he");

    char utf8[3];
    CHECK_INT(WideToUtf8(L"hello", utf8, 3), 2);
    CHECK_STR(utf8, "he");
}

static void TruncationDoesNotSplitAMultiByteCharacter(void) {
    // Two characters, four UTF-8 bytes, into a buffer with room for one wide
    // character. Truncating the input by bytes could cut U+043E in half; the
    // result must still be a whole character.
    wchar_t wide[2];
    CHECK_INT(Utf8ToWide(kSearchUtf8, wide, 2), 1);
    CHECK_WSTR(wide, L"\u043F");

    // The same going the other way: U+043F needs two bytes, so a destination
    // with room for one byte holds no character at all rather than half of one.
    char utf8[2];
    CHECK_INT(WideToUtf8(kSearchWide, utf8, 2), 0);
    CHECK_STR(utf8, "");
}

// Regression: a destination sized for the terminator alone asked the Win32
// conversion functions for a zero-length output, which makes them report the
// size the result would need instead of converting. That count was then used
// as the number of units written, placing the terminator past the end of the
// buffer and reporting a conversion that never happened.
static void SingleUnitDestinationWritesOnlyTheTerminator(void) {
    enum { GUARD = 0x5A5A, SIZE = 8 };

    wchar_t wide[SIZE];
    for (int i = 0; i < SIZE; i++) wide[i] = GUARD;
    CHECK_INT(Utf8ToWide("hello", wide, 1), 0);
    CHECK_INT(wide[0], 0);
    for (int i = 1; i < SIZE; i++) CHECK_INT(wide[i], GUARD);

    char utf8[SIZE];
    for (int i = 0; i < SIZE; i++) utf8[i] = 'Z';
    CHECK_INT(WideToUtf8(L"hello", utf8, 1), 0);
    CHECK_INT(utf8[0], 0);
    for (int i = 1; i < SIZE; i++) CHECK_INT(utf8[i], 'Z');
}

static void NonPositiveSizeWritesNothing(void) {
    enum { GUARD = 0x5A5A };

    wchar_t wide = GUARD;
    CHECK_INT(Utf8ToWide("hello", &wide, 0), 0);
    CHECK_INT(Utf8ToWide("hello", &wide, -1), 0);
    CHECK_INT(wide, GUARD);

    char utf8 = 'Z';
    CHECK_INT(WideToUtf8(L"hello", &utf8, 0), 0);
    CHECK_INT(WideToUtf8(L"hello", &utf8, -1), 0);
    CHECK_INT(utf8, 'Z');
}

void RunUtf8Tests(void) {
    printf("-- utf8\n");
    Utf8ToWideConvertsAscii();
    Utf8ToWideConvertsNonAscii();
    WideToUtf8ConvertsNonAscii();
    ConversionRoundTripsUtf8();
    EmptyInputYieldsEmptyOutput();
    OversizedInputTruncatesInsteadOfFailing();
    TruncationDoesNotSplitAMultiByteCharacter();
    SingleUnitDestinationWritesOnlyTheTerminator();
    NonPositiveSizeWritesNothing();
}
