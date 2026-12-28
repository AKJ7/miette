// Fixes: applying them, and what each handler writes for them.

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

using miette::Fix;
using miette::FixErrorKind;
using miette::FixLevel;
using miette::MietteDiagnostic;
using miette::SourceSpan;

namespace {

std::string applied(std::string_view source, const std::vector<Fix>& fixes, FixLevel level = FixLevel::Certain) {
    auto result = miette::apply_fixes(source, fixes, level);
    return result.is_ok() ? *result : "error: " + result.error().message();
}

// --- applying -----------------------------------------------------------------------------------

TEST(ApplyFixes, MakesEveryKindOfEdit) {
    EXPECT_EQ(applied("standrad = 20", {Fix("f").replace({0, 8}, "standard")}), "standard = 20");
    EXPECT_EQ(applied("abc", {Fix("f").insert(0, "<").insert(3, ">")}), "<abc>");
    EXPECT_EQ(applied("a\nb\nc\n", {Fix("f").remove({2, 2})}), "a\nc\n");
    EXPECT_EQ(applied("", {Fix("f").insert(0, "x")}), "x");
    EXPECT_EQ(applied("abc", {}), "abc");
    EXPECT_EQ(applied("abc", {Fix("nothing")}), "abc");
}

TEST(ApplyFixes, OrderDoesNotMatter) {
    const Fix first = Fix("1").replace({0, 1}, "AA");
    const Fix second = Fix("2").replace({4, 1}, "").replace({2, 1}, "CCC");
    EXPECT_EQ(applied("abcde", {first, second}), "AAbCCCd");
    EXPECT_EQ(applied("abcde", {second, first}), "AAbCCCd");
}

TEST(ApplyFixes, EditsCanTouch) {
    EXPECT_EQ(applied("abcd", {Fix("1").replace({0, 2}, "x"), Fix("2").replace({2, 2}, "y")}), "xy");
    // An insertion at either end of what is replaced.
    EXPECT_EQ(applied("abcd", {Fix("1").replace({1, 2}, "-"), Fix("2").insert(1, "<"), Fix("3").insert(3, ">")}), "a<->d");
    // Insertions of one fix at the same place keep their order.
    EXPECT_EQ(applied("ab", {Fix("1").insert(1, "1").insert(1, "2").insert(1, "3")}), "a123b");
}

TEST(ApplyFixes, EditsCannotOverlap) {
    const auto kind = [](const std::vector<Fix>& fixes) {
        const auto result = miette::apply_fixes("abcdef", fixes);
        return result.is_err() ? std::optional(result.error().kind()) : std::nullopt;
    };
    EXPECT_EQ(kind({Fix("1").replace({0, 3}, "x"), Fix("2").replace({2, 2}, "y")}), FixErrorKind::Overlap);
    EXPECT_EQ(kind({Fix("1").replace({2, 2}, "x"), Fix("2").replace({0, 6}, "y")}), FixErrorKind::Overlap);
    EXPECT_EQ(kind({Fix("1").replace({2, 2}, "x"), Fix("2").replace({2, 2}, "x")}), FixErrorKind::Overlap);
    EXPECT_EQ(kind({Fix("1").replace({2, 3}, "x"), Fix("2").replace({2, 1}, "x")}), FixErrorKind::Overlap);
    EXPECT_EQ(kind({Fix("1").replace({0, 3}, "x").replace({1, 1}, "y")}), FixErrorKind::Overlap);
    EXPECT_EQ(kind({Fix("1").replace({0, 3}, "x"), Fix("2").insert(1, "y")}), FixErrorKind::Overlap);
    EXPECT_EQ(kind({Fix("1").insert(1, "x"), Fix("2").insert(1, "y")}), FixErrorKind::Overlap);
    EXPECT_EQ(applied("ab", {Fix("one").insert(1, "x"), Fix("two").insert(1, "y")}),
              "error: the fix `two` overlaps another");
}

TEST(ApplyFixes, EditsMustBeInTheSource) {
    constexpr auto max = static_cast<std::size_t>(-1);
    for (const SourceSpan span : {SourceSpan(4, 0), SourceSpan(0, 4), SourceSpan(3, 1), SourceSpan(1, max), SourceSpan(max, 1),
                                  SourceSpan(max, max)}) {
        const auto result = miette::apply_fixes("abc", std::vector{Fix("far").replace(span, "x")});
        ASSERT_TRUE(result.is_err());
        EXPECT_EQ(result.error().kind(), FixErrorKind::OutOfBounds);
        EXPECT_EQ(miette::DiagnosticRef(result.error()).code(), "miette::fix_out_of_bounds");
    }
}

TEST(ApplyFixes, GuessesOnlyOnRequest) {
    const std::vector fixes{Fix("sure").replace({0, 1}, "A"), Fix("guess").replace({1, 1}, "B").maybe_incorrect()};
    EXPECT_EQ(applied("ab", fixes), "Ab");
    EXPECT_EQ(applied("ab", fixes, FixLevel::All), "AB");
}

TEST(ApplyCompatibleFixes, SkipsWholeFixes) {
    const std::vector fixes{Fix("1").replace({0, 2}, "X"), Fix("2").replace({4, 1}, "Y").replace({1, 1}, "Z"),
                            Fix("3").replace({4, 1}, "E"), Fix("4").insert(99, "!"), Fix("5").insert(0, "?").maybe_incorrect()};
    const miette::FixedText fixed = miette::apply_compatible_fixes("abcdef", fixes);
    EXPECT_EQ(fixed.text, "XcdEf"); // the first edit of 2 isn't there either
    EXPECT_EQ(fixed.applied, 2U);
    EXPECT_EQ(fixed.skipped, (std::vector{fixes[1], fixes[3]}));
}

TEST(ApplyFixes, ErrorConvertsToAReport) {
    const auto fix = []() -> miette::Result<std::string> {
        RESULT_TRY_ASSIGN(std::string text, miette::apply_fixes("a", std::vector{Fix("f").remove({5, 1})}));
        return miette::Ok(std::move(text));
    };
    const auto result = fix();
    ASSERT_TRUE(result.is_err());
    EXPECT_NE(result.error().downcast_ref<miette::FixError>(), nullptr);
}

// --- where fixes come from ----------------------------------------------------------------------

template <class T>
struct Returns {
    T value;
    [[nodiscard]] static std::string message() { return "m"; }
    [[nodiscard]] const T& fixes() const { return value; }
};

TEST(Fixes, AreAPartOfADiagnostic) {
    const Fix fix = Fix("f").insert(0, "x");
    const auto count = [](miette::DiagnosticRef d) { return d.fixes().size(); };
    EXPECT_EQ(count(MietteDiagnostic("m")), 0U);
    EXPECT_EQ(count(MietteDiagnostic("m").with_fix(fix).and_fix(fix)), 2U);
    EXPECT_EQ(count(MietteDiagnostic("m").with_fix(fix).with_fix(fix)), 1U);
    EXPECT_EQ(count(Returns<Fix>{fix}), 1U);
    EXPECT_EQ(count(Returns<std::optional<Fix>>{std::nullopt}), 0U);
    EXPECT_EQ(count(Returns<std::optional<Fix>>{fix}), 1U);
    EXPECT_EQ(count(Returns<std::vector<Fix>>{{fix, fix, fix}}), 3U);
    EXPECT_EQ(count(Returns<std::optional<std::vector<Fix>>>{std::vector{fix, fix}}), 2U);
}

struct FromBase final : miette::DiagnosticBase {
    [[nodiscard]] std::string message() const override { return "m"; }
    [[nodiscard]] std::vector<Fix> fixes() const override { return {Fix("f")}; }
};

TEST(Fixes, StayInAReport) {
    const auto report = miette::Report(FromBase()).wrap_err("w").with_source_code(std::string("text"));
    ASSERT_EQ(report.fixes().size(), 1U);
    EXPECT_EQ(report.fixes().front().message(), "f");
    EXPECT_TRUE(miette::make_diagnostic("m").fixes().empty());
}

// --- drawing ------------------------------------------------------------------------------------

/** @brief What the graphical handler writes after the message, for a diagnostic without labels. */
std::string drawn(const std::string& source, std::vector<Fix> fixes,
                  const miette::GraphicalTheme& theme = miette::GraphicalTheme::unicode_nocolor()) {
    MietteDiagnostic d = MietteDiagnostic("m").with_source_code(source);
    for (Fix& fix : fixes) {
        d = std::move(d).and_fix(std::move(fix));
    }
    std::string out;
    miette::GraphicalReportHandler(theme).with_width(40).render_report(out, d);
    return out.substr(out.find('\n') + 1);
}

struct UnknownField {
    miette::NamedSource src;
    miette::Label<"unknown field"> span;
    [[nodiscard]] std::vector<miette::LabeledSpan> labels() const { return {span}; }

    [[nodiscard]] static std::string message() { return "unknown field `standrad`"; }
    [[nodiscard]] static std::string_view help() { return "the fields are listed in the manual"; }
    [[nodiscard]] std::vector<Fix> fixes() const { return {Fix("use `standard`").replace(span, "standard")}; }
};
static_assert(miette::check_diagnostic<UnknownField>());

TEST(DrawnFixes, AreAfterTheHelp) {
    const std::string text = "[package]\nname = \"x\"\nstandrad = 20\n";
    std::string out;
    miette::GraphicalReportHandler(miette::GraphicalTheme::unicode_nocolor())
        .render_report(out, UnknownField{miette::NamedSource("cx.toml", text), {21, 8}});
    EXPECT_EQ(out, R"(  × unknown field `standrad`
   ╭─[cx.toml:3:1]
 2 │ name = "x"
 3 │ standrad = 20
   · ────┬───
   ·     ╰── unknown field
   ╰────
  help: the fields are listed in the manual
  fix: use `standard`
   3 - standrad = 20
   3 + standard = 20
)");
}

TEST(DrawnFixes, OfSeveralLines) {
    EXPECT_EQ(drawn("a\nb\nc\nd\n", {Fix("join them").replace({3, 1}, ", ").replace({5, 1}, ", ")}), "  fix: join them\n"
                                                                                               "   2 - b\n"
                                                                                               "   3 - c\n"
                                                                                               "   4 - d\n"
                                                                                               "   2 + b, c, d\n");
    // All of a line, and the end of the file.
    EXPECT_EQ(drawn("a\nb\n", {Fix("f").remove({0, 2})}), "  fix: f\n   1 - a\n");
    EXPECT_EQ(drawn("a\nb\n", {Fix("f").remove({3, 1})}), "  fix: f\n");
}

TEST(DrawnFixes, InTwoPlacesNumbersTheNewLines) {
    std::string source;
    for (int i = 1; i <= 12; ++i) {
        source += "x\n";
    }
    EXPECT_EQ(drawn(source, {Fix("f").insert(0, "1\n2\n").replace({20, 1}, "y")}), "  fix: f\n"
                                                                                  "    1 + 1\n"
                                                                                  "    2 + 2\n"
                                                                                  "   11 - x\n"
                                                                                  "   13 + y\n");
}

TEST(DrawnFixes, AtTheEndOfTheFile) {
    EXPECT_EQ(drawn("a\n", {Fix("f").insert(2, "b\n")}), "  fix: f\n   2 + b\n");
    EXPECT_EQ(drawn("a", {Fix("f").insert(1, ";")}), "  fix: f\n   1 - a\n   1 + a;\n");
    EXPECT_EQ(drawn("a", {Fix("f").insert(1, "\nb")}), "  fix: f\n   2 + b\n");
    EXPECT_EQ(drawn("", {Fix("f").insert(0, "b")}), "  fix: f\n   1 + b\n");
}

TEST(DrawnFixes, OfRemovedLines) {
    EXPECT_EQ(drawn("a\nb\nc\n", {Fix("f").remove({2, 2})}), "  fix: f\n   2 - b\n");
    EXPECT_EQ(drawn("a\n\nc\n", {Fix("f").remove({2, 1})}), "  fix: f\n   2 -\n");
    EXPECT_EQ(drawn("a\nb\nc\n", {Fix("f").remove({0, 6})}), "  fix: f\n   1 - a\n   2 - b\n   3 - c\n");
}

TEST(DrawnFixes, OfTabsWideCharactersAndLineEnds) {
    EXPECT_EQ(drawn("\ta\tb\n", {Fix("f").replace({1, 1}, "abc")}), "  fix: f\n   1 -     a   b\n   1 +     abc b\n");
    EXPECT_EQ(drawn("\u4f60\u597d\n", {Fix("f").replace({3, 3}, "!")}), "  fix: f\n   1 - \u4f60\u597d\n   1 + \u4f60!\n");
    EXPECT_EQ(drawn("a\r\nb\r\nc\r\n", {Fix("f").replace({3, 1}, "x")}), "  fix: f\n   2 - b\n   2 + x\n");
    EXPECT_EQ(drawn("a\xff", {Fix("f").insert(0, "x")}), "  fix: f\n   1 - a\uFFFD\n   1 + xa\uFFFD\n");
}

TEST(DrawnFixes, OnlyTheTextWhenTheLinesAreUnknown) {
    EXPECT_EQ(drawn("a", {Fix("f").insert(9, "x")}), "  fix: f\n");
    EXPECT_EQ(drawn("abc", {Fix("f").remove({0, 2}).remove({1, 2})}), "  fix: f\n");
    EXPECT_EQ(drawn("abc", {Fix("f")}), "  fix: f\n");
    EXPECT_EQ(drawn("abc", {Fix("f").replace({0, 1}, "a")}), "  fix: f\n"); // nothing changes
    std::string out;
    miette::GraphicalReportHandler(miette::GraphicalTheme::unicode_nocolor())
        .render_report(out, MietteDiagnostic("m").with_fix(Fix("f").insert(0, "x")));
    EXPECT_EQ(out, "  × m\n  fix: f\n");
}

TEST(DrawnFixes, GuessesAndLongTexts) {
    EXPECT_EQ(drawn("a", {Fix("a text that is too long for one line of forty").insert(0, "x").maybe_incorrect()}),
              "  possible fix: a text that is too\n"
              "                long for one line of\n"
              "                forty\n"
              "   1 - a\n"
              "   1 + xa\n");
}

TEST(DrawnFixes, InEveryTheme) {
    const std::vector fixes{Fix("f").replace({0, 1}, "b")};
    EXPECT_EQ(drawn("a", fixes, miette::GraphicalTheme::none()), "  fix: f\n   1 - a\n   1 + b\n");
    EXPECT_EQ(drawn("a", fixes, miette::GraphicalTheme::unicode()), "\x1b[36m  fix: \x1b[0mf\n"
                                                                    "   \x1b[2m1\x1b[0m \x1b[31m-\x1b[0m a\n"
                                                                    "   \x1b[2m1\x1b[0m \x1b[36m+\x1b[0m b\n");
}

// --- the other handlers -------------------------------------------------------------------------

TEST(Fixes, InTheOtherHandlers) {
    const MietteDiagnostic d = MietteDiagnostic("m")
                                   .with_source_code(std::string("ab\n"))
                                   .with_fix(Fix("do \"it\"").replace({0, 1}, "x").insert(3, "y\n"))
                                   .and_fix(Fix("or this").maybe_incorrect());
    std::string text;
    miette::NarratableReportHandler().render_report(text, d);
    EXPECT_EQ(text, "m\n    Diagnostic severity: error\n"
                    "suggested fix: do \"it\"\n    remove line 1: ab\n    add line 1: xb\n    add line 2: y\n"
                    "possible fix: or this\n");
    text.clear();
    miette::JsonReportHandler().render_report(text, d);
    EXPECT_EQ(text, R"({"message": "m","severity": "error","causes": [],"filename": "","labels": [],"related": [],)"
                    R"("fixes": [{"message": "do \"it\"","maybe_incorrect": false,"edits": [)"
                    R"({"span": {"offset": 0,"length": 1},"replacement": "x"},)"
                    R"({"span": {"offset": 3,"length": 0},"replacement": "y\n"}]},)"
                    R"({"message": "or this","maybe_incorrect": true,"edits": []}]})");
    text.clear();
    miette::DebugReportHandler().render_report(text, d);
    EXPECT_EQ(text, "Diagnostic { message: \"m\", severity: \"Error\", fixes: [\"do \\\"it\\\"\", \"or this\"] }\n");
}

} // namespace
