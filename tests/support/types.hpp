// Diagnostic types shared by the tests.
#pragma once

#include <miette/miette.hpp>

#include <exception>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace test {

/** @brief The message and nothing else. */
struct OnlyMessage {
    std::string text = "only a message";
    [[nodiscard]] const std::string& message() const { return text; }
};

/** @brief An aggregate with the usual parts. */
struct BadVersion {
    miette::NamedSource source;
    miette::SourceSpan span;

    [[nodiscard]] std::string message() const { return "the version must be a string"; }
    [[nodiscard]] std::string_view code() const { return "cx::manifest::bad_version"; }
    [[nodiscard]] std::string help() const { return "quote it"; }
    [[nodiscard]] const miette::SourceCode* source_code() const { return &source; }
    [[nodiscard]] std::vector<miette::LabeledSpan> labels() const {
        return {miette::LabeledSpan::at(span, "this is a number")};
    }
};

/** @brief Every part. */
struct Everything {
    miette::TextSource text{"some text"};
    std::vector<OnlyMessage> others{{"first"}, {"second"}};
    OnlyMessage cause{"the cause"};
    std::runtime_error plain_cause{"the plain cause"};

    [[nodiscard]] const char* message() const { return "everything"; }
    [[nodiscard]] int code() const { return 42; }
    [[nodiscard]] miette::Severity severity() const { return miette::Severity::Warning; }
    [[nodiscard]] std::optional<std::string> help() const { return "help"; }
    [[nodiscard]] std::string url() const { return "https://example.org"; }
    [[nodiscard]] const miette::SourceCode& source_code() const { return text; }
    [[nodiscard]] std::vector<miette::LabeledSpan> labels() const {
        return {miette::LabeledSpan::at({5, 4}, "second"), miette::LabeledSpan::underline({0, 4})};
    }
    [[nodiscard]] const std::vector<OnlyMessage>& related() const { return others; }
    [[nodiscard]] const OnlyMessage& diagnostic_source() const { return cause; }
    [[nodiscard]] const std::exception* source() const { return &plain_cause; }
};

/** @brief The messages of the diagnostics related to `d`. */
inline std::vector<std::string> related_messages(miette::DiagnosticRef d) {
    std::vector<std::string> messages;
    d.for_each_related([&](miette::DiagnosticRef related) { messages.push_back(related.message()); });
    return messages;
}

} // namespace test
