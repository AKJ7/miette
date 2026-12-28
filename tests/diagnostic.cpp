// The diagnostic concept, DiagnosticRef and labels.

#include <gtest/gtest.h>

#include <array>
#include <filesystem>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_set>
#include <vector>

#include <miette/miette.hpp>

#include "support/types.hpp"

using miette::DiagnosticRef;
using miette::LabeledSpan;
using miette::Severity;
using miette::SourceSpan;
using namespace test;

namespace {

/** @brief A type of another library. */
struct Foreign {
    int line = 0;
    int message = 0; // not a diagnostic's message
};

/** @brief Optional parts that are empty at run time. */
struct Absent {
    [[nodiscard]] std::string message() const { return "absent"; }
    [[nodiscard]] std::optional<std::string_view> code() const { return std::nullopt; }
    [[nodiscard]] const char* help() const { return nullptr; }
    [[nodiscard]] std::nullopt_t url() const { return std::nullopt; }
    [[nodiscard]] std::optional<Severity> severity() const { return std::nullopt; }
    [[nodiscard]] const miette::NamedSource* source_code() const { return nullptr; }
    [[nodiscard]] std::optional<std::vector<LabeledSpan>> labels() const { return std::nullopt; }
    [[nodiscard]] std::optional<std::vector<OnlyMessage>> related() const { return std::nullopt; }
    [[nodiscard]] const OnlyMessage* diagnostic_source() const { return nullptr; }
    [[nodiscard]] std::optional<DiagnosticRef> source() const { return std::nullopt; }
};

/** @brief Parts as data members. */
struct Data {
    static constexpr std::string_view code = "data::code";
    static constexpr const char* help = "data help";
    static constexpr Severity severity = Severity::Advice;
    std::optional<std::string> url;
    miette::NamedSource src{"file", "text"};

    [[nodiscard]] std::string message() const { return "data"; }
};

/** @brief Members named like parts, but which are something else. */
struct Unrelated {
    std::vector<int> code;
    int severity = 7;
    std::string src = "a path";
    std::string source = "a source";

    [[nodiscard]] std::string message() const { return "unrelated"; }
};

/** @brief An exception with members named like parts. */
class Odd : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
    [[nodiscard]] int severity() const { return 3; }
    [[nodiscard]] std::string help() const { return "odd help"; }
};

struct ArrayLabels {
    [[nodiscard]] std::string message() const { return "array"; }
    [[nodiscard]] std::array<LabeledSpan, 2> labels() const {
        return {LabeledSpan::at({1, 1}, "a"), LabeledSpan::at({2, 1}, "b")};
    }
};

struct ViewLabels {
    std::vector<std::size_t> offsets{4, 2};
    [[nodiscard]] std::string message() const { return "view"; }
    [[nodiscard]] auto labels() const {
        return offsets | std::views::transform([](std::size_t o) { return LabeledSpan::at_offset(o, "here"); });
    }
};

/** @brief Related diagnostics of several types, made on the fly or behind pointers. */
struct Pointers {
    std::vector<std::shared_ptr<OnlyMessage>> related_{std::make_shared<OnlyMessage>(OnlyMessage{"one"}), nullptr,
                                                       std::make_shared<OnlyMessage>(OnlyMessage{"two"})};
    [[nodiscard]] std::string message() const { return "pointers"; }
    [[nodiscard]] const auto& related() const { return related_; }
};
struct Mixed {
    OnlyMessage a{"a"};
    std::runtime_error b{"b"};
    [[nodiscard]] std::string message() const { return "mixed"; }
    [[nodiscard]] std::vector<DiagnosticRef> related() const { return {a, b}; }
};
struct OnTheFly {
    [[nodiscard]] std::string message() const { return "on the fly"; }
    [[nodiscard]] std::vector<OnlyMessage> related() const { return {{"made"}, {"now"}}; }
};

/** @brief A diagnostic that contains others of its own type. */
struct Tree {
    std::string text;
    std::vector<Tree> children;
    [[nodiscard]] const std::string& message() const { return text; }
    [[nodiscard]] const std::vector<Tree>& related() const { return children; }
};

struct DiagnosticCause {
    std::unique_ptr<OnlyMessage> cause = std::make_unique<OnlyMessage>();
    [[nodiscard]] std::string message() const { return "outer"; }
    [[nodiscard]] const std::unique_ptr<OnlyMessage>& diagnostic_source() const { return cause; }
};
struct SourceIsDiagnostic {
    OnlyMessage cause;
    [[nodiscard]] std::string message() const { return "outer"; }
    [[nodiscard]] const OnlyMessage* source() const { return &cause; }
};
struct SourceIsException {
    std::runtime_error cause{"plain"};
    [[nodiscard]] std::string message() const { return "outer"; }
    [[nodiscard]] const std::exception& source() const { return cause; }
};

class Virtual : public miette::DiagnosticBase {
public:
    [[nodiscard]] std::string message() const override { return "virtual"; }
    [[nodiscard]] std::optional<std::string> code() const override { return "virtual::code"; }
    [[nodiscard]] std::vector<DiagnosticRef> related() const override { return {other_}; }
    [[nodiscard]] std::optional<DiagnosticRef> diagnostic_source() const override { return other_; }

private:
    OnlyMessage other_;
};

} // namespace

template <>
struct miette::diagnostic_traits<Foreign> {
    static std::string message(const Foreign&) { return "foreign"; }
    static std::string code(const Foreign& f) { return "line" + std::to_string(f.line); }
};

// --- what is a diagnostic -----------------------------------------------------------------------

static_assert(miette::diagnostic<OnlyMessage>);
static_assert(miette::diagnostic<const BadVersion&>);
static_assert(miette::diagnostic<Everything>);
static_assert(miette::diagnostic<Foreign>);
static_assert(miette::diagnostic<Tree>);
static_assert(miette::diagnostic<std::runtime_error>);
static_assert(miette::diagnostic<std::exception>);
static_assert(miette::diagnostic<std::error_code>);
static_assert(miette::diagnostic<miette::DiagnosticBase>);
static_assert(miette::diagnostic<DiagnosticRef>);
static_assert(!miette::diagnostic<int>);
static_assert(!miette::diagnostic<void>);
static_assert(!miette::diagnostic<std::string>);
static_assert(!miette::diagnostic<miette::NamedSource>);
static_assert(!std::is_convertible_v<int, DiagnosticRef>);
static_assert(std::is_trivially_copyable_v<DiagnosticRef> && sizeof(DiagnosticRef) == 2 * sizeof(void*));

static_assert(miette::check_diagnostic<OnlyMessage>());
static_assert(miette::check_diagnostic<BadVersion>());
static_assert(miette::check_diagnostic<Everything>());
static_assert(miette::check_diagnostic<Foreign>());
static_assert(miette::check_diagnostic<Absent>());
static_assert(miette::check_diagnostic<Data>());
static_assert(miette::check_diagnostic<ViewLabels>());
static_assert(miette::check_diagnostic<Tree>());
static_assert(miette::check_diagnostic<DiagnosticCause>());
static_assert(miette::check_diagnostic<miette::DiagnosticBase>());
static_assert(miette::check_diagnostic<miette::MietteDiagnostic>());
static_assert(miette::check_diagnostic<miette::MietteError>());
static_assert(miette::check_diagnostic<std::system_error>());

// --- the parts ----------------------------------------------------------------------------------

TEST(Severity, IsOrdered) {
    static_assert(Severity::Advice < Severity::Warning && Severity::Warning < Severity::Error);
}

TEST(Diagnostic, OnlyMessage) {
    const OnlyMessage object;
    const DiagnosticRef d = object;
    EXPECT_EQ(d.message(), "only a message");
    EXPECT_FALSE(d.code());
    EXPECT_EQ(d.severity(), Severity::Error);
    EXPECT_FALSE(d.help());
    EXPECT_FALSE(d.url());
    EXPECT_EQ(d.source_code(), nullptr);
    EXPECT_TRUE(d.labels().empty());
    EXPECT_TRUE(related_messages(d).empty());
    EXPECT_FALSE(d.diagnostic_source());
    EXPECT_FALSE(d.source());
}

TEST(Diagnostic, Aggregate) {
    const BadVersion object{miette::NamedSource("cx.toml", "version = 1.0"), {10, 3}};
    const DiagnosticRef d = object;
    EXPECT_EQ(d.code(), "cx::manifest::bad_version");
    EXPECT_EQ(d.help(), "quote it");
    EXPECT_EQ(d.source_code(), &object.source);
    EXPECT_EQ(d.labels(), object.labels());
    EXPECT_EQ(d.source_code()->read_span(d.labels().at(0).inner(), 0, 0).unwrap()->data(), "1.0");
}

TEST(Diagnostic, EveryPart) {
    const Everything object;
    const DiagnosticRef d = object;
    EXPECT_EQ(d.message(), "everything");
    EXPECT_EQ(d.code(), "42");
    EXPECT_EQ(d.severity(), Severity::Warning);
    EXPECT_EQ(d.help(), "help");
    EXPECT_EQ(d.url(), "https://example.org");
    EXPECT_EQ(d.source_code(), &object.text);
    EXPECT_EQ(d.labels(), object.labels());
    EXPECT_EQ(related_messages(d), (std::vector<std::string>{"first", "second"}));
    EXPECT_EQ(d.diagnostic_source().value().message(), "the cause");
    EXPECT_EQ(d.source().value().message(), "the plain cause");
}

TEST(Diagnostic, PartsAbsentAtRunTime) {
    const Absent object;
    const DiagnosticRef d = object;
    EXPECT_FALSE(d.code());
    EXPECT_FALSE(d.help());
    EXPECT_FALSE(d.url());
    EXPECT_EQ(d.severity(), Severity::Error);
    EXPECT_EQ(d.source_code(), nullptr);
    EXPECT_TRUE(d.labels().empty());
    EXPECT_TRUE(related_messages(d).empty());
    EXPECT_FALSE(d.diagnostic_source());
    EXPECT_FALSE(d.source());
}

// --- how the parts are found --------------------------------------------------------------------

TEST(Diagnostic, DataMembers) {
    Data object;
    const DiagnosticRef d = object;
    EXPECT_EQ(d.code(), "data::code");
    EXPECT_EQ(d.help(), "data help");
    EXPECT_EQ(d.severity(), Severity::Advice);
    EXPECT_FALSE(d.url());
    object.url = "https://example.org";
    EXPECT_EQ(d.url(), "https://example.org");
    EXPECT_EQ(d.source_code(), &object.src);
}

TEST(Diagnostic, MembersThatOnlyLookLikePartsAreIgnored) {
    const Unrelated object;
    const DiagnosticRef d = object;
    EXPECT_FALSE(d.code());
    EXPECT_EQ(d.severity(), Severity::Error);
    EXPECT_EQ(d.source_code(), nullptr);
    EXPECT_FALSE(d.source());
}

TEST(Diagnostic, Traits) {
    const Foreign object{12};
    const DiagnosticRef d = object;
    EXPECT_EQ(d.message(), "foreign");
    EXPECT_EQ(d.code(), "line12");
    EXPECT_FALSE(d.help());
}

TEST(Diagnostic, ExceptionsAndErrorCodes) {
    const std::runtime_error error("boom");
    EXPECT_EQ(DiagnosticRef(error).message(), "boom");
    EXPECT_FALSE(DiagnosticRef(error).code());
    const std::exception& base = error; // the dynamic type's what()
    EXPECT_EQ(DiagnosticRef(base).message(), "boom");

    const Odd odd("odd");
    EXPECT_EQ(DiagnosticRef(odd).severity(), Severity::Error);
    EXPECT_EQ(DiagnosticRef(odd).help(), "odd help");

    const std::error_code code = std::make_error_code(std::errc::no_such_file_or_directory);
    EXPECT_EQ(DiagnosticRef(code).message(), code.message());
    EXPECT_EQ(DiagnosticRef(code).code(), "generic::" + std::to_string(code.value()));
    const std::system_error system(code, "open");
    EXPECT_EQ(DiagnosticRef(system).message(), system.what());
    EXPECT_EQ(DiagnosticRef(system).code(), DiagnosticRef(code).code());
}

// --- labels, related diagnostics and causes -----------------------------------------------------

TEST(Diagnostic, LabelRanges) {
    const ArrayLabels array;
    EXPECT_EQ(DiagnosticRef(array).labels(),
              (std::vector{LabeledSpan::at({1, 1}, "a"), LabeledSpan::at({2, 1}, "b")}));
    const ViewLabels view;
    EXPECT_EQ(DiagnosticRef(view).labels(),
              (std::vector{LabeledSpan::at_offset(4, "here"), LabeledSpan::at_offset(2, "here")}));
}

TEST(Diagnostic, UnusableLabelTypes) {
    static_assert(!miette::detail::label_values<int>);
    static_assert(!miette::detail::label_values<std::string>);
    static_assert(!miette::detail::label_values<std::filesystem::path>);
}

TEST(Diagnostic, Related) {
    const Pointers pointers;
    EXPECT_EQ(related_messages(pointers), (std::vector<std::string>{"one", "two"}));
    const Mixed mixed;
    EXPECT_EQ(related_messages(mixed), (std::vector<std::string>{"a", "b"}));
    const OnTheFly made;
    EXPECT_EQ(related_messages(made), (std::vector<std::string>{"made", "now"}));
    const Tree tree{"root", {{"left", {}}, {"right", {{"leaf", {}}}}}};
    EXPECT_EQ(related_messages(tree), (std::vector<std::string>{"left", "right"}));
    EXPECT_EQ(related_messages(tree.children[1]), (std::vector<std::string>{"leaf"}));
}

TEST(Diagnostic, OneCauseServesAsBoth) {
    const DiagnosticCause full;
    EXPECT_EQ(DiagnosticRef(full).source().value().downcast_ref<OnlyMessage>(), full.cause.get());
    const SourceIsDiagnostic source;
    EXPECT_EQ(DiagnosticRef(source).diagnostic_source().value().downcast_ref<OnlyMessage>(), &source.cause);
    const SourceIsException plain;
    EXPECT_EQ(DiagnosticRef(plain).source().value().message(), "plain");
    EXPECT_FALSE(DiagnosticRef(plain).diagnostic_source());
}

// --- DiagnosticRef and DiagnosticBase -----------------------------------------------------------

TEST(Diagnostic, Downcast) {
    const OnlyMessage object;
    const DiagnosticRef d = object;
    EXPECT_TRUE(d.is<OnlyMessage>());
    EXPECT_EQ(d.downcast_ref<OnlyMessage>(), &object);
    EXPECT_FALSE(d.is<BadVersion>());
    EXPECT_EQ(d.downcast_ref<Tree>(), nullptr);
    const DiagnosticRef copy = d;
    EXPECT_TRUE(copy.is<OnlyMessage>());
}

TEST(Diagnostic, VirtualBase) {
    const Virtual object;
    const miette::DiagnosticBase& base = object;
    const DiagnosticRef d = base;
    EXPECT_EQ(d.message(), "virtual");
    EXPECT_EQ(d.code(), "virtual::code");
    EXPECT_FALSE(d.help());
    EXPECT_FALSE(d.url());
    EXPECT_EQ(d.severity(), Severity::Error);
    EXPECT_EQ(d.source_code(), nullptr);
    EXPECT_TRUE(d.labels().empty());
    EXPECT_EQ(related_messages(d), (std::vector<std::string>{"only a message"}));
    EXPECT_TRUE(d.source().value().is<OnlyMessage>());
}

// --- LabeledSpan --------------------------------------------------------------------------------

TEST(LabeledSpan, Constructors) {
    const LabeledSpan plain("text", 2, 3);
    EXPECT_EQ(plain.label(), "text");
    EXPECT_EQ(plain.offset(), 2U);
    EXPECT_EQ(plain.len(), 3U);
    EXPECT_EQ(plain.inner(), SourceSpan(2, 3));
    EXPECT_FALSE(plain.primary());
    EXPECT_FALSE(plain.is_empty());

    EXPECT_EQ(LabeledSpan::new_with_span("text", {2, 3}), plain);
    EXPECT_EQ(LabeledSpan::at({2, 3}, "text"), plain);
    EXPECT_EQ(LabeledSpan::at_offset(4, "point"), LabeledSpan("point", 4, 0));
    EXPECT_TRUE(LabeledSpan::at_offset(4, "point").is_empty());
    EXPECT_EQ(LabeledSpan::underline(SourceSpan::range(12, 16)), LabeledSpan(std::nullopt, 12, 4));

    const LabeledSpan primary = LabeledSpan::new_primary_with_span("text", {2, 3});
    EXPECT_TRUE(primary.primary());
    EXPECT_NE(primary, plain);
    EXPECT_EQ(LabeledSpan(primary).set_primary(false), plain);
}

TEST(LabeledSpan, SetLabelAndHash) {
    LabeledSpan label = LabeledSpan::underline({2, 3});
    label.set_label("text");
    EXPECT_EQ(label, LabeledSpan("text", 2, 3));
    const std::unordered_set<LabeledSpan> labels{label, LabeledSpan("text", 2, 3), LabeledSpan::underline({2, 3}),
                                                 LabeledSpan(label).set_primary(true)};
    EXPECT_EQ(labels.size(), 3U);
}
