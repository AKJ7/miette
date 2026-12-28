// Labels in more than one source.

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include <miette/emitter.hpp>
#include <miette/miette.hpp>

using miette::LabeledSpan;
using miette::MietteDiagnostic;
using miette::NamedSource;

namespace {

const NamedSource header("a.hpp", std::string("#pragma once\n\nvoid connect(std::string host, int port);\n"));
const NamedSource program("b.cpp", std::string("#include \"a.hpp\"\n\nint main() {\n    connect(host);\n}\n"));

std::string graphical(miette::DiagnosticRef d,
                      const miette::GraphicalTheme& theme = miette::GraphicalTheme::unicode_nocolor()) {
    std::string out;
    miette::GraphicalReportHandler(theme).with_width(80).render_report(out, d);
    return out;
}

/** @brief The error of the documentation, without labels. */
MietteDiagnostic wrong_call() { return MietteDiagnostic("2 arguments expected, 1 given").with_source_code(program); }

LabeledSpan call() { return LabeledSpan::at({35, 7}, "1 argument"); }
LabeledSpan declaration() { return LabeledSpan::at({19, 7}, "declared here"); }

constexpr std::string_view both_files = R"(  × 2 arguments expected, 1 given
   ╭─[b.cpp:4:5]
 3 │ int main() {
 4 │     connect(host);
   ·     ───┬───
   ·        ╰── 1 argument
 5 │ }
   ├─[a.hpp:3:6]
 2 │ 
 3 │ void connect(std::string host, int port);
   ·      ───┬───
   ·         ╰── declared here
   ╰────
)";

TEST(SeveralFiles, ShareAFrame) {
    EXPECT_EQ(graphical(wrong_call().with_label(call()).and_label(declaration().in(header))), both_files);
    // By offset, the declaration is first.
    EXPECT_EQ(graphical(wrong_call().with_label(call().set_primary(true)).and_label(declaration().in(header))), both_files);
}

TEST(SeveralFiles, ThePrimaryLabelIsFirst) {
    EXPECT_EQ(graphical(wrong_call().with_label(declaration().in(header)).and_label(call().set_primary(true))), both_files);
    const std::string text =
        graphical(wrong_call().with_label(call()).and_label(declaration().in(header).set_primary(true)));
    EXPECT_LT(text.find("╭─[a.hpp:3:6]"), text.find("├─[b.cpp:4:5]"));
}

TEST(SeveralFiles, TheDiagnosticNeedsNoSource) {
    EXPECT_EQ(graphical(MietteDiagnostic("2 arguments expected, 1 given")
                            .with_label(call().in(program))
                            .and_label(declaration().in(header))
                            .and_label(LabeledSpan::at({0, 1}, "nowhere"))),
              both_files);
}

TEST(SeveralFiles, ALabelInTheDiagnosticsOwnSourceIsNoOther) {
    const std::string one = graphical(wrong_call().with_label(call()));
    EXPECT_EQ(graphical(wrong_call().with_label(call().in(program))), one);
    std::string json;
    miette::JsonReportHandler().render_report(json, wrong_call().with_label(call().in(program)));
    EXPECT_EQ(json.find("filename"), json.rfind("filename"));
}

TEST(SeveralFiles, CopiesAreTheSameFile) {
    const std::string text = graphical(wrong_call()
                                           .with_label(LabeledSpan::at({5, 7}, "one").in(header))
                                           .and_label(LabeledSpan::at({19, 7}, "two").in(NamedSource(header))));
    EXPECT_EQ(text.find("a.hpp"), text.rfind("a.hpp")) << text;
    // Files with the same name are two when they aren't the same text, and so are two empty files.
    const auto frames = [](const NamedSource& a, const NamedSource& b) {
        const std::string drawn = graphical(MietteDiagnostic("m")
                                                .with_label(LabeledSpan::underline({0, 0}).in(a))
                                                .and_label(LabeledSpan::underline({0, 0}).in(b)));
        return drawn.find("├─") != std::string::npos;
    };
    EXPECT_TRUE(frames(NamedSource("x", std::string("text")), NamedSource("x", std::string("text"))));
    EXPECT_TRUE(frames(NamedSource("x", std::string_view("")), NamedSource("y", std::string_view(""))));
    const auto shared = std::make_shared<const std::string>("text");
    EXPECT_FALSE(frames(NamedSource("x", shared), NamedSource("x", shared)));
}

TEST(SeveralFiles, NumbersHaveTheSameWidth) {
    std::string lines;
    for (int i = 0; i < 120; ++i) {
        lines += "x\n";
    }
    EXPECT_EQ(graphical(MietteDiagnostic("m")
                            .with_source_code(NamedSource("short", std::string("one line\n")))
                            .with_label(LabeledSpan::at({0, 3}, "a"))
                            .and_label(LabeledSpan::at({4, 1}, "b").in(NamedSource("long", lines)))
                            .and_label(LabeledSpan::at({220, 1}, "c").in(std::string(lines)))),
              R"(  × m
     ╭─[short:1:1]
   1 │ one line
     · ─┬─
     ·  ╰── a
     ├─[long:3:1]
   2 │ x
   3 │ x
     · ┬
     · ╰── b
   4 │ x
     ├─[111:1]
 110 │ x
 111 │ x
     · ┬
     · ╰── c
 112 │ x
     ╰────
)");
}

TEST(SeveralFiles, OneThatCannotBeRead) {
    const std::string text =
        graphical(wrong_call().with_label(call()).and_label(LabeledSpan::at({900, 1}, "gone").in(header)));
    EXPECT_NE(text.find("[Failed to read contents for label `gone` (offset: 900, length: 1): OutOfBounds]"),
              std::string::npos) << text;
    EXPECT_NE(text.find("╭─[b.cpp:4:5]"), std::string::npos) << text;
    EXPECT_EQ(graphical(MietteDiagnostic("m")
                            .with_label(LabeledSpan::underline({90, 1}).in(std::string("a")))
                            .and_label(LabeledSpan::underline({90, 1}).in(std::string("b"))))
                  .find("╰"),
              std::string::npos);
}

TEST(SeveralFiles, ColorsGoOn) {
    miette::GraphicalTheme theme{miette::ThemeCharacters::ascii(), miette::ThemeStyles::none()};
    theme.styles.highlights = {miette::Style{.foreground = miette::AnsiColor::Red},
                               miette::Style{.foreground = miette::AnsiColor::Green}};
    const std::string text = graphical(wrong_call().with_label(call()).and_label(declaration().in(header)), theme);
    EXPECT_NE(text.find("\x1b[31m`-- \x1b[31m1 argument"), std::string::npos) << text;
    EXPECT_NE(text.find("\x1b[32m`-- \x1b[32mdeclared here"), std::string::npos) << text;
    EXPECT_NE(text.find("|-[a.hpp:3:6]"), std::string::npos) << text;
}

struct Duplicate {
    NamedSource src;
    miette::Label<"first"> first;
    std::vector<LabeledSpan> others;
    [[nodiscard]] std::vector<LabeledSpan> labels() const {
        std::vector<LabeledSpan> all{first};
        all.insert(all.end(), others.begin(), others.end());
        return all;
    }
    [[nodiscard]] static std::string message() { return "twice"; }
};
static_assert(miette::check_diagnostic<Duplicate>());

TEST(SeveralFiles, InUserTypesAndReports) {
    const Duplicate d{program, {35, 7}, {declaration().in(header)}};
    ASSERT_EQ(d.labels().size(), 2U);
    EXPECT_NE(graphical(miette::Report(d).wrap_err("w")).find("├─[a.hpp:3:6]"), std::string::npos);
    // The source added later is only that of the labels without their own.
    const miette::Report late =
        miette::Report(MietteDiagnostic("m").with_label(call()).and_label(declaration().in(header))).with_source_code(program);
    EXPECT_NE(graphical(late).find("╭─[b.cpp:4:5]"), std::string::npos);
    EXPECT_NE(graphical(late).find("├─[a.hpp:3:6]"), std::string::npos);
}

TEST(SeveralFiles, InTheOtherHandlers) {
    const MietteDiagnostic d = wrong_call().with_label(call()).and_label(declaration().in(header));
    std::string text;
    miette::NarratableReportHandler().render_report(text, d);
    EXPECT_EQ(text, R"(2 arguments expected, 1 given
    Diagnostic severity: error
Begin snippet for b.cpp starting at line 3, column 1

snippet line 3: int main() {
snippet line 4:     connect(host);
    label at line 4, columns 5 to 11: 1 argument
snippet line 5: }
Begin snippet for a.hpp starting at line 2, column 1

snippet line 2: 
snippet line 3: void connect(std::string host, int port);
    label at line 3, columns 6 to 12: declared here
)");
    text.clear();
    miette::JsonReportHandler().render_report(text, d);
    EXPECT_EQ(text, R"({"message": "2 arguments expected, 1 given","severity": "error","causes": [],"filename": "b.cpp",)"
                    R"("labels": [{"label": "1 argument","span": {"offset": 35,"length": 7}},)"
                    R"({"label": "declared here","span": {"offset": 19,"length": 7},"filename": "a.hpp"}],"related": []})");
    text.clear();
    miette::DebugReportHandler().render_report(text, d);
    EXPECT_NE(text.find("primary: false, source_code: \\\"a.hpp\\\" }]"), std::string::npos) << text;
}

TEST(SeveralFiles, TheEmitterUsesThePrimaryLabel) {
    std::string out;
    miette::Emitter emitter(miette::EmitterOpts().format(miette::Format::Short).output([&](std::string_view t) { out += t; }));
    emitter.emit(wrong_call().with_label(call()).and_label(declaration().in(header).set_primary(true)));
    emitter.emit(MietteDiagnostic("m").with_label(call().in(program)));
    emitter.emit(MietteDiagnostic("m").with_label(call().in(header))); // no duplicate: it is another file
    EXPECT_EQ(out, "a.hpp:3:6: error: 2 arguments expected, 1 given\nb.cpp:4:5: error: m\na.hpp:3:22: error: m\n");
}

TEST(SeveralFiles, AreAPartOfALabel) {
    const LabeledSpan plain = declaration();
    const LabeledSpan in_header = declaration().in(header);
    EXPECT_EQ(plain.source_code(), nullptr);
    ASSERT_NE(in_header.source_code(), nullptr);
    EXPECT_NE(plain, in_header);
    EXPECT_NE(in_header, declaration().in(program));
    EXPECT_EQ(in_header, declaration().in(header));
    EXPECT_EQ((std::unordered_set<LabeledSpan>{plain, in_header, declaration().in(header), declaration().in(program)}).size(), 3U);
}

} // namespace
