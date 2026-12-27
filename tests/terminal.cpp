// What a terminal can show, for made-up environments.

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS // tmpfile
#endif
#include <gtest/gtest.h>

#include <cstdio>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "term/terminal.hpp"

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

namespace term = miette::term;
using miette::ColorLevel;
using term::Console;

namespace {

using Variables = std::map<std::string, std::string, std::less<>>;

term::Environment environment(Variables variables) {
    return [variables = std::move(variables)](const char* name) -> std::optional<std::string> {
        const auto it = variables.find(std::string_view(name));
        return it != variables.end() ? std::optional<std::string>(it->second) : std::nullopt;
    };
}

constexpr Console terminal{.is_terminal = true};
constexpr Console file{};
constexpr Console windows{.is_terminal = true, .is_windows = true};
constexpr Console old_windows{.is_terminal = true, .is_windows = true, .has_escapes = false};

ColorLevel color(const Variables& variables, const Console& console = terminal) {
    return term::color_level(environment(variables), console);
}
bool unicode(const Variables& variables, const Console& console = terminal) {
    return term::has_unicode(environment(variables), console);
}
bool hyperlinks(const Variables& variables, const Console& console = terminal) {
    return term::has_hyperlinks(environment(variables), console);
}

// --- color --------------------------------------------------------------------------------------

TEST(TerminalColor, FromTheTerminal) {
    EXPECT_EQ(color({}), ColorLevel::None);
    EXPECT_EQ(color({{"TERM", "xterm"}}), ColorLevel::Basic);
    EXPECT_EQ(color({{"TERM", "dumb"}, {"COLORTERM", "truecolor"}}), ColorLevel::None);
    EXPECT_EQ(color({{"TERM", "xterm-256color"}}), ColorLevel::Ansi256);
    EXPECT_EQ(color({{"TERM_PROGRAM", "Apple_Terminal"}}), ColorLevel::Ansi256);
    EXPECT_EQ(color({{"TERM", "xterm-256color"}, {"COLORTERM", "truecolor"}}), ColorLevel::TrueColor);
    EXPECT_EQ(color({{"COLORTERM", "24bit"}}), ColorLevel::TrueColor);
    EXPECT_EQ(color({{"COLORTERM", "yes"}}), ColorLevel::Basic);
    EXPECT_EQ(color({{"TERM", "xterm-direct"}}), ColorLevel::TrueColor);
    EXPECT_EQ(color({{"TERM_PROGRAM", "iTerm.app"}}), ColorLevel::TrueColor);
    EXPECT_EQ(color({{"CLICOLOR", "1"}}), ColorLevel::Basic);
    EXPECT_EQ(color({{"CLICOLOR", "0"}}), ColorLevel::None);
    EXPECT_EQ(color({{"CI", "true"}}), ColorLevel::Basic);
    EXPECT_EQ(color({{"GITHUB_ACTION", "x"}}), ColorLevel::Basic);
}

TEST(TerminalColor, NotInFiles) {
    EXPECT_EQ(color({{"COLORTERM", "truecolor"}}, file), ColorLevel::None);
    EXPECT_EQ(color({{"COLORTERM", "truecolor"}, {"IGNORE_IS_TERMINAL", "1"}}, file), ColorLevel::TrueColor);
}

TEST(TerminalColor, NoColor) {
    EXPECT_EQ(color({{"TERM", "xterm"}, {"NO_COLOR", "1"}}), ColorLevel::None);
    EXPECT_EQ(color({{"TERM", "xterm"}, {"NO_COLOR", ""}}), ColorLevel::None);
    EXPECT_EQ(color({{"TERM", "xterm"}, {"NO_COLOR", "0"}}), ColorLevel::Basic);
}

TEST(TerminalColor, Forced) {
    EXPECT_EQ(color({{"FORCE_COLOR", ""}}, file), ColorLevel::Basic);
    EXPECT_EQ(color({{"FORCE_COLOR", "true"}}, file), ColorLevel::Basic);
    EXPECT_EQ(color({{"FORCE_COLOR", "2"}}, file), ColorLevel::Ansi256);
    EXPECT_EQ(color({{"FORCE_COLOR", "9"}}, file), ColorLevel::TrueColor);
    EXPECT_EQ(color({{"FORCE_COLOR", "what"}}, file), ColorLevel::Basic);
    EXPECT_EQ(color({{"CLICOLOR_FORCE", "1"}}, file), ColorLevel::Basic);
    EXPECT_EQ(color({{"FORCE_COLOR", "1"}, {"NO_COLOR", "1"}}, file), ColorLevel::Basic); // it wins
    EXPECT_EQ(color({{"FORCE_COLOR", "0"}, {"CLICOLOR_FORCE", "1"}}, file), ColorLevel::None);
    EXPECT_EQ(color({{"FORCE_COLOR", "0"}, {"TERM", "xterm"}}), ColorLevel::Basic); // it doesn't turn colors off
}

TEST(TerminalColor, OnWindows) {
    EXPECT_EQ(color({}, windows), ColorLevel::Basic);
    EXPECT_EQ(color({{"TERM", "cygwin"}}, windows), ColorLevel::None);
    EXPECT_EQ(color({{"FORCE_COLOR", "3"}}, old_windows), ColorLevel::None);
}

// --- Unicode ------------------------------------------------------------------------------------

TEST(TerminalUnicode, FromTheLocale) {
    EXPECT_TRUE(unicode({}, file));
    EXPECT_FALSE(unicode({}));
    EXPECT_TRUE(unicode({{"LANG", "de_DE.UTF-8"}}));
    EXPECT_TRUE(unicode({{"LANG", "C.utf8"}}));
    EXPECT_FALSE(unicode({{"LANG", "C.UTF-8"}, {"LC_ALL", "C"}}));
    EXPECT_FALSE(unicode({{"LANG", "C.UTF-8"}, {"LC_CTYPE", ""}}));
    EXPECT_FALSE(unicode({{"LANG", "C.UTF-8"}, {"TERM", "linux"}}));
}

TEST(TerminalUnicode, OnWindows) {
    EXPECT_FALSE(unicode({{"LANG", "C.UTF-8"}}, windows));
    EXPECT_TRUE(unicode({{"WT_SESSION", "x"}}, windows));
    EXPECT_TRUE(unicode({{"ConEmuTask", "{cmd:Cmder}"}}, windows));
    EXPECT_TRUE(unicode({{"TERM_PROGRAM", "vscode"}}, windows));
    EXPECT_TRUE(unicode({}, {.is_terminal = true, .is_windows = true, .is_utf8 = true}));
}

// --- links --------------------------------------------------------------------------------------

TEST(TerminalHyperlinks, KnownTerminals) {
    EXPECT_FALSE(hyperlinks({{"TERM", "xterm"}}));
    EXPECT_TRUE(hyperlinks({{"TERM", "xterm-kitty"}}));
    EXPECT_TRUE(hyperlinks({{"TERM_PROGRAM", "WezTerm"}}));
    EXPECT_FALSE(hyperlinks({{"VTE_VERSION", "4999"}}));
    EXPECT_TRUE(hyperlinks({{"VTE_VERSION", "5000"}}));
    EXPECT_TRUE(hyperlinks({{"KONSOLE_VERSION", "1"}}));
    EXPECT_FALSE(hyperlinks({{"KONSOLE_VERSION", "1"}}, file));
    EXPECT_TRUE(hyperlinks({{"WT_SESSION", "x"}}, windows));
}

TEST(TerminalHyperlinks, Forced) {
    EXPECT_TRUE(hyperlinks({{"FORCE_HYPERLINK", "1"}}, file));
    EXPECT_FALSE(hyperlinks({{"FORCE_HYPERLINK", " 0 "}, {"TERM", "xterm-kitty"}}));
    EXPECT_FALSE(hyperlinks({{"FORCE_HYPERLINK", "1"}}, old_windows));
}

// --- width and output ---------------------------------------------------------------------------

TEST(TerminalWidth, FromTheSystemThenColumns) {
    EXPECT_EQ(term::width(environment({{"COLUMNS", "100"}}), 120), 120U);
    EXPECT_EQ(term::width(environment({{"COLUMNS", "100"}}), 0), 100U);
    EXPECT_EQ(term::width(environment({{"COLUMNS", "wide"}}), 0), 80U);
    EXPECT_EQ(term::width(environment({{"COLUMNS", "0"}}), 0), 80U);
    EXPECT_EQ(term::width(environment({}), 0), 80U);
}

TEST(TerminalOutput, ConvertsToUtf16) {
    EXPECT_EQ(term::to_utf16("a─💥"), u"a─💥");
    EXPECT_EQ(term::to_utf16("\xFFz"), u"\uFFFDz");
}

TEST(TerminalOutput, WritesToFiles) {
    std::FILE* stream = std::tmpfile();
    ASSERT_NE(stream, nullptr);
    EXPECT_FALSE(term::console(stream).is_terminal);
    EXPECT_TRUE(term::write(stream, "a─b"));
    std::rewind(stream);
    std::string text(16, '\0');
    text.resize(std::fread(text.data(), 1, text.size(), stream));
    EXPECT_EQ(text, "a─b");
    std::fclose(stream);
}

#if defined(_WIN32)

// A console with an old code page, as cmd.exe has it.
TEST(WindowsConsole, ShowsColorsAndMoreThanAscii) {
    if (GetConsoleWindow() == nullptr) {
        AllocConsole(); // fails when there is one without a window, which is as good
    }
    const HANDLE screen = CreateConsoleScreenBuffer(GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                                    nullptr, CONSOLE_TEXTMODE_BUFFER, nullptr);
    if (screen == INVALID_HANDLE_VALUE) {
        GTEST_SKIP() << "there is no console";
    }
    std::FILE* stream = _fdopen(_open_osfhandle(reinterpret_cast<intptr_t>(screen), _O_TEXT), "w");
    ASSERT_NE(stream, nullptr);
    const UINT code_page = GetConsoleOutputCP();
    SetConsoleOutputCP(437);

    const Console console = term::console(stream);
    EXPECT_TRUE(console.is_terminal && console.is_windows && console.has_escapes);
    EXPECT_FALSE(console.is_utf8);
    DWORD mode = 0;
    EXPECT_NE(GetConsoleMode(screen, &mode), 0);
    EXPECT_NE(mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING, 0U);

    EXPECT_TRUE(term::write(stream, "\xC3\x97 \xE2\x94\x80\xE2\x96\xB6 x"));
    wchar_t cells[6] = {};
    DWORD count = 0;
    EXPECT_NE(ReadConsoleOutputCharacterW(screen, cells, 6, COORD{0, 0}, &count), 0);
    EXPECT_EQ(std::wstring(cells, count), L"\u00D7 \u2500\u25B6 x");

    SetConsoleOutputCP(code_page);
    std::fclose(stream);
}

#endif

} // namespace
