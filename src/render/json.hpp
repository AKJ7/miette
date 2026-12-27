/**
 * @file json.hpp
 * @brief Writing JSON. Not API.
 */
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace miette::json {

/** @brief Appends a JSON string. */
void append_string(std::string& out, std::string_view text);
/** @brief Appends a key with a string, and a comma. */
void append_member(std::string& out, std::string_view key, std::string_view value);
/** @brief The same, or nothing when there is no value. */
void append_member(std::string& out, std::string_view key, const std::optional<std::string>& value);

} // namespace miette::json
