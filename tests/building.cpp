// MietteDiagnostic, make_diagnostic, and diagnostic types with data members and labels.

#include <gtest/gtest.h>

#include <array>
#include <format>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <miette/miette.hpp>

using miette::DiagnosticRef;
using miette::Label;
using miette::LabeledSpan;
using miette::MietteDiagnostic;
using miette::Severity;

namespace {

struct BadVersion {
    static constexpr std::string_view code = "cx::manifest::bad_version";
    static constexpr std::string_view help = "quote it";

    miette::NamedSource src;
    Label<"this is a number"> span;
    [[nodiscard]] std::vector<miette::LabeledSpan> labels() const { return {span}; }

    [[nodiscard]] std::string message() const { return "the version must be a string"; }
};
static_assert(miette::check_diagnostic<BadVersion>());

struct ManyLabels {
    Label<"first"> first;
    std::optional<Label<"maybe">> maybe;
    Label<> plain;
    miette::SourceSpan span;
    LabeledSpan primary = LabeledSpan::new_primary_with_span("primary", {8, 1});
    std::vector<Label<"each">> each;
    [[nodiscard]] std::vector<LabeledSpan> labels() const {
        std::vector<LabeledSpan> all{first, plain, LabeledSpan::underline(span), primary};
        if (maybe) {
            all.insert(all.begin() + 1, *maybe);
        }
        all.insert(all.end(), each.begin(), each.end());
        return all;
    }

    [[nodiscard]] std::string message() const { return "many"; }
};
static_assert(miette::check_diagnostic<ManyLabels>());

/** @brief `labels()` returns a `V`. */
template <class V>
struct LabelsOf {
    V value;

    [[nodiscard]] const V& labels() const { return value; }
    [[nodiscard]] static std::string message() { return "labels"; }
};

/** @brief The parts of two diagnostics are the same. */
void expect_same(DiagnosticRef a, DiagnosticRef b) {
    EXPECT_EQ(a.message(), b.message());
    EXPECT_EQ(a.code(), b.code());
    EXPECT_EQ(a.severity(), b.severity());
    EXPECT_EQ(a.help(), b.help());
    EXPECT_EQ(a.url(), b.url());
    EXPECT_EQ(a.labels(), b.labels());
}

} // namespace

// --- MietteDiagnostic ---------------------------------------------------------------------------

TEST(MietteDiagnostic, StartsWithOnlyAMessage) {
    const MietteDiagnostic d("Oops, something went wrong!");
    EXPECT_EQ(d.message(), "Oops, something went wrong!");
    EXPECT_FALSE(d.code());
    EXPECT_FALSE(d.severity());
    EXPECT_FALSE(d.help());
    EXPECT_FALSE(d.url());
    EXPECT_TRUE(d.labels().empty());
    EXPECT_EQ(d.source_code(), nullptr);
    EXPECT_EQ(DiagnosticRef(d).severity(), Severity::Error);
}

TEST(MietteDiagnostic, With) {
    const auto d = MietteDiagnostic("message")
                       .with_code("foo::bar::baz")
                       .with_severity(Severity::Warning)
                       .with_help("help")
                       .with_url("https://example.org")
                       .with_label(LabeledSpan::at({0, 3}, "label"));
    EXPECT_EQ(d.code(), "foo::bar::baz");
    EXPECT_EQ(d.severity(), Severity::Warning);
    EXPECT_EQ(d.help(), "help");
    EXPECT_EQ(d.url(), "https://example.org");
    EXPECT_EQ(d.labels(), std::vector{LabeledSpan::at({0, 3}, "label")});

    const DiagnosticRef ref = d;
    EXPECT_EQ(ref.message(), "message");
    EXPECT_EQ(ref.code(), "foo::bar::baz");
    EXPECT_EQ(ref.severity(), Severity::Warning);
    EXPECT_EQ(ref.labels(), d.labels());
}

TEST(MietteDiagnostic, WithLabelsReplacesAndAndLabelsAppends) {
    const LabeledSpan a = LabeledSpan::at_offset(3, "add 'l'");
    const LabeledSpan b = LabeledSpan::at_offset(6, "add 'r'");
    const LabeledSpan c = LabeledSpan::at_offset(9, "add '!'");
    EXPECT_EQ(MietteDiagnostic("m").with_label(a).with_label(b).labels(), std::vector{b});
    EXPECT_EQ(MietteDiagnostic("m").with_label(a).with_labels({b, c}).labels(), (std::vector{b, c}));
    EXPECT_EQ(MietteDiagnostic("m").and_label(a).and_label(b).labels(), (std::vector{a, b}));
    EXPECT_EQ(MietteDiagnostic("m").and_label(a).and_labels({b, c}).labels(), (std::vector{a, b, c}));
    // Other ranges, and labels of other types.
    EXPECT_EQ(MietteDiagnostic("m").with_label(c).with_labels(std::array{a, b}).labels(), (std::vector{a, b}));
    EXPECT_EQ(MietteDiagnostic("m").with_label(a).and_labels(std::list{b, c}).labels(), (std::vector{a, b, c}));
    EXPECT_EQ(MietteDiagnostic("m").with_label(Label<"x">(1, 2)).labels(), std::vector{LabeledSpan::at({1, 2}, "x")});
}

TEST(MietteDiagnostic, ChangedInPlace) {
    MietteDiagnostic d("message");
    d = std::move(d).with_help("help");
    EXPECT_EQ(d.message(), "message");
    EXPECT_EQ(d.help(), "help");
}

TEST(MietteDiagnostic, SourceCodeAndEquality) {
    const auto source = std::make_shared<const miette::NamedSource>("file", "text");
    const auto d = MietteDiagnostic("m").with_source_code(source);
    EXPECT_EQ(d.source_code(), source.get());
    EXPECT_EQ(d, MietteDiagnostic(d));
    EXPECT_NE(d, MietteDiagnostic("m"));
    EXPECT_NE(MietteDiagnostic("m"), MietteDiagnostic("n"));
    EXPECT_EQ(MietteDiagnostic("m").with_source_code("text").source_code()->read_span({1, 2}, 0, 0).unwrap()->data(), "ex");
}

// --- make_diagnostic ----------------------------------------------------------------------------

TEST(MakeDiagnostic, FormatsTheMessage) {
    EXPECT_EQ(miette::make_diagnostic("unexpected end after `{}`", "key"), MietteDiagnostic("unexpected end after `key`"));
    EXPECT_EQ(miette::make_diagnostic("plain").with_code("c"), MietteDiagnostic("plain").with_code("c"));
}

// --- types with data members and labels ---------------------------------------------------------

TEST(Label, IsASpanWithAText) {
    constexpr Label<"text"> label(3, 4);
    static_assert(label.offset() == 3 && label.len() == 4 && label.text() == "text");
    static_assert(Label<>().text().empty());
    EXPECT_EQ(LabeledSpan(label), LabeledSpan::at({3, 4}, "text"));
    EXPECT_EQ(LabeledSpan(Label<>(3, 4)), LabeledSpan::underline({3, 4}));
    EXPECT_EQ(LabeledSpan(Label<"text">(miette::SourceSpan(3, 4))), LabeledSpan(label));
}

TEST(UserTypes, StaticPartsAndLabels) {
    const BadVersion d{miette::NamedSource("cx.toml", "version = 1.0"), {10, 3}};
    expect_same(d, MietteDiagnostic("the version must be a string")
                       .with_code("cx::manifest::bad_version")
                       .with_help("quote it")
                       .with_label(LabeledSpan::at({10, 3}, "this is a number")));
    EXPECT_EQ(DiagnosticRef(d).source_code(), &d.src);
}

TEST(UserTypes, EveryKindOfLabelMember) {
    ManyLabels d;
    d.first = {1, 1};
    d.plain = {3, 1};
    d.span = {4, 1};
    std::vector<LabeledSpan> expected{LabeledSpan::at({1, 1}, "first"), LabeledSpan::underline({3, 1}),
                                      LabeledSpan::underline({4, 1}), d.primary};
    EXPECT_EQ(DiagnosticRef(d).labels(), expected);

    d.maybe = {2, 1};
    d.each = {{5, 1}, {6, 1}};
    expected.insert(expected.begin() + 1, LabeledSpan::at({2, 1}, "maybe"));
    expected.push_back(LabeledSpan::at({5, 1}, "each"));
    expected.push_back(LabeledSpan::at({6, 1}, "each"));
    EXPECT_EQ(DiagnosticRef(d).labels(), expected);
}

TEST(UserTypes, EveryKindOfLabelsFunction) {
    const LabeledSpan a = LabeledSpan::at({1, 1}, "a");
    using A = Label<"a">;
    EXPECT_EQ(DiagnosticRef(LabelsOf<A>{{1, 1}}).labels(), std::vector{a});
    EXPECT_EQ(DiagnosticRef(LabelsOf<std::optional<A>>{A(1, 1)}).labels(), std::vector{a});
    EXPECT_TRUE(DiagnosticRef(LabelsOf<std::optional<A>>{std::nullopt}).labels().empty());
    EXPECT_EQ(DiagnosticRef(LabelsOf<std::vector<A>>{{A(1, 1), A(1, 1)}}).labels(), (std::vector{a, a}));
    EXPECT_EQ(DiagnosticRef(LabelsOf<std::vector<std::optional<A>>>{{std::nullopt, A(1, 1)}}).labels(), std::vector{a});
    EXPECT_EQ(DiagnosticRef(LabelsOf<std::vector<std::vector<LabeledSpan>>>{{{a}, {}, {a}}}).labels(), (std::vector{a, a}));
    EXPECT_EQ(DiagnosticRef(LabelsOf<std::vector<miette::SourceSpan>>{{{3, 1}}}).labels(),
              std::vector{LabeledSpan::underline({3, 1})});
}
