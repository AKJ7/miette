// The emitter: its formats, counts and options, and many threads.

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS // getenv
#endif
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <miette/emitter.hpp>
#include <miette/miette.hpp>

using miette::Emitter;
using miette::EmitterOpts;
using miette::Format;
using miette::LabeledSpan;
using miette::MietteDiagnostic;
using miette::Severity;

namespace {

/** @brief Reports that look the same on every terminal. */
const bool hook_is_set = miette::set_hook([](miette::DiagnosticRef) {
                             return std::make_unique<miette::GraphicalReportHandler>(
                                 miette::GraphicalReportHandler(miette::GraphicalTheme::unicode_nocolor()).with_width(80));
                         }).is_ok();

/** @brief Options that write to a string. */
EmitterOpts to(std::string& out) {
    return EmitterOpts().output([&out](std::string_view text) { out += text; });
}

MietteDiagnostic error(const std::string& message) { return MietteDiagnostic(message); }
MietteDiagnostic warning(const std::string& message) { return MietteDiagnostic(message).with_severity(Severity::Warning); }

MietteDiagnostic at(const std::string& file, std::size_t offset, const std::string& message) {
    return MietteDiagnostic(message)
        .with_code("a::b")
        .with_label(LabeledSpan::at({offset, 1}, "here"))
        .with_source_code(miette::NamedSource(file, "ab\ncd\n"));
}

// --- the summary --------------------------------------------------------------------------------

/** @brief The summary after a number of errors and warnings. */
std::string summary(std::size_t errors, std::size_t warnings, bool deny = false) {
    std::string out;
    Emitter emitter(to(out).deduplicate(false).deny_warnings(deny));
    for (std::size_t i = 0; i < errors; ++i) {
        emitter.emit(error("e"));
    }
    for (std::size_t i = 0; i < warnings; ++i) {
        emitter.emit(warning("w"));
    }
    out.clear();
    const auto result = emitter.finish();
    EXPECT_EQ(result.is_err(), errors > 0 || (deny && warnings > 0));
    if (result.is_err()) {
        EXPECT_EQ("error: " + result.error().message() + '\n', out);
        const auto* failure = result.error().downcast_ref<miette::EmittedErrors>();
        EXPECT_TRUE(failure != nullptr && failure->errors() == errors && failure->warnings() == warnings);
    }
    return out;
}

TEST(Emitter, Summary) {
    EXPECT_EQ(summary(0, 0), "");
    EXPECT_EQ(summary(0, 1), "warning: 1 warning emitted\n");
    EXPECT_EQ(summary(0, 2), "warning: 2 warnings emitted\n");
    EXPECT_EQ(summary(1, 0), "error: aborting due to 1 previous error\n");
    EXPECT_EQ(summary(2, 0), "error: aborting due to 2 previous errors\n");
    EXPECT_EQ(summary(1, 1), "error: aborting due to 1 previous error; 1 warning emitted\n");
    EXPECT_EQ(summary(3, 2), "error: aborting due to 3 previous errors; 2 warnings emitted\n");
    EXPECT_EQ(summary(0, 1, true), "error: aborting due to 1 warning, because warnings are denied\n");
    EXPECT_EQ(summary(0, 2, true), "error: aborting due to 2 warnings, because warnings are denied\n");
    EXPECT_EQ(summary(1, 2, true), "error: aborting due to 1 previous error; 2 warnings emitted\n");
    EXPECT_EQ(summary(0, 0, true), "");
}

TEST(Emitter, StartsAnewAfterFinish) {
    std::string out;
    Emitter emitter(to(out).max_errors(1));
    EXPECT_FALSE(emitter.emit(error("e")));
    EXPECT_TRUE(emitter.finish().is_err());
    EXPECT_EQ(emitter.errors(), 0U);
    out.clear();
    EXPECT_TRUE(emitter.finish().is_ok());
    EXPECT_EQ(out, "");
    emitter.emit(error("e")); // not a duplicate, and not too many
    EXPECT_EQ(emitter.errors(), 1U);
}

// --- formats ------------------------------------------------------------------------------------

/** @brief What an emitter writes for a fixed set of diagnostics. */
std::string everything(Format format) {
    std::string out;
    Emitter emitter(to(out).format(format));
    emitter.emit(miette::Report(at("a.txt", 3, "bad\nletter")).wrap_err("failed"));
    emitter.emit(warning("no place"));
    emitter.emit(error("no name")
                     .with_severity(Severity::Advice)
                     .with_labels(std::vector{LabeledSpan::underline({0, 1}),
                                              LabeledSpan::new_primary_with_span("x", {4, 1})})
                     .with_source_code("ab\ncd\n"));
    EXPECT_TRUE(emitter.finish().is_err());
    return out;
}

TEST(Emitter, WritesReports) {
    ASSERT_TRUE(hook_is_set);
    EXPECT_EQ(everything(Format::Human), R"(a::b

  × failed
  ╰─▶ bad
      letter
   ╭─[a.txt:2:1]
 1 │ ab
 2 │ cd
   · ┬
   · ╰── here
   ╰────

  ⚠ no place

  ☞ no name
   ╭─[2:2]
 1 │ ab
   · ─
 2 │ cd
   ·  ┬
   ·  ╰── x
   ╰────

error: aborting due to 1 previous error; 1 warning emitted
)");
}

TEST(Emitter, WritesOneJsonObjectPerLine) {
    EXPECT_EQ(
        everything(Format::Json),
        R"({"message": "failed","code": "a::b","severity": "error","causes": ["bad\nletter"],"filename": "a.txt","labels": [{"label": "here","span": {"offset": 3,"length": 1}}],"related": []}
{"message": "no place","severity": "warning","causes": [],"labels": [],"related": []}
{"message": "no name","severity": "advice","causes": [],"filename": "","labels": [{"span": {"offset": 0,"length": 1}},{"label": "x","span": {"offset": 4,"length": 1}}],"related": []}
{"message": "aborting due to 1 previous error; 1 warning emitted","severity": "error","causes": [],"labels": [],"related": []}
)");
}

TEST(Emitter, WritesLinesForEditors) {
    EXPECT_EQ(everything(Format::Short), "a.txt:2:1: error[a::b]: failed: bad letter\n"
                                         "warning: no place\n"
                                         "<source>:2:2: note: no name\n"
                                         "error: aborting due to 1 previous error; 1 warning emitted\n");
}

/** @brief A diagnostic with others, which are in its source. */
struct Many {
    miette::NamedSource src{"m.txt", "ab\ncd\n"};
    std::vector<miette::Report> others{};
    [[nodiscard]] static std::string message() { return "many"; }
    [[nodiscard]] const std::vector<miette::Report>& related() const { return others; }
};

TEST(Emitter, ShortLinesForRelatedDiagnostics) {
    std::string out;
    Emitter emitter(to(out).format(Format::Short));
    Many many;
    many.others.emplace_back(error("one").with_label(LabeledSpan::underline({3, 1})));
    many.others.emplace_back(error("two").with_label(LabeledSpan::underline({90, 1})));
    emitter.emit(std::move(many));
    EXPECT_EQ(out, "error: many\nm.txt:2:1: error: one\nerror: two\n");
}

/** @brief `outer`, related to it `middle`, and to that `inner`, which has a label and a fix. */
Many nested(const std::string& inner_help = "") {
    Many middle;
    middle.src = miette::NamedSource("middle.txt", "ab\ncd\n");
    middle.others.emplace_back(error("inner")
                                   .with_code("in::ner")
                                   .with_help(inner_help)
                                   .with_label(LabeledSpan::underline({3, 1}))
                                   .with_fix(miette::Fix("f").replace({3, 1}, "C")));
    Many outer;
    outer.others.emplace_back(std::move(middle));
    return outer;
}

TEST(Emitter, FollowsRelatedDiagnosticsToTheEnd) {
    std::string out;
    Emitter emitter(to(out).format(Format::Short));
    emitter.emit(nested());
    EXPECT_EQ(out, "error: many\nerror: many\nmiddle.txt:2:1: error[in::ner]: inner\n");
    const std::vector<miette::SourceFixes> fixes = emitter.take_fixes();
    ASSERT_EQ(fixes.size(), 1U);
    EXPECT_EQ(fixes[0].source, "middle.txt");

    std::string sarif;
    Emitter sarif_emitter(to(sarif).format(Format::Sarif));
    sarif_emitter.emit(nested());
    EXPECT_TRUE(sarif_emitter.finish().is_err());
    EXPECT_NE(sarif.find("\"uri\": \"middle.txt\""), std::string::npos) << sarif;
    EXPECT_NE(sarif.find("\"text\": \"inner"), std::string::npos) << sarif;
}

/** @brief A diagnostic that is related to itself. */
struct Circle {
    [[nodiscard]] static std::string message() { return "round"; }
    [[nodiscard]] std::vector<miette::DiagnosticRef> related() const { return {miette::DiagnosticRef(*this)}; }
};

TEST(Emitter, RelatedDiagnosticsInACircleEnd) {
    for (const Format format : {Format::Short, Format::Sarif}) {
        std::string out;
        Emitter emitter(to(out).format(format));
        emitter.emit(Circle());
        EXPECT_TRUE(emitter.finish().is_err());
        EXPECT_NE(out.find("round"), std::string::npos);
    }
}

// --- SARIF --------------------------------------------------------------------------------------

/** @brief Everything SARIF has a place for. */
std::string sarif(EmitterOpts options) {
    std::string out;
    const miette::NamedSource source("src\\a b.txt", std::string("h\u00e9llo {w}\r\nsecond line\n"));
    Emitter emitter(std::move(options).format(Format::Sarif).output([&](std::string_view text) { out += text; }));
    MietteDiagnostic full = error("bad {word}")
                                .with_code("a::b")
                                .with_url("https://example.org/a b")
                                .with_help("say \"world\"")
                                .with_source_code(source)
                                .with_label(LabeledSpan::at({0, 6}, "first"))
                                .and_label(LabeledSpan::new_primary_with_span("this one", {7, 3}))
                                .and_label(LabeledSpan::at({0, 1}, "elsewhere").in(miette::NamedSource("/abs/x.h", "x")))
                                .with_fix(miette::Fix("say it").replace({8, 1}, "world").insert(24, "end\n"))
                                .and_fix(miette::Fix("a guess").insert(0, "x").maybe_incorrect());
    emitter.emit(miette::Report(std::move(full)).wrap_err("failed"));
    emitter.emit(warning("no place"));
    emitter.emit(error("no name").with_code("a::b").with_severity(Severity::Advice).with_source_code("ab").with_label(
        LabeledSpan::underline({0, 1})));
    Many many;
    many.others.emplace_back(error("one").with_code("other").with_label(LabeledSpan::underline({3, 1})));
    emitter.emit(std::move(many));
    EXPECT_EQ(out, ""); // it is one document
    EXPECT_TRUE(emitter.finish().is_err());
    return out;
}

TEST(Emitter, WritesSarif) {
    const std::filesystem::path path = std::filesystem::path(__FILE__).parent_path() / "data" / "emitter.sarif";
    const std::string actual = sarif(EmitterOpts().tool("mylint", "1.2.0"));
    if (std::getenv("MIETTE_UPDATE_SNAPSHOTS") != nullptr) {
        std::ofstream(path, std::ios::binary) << actual;
        return;
    }
    std::ifstream file(path, std::ios::binary);
    std::string expected((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    std::erase(expected, '\r');
    EXPECT_EQ(expected, actual);
}

TEST(Emitter, WritesSarifWithoutDiagnostics) {
    std::string out;
    Emitter emitter(to(out).format(Format::Sarif));
    EXPECT_TRUE(emitter.finish().is_ok());
    EXPECT_EQ(out, R"({"$schema": "https://json.schemastore.org/sarif-2.1.0.json","version": "2.1.0","runs": [)"
                   R"({"tool": {"driver": {"name": "miette","rules": []}},"columnKind": "unicodeCodePoints",)"
                   R"("newlineSequences": ["\r\n","\n","\r"],"results": []}]})"
                   "\n");
}

TEST(Emitter, SarifNamesFilesAsUris) {
    const auto uri = [](const std::string& name) {
        std::string out;
        Emitter emitter(to(out).format(Format::Sarif));
        emitter.emit(at(name, 0, "m"));
        EXPECT_TRUE(emitter.finish().is_err());
        const std::size_t start = out.find("\"uri\": \"") + 8;
        return out.substr(start, out.find('"', start) - start);
    };
    EXPECT_EQ(uri("src/a.c"), "src/a.c");
    EXPECT_EQ(uri("src\\a.c"), "src/a.c");
    EXPECT_EQ(uri("/home/a#b.c"), "file:///home/a%23b.c");
    EXPECT_EQ(uri("C:\\x\\a.c"), "file:///C:/x/a.c");
    EXPECT_EQ(uri("<stdin>"), "%3Cstdin%3E");
    EXPECT_EQ(uri("a:b%.c"), "a%3Ab%25.c");
    EXPECT_EQ(uri("\u00e9.c"), "%C3%A9.c");
}

TEST(Emitter, SarifCountsEveryLineEnd) {
    const auto start = [](const std::string& text, std::size_t offset) {
        std::string out;
        Emitter emitter(to(out).format(Format::Sarif));
        emitter.emit(error("m").with_label(LabeledSpan::underline({offset, 1})).with_source_code(miette::NamedSource("a", text)));
        EXPECT_TRUE(emitter.finish().is_err());
        EXPECT_NE(out.find(R"("newlineSequences": ["\r\n","\n","\r"])"), std::string::npos);
        const std::size_t from = out.find("\"startLine\"");
        return out.substr(from, out.find(",\"endLine\"") - from);
    };
    EXPECT_EQ(start("a\rb\rcd\re", 5), R"("startLine": 3,"startColumn": 2)");
    EXPECT_EQ(start("a\nb\ncd\ne", 5), R"("startLine": 3,"startColumn": 2)");
    EXPECT_EQ(start("a\r\nb\r\ncd\r\ne", 7), R"("startLine": 3,"startColumn": 2)");
    EXPECT_EQ(start("a\r\nb\r\ncd\r\ne", 5), R"("startLine": 2,"startColumn": 3)"); // the `\n` of a line end
    EXPECT_EQ(start("a\rb\nc\r\nd", 7), R"("startLine": 4,"startColumn": 1)");
}

// --- fixes --------------------------------------------------------------------------------------

TEST(Emitter, CollectsFixes) {
    std::string out;
    Emitter emitter(to(out).format(Format::Short));
    const auto fixed = [](const std::string& file, std::size_t offset, const std::string& text) {
        return at(file, offset, "m").with_fix(miette::Fix("use " + text).replace({offset, 1}, text));
    };
    emitter.emit(fixed("a.txt", 0, "A"));
    emitter.emit(fixed("b.txt", 1, "B"));
    emitter.emit(fixed("a.txt", 0, "A"));                                                     // a duplicate
    emitter.emit(miette::Report(fixed("a.txt", 3, "C")).wrap_err("on top"));
    emitter.emit(error("no name").with_source_code("x").with_fix(miette::Fix("f").remove({0, 1}))); // left out
    Many many;
    many.others.emplace_back(error("one").with_fix(miette::Fix("related").insert(0, "-")));
    emitter.emit(std::move(many));
    EXPECT_TRUE(emitter.finish().is_err());

    const std::vector<miette::SourceFixes> fixes = emitter.take_fixes();
    ASSERT_EQ(fixes.size(), 3U);
    EXPECT_EQ(fixes[0].source, "a.txt");
    EXPECT_EQ(miette::apply_compatible_fixes("ab\ncd\n", fixes[0].fixes).text, "Ab\nCd\n");
    EXPECT_EQ(fixes[1].source, "b.txt");
    EXPECT_EQ(fixes[1].fixes.size(), 1U);
    EXPECT_EQ(fixes[2].source, "m.txt");
    EXPECT_TRUE(emitter.take_fixes().empty());
}

// --- options ------------------------------------------------------------------------------------

TEST(Emitter, StopsAfterTooManyErrors) {
    std::string out;
    Emitter emitter(to(out).format(Format::Short).max_errors(2));
    EXPECT_TRUE(emitter.emit(error("1")));
    EXPECT_TRUE(emitter.emit(warning("2")));
    EXPECT_TRUE(emitter.emit(warning("3")));
    EXPECT_FALSE(emitter.emit(error("4")));
    EXPECT_FALSE(emitter.emit(error("5")));
    EXPECT_FALSE(emitter.emit(warning("6")));
    EXPECT_EQ(out, "error: 1\nwarning: 2\nwarning: 3\nerror: 4\n");
    EXPECT_EQ(emitter.errors(), 2U);
    EXPECT_EQ(emitter.warnings(), 2U);
}

TEST(Emitter, TheSummarySaysThatTheLimitWasReached) {
    std::string out;
    Emitter emitter(to(out).format(Format::Short).max_errors(2));
    const auto finish = [&](std::size_t errors, bool with_warning) {
        for (std::size_t i = 0; i < errors; ++i) {
            emitter.emit(error(std::to_string(i)));
            if (with_warning && i == 0) {
                emitter.emit(warning("w"));
            }
        }
        out.clear();
        const auto result = emitter.finish();
        const auto* failure = result.is_err() ? result.error().downcast_ref<miette::EmittedErrors>() : nullptr;
        EXPECT_TRUE(failure != nullptr && failure->reached_limit() == (errors >= 2));
        return out;
    };
    EXPECT_EQ(finish(3, false), "error: stopped after 2 errors, the limit\n");
    EXPECT_EQ(finish(1, false), "error: aborting due to 1 previous error\n"); // it starts anew
    EXPECT_EQ(finish(2, true), "error: stopped after 2 errors, the limit; 1 warning emitted\n");
}

TEST(Emitter, LeavesOutDuplicates) {
    const auto emit_all = [](EmitterOpts options) {
        Emitter emitter(std::move(options).format(Format::Short));
        emitter.emit(at("a.txt", 0, "m"));
        emitter.emit(at("a.txt", 0, "m"));                          // the same
        emitter.emit(at("a.txt", 1, "m"));                          // another place
        emitter.emit(at("b.txt", 0, "m"));                          // another file
        emitter.emit(at("a.txt", 0, "n"));                          // another message
        emitter.emit(at("a.txt", 0, "m").with_code("a::c"));        // another code
        emitter.emit(miette::Report(at("a.txt", 0, "m")).wrap_err("w")); // another message on top
        return emitter.errors();
    };
    std::string out;
    EXPECT_EQ(emit_all(to(out)), 6U);
    EXPECT_EQ(emit_all(to(out).deduplicate(false)), 7U);
}

/** @brief A diagnostic whose cause has a place. */
struct Caused {
    MietteDiagnostic cause;
    [[nodiscard]] static std::string message() { return "caused"; }
    [[nodiscard]] miette::DiagnosticRef diagnostic_source() const { return cause; }
};

TEST(Emitter, DiagnosticsThatDifferAreNoDuplicates) {
    const auto are_two = [](miette::Report a, miette::Report b) {
        std::string out;
        Emitter emitter(to(out).format(Format::Short));
        emitter.emit(std::move(a));
        emitter.emit(std::move(b));
        return emitter.errors() == 2;
    };
    const auto in_text = [](const std::string& text) {
        return error("m").with_label(LabeledSpan::underline({0, 1})).with_source_code(text);
    };
    EXPECT_FALSE(are_two(in_text("ab"), in_text("ab"))); // two copies of a text
    EXPECT_TRUE(are_two(in_text("ab"), in_text("ac")));

    const MietteDiagnostic base = at("a.txt", 0, "m");
    const miette::Fix fix = miette::Fix("f").insert(0, "x");
    EXPECT_FALSE(are_two(base, base));
    EXPECT_TRUE(are_two(base, MietteDiagnostic(base).with_help("h")));
    EXPECT_TRUE(are_two(base, MietteDiagnostic(base).with_url("u")));
    EXPECT_TRUE(are_two(base, MietteDiagnostic(base).with_fix(fix)));
    EXPECT_TRUE(are_two(MietteDiagnostic(base).with_fix(fix),
                        MietteDiagnostic(base).with_fix(miette::Fix("f").insert(0, "y"))));

    EXPECT_FALSE(are_two(nested("h"), nested("h")));
    EXPECT_TRUE(are_two(nested("h"), nested("i")));
    EXPECT_FALSE(are_two(Caused{at("a.txt", 0, "m")}, Caused{at("a.txt", 0, "m")}));
    EXPECT_TRUE(are_two(Caused{at("a.txt", 0, "m")}, Caused{at("a.txt", 1, "m")}));
}

TEST(Emitter, Sorts) {
    std::string out;
    Emitter emitter(to(out).format(Format::Short).sorted(true));
    emitter.emit(at("b.txt", 0, "4"));
    emitter.emit(at("a.txt", 4, "3"));
    emitter.emit(at("a.txt", 1, "1"));
    emitter.emit(at("a.txt", 1, "2"));
    emitter.emit(warning("0"));
    EXPECT_EQ(out, "");
    EXPECT_TRUE(emitter.finish().is_err());
    EXPECT_EQ(out, "warning: 0\na.txt:1:2: error[a::b]: 1\na.txt:1:2: error[a::b]: 2\na.txt:2:2: error[a::b]: 3\n"
                   "b.txt:1:1: error[a::b]: 4\nerror: aborting due to 4 previous errors; 1 warning emitted\n");
}

TEST(Emitter, WritesToStandardErrorByDefault) {
    testing::internal::CaptureStderr();
    Emitter emitter(EmitterOpts().format(Format::Short));
    emitter.emit(error("oops"));
    EXPECT_EQ(testing::internal::GetCapturedStderr(), "error: oops\n");
}

TEST(Emitter, MainDoesNotPrintTheSummaryAgain) {
    std::string out;
    Emitter emitter(to(out));
    emitter.emit(error("oops"));
    miette::Result<> result = emitter.finish();
    testing::internal::CaptureStderr();
    EXPECT_EQ(result::exit_code(result), 1);
    EXPECT_EQ(testing::internal::GetCapturedStderr(), "");
    testing::internal::CaptureStderr();
    EXPECT_EQ(result::exit_code(std::move(result).context("the build failed")), 1); // but what is new
    EXPECT_NE(testing::internal::GetCapturedStderr().find("the build failed"), std::string::npos);
}

TEST(Emitter, ThreadsWriteWholeDiagnostics) {
    std::string out;
    Emitter emitter(to(out).format(Format::Short).max_errors(500));
    std::vector<std::thread> threads;
    for (int t = 0; t < 8; ++t) {
        threads.emplace_back([&emitter, t] {
            for (int i = 0; i < 100; ++i) {
                emitter.emit(error("<" + std::to_string(t) + '-' + std::to_string(i) + '>'));
                emitter.emit(warning("shared " + std::to_string(i)));
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    EXPECT_EQ(emitter.errors(), 500U);
    std::size_t lines = 0;
    for (std::string_view rest = out; !rest.empty(); ++lines) {
        const std::string_view line = rest.substr(0, rest.find('\n'));
        rest.remove_prefix(line.size() + 1);
        EXPECT_TRUE((line.starts_with("error: <") && line.ends_with('>')) || line.starts_with("warning: shared ")) << line;
    }
    EXPECT_EQ(lines, emitter.errors() + emitter.warnings());
}

} // namespace
