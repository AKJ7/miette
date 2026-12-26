/**
 * @file handler.hpp
 * @brief Builds a `MietteHandler` for a given terminal and environment. Not API.
 */
#pragma once

#include <cstddef>

#include <miette/handler.hpp>

#include "../term/terminal.hpp"

namespace miette::detail {

/** @brief What `MietteHandlerOpts::build` does, with everything it asks the system as parameters. */
struct HandlerBuilder {
    /**
     * @param options the options.
     * @param environment the environment variables.
     * @param console the stream reports are printed to.
     * @param console_width what `term::console_width()` says.
     */
    [[nodiscard]] static MietteHandler build(MietteHandlerOpts options, const term::Environment& environment,
                                             const term::Console& console, std::size_t console_width);
};

} // namespace miette::detail
