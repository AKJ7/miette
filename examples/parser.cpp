// A calculator whose errors point into the expression.
//
//   cx run --example parser
//   cx run --example parser -- "1 + (2 * 3"

#include <cstddef>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

#include <miette/miette.hpp>

#include "support/print.hpp"

namespace {

struct UnexpectedToken {
    static constexpr std::string_view code = "calc::unexpected";
    static constexpr std::string_view help = "a number or `(` can be here";

    miette::Label<"here"> at;
    std::vector<miette::LabeledSpan> labels() const { return {at}; }

    std::string message() const { return "this isn't the start of an expression"; }
};

struct Unclosed {
    static constexpr std::string_view code = "calc::unclosed";

    miette::Label<"opened here"> open;
    miette::Label<"`)` expected here"> end;
    std::vector<miette::LabeledSpan> labels() const { return {open, end}; }

    std::string message() const { return "the parenthesis is never closed"; }
};

struct DivisionByZero {
    static constexpr std::string_view code = "calc::division_by_zero";

    miette::Label<"this is 0"> divisor;
    std::vector<miette::LabeledSpan> labels() const { return {divisor}; }

    std::string message() const { return "division by zero"; }
};

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    miette::Result<long> parse() {
        RESULT_TRY_ASSIGN(long value, sum());
        if (peek() != '\0') {
            return miette::Err(
                miette::report({.code = "calc::trailing",
                                .labels = {miette::LabeledSpan::at({at_, text_.size() - at_}, "this")}},
                               "there is something after the expression"));
        }
        return miette::Ok(value);
    }

private:
    miette::Result<long> sum() {
        RESULT_TRY_ASSIGN(long value, product());
        for (char c = peek(); c == '+' || c == '-'; c = peek()) {
            ++at_;
            RESULT_TRY_ASSIGN(long right, product());
            value = c == '+' ? value + right : value - right;
        }
        return miette::Ok(value);
    }

    miette::Result<long> product() {
        RESULT_TRY_ASSIGN(long value, atom());
        for (char c = peek(); c == '*' || c == '/'; c = peek()) {
            ++at_;
            peek(); // skips the spaces
            const std::size_t start = at_;
            RESULT_TRY_ASSIGN(long right, atom());
            if (c == '/' && right == 0) {
                return miette::Err(DivisionByZero{miette::SourceSpan::range(start, at_)});
            }
            value = c == '*' ? value * right : value / right;
        }
        return miette::Ok(value);
    }

    miette::Result<long> atom() {
        const char c = peek();
        const std::size_t start = at_;
        if (c == '(') {
            ++at_;
            RESULT_TRY_ASSIGN(long value, sum());
            if (peek() != ')') {
                return miette::Err(Unclosed{{start, 1}, {at_, 0}});
            }
            ++at_;
            return miette::Ok(value);
        }
        long value = 0;
        while (at_ < text_.size() && text_[at_] >= '0' && text_[at_] <= '9') {
            value = value * 10 + (text_[at_++] - '0');
        }
        if (at_ == start) {
            return miette::Err(UnexpectedToken{{start, 1}});
        }
        return miette::Ok(value);
    }

    /** @brief The next character that isn't a space, or `\0` at the end. */
    char peek() {
        while (at_ < text_.size() && text_[at_] == ' ') {
            ++at_;
        }
        return at_ < text_.size() ? text_[at_] : '\0';
    }

    std::string_view text_;
    std::size_t at_ = 0;
};

bool calculate(std::string_view text) {
    const auto value = Parser(text).parse().map_err([&](miette::Report report) {
        return std::move(report).with_source_code(miette::NamedSource("input", std::string(text)));
    });
    if (value.is_err()) {
        example::print(value.error());
        return false;
    }
    std::cout << text << " = " << *value << '\n';
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        return calculate(argv[1]) ? 0 : 1;
    }
    for (const char* text : {"1 + 2 * (3 - 4)", "2 * (3 + 4", "1 + * 2", "8 / (2 - 2)", "1 2"}) {
        calculate(text);
    }
}
