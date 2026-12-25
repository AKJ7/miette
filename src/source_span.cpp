/**
 * @file source_span.cpp
 * @brief Turns lines and columns into byte offsets.
 */
#include <miette/error.hpp>
#include <miette/source_span.hpp>

#include <array>
#include <cerrno>
#include <cstdio>
#include <memory>

namespace miette {
namespace {

/** @brief Whether `c` continues a UTF-8 character started by an earlier byte. */
constexpr bool is_continuation(char c) noexcept { return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U; }

/** @brief Closes a C file. */
struct CloseFile {
    void operator()(std::FILE* file) const noexcept { static_cast<void>(std::fclose(file)); }
};

/** @brief The error in `errno`. */
MietteError last_error() { return MietteError::io(std::error_code(errno, std::generic_category())); }

/**
 * @brief Reads a whole file, with C's functions: they report errors without exceptions.
 *
 * @param path the file's name.
 * @return its bytes, or an `Io` error.
 */
result::Result<std::string, MietteError> read_file(const char* path) {
#if defined(_MSC_VER)
#pragma warning(suppress : 4996) // fopen: fopen_s adds nothing for reading
#endif
    const std::unique_ptr<std::FILE, CloseFile> file(std::fopen(path, "rb"));
    if (!file) {
        return result::Err(last_error());
    }
    std::string text;
    std::array<char, 4096> buffer{};
    while (const std::size_t size = std::fread(buffer.data(), 1, buffer.size(), file.get())) {
        text.append(buffer.data(), size);
    }
    if (std::ferror(file.get()) != 0) {
        return result::Err(last_error());
    }
    return result::Ok(std::move(text));
}

} // namespace

// --- SourceOffset -------------------------------------------------------------------------------

SourceOffset SourceOffset::from_location(std::string_view source, std::size_t line, std::size_t column) noexcept {
    std::size_t current_line = 1;
    std::size_t current_column = 1;
    std::size_t offset = 0;
    while (offset < source.size() && (current_line < line || current_column < column)) {
        if (source[offset] == '\n') {
            current_column = 1;
            ++current_line;
        } else {
            ++current_column;
        }
        // A character is its first byte and the continuation bytes after it. In invalid UTF-8, a stray
        // continuation byte belongs to the character before it, so the loop always advances.
        do {
            ++offset;
        } while (offset < source.size() && is_continuation(source[offset]));
    }
    return offset;
}

result::Result<std::pair<std::string, SourceOffset>, MietteError>
SourceOffset::from_current_location(std::source_location location) {
    return read_file(location.file_name()).map([&](const std::string& text) {
        return std::pair<std::string, SourceOffset>(location.file_name(),
                                                    from_location(text, location.line(), location.column()));
    });
}

} // namespace miette
