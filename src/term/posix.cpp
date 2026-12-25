/**
 * @file posix.cpp
 * @brief Asks the system about the terminal, everywhere but on Windows.
 */
#if !defined(_WIN32)

#include <cstdlib>

#include <sys/ioctl.h>
#include <unistd.h>

#include "terminal.hpp"

namespace miette::term {

std::optional<std::string> system_environment(const char* name) {
    const char* value = std::getenv(name);
    return value != nullptr ? std::optional<std::string>(value) : std::nullopt;
}

Console console(std::FILE* stream) noexcept {
    return {.is_terminal = stream != nullptr && isatty(fileno(stream)) != 0};
}

std::size_t console_width() noexcept {
    for (const int descriptor : {STDOUT_FILENO, STDERR_FILENO, STDIN_FILENO}) {
        winsize size{};
        if (isatty(descriptor) != 0 && ioctl(descriptor, TIOCGWINSZ, &size) == 0 && size.ws_col > 0 && size.ws_row > 0) {
            return size.ws_col;
        }
    }
    return 0;
}

bool write(std::FILE* stream, std::string_view text) {
    return std::fwrite(text.data(), 1, text.size(), stream) == text.size();
}

} // namespace miette::term

#endif
