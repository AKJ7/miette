# Rendering cases

Each file is a diagnostic, the options to render it with, and what three handlers write for it. `tests/rendering.cpp`
compares them.

The output is that of Rust's miette 7.6.0, given the same diagnostic. Comments at the top of a file name the exceptions,
where miette panics or fails.

The files named like a test in miette's `tests/graphical.rs`, or with the prefix `narrated_` or `json_` like one in
`tests/narrated.rs` or `tests/test_json.rs`, have the diagnostic of that test. They are under the Apache License 2.0
(`LICENSE-miette`).

## Format

One part or option per line: a key, a space and the value. In values, `\n`, `\r`, `\t`, `\\` and `\xNN` are
escapes. In the output, only the escape character is replaced, by `\x1b`.

| Key | Value |
| --- | --- |
| `message`, `code`, `url`, `help`, `name` | text; `name` is that of the source code |
| `severity` | `error`, `warning` or `advice` |
| `source` | a part of the source code; the lines are joined as they are |
| `label`, `primary` | the offset, the length and the text |
| `underline` | the offset and the length |
| `cause {`, `diagnostic_source {`, `related {` | another diagnostic, up to `}` |
| anything else | an option: see `graphical_handler` in `tests/support/case.hpp` |

`scripts/check-upstream.sh` compares the output in the files with what Rust's miette really writes, and with `--update` writes it into
them: that is how to add a case. The parts that a comment names are left alone.

With the environment variable `MIETTE_UPDATE_SNAPSHOTS=1`, the test writes what this library renders into the files. Only
do that for an intended difference from miette.
