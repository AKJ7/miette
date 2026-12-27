# GDB pretty-printers for the miette library. A Report prints as its messages, its code and its severity,
# `Report("failed to load": "bad version", code = "manifest::bad_version")`, with the diagnostic and the source code
# as children; a SourceSpan as `[10, 13)`, a LabeledSpan as `[10, 13) "here"`, with its source code when it has its own. The message of a type of your own is a
# function, which a debugger doesn't call, so the name of the type is there instead.
#
# Load them from ~/.gdbinit (or a project's .gdbinit):
#
#     source /path/to/miette/tools/gdb/miette_printers.py
#
# They read the library's storage layout, so they belong to the version they ship with.

import gdb
import gdb.printing


def _pointer_in(value, depth=0):
    """The raw pointer inside a std::unique_ptr or std::shared_ptr (libstdc++ or libc++): the first pointer member,
    searched through members and base classes."""
    t = value.type.strip_typedefs()
    if t.code == gdb.TYPE_CODE_PTR:
        return value
    if t.code not in (gdb.TYPE_CODE_STRUCT, gdb.TYPE_CODE_UNION) or depth > 8:
        return None
    for field in t.fields():
        if field.is_base_class:
            found = _pointer_in(value.cast(field.type), depth + 1)
        elif not hasattr(field, "bitpos"):  # a static member
            continue
        else:
            found = _pointer_in(value[field], depth + 1)
        if found is not None:
            return found
    return None


def _dynamic(pointer):
    """The object a pointer to a class with virtual functions points to, as its own type; or None."""
    if pointer is None or int(pointer) == 0:
        return None
    # GDB finds no dynamic type through a typedef, such as std::shared_ptr's element_type.
    pointer = pointer.cast(pointer.type.strip_typedefs().target().strip_typedefs().unqualified().pointer())
    try:
        return pointer.cast(pointer.dynamic_type).dereference()
    except gdb.error:
        return pointer.dereference()


def _optional(value):
    """What is in a std::optional (libstdc++ or libc++), or None."""
    try:
        payload = value["_M_payload"]
        return payload["_M_payload"]["_M_value"] if bool(payload["_M_engaged"]) else None
    except gdb.error:
        pass
    try:
        return value["__val_"] if bool(value["__engaged_"]) else None
    except gdb.error:
        return None


def _vector_items(vec):
    """The elements of a std::vector (libstdc++ or libc++)."""
    for begin, end in ((("_M_impl", "_M_start"), ("_M_impl", "_M_finish")), (("__begin_",), ("__end_",))):
        try:
            b, e = vec, vec
            for f in begin:
                b = b[f]
            for f in end:
                e = e[f]
        except gdb.error:
            continue
        items = []
        while b != e:
            items.append(b.dereference())
            b += 1
        return items
    return []


def _type_name(value):
    return str(value.type.strip_typedefs().unqualified())


def _text(value):
    return value.format_string(raw=False)


def _field(value, name):
    """A member or a static member, or None."""
    try:
        return value[name]
    except gdb.error:
        return None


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
    if _type_name(diagnostic) == "miette::MietteDiagnostic":
        parts = _parts(_optional(diagnostic["code_"]), _optional(diagnostic["severity_"]))
        return _text(diagnostic["message_"]), parts
    found = {}
    for name in ("code", "severity"):
        member = _field(diagnostic, name)
        if member is None or member.type.strip_typedefs().code in (gdb.TYPE_CODE_FUNC, gdb.TYPE_CODE_METHOD):
            continue
        found[name] = _optional(member) if _type_name(member).startswith("std::optional<") else member
    return _type_name(diagnostic), _parts(found.get("code"), found.get("severity"))


class SourceOffsetPrinter:
    def __init__(self, value):
        self.value = value

    def to_string(self):
        return str(int(self.value["offset_"]))


class SourceSpanPrinter:
    def __init__(self, value):
        self.value = value

    def to_string(self):
        start = int(self.value["start_"]["offset_"])
        return "[%d, %d)" % (start, start + int(self.value["length_"]))


class LabeledSpanPrinter:
    def __init__(self, value):
        self.value = value

    def to_string(self):
        text = SourceSpanPrinter(self.value["span_"]).to_string()
        label = _optional(self.value["label_"])
        if label is not None:
            text += " " + _text(label)
        if bool(self.value["primary_"]):
            text += " primary"
        source = _dynamic(_pointer_in(self.value["source_"]))  # only that of a label in another source
        return text + (" in %s" % (_text(source) if _type_name(source).startswith("miette::") else _type_name(source))
                       if source is not None else "")


class NamedSourcePrinter:
    def __init__(self, value):
        self.value = value

    def to_string(self):
        return "NamedSource(%s)" % _text(self.value["name_"])


class MietteDiagnosticPrinter:
    def __init__(self, value):
        self.value = value

    def to_string(self):
        return "MietteDiagnostic(%s%s)" % _describe(self.value)

    def children(self):
        for name in ("help_", "url_"):
            part = _optional(self.value[name])
            if part is not None:
                yield name[:-1], part
        for i, label in enumerate(_vector_items(self.value["labels_"])):
            yield "labels[%d]" % i, label
        source = _dynamic(_pointer_in(self.value["source_"]))
        if source is not None:
            yield "source_code", source


class DiagnosticRefPrinter:
    """A DiagnosticRef, whose type is in the name of its table of functions."""

    def __init__(self, value):
        self.value = value

    def to_string(self):
        symbol = str(self.value["table_"].format_string(symbols=True, raw=True))
        name = symbol.partition("Erased<")[2].rpartition(">::table")[0]
        try:
            pointer = self.value["object_"].cast(gdb.lookup_type(name).const().pointer())
            return "DiagnosticRef(%s%s)" % _describe(pointer.dereference())
        except gdb.error:
            return "DiagnosticRef(%s)" % (name or "?")


class ReportPrinter:
    def __init__(self, value):
        self.messages = []
        self.parts = ""
        self.found = []  # the children
        self.read(_dynamic(_pointer_in(value["node_"])))

    def read(self, node):
        source = None
        while node is not None:
            name = _type_name(node)
            if name.endswith("::ContextNode"):
                self.messages.append(_text(node["message_"]))
            elif name.endswith("::SourceNode"):
                source = source or _dynamic(_pointer_in(node["source_"]))
            else:
                self.read_innermost(node, name)
                break
            node = _dynamic(_pointer_in(node["inner_"]))
        if source is not None:
            self.found.append(("source_code", source))

    def read_innermost(self, node, name):
        if name.startswith("miette::detail::ErrorNode<"):
            self.messages += [_text(m["text_"]) for m in _vector_items(node["messages_"])]
            return
        described = name.startswith("miette::detail::DescribedNode<")
        diagnostic = _field(node, "description_" if described else "diagnostic_")
        if diagnostic is None:  # a node of a file without debug information
            self.messages.append(name)
            return
        message, self.parts = _describe(diagnostic)
        self.messages.append(message)
        if described:
            self.found.append(("original", node["original_"]))
        else:
            self.found.append(("diagnostic", diagnostic))

    def to_string(self):
        return "Report(%s%s)" % (": ".join(self.messages) or "<moved-from>", self.parts)

    def children(self):
        return iter(self.found)


def build_pretty_printer():
    pp = gdb.printing.RegexpCollectionPrettyPrinter("miette")
    pp.add_printer("Report", "^miette::Report$", ReportPrinter)
    pp.add_printer("DiagnosticRef", "^miette::DiagnosticRef$", DiagnosticRefPrinter)
    pp.add_printer("MietteDiagnostic", "^miette::MietteDiagnostic$", MietteDiagnosticPrinter)
    pp.add_printer("LabeledSpan", "^miette::LabeledSpan$", LabeledSpanPrinter)
    pp.add_printer("SourceSpan", "^miette::(SourceSpan|Label<.*>)$", SourceSpanPrinter)
    pp.add_printer("SourceOffset", "^miette::SourceOffset$", SourceOffsetPrinter)
    pp.add_printer("NamedSource", "^miette::NamedSource$", NamedSourcePrinter)
    return pp


gdb.printing.register_pretty_printer(gdb.current_objfile(), build_pretty_printer(), replace=True)
