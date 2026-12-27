/**
 * @file backtrace.cpp
 * @brief Backtraces: whether to capture them, and what they look like.
 */
#include "backtrace.hpp"

#include <atomic>
#include <cstdlib>
#include <vector>

#include <miette/report_handler.hpp>

namespace miette {

// Defined here and not in the class, so the vtable is in one object file.
Backtrace::~Backtrace() = default;

namespace {

/** @brief What captures a backtrace; null in a program that doesn't include `<miette/backtrace.hpp>`. */
std::atomic<detail::CaptureBacktrace> capture = nullptr;

/** @brief The style that was set; -1 for none. */
std::atomic<int> chosen_style = -1;

/** @brief The name of a function without what it returns and takes: `std::vector<int> a::f<int>(int)` is `a::f<int>`. */
std::string_view function_name(std::string_view description) noexcept {
    if (const std::size_t module = description.find('!'); module != std::string_view::npos) {
        description.remove_prefix(module + 1); // `program!function+0x12`, on Windows
    }
    std::size_t depth = 0;
    std::size_t start = 0;
    for (std::size_t i = 0; i < description.size(); ++i) {
        const char c = description[i];
        if (constexpr std::string_view deduced = "decltype(auto)"; description.substr(i).starts_with(deduced)) {
            i += deduced.size() - 1; // its bracket isn't the one before the parameters
            continue;
        }
        if (description.substr(i).starts_with("operator") || (c == '(' && depth == 0 && i > start)) {
            break;
        }
        if (c == '<' || c == '(') {
            ++depth;
        } else if ((c == '>' || c == ')') && depth > 0) {
            --depth;
        } else if (c == ' ' && depth == 0) {
            start = i + 1;
        }
    }
    return description.substr(start);
}

} // namespace

BacktraceStyle backtrace_style() noexcept {
    if (const int style = chosen_style.load(); style >= 0) {
        return static_cast<BacktraceStyle>(style);
    }
    static const BacktraceStyle from_environment = detail::backtrace_style_of(term::system_environment);
    return from_environment;
}

void set_backtrace_style(BacktraceStyle style) noexcept { chosen_style = static_cast<int>(style); }

bool detail::register_backtraces(CaptureBacktrace function) noexcept {
    capture = function;
    return true;
}

std::shared_ptr<const Backtrace> detail::capture_backtrace() {
    const CaptureBacktrace function = capture.load();
    return function != nullptr && backtrace_style() != BacktraceStyle::Off ? function() : nullptr;
}

// --- rendering ----------------------------------------------------------------------------------

BacktraceStyle detail::backtrace_style_of(const term::Environment& environment) {
    std::optional<std::string> value = environment("MIETTE_BACKTRACE");
    if (!value.has_value()) {
        value = environment("RUST_BACKTRACE");
    }
    if (!value.has_value() || value->empty() || *value == "0") {
        return BacktraceStyle::Off;
    }
    return *value == "full" ? BacktraceStyle::Full : BacktraceStyle::Short;
}

void detail::append_backtrace(std::string& out, const Backtrace& backtrace, BacktraceStyle style) {
    std::vector<BacktraceFrame> frames;
    bool in_library = true; // the innermost functions are those that made the report
    for (std::size_t i = 0; i < backtrace.size(); ++i) {
        BacktraceFrame frame = backtrace.frame(i);
        if (style == BacktraceStyle::Full) {
            frames.push_back(std::move(frame));
            continue;
        }
        const std::string_view name = function_name(frame.function);
        const bool of_library = name.starts_with("miette::") || name.starts_with("result::");
        in_library = in_library && (of_library || name.starts_with("std::") || name.empty());
        if (in_library || of_library) {
            continue;
        }
        const bool is_main = name == "main" || name.starts_with("main(") || name.starts_with("main+");
        frames.push_back(std::move(frame));
        if (is_main) {
            break; // what is around it is the system's
        }
    }
    if (frames.empty()) {
        return;
    }
    out += "Backtrace:\n";
    const std::size_t width = std::to_string(frames.size() - 1).size() + 2;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const std::string number = std::to_string(i);
        out.append(width - number.size(), ' ');
        out += number + ": " + (frames[i].function.empty() ? "<unknown>" : frames[i].function) + '\n';
        if (!frames[i].file.empty()) {
            out.append(width + 2, ' ');
            out += "at " + frames[i].file + ':' + std::to_string(frames[i].line) + '\n';
        }
    }
}

} // namespace miette
