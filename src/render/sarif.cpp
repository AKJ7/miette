/**
 * @file sarif.cpp
 * @brief Diagnostics as SARIF 2.1.0: https://docs.oasis-open.org/sarif/sarif/v2.1.0/
 */
#include "sarif.hpp"

#include <algorithm>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../unicode/text.hpp"
#include "common.hpp"
#include "json.hpp"

namespace miette::rendering {
namespace {

/** @brief How many causes are written; they could go in a circle. */
constexpr std::size_t max_causes = 16;

// --- texts --------------------------------------------------------------------------------------

/** @brief Appends `"text": "..."`. In a message, braces are placeholders unless they are doubled. */
void append_text(std::string& out, std::string_view text) {
    std::string escaped;
    for (const char c : text) {
        escaped.append(c == '{' || c == '}' ? 2 : 1, c);
    }
    out += "\"text\": ";
    json::append_string(out, escaped);
}

/** @brief Appends a text for a URI, where only some characters can be themselves. */
void append_encoded(std::string& out, std::string_view text, std::string_view allowed) {
    constexpr std::string_view digits = "0123456789ABCDEF";
    for (const char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            allowed.find(c) != std::string_view::npos) {
            out += c;
        } else {
            const auto byte = static_cast<unsigned char>(c);
            out += '%';
            out += digits[byte / 16U];
            out += digits[byte % 16U];
        }
    }
}

/** @brief The URI of a file: a relative one for a relative path. */
std::string uri_of(std::string_view name) {
    std::string path(name);
    std::ranges::replace(path, '\\', '/');
    const bool has_drive = path.size() > 2 && path[1] == ':' && path[2] == '/' && path[0] != '/';
    std::string uri = has_drive ? "file:///" : path.starts_with("//") ? "file:" : path.starts_with('/') ? "file://" : "";
    if (has_drive) {
        uri += path.substr(0, 2);
        path.erase(0, 2);
    }
    // Not `:`, which would end a scheme.
    append_encoded(uri, path, "-._~/!$&'()*+,;=@");
    return uri;
}

/** @brief A URL that a program may have written with characters that can't be in one. */
std::string valid_url(std::string_view url) {
    std::string result;
    append_encoded(result, url, "-._~:/?#[]@!$&'()*+,;=%");
    return result;
}

// --- places -------------------------------------------------------------------------------------

/** @brief A line and a column, from 1, in characters. */
struct LineColumn {
    std::size_t line;
    std::size_t column;
};

/** @brief The place of an offset in the contents, which begin with whole lines. Lines end where `SpanContents::line` counts. */
LineColumn place_in(const SpanContents& contents, std::size_t offset) {
    const std::string_view data = contents.data();
    const std::size_t size = std::min(data.size(), saturating_sub(offset, contents.span().offset()));
    LineColumn place{contents.line() + 1, contents.column() + 1};
    for (std::size_t i = 0; i < size;) {
        // The `\r` of a `\r\n` is the last character of its line.
        if (data[i] == '\n' || (data[i] == '\r' && !data.substr(i + 1).starts_with('\n'))) {
            ++place.line;
            place.column = 1;
            ++i;
        } else {
            ++place.column;
            i += unicode::decode(data.substr(0, size), i).size;
        }
    }
    return place;
}

/** @brief The JSON object of a region, or nothing when it isn't in the source. */
std::optional<std::string> region_of(const SourceCode& source, const SourceSpan& span) {
    const auto read = source.read_span(span, 1, 1); // with whole lines, to count the characters before the span
    if (read.is_err()) {
        return std::nullopt;
    }
    const SpanContents& contents = **read;
    // A span may reach one byte past the end of the source.
    const std::size_t size = std::max(end_of(contents.span()), span.offset());
    const std::size_t end = std::min(end_of(span), size);
    const LineColumn from = place_in(contents, span.offset());
    const LineColumn to = place_in(contents, end);
    return "{\"startLine\": " + std::to_string(from.line) + ",\"startColumn\": " + std::to_string(from.column) +
           ",\"endLine\": " + std::to_string(to.line) + ",\"endColumn\": " + std::to_string(to.column) +
           ",\"byteOffset\": " + std::to_string(span.offset()) + ",\"byteLength\": " + std::to_string(end - span.offset()) +
           '}';
}

/** @brief `"artifactLocation": {...}`, or nothing for a source without a name. */
std::optional<std::string> artifact_of(const SourceCode& source, const SourceSpan& span) {
    const std::optional<std::string> name = name_of(source, span);
    if (!name.has_value() || name->empty()) {
        return std::nullopt;
    }
    std::string text = "\"artifactLocation\": {\"uri\": ";
    json::append_string(text, uri_of(*name));
    return text + '}';
}

/** @brief `"physicalLocation": {...}`, or nothing when that isn't known. */
std::optional<std::string> physical_location(const SourceCode* source, const SourceSpan& span) {
    if (source == nullptr) {
        return std::nullopt;
    }
    std::optional<std::string> artifact = artifact_of(*source, span);
    std::optional<std::string> region = region_of(*source, span);
    if (!artifact.has_value() || !region.has_value()) {
        return std::nullopt;
    }
    return "\"physicalLocation\": {" + *artifact + ",\"region\": " + *region + '}';
}

/** @brief The JSON object of a location, of its place and its text, which can both be missing. */
std::string location(const std::optional<std::string>& physical, const std::optional<std::string>& text) {
    std::string out = "{" + physical.value_or("");
    if (text.has_value()) {
        out += physical.has_value() ? ",\"message\": {" : "\"message\": {";
        append_text(out, *text);
        out += '}';
    }
    return out + '}';
}

// --- diagnostics --------------------------------------------------------------------------------

/** @brief The labels, the primary one or else the first in the source shown first. */
struct Labels {
    std::vector<SourceLabels> sources;
    const LabeledSpan* primary = nullptr;

    Labels(DiagnosticRef d, const SourceCode* source) : sources(labels_by_source(d, source)) {
        if (!sources.empty()) {
            const std::vector<LabeledSpan>& labels = sources.front().labels;
            const auto found = std::ranges::find_if(labels, &LabeledSpan::primary);
            primary = found != labels.end() ? &*found : &labels.front();
        }
    }

    /** @brief The place of the primary label. */
    [[nodiscard]] std::optional<std::string> place() const {
        return primary != nullptr ? physical_location(sources.front().source, primary->inner()) : std::nullopt;
    }
};

/** @brief The rules of a run: the codes, in the order they are first used. */
class Rules {
public:
    /** @brief The index of the rule of a code, which is added when it is new. */
    std::size_t add(const std::string& code, const std::optional<std::string>& url) {
        const auto [found, is_new] = indices_.try_emplace(code, rules_.size());
        if (is_new) {
            rules_.push_back({code, url});
        } else if (!rules_[found->second].url.has_value()) {
            rules_[found->second].url = url;
        }
        return found->second;
    }

    /** @brief Appends the JSON array. */
    void append_to(std::string& out) const {
        std::string_view comma = "[";
        for (const Rule& rule : rules_) {
            out += comma;
            out += "{\"id\": ";
            json::append_string(out, rule.code);
            if (rule.url.has_value()) {
                out += ",\"helpUri\": ";
                json::append_string(out, valid_url(*rule.url));
            }
            out += '}';
            comma = ",";
        }
        out += rules_.empty() ? "[]" : "]";
    }

private:
    struct Rule {
        std::string code;
        std::optional<std::string> url;
    };
    std::vector<Rule> rules_;
    std::unordered_map<std::string, std::size_t> indices_;
};

/** @brief The message, the causes and the help, one per line. */
std::string text_of(DiagnosticRef d) {
    std::string text;
    std::size_t causes = 0;
    for (const DiagnosticRef cause : Chain(d)) {
        text += text.empty() ? "" : "\n";
        text += cause.message();
        if (++causes == max_causes) {
            break;
        }
    }
    if (const std::optional<std::string> help = d.help()) {
        text += "\nhelp: " + *help;
    }
    return text;
}

/** @brief The JSON objects of the fixes, with commas between them. */
std::string fixes_of(DiagnosticRef d, const SourceCode* source) {
    std::string out;
    if (source == nullptr) {
        return out;
    }
    for (const Fix& fix : d.fixes()) {
        // SARIF can't say that a fix is only a guess, and a viewer may offer it like any other.
        if (!fix.is_certain() || fix.edits().empty()) {
            continue;
        }
        const std::optional<std::string> artifact = artifact_of(*source, fix.edits().front().span());
        std::string replacements;
        bool is_readable = artifact.has_value();
        for (const FixEdit& edit : fix.edits()) {
            const std::optional<std::string> region = region_of(*source, edit.span());
            is_readable = is_readable && region.has_value();
            if (!is_readable) {
                break;
            }
            replacements += replacements.empty() ? "{\"deletedRegion\": " : ",{\"deletedRegion\": ";
            replacements += *region + ",\"insertedContent\": {\"text\": ";
            json::append_string(replacements, edit.replacement());
            replacements += "}}";
        }
        if (is_readable) {
            out += out.empty() ? "{\"description\": {" : ",{\"description\": {";
            append_text(out, fix.message());
            out += "},\"artifactChanges\": [{" + *artifact + ",\"replacements\": [" + replacements + "]}]}";
        }
    }
    return out;
}

/** @brief Calls `f` with every diagnostic related to `d`, also through others, and the source of its labels. */
template <class F>
void for_all_related(const Level& level, DiagnosticRef d, const SourceCode* source, const F& f) {
    d.for_each_related([&](DiagnosticRef related) {
        if (level.admits(related)) {
            const SourceCode* own = related.source_code();
            const SourceCode* in = own != nullptr ? own : source;
            f(related, in);
            for_all_related(Level(related, level), related, in, f);
        }
    });
}

/** @brief Appends the JSON object of a result. */
void append_result(std::string& out, DiagnosticRef d, Rules& rules) {
    const SourceCode* source = d.source_code();
    out += '{';
    if (const std::optional<std::string> code = d.code()) {
        const std::size_t index = rules.add(*code, d.url());
        json::append_member(out, "ruleId", std::string_view(*code));
        out += "\"ruleIndex\": " + std::to_string(index) + ',';
    }
    const Severity severity = d.severity();
    json::append_member(out, "level", severity == Severity::Advice ? "note" : severity_name(severity));
    out += "\"message\": {";
    append_text(out, text_of(d));
    out += '}';

    const Labels labels(d, source);
    if (const std::optional<std::string> place = labels.place()) {
        out += ",\"locations\": [" + location(place, labels.primary->label()) + ']';
    }
    std::string related;
    const auto add = [&related](const std::optional<std::string>& place, const std::optional<std::string>& text) {
        if (place.has_value() || text.has_value()) {
            related += (related.empty() ? "" : ",") + location(place, text);
        }
    };
    for (const SourceLabels& group : labels.sources) {
        for (const LabeledSpan& label : group.labels) {
            if (&label != labels.primary) {
                add(physical_location(group.source, label.inner()), label.label());
            }
        }
    }
    for_all_related(Level(d), d, source, [&](DiagnosticRef other, const SourceCode* other_source) {
        add(Labels(other, other_source).place(), text_of(other));
    });
    if (!related.empty()) {
        out += ",\"relatedLocations\": [" + related + ']';
    }
    if (const std::string fixes = fixes_of(d, source); !fixes.empty()) {
        out += ",\"fixes\": [" + fixes + ']';
    }
    out += '}';
}

} // namespace

std::string sarif_document(std::string_view tool, std::string_view version, std::span<const Report* const> reports) {
    Rules rules;
    std::string results;
    for (const Report* report : reports) {
        results += results.empty() ? "" : ",";
        append_result(results, *report, rules);
    }
    std::string out = "{\"$schema\": \"https://json.schemastore.org/sarif-2.1.0.json\",\"version\": \"2.1.0\","
                      "\"runs\": [{\"tool\": {\"driver\": {";
    json::append_member(out, "name", tool);
    if (!version.empty()) {
        json::append_member(out, "version", version);
    }
    out += "\"rules\": ";
    rules.append_to(out);
    out += "}},\"columnKind\": \"unicodeCodePoints\",\"newlineSequences\": [\"\\r\\n\",\"\\n\",\"\\r\"],\"results\": [" + results + "]}]}";
    return unicode::to_valid(out);
}

} // namespace miette::rendering
