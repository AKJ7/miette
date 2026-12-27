// Applies random edits to a random text: no crash, a text only when every edit fits, and then nothing changed outside
// the edits.
//
//   cx fuzz run fixes --time 60

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <miette/miette.hpp>

namespace {

void require(bool condition) {
    if (!condition) {
        std::abort();
    }
}

/** @brief The text with the edits made from the last to the first, which is right for edits that don't overlap. */
std::string simply_applied(std::string text, const std::vector<miette::Fix>& fixes) {
    std::vector<const miette::FixEdit*> edits;
    for (const miette::Fix& fix : fixes) {
        for (const miette::FixEdit& edit : fix.edits()) {
            edits.push_back(&edit);
        }
    }
    std::ranges::stable_sort(edits, {}, [](const miette::FixEdit* edit) {
        return std::pair(edit->span().offset(), edit->span().len());
    });
    for (auto edit = edits.rbegin(); edit != edits.rend(); ++edit) {
        text.replace((*edit)->span().offset(), (*edit)->span().len(), (*edit)->replacement());
    }
    return text;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    // Three bytes for each edit; the rest is the text.
    const std::size_t count = size == 0 ? 0 : std::min<std::size_t>(data[0] % 8U, (size - 1) / 3);
    std::vector<miette::Fix> fixes;
    bool fits = true;
    const std::size_t start = size == 0 ? 0 : 1 + 3 * count;
    const std::string text(reinterpret_cast<const char*>(data) + start, size - start);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t offset = data[1 + 3 * i];
        const std::size_t length = data[2 + 3 * i] % 32U;
        const std::size_t kind = data[3 + 3 * i];
        fits = fits && offset + length <= text.size();
        if (fixes.empty() || (kind & 1U) != 0) {
            fixes.emplace_back("fix " + std::to_string(i));
        }
        fixes.back() = std::move(fixes.back()).replace({offset, length}, std::string(kind % 5, kind % 3 == 0 ? '\n' : '#'));
    }

    const auto all = miette::apply_fixes(text, fixes);
    if (all.is_ok()) {
        require(fits && *all == simply_applied(text, fixes));
    } else {
        require(!fits || all.unwrap_err().kind() == miette::FixErrorKind::Overlap);
    }

    // What fits together is what applying only that gives.
    const miette::FixedText some = miette::apply_compatible_fixes(text, fixes);
    require(some.applied + some.skipped.size() == fixes.size());
    require(some.skipped.empty() == all.is_ok());
    std::vector<miette::Fix> kept;
    std::size_t skipped = 0;
    for (const miette::Fix& fix : fixes) {
        if (skipped < some.skipped.size() && fix.message() == some.skipped[skipped].message()) {
            ++skipped;
        } else {
            kept.push_back(fix);
        }
    }
    const auto again = miette::apply_fixes(text, kept);
    require(again.is_ok() && *again == some.text);

    // Drawing them reads the source around each edit.
    std::string out;
    const auto diagnostic = miette::MietteDiagnostic("m").with_source_code(text);
    for (const miette::Fix& fix : fixes) {
        miette::GraphicalReportHandler(miette::GraphicalTheme::none()).render_report(out, miette::MietteDiagnostic(diagnostic).with_fix(fix));
    }
    return 0;
}
