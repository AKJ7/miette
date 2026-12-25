/**
 * @file windows.cpp
 * @brief Asks Windows about the console.
 */
#if defined(_WIN32)

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS // getenv
#include <algorithm>
#include <cstdlib>
#include <cwchar>

#include <io.h>
#include <windows.h>

#include "terminal.hpp"

namespace miette::term {
namespace {

/** @brief The handle behind a stream; invalid for a program without a console. */
HANDLE handle_of(std::FILE* stream) noexcept {
    const int descriptor = stream != nullptr ? _fileno(stream) : -1;
    return descriptor >= 0 ? reinterpret_cast<HANDLE>(_get_osfhandle(descriptor)) : INVALID_HANDLE_VALUE;
}

/** @brief Whether the handle is a pipe to the terminal of MSYS or Cygwin, such as Git Bash's. */
bool is_msys_terminal(HANDLE handle) noexcept {
    if (GetFileType(handle) != FILE_TYPE_PIPE) {
        return false;
    }
    struct {
        FILE_NAME_INFO info;
        WCHAR rest[MAX_PATH];
    } name{};
    // The size leaves room for the null at the end, which Windows doesn't write.
    if (GetFileInformationByHandleEx(handle, FileNameInfo, &name, sizeof(name) - sizeof(WCHAR)) == 0) {
        return false;
    }
    const wchar_t* text = name.info.FileName;
    return (std::wcsstr(text, L"msys-") != nullptr || std::wcsstr(text, L"cygwin-") != nullptr) &&
           std::wcsstr(text, L"-pty") != nullptr;
}

} // namespace

std::optional<std::string> system_environment(const char* name) {
    const char* value = std::getenv(name);
    return value != nullptr ? std::optional<std::string>(value) : std::nullopt;
}

Console console(std::FILE* stream) noexcept {
    Console console{.is_windows = true};
    const HANDLE handle = handle_of(stream);
    DWORD mode = 0;
    if (GetConsoleMode(handle, &mode) == 0) {
        console.is_terminal = is_msys_terminal(handle);
        return console;
    }
    console.is_terminal = true;
    console.is_utf8 = GetConsoleOutputCP() == CP_UTF8;
    // Fails before Windows 10.
    console.has_escapes = (mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0 ||
                          SetConsoleMode(handle, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
    return console;
}

std::size_t console_width() noexcept {
    for (const DWORD id : {STD_OUTPUT_HANDLE, STD_ERROR_HANDLE}) {
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (GetConsoleScreenBufferInfo(GetStdHandle(id), &info) != 0 && info.srWindow.Right >= info.srWindow.Left) {
            return static_cast<std::size_t>(info.srWindow.Right - info.srWindow.Left) + 1;
        }
    }
    return 0;
}

bool write(std::FILE* stream, std::string_view text) {
    const HANDLE handle = handle_of(stream);
    DWORD mode = 0;
    if (GetConsoleMode(handle, &mode) == 0 || GetConsoleOutputCP() == CP_UTF8) {
        return std::fwrite(text.data(), 1, text.size(), stream) == text.size();
    }
    // What the stream still has must come first.
    if (std::fflush(stream) != 0) {
        return false;
    }
    const std::u16string units = to_utf16(text);
    // Old consoles take less than 64 KiB at a time.
    constexpr std::size_t most = 8192;
    for (std::size_t offset = 0; offset < units.size();) {
        std::size_t size = std::min(most, units.size() - offset);
        if (offset + size < units.size() && (units[offset + size - 1] & 0xFC00) == 0xD800) {
            --size; // keeps the two halves of a character together
        }
        DWORD written = 0;
        if (WriteConsoleW(handle, reinterpret_cast<const wchar_t*>(units.data() + offset), static_cast<DWORD>(size),
                          &written, nullptr) == 0 ||
            written == 0) {
            return false;
        }
        offset += written;
    }
    return true;
}

} // namespace miette::term

#endif
