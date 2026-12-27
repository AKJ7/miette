# Testing errors

`<miette/testing.hpp>` has what the tests of your program need to check the errors it returns. It is for
[GoogleTest](https://github.com/google/googletest) with GoogleMock, and isn't part of `<miette/miette.hpp>`. The code is in
`examples/testing.cpp`.

## Matchers

```cpp
using namespace miette::matchers;
using testing::AllOf;
using testing::HasSubstr;
```

```cpp
TEST(Version, MustBeAString) {
    EXPECT_THAT(version_of("version = \"1.0\""), IsOk("1.0"));
    EXPECT_THAT(version_of("version = 1.0"), IsErr(AllOf(HasCode("manifest::bad_version"),
                                                         HasLabel(10, 3, HasSubstr("a number")), // by its place
                                                         HasLabelOn("1.0"))));                  // or by the text under it
}
```

They work on every diagnostic, on a `Report` and on a `DiagnosticRef`. Each takes a value or another matcher, and a failure shows
the report as it is drawn.

| Matcher | Matches a diagnostic |
| --- | --- |
| `HasMessage(text)`, `HasCode(text)`, `HasHelp(text)`, `HasUrl(text)` | with this part |
| `HasSeverity(severity)` | with this severity; without one, it is `Severity::Error` |
| `HasLabel(offset, length)`, `HasLabel(offset, length, text)` | with a label at this place |
| `HasLabelOn(source)`, `HasLabelOn(source, text)` | with a label under this text of the source code |
| `HasCause(cause)` | with a cause, at any depth, with this message, or that another of these matchers matches |
| `HasRelated(related)` | the same, for a related diagnostic |
| `IsOk`, `IsErr`, `IsSome`, `IsNone` | those of `<result/testing.hpp>`, for a `Result` or an `Option` |

## The whole report

`miette::testing::render` draws a diagnostic without colors and links, with Unicode characters and 80 columns wide, whatever the
terminal, the environment and the hook say. It works with any test framework:

```cpp
EXPECT_EQ(miette::testing::render(version_of("version = 1.0").unwrap_err()), R"(manifest::bad_version
```

`MIETTE_EXPECT_SNAPSHOT(report, "bad_version")` compares the same text with the file `snapshots/bad_version.txt` next to the test.
Run the tests with the environment variable `MIETTE_UPDATE_SNAPSHOTS=1` to write the files, and look at the differences before you
commit them.
