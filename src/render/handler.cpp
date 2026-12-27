/**
 * @file handler.cpp
 * @brief The hook, the default handler and its options: a port of Rust's miette 7.6.0, src/handler.rs, under the
 * Apache License 2.0 (LICENSE-miette).
 */
#include "handler.hpp"

#include <atomic>
#include <cstdio>
#include <utility>

#include <miette/graphical.hpp>
#include <miette/narratable.hpp>

#include "../backtrace.hpp"
#include "../unicode/text.hpp"

namespace miette {

// --- ReportHandler ------------------------------------------------------------------------------

// Defined here and not in the class, so the vtable is in one object file.
ReportHandler::~ReportHandler() = default;

void ReportHandler::display(DiagnosticRef diagnostic, std::string& out) const { out += diagnostic.message(); }
void ReportHandler::set_backtrace(std::shared_ptr<const Backtrace> /*backtrace*/) {}

// --- the hook -----------------------------------------------------------------------------------

namespace {

/** @brief The hook; null until one is set or a report is made. It is never freed: reports can outlive `main`. */
std::atomic<const HookFn*> installed_hook = nullptr;

/** @brief Installs a hook unless there is one; returns whether it did. */
bool install(const HookFn* hook) noexcept {
    const HookFn* none = nullptr;
    return installed_hook.compare_exchange_strong(none, hook, std::memory_order_acq_rel, std::memory_order_acquire);
}

/** @brief The hook that is installed when a report is made and there is none: an empty function. */
const HookFn* default_hook() {
    static const HookFn* const hook = new HookFn(); // NOLINT(*-owning-memory): see installed_hook
    return hook;
}

} // namespace

result::Result<void, InstallError> set_hook(HookFn hook) {
    auto owner = std::make_unique<const HookFn>(std::move(hook));
    if (!install(owner.get())) {
        return result::Err(InstallError{});
    }
    static_cast<void>(owner.release());
    return result::Ok();
}

std::unique_ptr<ReportHandler> detail::make_handler(DiagnosticRef diagnostic) {
    const HookFn* hook = installed_hook.load(std::memory_order_acquire);
    if (hook == nullptr) {
        install(default_hook());
        hook = installed_hook.load(std::memory_order_acquire); // another thread's, perhaps
    }
    std::unique_ptr<ReportHandler> handler = *hook ? (*hook)(diagnostic) : nullptr;
    return handler ? std::move(handler) : std::make_unique<MietteHandler>();
}

// --- MietteHandler ------------------------------------------------------------------------------

void MietteHandler::debug(DiagnosticRef diagnostic, std::string& out) const {
    if (inner_) {
        inner_->debug(diagnostic, out);
    } else {
        MietteHandlerOpts().build().debug(diagnostic, out);
    }
    if (backtrace_) {
        std::string text;
        detail::append_backtrace(text, *backtrace_, backtrace_style());
        out += text.empty() ? "" : "\n";
        out += unicode::to_valid(text);
    }
}

void MietteHandler::set_backtrace(std::shared_ptr<const Backtrace> backtrace) { backtrace_ = std::move(backtrace); }

// --- MietteHandlerOpts --------------------------------------------------------------------------

MietteHandlerOpts MietteHandlerOpts::terminal_links(bool links) && {
    links_ = links;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::unicode(bool unicode) && {
    unicode_ = unicode;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::color(bool color) && {
    color_ = color;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::rgb_colors(RgbColors colors) && {
    rgb_colors_ = colors;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::graphical_theme(GraphicalTheme theme) && {
    theme_ = std::move(theme);
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::width(std::size_t width) && {
    width_ = width;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::wrap_lines(bool wrap_lines) && {
    wrap_lines_ = wrap_lines;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::break_words(bool break_words) && {
    break_words_ = break_words;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::word_separator(WordSeparator separator) && {
    separator_ = separator;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::word_splitter(WordSplitter splitter) && {
    splitter_ = splitter;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::context_lines(std::size_t lines) && {
    context_lines_ = lines;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::tab_width(std::size_t width) && {
    tab_width_ = width;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::with_cause_chain() && {
    cause_chain_ = true;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::without_cause_chain() && {
    cause_chain_ = false;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::show_related_errors_as_siblings() && {
    related_as_nested_ = false;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::show_related_errors_as_nested() && {
    related_as_nested_ = true;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::footer(std::string footer) && {
    footer_ = std::move(footer);
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::force_graphical(bool force) && {
    force_graphical_ = force;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::force_narrated(bool force) && {
    force_narrated_ = force;
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::with_syntax_highlighting(std::shared_ptr<const Highlighter> highlighter) && {
    highlighter_ = std::move(highlighter);
    return std::move(*this);
}

MietteHandlerOpts MietteHandlerOpts::without_syntax_highlighting() && {
    highlighter_ = nullptr;
    return std::move(*this);
}

MietteHandler MietteHandlerOpts::build() && {
    return detail::HandlerBuilder::build(std::move(*this), term::system_environment, term::console(stderr),
                                         term::console_width());
}

// --- building -----------------------------------------------------------------------------------

namespace {

/** @brief The colors for a terminal. */
ThemeStyles choose_styles(std::optional<bool> color, RgbColors rgb_colors, ColorLevel level) {
    if (color == false || (!color.has_value() && level == ColorLevel::None)) {
        return ThemeStyles::none();
    }
    const bool rgb = rgb_colors == RgbColors::Always ||
                     (rgb_colors == RgbColors::Preferred && level == ColorLevel::TrueColor);
    return rgb ? ThemeStyles::rgb() : ThemeStyles::ansi();
}

} // namespace

MietteHandler detail::HandlerBuilder::build(MietteHandlerOpts options, const term::Environment& environment,
                                            const term::Console& console, std::size_t console_width) {
    bool graphical = environment("NO_GRAPHICS").value_or("0") == "0";
    if (options.force_narrated_.has_value()) {
        graphical = !*options.force_narrated_;
    } else if (options.force_graphical_.has_value()) {
        graphical = *options.force_graphical_;
    }

    if (!graphical) {
        NarratableReportHandler handler;
        if (options.footer_.has_value()) {
            handler = std::move(handler).with_footer(*std::move(options.footer_));
        }
        if (options.context_lines_.has_value()) {
            handler = std::move(handler).with_context_lines(*options.context_lines_);
        }
        if (options.cause_chain_ == false) {
            handler = std::move(handler).without_cause_chain();
        }
        return MietteHandler(std::make_unique<NarratableReportHandler>(std::move(handler)));
    }

    if (!options.theme_.has_value()) {
        const bool unicode = options.unicode_.has_value() ? *options.unicode_ : term::has_unicode(environment, console);
        options.theme_ = GraphicalTheme{
            .characters = unicode ? ThemeCharacters::unicode() : ThemeCharacters::ascii(),
            .styles = choose_styles(options.color_, options.rgb_colors_, term::color_level(environment, console)),
        };
    }
    GraphicalReportHandler handler =
        GraphicalReportHandler(*std::move(options.theme_))
            .with_width(options.width_.has_value() ? *options.width_ : term::width(environment, console_width))
            .with_links(options.links_.has_value() ? *options.links_ : term::has_hyperlinks(environment, console))
            .with_wrap_lines(options.wrap_lines_.value_or(true))
            .with_break_words(options.break_words_.value_or(true))
            .with_word_separator(options.separator_.value_or(WordSeparator::UnicodeBreakProperties))
            .with_word_splitter(options.splitter_.value_or(WordSplitter::HyphenSplitter))
            .with_context_lines(options.context_lines_.value_or(1))
            .with_tab_width(options.tab_width_.value_or(4))
            .with_show_related_as_nested(options.related_as_nested_.value_or(false));
    if (options.color_.value_or(term::color_level(environment, console) != ColorLevel::None)) {
        handler = std::move(handler).with_syntax_highlighting(std::move(options.highlighter_));
    }
    if (options.footer_.has_value()) {
        handler = std::move(handler).with_footer(*std::move(options.footer_));
    }
    if (options.cause_chain_ == false) {
        handler = std::move(handler).without_cause_chain();
    }
    return MietteHandler(std::make_unique<GraphicalReportHandler>(std::move(handler)));
}

} // namespace miette
