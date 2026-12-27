# LLDB summaries for the miette library. A Report shows its messages, its code and its severity,
# `Report("failed to load": "bad version", code = "manifest::bad_version")`, with the diagnostic and the source code
# as children; a SourceSpan is `[10, 13)`, a LabeledSpan `[10, 13) "here"`. The message of a type of your own is a
# function, which a debugger doesn't call, so the name of the type is there instead.
#
# Load them from ~/.lldbinit (or a project's .lldbinit):
#
#     command script import /path/to/miette/tools/lldb/miette_formatters.py
#
# They read the library's storage layout, so they belong to the version they ship with.

import lldb


def _member(value, name):
    """A member, which may be in a base class."""
    return value.GetNonSyntheticValue().GetChildMemberWithName(name)


def _text(value):
    """What LLDB shows for a value: its summary, else its value."""
    return value.GetSummary() or value.GetValue() or _string_view(value) or "?"


def _string_view(value):
    """The text of a std::string_view (libstdc++ or libc++), for which not every LLDB has a summary, or None."""
    for data, size in (("_M_str", "_M_len"), ("__data_", "__size_")):
        pointer, length = _member(value, data), _member(value, size)
        if pointer.IsValid() and length.IsValid():
            read = value.GetProcess().ReadMemory(pointer.GetValueAsUnsigned(), length.GetValueAsUnsigned(), lldb.SBError())
            return '"%s"' % (read or b"").decode("utf-8", "replace")
    return None


def _type_name(value):
    return value.GetType().GetCanonicalType().GetUnqualifiedType().GetName()


def _pointer_in(value, depth=0):
    """The raw pointer inside a std::unique_ptr or std::shared_ptr: the first pointer member, searched recursively."""
    value = value.GetNonSyntheticValue()
    if value.GetType().GetCanonicalType().IsPointerType():
        return value
    if depth > 8:
        return None
    for i in range(value.GetNumChildren()):
        found = _pointer_in(value.GetChildAtIndex(i), depth + 1)
        if found is not None:
            return found
    return None


def _dynamic(pointer):
    """The object a pointer to a class with virtual functions points to, as its own type; or None."""
    if pointer is None or pointer.GetValueAsUnsigned() == 0:
        return None
    return pointer.GetDynamicValue(lldb.eDynamicDontRunTarget).Dereference()


def _symbol(value, address):
    """The name of the symbol at an address, or an empty text."""
    return value.GetTarget().ResolveLoadAddress(address).GetSymbol().GetName() or ""


def _optional(value):
    """What is in a std::optional, which LLDB shows as its only child, or None."""
    value = value.GetSyntheticValue() if value.GetSyntheticValue().IsValid() else value
    return value.GetChildAtIndex(0) if value.GetNumChildren() == 1 else None


def _static(value, name):
    """A static member, or None."""
    found = value.GetTarget().FindFirstGlobalVariable("%s::%s" % (_type_name(value), name))
    return found if found.IsValid() else None


def _parts(code, severity):
    """The code and the severity, as `, code = "...", severity = ...`."""
    text = ""
    if code is not None:
        text += ", code = %s" % _text(code)
    if severity is not None:
        text += ", severity = %s" % _text(severity).rsplit("::", 1)[-1]
    return text


def _describe(diagnostic):
    """The message of a diagnostic, or its type; and its code and severity, when they are members."""
    name = _type_name(diagnostic)
    if name == "miette::MietteDiagnostic":
        parts = _parts(_optional(_member(diagnostic, "code_")), _optional(_member(diagnostic, "severity_")))
        return _text(_member(diagnostic, "message_")), parts
    found = []
    for part in ("code", "severity"):
        member = _member(diagnostic, part)
        if not member.IsValid():
            member = _static(diagnostic, part)
        elif _type_name(member).startswith("std::optional<"):
            member = _optional(member)
        found.append(member)
    return name, _parts(*found)


def offset_summary(value, _dict):
    return str(_member(value, "offset_").GetValueAsUnsigned())


def span_summary(value, _dict):
    start = _member(_member(value, "start_"), "offset_").GetValueAsUnsigned()
    return "[%d, %d)" % (start, start + _member(value, "length_").GetValueAsUnsigned())


def label_summary(value, _dict):
    text = span_summary(_member(value, "span_"), _dict)
    label = _optional(_member(value, "label_"))
    if label is not None:
        text += " " + _text(label)
    if _member(value, "primary_").GetValueAsUnsigned():
        text += " primary"
    source = _dynamic(_pointer_in(_member(value, "source_")))  # only that of a label in another source
    return text + (" in %s" % (source.GetSummary() or _type_name(source)) if source is not None else "")


def named_source_summary(value, _dict):
    return "NamedSource(%s)" % _text(_member(value, "name_"))


def diagnostic_summary(value, _dict):
    return "MietteDiagnostic(%s%s)" % _describe(value.GetNonSyntheticValue())


def ref_summary(value, _dict):
    """A DiagnosticRef, whose type is in the name of its table of functions."""
    target = value.GetTarget()
    name = _symbol(value, _member(value, "table_").GetValueAsUnsigned()).partition("Erased<")[2].rpartition(">::table")[0]
    diagnostic_type = target.FindFirstType(name) if name else None
    if diagnostic_type is None or not diagnostic_type.IsValid():
        return "DiagnosticRef(%s)" % (name or "?")
    address = lldb.SBAddress(_member(value, "object_").GetValueAsUnsigned(), target)
    return "DiagnosticRef(%s%s)" % _describe(target.CreateValueFromAddress("diagnostic", address, diagnostic_type))


def _described(node):
    """The description in a DescribedNode of which LLDB doesn't find the type, as when it has a std::string: it comes
    right after the base class. None for other nodes."""
    target = node.GetTarget()
    vtable = node.GetProcess().ReadPointerFromMemory(node.GetLoadAddress(), lldb.SBError())
    if not _symbol(node, vtable).startswith("vtable for miette::detail::DescribedNode<"):
        return None
    address = lldb.SBAddress(node.GetLoadAddress() + node.GetType().GetByteSize(), target)
    return target.CreateValueFromAddress("description", address, target.FindFirstType("miette::MietteDiagnostic"))


def _read_report(value):
    """The messages of a Report, outermost first, its other parts as a text, and its children."""
    messages, parts, children, source = [], "", [], None
    node = _dynamic(_pointer_in(_member(value, "node_")))
    while node is not None:
        name = _type_name(node)
        if name.endswith("::ContextNode"):
            messages.append(_text(_member(node, "message_")))
        elif name.endswith("::SourceNode"):
            source = source or _dynamic(_pointer_in(_member(node, "source_")))
        elif name.startswith("miette::detail::ErrorNode<"):
            errors = node.GetChildMemberWithName("messages_")
            messages += [_text(_member(errors.GetChildAtIndex(i), "text_")) for i in range(errors.GetNumChildren())]
            break
        else:
            described = name.startswith("miette::detail::DescribedNode<")
            diagnostic = _member(node, "description_" if described else "diagnostic_")
            if not diagnostic.IsValid():
                description = _described(node)  # else a node of a file without debug information
                if description is None:
                    messages.append(name)
                else:
                    message, parts = _describe(description)
                    messages.append(message)
                break
            message, parts = _describe(diagnostic)
            messages.append(message)
            children.append(("original", _member(node, "original_")) if described else ("diagnostic", diagnostic))
            break
        node = _dynamic(_pointer_in(_member(node, "inner_")))
    if source is not None:
        children.append(("source_code", source))
    return messages, parts, children


def report_summary(value, _dict):
    messages, parts, _ = _read_report(value)
    return "Report(%s%s)" % (": ".join(messages) or "<moved-from>", parts)


class ReportChildren:
    """The diagnostic a Report was made from, and the source code that was added to it."""

    def __init__(self, value, _dict):
        self.value = value
        self.found = []

    def update(self):
        self.found = _read_report(self.value)[2]
        return False

    def num_children(self):
        return len(self.found)

    def get_child_index(self, name):
        names = [n for n, _ in self.found]
        return names.index(name) if name in names else -1

    def get_child_at_index(self, index):
        if not 0 <= index < len(self.found):
            return None
        name, value = self.found[index]
        return self.value.CreateValueFromAddress(name, value.GetLoadAddress(), value.GetType())


def __lldb_init_module(debugger, _dict):
    for regex, function in (
        ("^miette::Report$", "report_summary"),
        ("^miette::DiagnosticRef$", "ref_summary"),
        ("^miette::MietteDiagnostic$", "diagnostic_summary"),
        ("^miette::LabeledSpan$", "label_summary"),
        ("^miette::(SourceSpan|Label<.*>)$", "span_summary"),
        ("^miette::SourceOffset$", "offset_summary"),
        ("^miette::NamedSource$", "named_source_summary"),
    ):
        # -e: a value with a summary can still be expanded.
        debugger.HandleCommand('type summary add -e -x "%s" -F %s.%s -w miette' % (regex, __name__, function))
    debugger.HandleCommand('type synthetic add -x "^miette::Report$" -l %s.ReportChildren -w miette' % __name__)
    debugger.HandleCommand("type category enable miette")
