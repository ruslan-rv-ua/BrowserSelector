// PlaceholderIsQuoted, EscapeUrlForCmd and ReplaceUrlPlaceholder are static:
// they are internal to the executor and nothing outside it has any business
// calling them. Including the translation unit is how the tests reach them.
// executor.o is deliberately kept out of the test binary, so ExecuteCommand --
// which needs a real cmd.exe and a message loop and is not exercised here --
// is still defined exactly once.
#include "../src/executor/executor.c"

#include "test.h"

#include <stdio.h>

#define CHECK_ESCAPED(url, insideQuotes, expected) \
    do { \
        char* escaped = EscapeUrlForCmd((url), (insideQuotes)); \
        CHECK_STR(escaped, (expected)); \
        free(escaped); \
    } while (0)

#define CHECK_REPLACED(command, url, expected) \
    do { \
        char* replaced = ReplaceUrlPlaceholder((command), (url)); \
        CHECK_STR(replaced, (expected)); \
        free(replaced); \
    } while (0)

// The three functions in the order ExecuteCommand calls them: decide the
// quoting context from the template, escape the URL for that context, then
// substitute. Getting this order wrong is what produced the stray carets the
// quoted-placeholder fix removed, so the composition is worth testing as a
// unit and not only the parts.
static char* BuildCommandLine(const char* command, const char* url) {
    char* escaped = EscapeUrlForCmd(url, PlaceholderIsQuoted(command));
    char* line = ReplaceUrlPlaceholder(command, escaped);
    free(escaped);
    return line;
}

#define CHECK_COMMAND_LINE(command, url, expected) \
    do { \
        char* line = BuildCommandLine((command), (url)); \
        CHECK_STR(line, (expected)); \
        free(line); \
    } while (0)

static void PlaceholderOutsideQuotesIsUnquoted(void) {
    CHECK_INT(PlaceholderIsQuoted("chrome.exe {url}"), 0);
    CHECK_INT(PlaceholderIsQuoted("{url}"), 0);
    CHECK_INT(PlaceholderIsQuoted("echo {url}| clip"), 0);
    // A quoted program path that closes before the placeholder leaves it outside.
    CHECK_INT(PlaceholderIsQuoted("\"C:\\Program Files\\app.exe\" {url}"), 0);
}

static void PlaceholderInsideQuotesIsQuoted(void) {
    CHECK_INT(PlaceholderIsQuoted("chrome.exe \"{url}\""), 1);
    CHECK_INT(PlaceholderIsQuoted("\"C:\\Program Files\\app.exe\" \"{url}\""), 1);
    CHECK_INT(PlaceholderIsQuoted("app.exe \"prefix {url} suffix\""), 1);
}

static void QuoteStateIgnoresCaretEscapedQuotes(void) {
    // Outside quotes a caret escapes the next character, so this quote never
    // opens a quoted region.
    CHECK_INT(PlaceholderIsQuoted("app.exe ^\"{url}"), 0);
    // A caret escaping a caret is consumed itself; the quote after it counts.
    CHECK_INT(PlaceholderIsQuoted("app.exe ^^\"{url}"), 1);
}

static void MissingPlaceholderReportsUnquoted(void) {
    // Nothing is substituted, so the answer only has to be defined.
    CHECK_INT(PlaceholderIsQuoted("chrome.exe --incognito"), 0);
    CHECK_INT(PlaceholderIsQuoted("app.exe \"no placeholder here\""), 0);
}

static void OnlyTheFirstPlaceholderDecidesQuoting(void) {
    // ReplaceUrlPlaceholder substitutes the first occurrence, so that is the
    // one whose context matters.
    CHECK_INT(PlaceholderIsQuoted("app.exe \"{url}\" {url}"), 1);
    CHECK_INT(PlaceholderIsQuoted("app.exe {url} \"{url}\""), 0);
}

static void OrdinaryUrlsPassThroughUnchanged(void) {
    CHECK_ESCAPED("https://example.com", 0, "https://example.com");
    CHECK_ESCAPED("https://example.com/a/b?c=d#e", 0, "https://example.com/a/b?c=d#e");
    CHECK_ESCAPED("", 0, "");
}

static void ShellSeparatorsAreCaretEscapedOutsideQuotes(void) {
    // These are legal in a URL, so they cannot be percent-encoded without
    // changing what the browser receives; cmd.exe has to be told to pass them
    // through instead.
    CHECK_ESCAPED("https://example.com/?q=a&b=c", 0, "https://example.com/?q=a^&b=c");
    CHECK_ESCAPED("https://example.com/?q=a|b", 0, "https://example.com/?q=a^|b");
    CHECK_ESCAPED("https://example.com/?q=(a)", 0, "https://example.com/?q=^(a^)");
}

static void ShellSeparatorsAreLeftAloneInsideQuotes(void) {
    // Inside a quoted region cmd.exe does not act on these, and a caret is an
    // ordinary character that would reach the browser as part of the URL.
    CHECK_ESCAPED("https://example.com/?q=a&b=c", 1, "https://example.com/?q=a&b=c");
    CHECK_ESCAPED("https://example.com/?q=a|b", 1, "https://example.com/?q=a|b");
    CHECK_ESCAPED("https://example.com/?q=(a)", 1, "https://example.com/?q=(a)");
}

static void CharactersInvalidInUrlsArePercentEncoded(void) {
    // None of these may appear in a URL unencoded, so encoding them cannot
    // change its meaning -- and it applies in either quoting context.
    for (int insideQuotes = 0; insideQuotes <= 1; insideQuotes++) {
        CHECK_ESCAPED("https://example.com/?q=a b", insideQuotes,
                      "https://example.com/?q=a%20b");
        CHECK_ESCAPED("https://example.com/?q=<a>", insideQuotes,
                      "https://example.com/?q=%3Ca%3E");
        CHECK_ESCAPED("https://example.com/?q=a^b", insideQuotes,
                      "https://example.com/?q=a%5Eb");
        CHECK_ESCAPED("https://example.com/?q=a`b", insideQuotes,
                      "https://example.com/?q=a%60b");
    }
}

static void QuotesInTheUrlCannotCloseTheQuotedRegion(void) {
    // The whole reason the quoted case is safe: a double quote in the URL is
    // encoded, so it can never end the region it was substituted into and let
    // the rest of the URL be read as a command.
    CHECK_ESCAPED("https://example.com/?q=\"x\"", 1,
                  "https://example.com/?q=%22x%22");
    CHECK_ESCAPED("https://example.com/?q=\" & calc.exe", 1,
                  "https://example.com/?q=%22%20&%20calc.exe");
}

static void BracesAreEncodedSoTheUrlCannotForgeAPlaceholder(void) {
    // Substitution happens after escaping, but a URL carrying a literal {url}
    // must not look like a placeholder to anything reading the result.
    CHECK_ESCAPED("https://example.com/{url}", 0, "https://example.com/%7Burl%7D");
}

static void ValidPercentEscapesSurvive(void) {
    CHECK_ESCAPED("https://example.com/%20path", 0, "https://example.com/%20path");
    CHECK_ESCAPED("https://example.com/%2Fx%2fy", 0, "https://example.com/%2Fx%2fy");
}

static void StrayPercentsAreEncodedSoCmdCannotExpandVariables(void) {
    CHECK_ESCAPED("https://example.com/a?b=%USERNAME%", 0,
                  "https://example.com/a?b=%25USERNAME%25");
    // A percent at the very end has nothing following it to inspect.
    CHECK_ESCAPED("https://example.com/100%", 0, "https://example.com/100%25");
    // One hex digit is not a %XX sequence.
    CHECK_ESCAPED("https://example.com/%A", 0, "https://example.com/%25A");
    CHECK_ESCAPED("https://example.com/%zz", 0, "https://example.com/%25zz");
}

static void ControlCharactersAreDropped(void) {
    CHECK_ESCAPED("https://example.com/\x01\x1F" "a", 0, "https://example.com/a");
    CHECK_ESCAPED("https://example.com/a\x7F" "b", 0, "https://example.com/ab");
    // A newline would otherwise start a second command line for cmd.exe.
    CHECK_ESCAPED("https://example.com/\ncalc.exe", 0, "https://example.com/calc.exe");
}

static void Utf8BytesArePreserved(void) {
    // The URL stays UTF-8 all the way to CreateProcessW; escaping must not
    // touch the continuation bytes of a multi-byte character.
    // "https://example.com/" followed by U+043F U+043E U+0448 U+0443 U+043A.
    const char* url = "https://example.com/\xD0\xBF\xD0\xBE\xD1\x88\xD1\x83\xD0\xBA";
    CHECK_ESCAPED(url, 0, url);
    CHECK_ESCAPED(url, 1, url);
}

static void EscapedOutputStaysWithinItsAllocation(void) {
    // EscapeUrlForCmd sizes its buffer at three bytes per input character.
    // A string made entirely of characters that expand to %XX is the worst
    // case, and the result has to land exactly on that bound.
    char* escaped = EscapeUrlForCmd("      ", 0);
    CHECK_INT(strlen(escaped), 18);
    CHECK_STR(escaped, "%20%20%20%20%20%20");
    free(escaped);
}

static void PlaceholderIsReplacedInPlace(void) {
    CHECK_REPLACED("chrome.exe {url}", "https://example.com",
                   "chrome.exe https://example.com");
    CHECK_REPLACED("{url}", "https://example.com", "https://example.com");
    CHECK_REPLACED("echo {url}| clip", "https://example.com",
                   "echo https://example.com| clip");
}

static void OnlyTheFirstPlaceholderIsReplaced(void) {
    CHECK_REPLACED("app.exe {url} --referrer {url}", "https://example.com",
                   "app.exe https://example.com --referrer {url}");
}

static void CommandWithoutPlaceholderIsCopiedVerbatim(void) {
    // The URL is dropped rather than appended: a template with no placeholder
    // is a command the user meant to run as written.
    CHECK_REPLACED("chrome.exe --incognito", "https://example.com",
                   "chrome.exe --incognito");
}

static void MissingUrlSubstitutesNothing(void) {
    CHECK_REPLACED("chrome.exe {url}", NULL, "chrome.exe ");
    CHECK_REPLACED("chrome.exe {url}", "", "chrome.exe ");
}

static void UnquotedTemplateGetsCaretEscapedSeparators(void) {
    CHECK_COMMAND_LINE("chrome.exe --incognito {url}",
                       "https://example.com/search?q=test&lang=uk",
                       "chrome.exe --incognito https://example.com/search?q=test^&lang=uk");
}

// Regression: escaping used to be chosen without looking at the template, so a
// quoted placeholder received carets that cmd.exe left in place and the
// browser was handed a URL containing a stray caret.
static void QuotedTemplateGetsNoCarets(void) {
    CHECK_COMMAND_LINE("chrome.exe \"{url}\"",
                       "https://example.com/search?q=test&lang=uk",
                       "chrome.exe \"https://example.com/search?q=test&lang=uk\"");
}

// Regression: the URL reached the command line verbatim, so a link such as
// http://example.com/&calc.exe ran a second command.
static void InjectionAttemptsAreNeutralized(void) {
    CHECK_COMMAND_LINE("chrome.exe {url}", "https://example.com/&calc.exe",
                       "chrome.exe https://example.com/^&calc.exe");
    CHECK_COMMAND_LINE("chrome.exe {url}", "https://example.com/\"&calc.exe",
                       "chrome.exe https://example.com/%22^&calc.exe");
    // Inside quotes the quote is what has to be neutralized; the separator is
    // already inert there.
    CHECK_COMMAND_LINE("chrome.exe \"{url}\"", "https://example.com/\"&calc.exe",
                       "chrome.exe \"https://example.com/%22&calc.exe\"");
}

// Regression: the clipboard default is written without a space before the pipe
// so echo does not copy one along with the URL. The pipe belongs to the
// template and has to stay live.
static void ClipboardDefaultKeepsItsPipeIntact(void) {
    CHECK_COMMAND_LINE("echo {url}| clip", "https://example.com/?a=1&b=2",
                       "echo https://example.com/?a=1^&b=2| clip");
}

void RunExecutorTests(void) {
    printf("-- executor\n");
    PlaceholderOutsideQuotesIsUnquoted();
    PlaceholderInsideQuotesIsQuoted();
    QuoteStateIgnoresCaretEscapedQuotes();
    MissingPlaceholderReportsUnquoted();
    OnlyTheFirstPlaceholderDecidesQuoting();
    OrdinaryUrlsPassThroughUnchanged();
    ShellSeparatorsAreCaretEscapedOutsideQuotes();
    ShellSeparatorsAreLeftAloneInsideQuotes();
    CharactersInvalidInUrlsArePercentEncoded();
    QuotesInTheUrlCannotCloseTheQuotedRegion();
    BracesAreEncodedSoTheUrlCannotForgeAPlaceholder();
    ValidPercentEscapesSurvive();
    StrayPercentsAreEncodedSoCmdCannotExpandVariables();
    ControlCharactersAreDropped();
    Utf8BytesArePreserved();
    EscapedOutputStaysWithinItsAllocation();
    PlaceholderIsReplacedInPlace();
    OnlyTheFirstPlaceholderIsReplaced();
    CommandWithoutPlaceholderIsCopiedVerbatim();
    MissingUrlSubstitutesNothing();
    UnquotedTemplateGetsCaretEscapedSeparators();
    QuotedTemplateGetsNoCarets();
    InjectionAttemptsAreNeutralized();
    ClipboardDefaultKeepsItsPipeIntact();
}
