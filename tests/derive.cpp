// Diagnostics from annotations, compared with the same ones written by hand. Only compilers with reflection have them: the
// cxx26 profile.

#include <gtest/gtest.h>

#include <miette/derive.hpp>
#include <miette/miette.hpp>

#if MIETTE_HAS_DERIVE

#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace derive = miette::derive;

namespace {

/** @brief Everything about a diagnostic, as two handlers write it. */
std::string rendered(miette::DiagnosticRef d) {
    std::string out;
    miette::GraphicalReportHandler(miette::GraphicalTheme::unicode_nocolor()).with_width(80).render_report(out, d);
    miette::JsonReportHandler().render_report(out, d);
    return out;
}

const miette::NamedSource manifest("cx.toml", "nmae = \"demo\"\nversion = 1.0\n");

// --- every annotation ---------------------------------------------------------------------------

struct [[=derive::diagnostic{.code = "cx::manifest::unknown_key",
                             .help = "remove `{key}`, or check the spelling",
                             .url = "https://example.org/{code}#{key}",
                             .severity = miette::Severity::Warning,
                             .exit_code = 3}]] [[=derive::message("unknown key `{key}` {{{line:02}}}")]] UnknownKey {
    std::string key;
    int line = 0;
    [[=derive::source_code]] miette::NamedSource text;
    [[=derive::label("`{key}` is here")]] miette::SourceSpan span;
    [[=derive::label(derive::primary, "and here")]] std::optional<miette::SourceSpan> second;
    [[=derive::label()]] std::vector<miette::SourceSpan> more;
    [[=derive::related]] std::vector<miette::Report> others;
};
static_assert(miette::check_diagnostic<UnknownKey>());

struct UnknownKeyByHand {
    static constexpr std::string_view code = "cx::manifest::unknown_key";
    static constexpr miette::Severity severity = miette::Severity::Warning;
    static constexpr int exit_code = 3;
    miette::NamedSource src;
    std::vector<miette::Report> others;
    [[nodiscard]] static std::string message() { return "unknown key `nmae` {01}"; }
    [[nodiscard]] static std::string help() { return "remove `nmae`, or check the spelling"; }
    [[nodiscard]] static std::string url() { return "https://example.org/cx::manifest::unknown_key#nmae"; }
    [[nodiscard]] static std::vector<miette::LabeledSpan> labels() {
        return {miette::LabeledSpan::at({0, 4}, "`nmae` is here"),
                miette::LabeledSpan::new_primary_with_span("and here", {13, 7}), miette::LabeledSpan::underline({5, 1}),
                miette::LabeledSpan::underline({21, 1})};
    }
    [[nodiscard]] const std::vector<miette::Report>& related() const { return others; }
};

TEST(Derive, IsLikeTheTypeWrittenByHand) {
    UnknownKey derived{.key = "nmae", .line = 1, .text = manifest, .span = {0, 4}, .second = miette::SourceSpan(13, 7),
                       .more = {{5, 1}, {21, 1}}, .others = {}};
    UnknownKeyByHand by_hand{.src = manifest, .others = {}};
    EXPECT_EQ(rendered(derived), rendered(by_hand));
    derived.others.push_back(miette::report("other"));
    by_hand.others.push_back(miette::report("other"));
    EXPECT_EQ(rendered(derived), rendered(by_hand));
    EXPECT_EQ(miette::DiagnosticRef(derived).labels(), by_hand.labels());
    EXPECT_EQ(miette::DiagnosticRef(derived).exit_code(), 3);

    derived.second.reset();
    derived.more.clear();
    EXPECT_EQ(miette::DiagnosticRef(derived).labels().size(), 1U);

    const miette::Report report = std::move(derived);
    EXPECT_TRUE(report.is<UnknownKey>());
    EXPECT_EQ(report.code(), "cx::manifest::unknown_key");
}

// --- causes, and parts in members ---------------------------------------------------------------

struct [[=derive::message("cannot load")]] LoadFailed {
    [[=derive::diagnostic_source]] miette::Report cause;
    [[=derive::help]] std::optional<std::string> advice;
    [[=derive::severity]] miette::Severity level = miette::Severity::Error;
};

struct [[=derive::message("cannot save")]] SaveFailed {
    [[=derive::source]] std::unique_ptr<miette::MietteDiagnostic> cause;
};

TEST(Derive, Causes) {
    const LoadFailed failed{.cause = miette::report({.code = "a::b"}, "no disk"),
                            .advice = "buy one",
                            .level = miette::Severity::Advice};
    const miette::DiagnosticRef d = failed;
    ASSERT_TRUE(d.diagnostic_source().has_value());
    EXPECT_EQ(d.diagnostic_source()->code(), "a::b");
    EXPECT_EQ(d.help(), "buy one");
    EXPECT_EQ(d.severity(), miette::Severity::Advice);
    EXPECT_EQ(miette::DiagnosticRef(LoadFailed{.cause = miette::report("x"), .advice = {}}).help(), std::nullopt);

    EXPECT_FALSE(miette::DiagnosticRef(SaveFailed{}).source().has_value());
    const SaveFailed saving{std::make_unique<miette::MietteDiagnostic>("full")};
    EXPECT_EQ(miette::DiagnosticRef(saving).source()->message(), "full");
}

// --- labels with texts of their own, bases, and parts found by name -----------------------------

struct Located {
    [[=derive::source_code]] miette::NamedSource text;
    [[=derive::label("here")]] miette::SourceSpan span;
};

class [[=derive::diagnostic{.code = "c::d"}]] Mixed : public Located {
public:
    explicit Mixed(std::string name) : Located{manifest, {0, 4}}, name_(std::move(name)) {}

    static constexpr std::string_view help = "found by name";
    [[nodiscard]] std::string message() const { return "mixed " + name_; }

private:
    [[=derive::label("of `{name_}`")]] std::vector<miette::LabeledSpan> own_{miette::LabeledSpan::at({5, 1}, "its own"),
                                                                              miette::LabeledSpan::underline({7, 1})};
    std::string name_;
};
static_assert(miette::check_diagnostic<Mixed>());

TEST(Derive, BasesAndPartsByName) {
    const Mixed mixed("x");
    const miette::DiagnosticRef d = mixed;
    EXPECT_EQ(d.message(), "mixed x");
    EXPECT_EQ(d.help(), "found by name");
    EXPECT_EQ(d.code(), "c::d");
    EXPECT_NE(d.source_code(), nullptr);
    const std::vector<miette::LabeledSpan> expected{miette::LabeledSpan::at({0, 4}, "here"),
                                                    miette::LabeledSpan::at({5, 1}, "its own"),
                                                    miette::LabeledSpan::at({7, 1}, "of `x`")};
    EXPECT_EQ(d.labels(), expected);
}

struct [[=derive::message("status {code}")]] Status {
    int code; // a member that isn't annotated isn't a part
};

TEST(Derive, MembersAreNotFoundByName) { EXPECT_EQ(miette::DiagnosticRef(Status{5}).code(), std::nullopt); }

// --- transparent --------------------------------------------------------------------------------

struct [[=derive::transparent]] Wrapper {
    UnknownKey inner;
};
struct [[=derive::transparent]] AnyError {
    miette::Report inner;
};

TEST(Derive, Transparent) {
    UnknownKey key{.key = "k", .line = 2, .text = manifest, .span = {0, 1}, .second = {}, .more = {}, .others = {}};
    key.others.push_back(miette::report("other"));
    const std::string expected = rendered(key);
    const Wrapper wrapper{std::move(key)};
    EXPECT_EQ(rendered(wrapper), expected);
    EXPECT_EQ(miette::DiagnosticRef(wrapper).exit_code(), 3);
    const AnyError any{miette::report({.code = "a::b"}, "m")};
    EXPECT_EQ(miette::DiagnosticRef(any).code(), "a::b");
}

// --- plain errors -------------------------------------------------------------------------------

struct [[=derive::message("port {port} is taken")]] PortTaken {
    int port;
};

TEST(Derive, OnlyAMessageCanBeFormatted) {
    EXPECT_EQ(std::format("<{:>20}>", PortTaken{80}), "<    port 80 is taken>");
    EXPECT_EQ(miette::Report(PortTaken{80}).message(), "port 80 is taken");
    static_assert(!std::is_default_constructible_v<std::formatter<UnknownKey, char>>);
    static_assert(!std::is_default_constructible_v<std::formatter<LoadFailed, char>>);
    static_assert(!miette::diagnostic<miette::NamedSource>);
}

} // namespace

#endif
