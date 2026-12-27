/**
 * @file diagnostic.cpp
 * @brief The defaults of `DiagnosticBase`. Everything else about diagnostics is a template, in the
 * header.
 */
#include <miette/diagnostic.hpp>

namespace miette {

// Defined here and not in the class, so the vtable is in one object file.
DiagnosticBase::~DiagnosticBase() = default;

// Every part but the message is absent until a derived class overrides it.
std::optional<std::string> DiagnosticBase::code() const { return std::nullopt; }
Severity DiagnosticBase::severity() const { return Severity::Error; }
std::optional<std::string> DiagnosticBase::help() const { return std::nullopt; }
std::optional<std::string> DiagnosticBase::url() const { return std::nullopt; }
const SourceCode* DiagnosticBase::source_code() const { return nullptr; }
std::vector<LabeledSpan> DiagnosticBase::labels() const { return {}; }
std::vector<Fix> DiagnosticBase::fixes() const { return {}; }
std::vector<DiagnosticRef> DiagnosticBase::related() const { return {}; }
std::optional<DiagnosticRef> DiagnosticBase::diagnostic_source() const { return std::nullopt; }

// A cause that is shown in full is also the plain cause, as for types without this base.
std::optional<DiagnosticRef> DiagnosticBase::source() const { return diagnostic_source(); }

std::optional<int> DiagnosticBase::exit_code() const { return std::nullopt; }

namespace detail {

const void* TypeTag<MietteDiagnostic>::get() noexcept { return &type_tag<MietteDiagnostic>; }
const void* TypeTag<EmittedErrors>::get() noexcept { return &type_tag<EmittedErrors>; }
const void* TypeTag<std::exception_ptr>::get() noexcept { return &type_tag<std::exception_ptr>; }

} // namespace detail
} // namespace miette
