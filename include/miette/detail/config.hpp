/**
 * @file config.hpp
 * @brief Feature detection and internal macros shared by every header of the library.
 */
#pragma once

#include <version>

#if !defined(__cpp_lib_format)
#error "miette needs <format>: GCC 13, Clang 17 or MSVC 19.34, or newer"
#endif

/**
 * @def MIETTE_LIFETIMEBOUND
 * @brief Marks a parameter the result keeps a reference to, or a member function whose result
 * refers into the object, so Clang warns when that outlives a temporary. Empty on other compilers.
 */
#if defined(__clang__)
#define MIETTE_LIFETIMEBOUND [[clang::lifetimebound]]
#else
#define MIETTE_LIFETIMEBOUND
#endif

/**
 * @def MIETTE_DETAIL_VISIBLE
 * @brief For a template that a program and its shared libraries must have in common, also with `-fvisibility=hidden`. Windows
 * has nothing like it.
 */
#if defined(__GNUC__) && !defined(_WIN32) && !defined(__CYGWIN__)
#define MIETTE_DETAIL_VISIBLE [[gnu::visibility("default")]]
#else
#define MIETTE_DETAIL_VISIBLE
#endif
