# How a program ends

Errors that reach `main`, panics and exceptions that nothing catches can all be printed as reports. The code is in
`examples/main.cpp` and `examples/panic.cpp`.

## Returning an error from `main`

Write the main function as one that returns a `miette::Result<>`, and let `RESULT_MAIN` define `main`:

```cpp
// The main function: with the command line, or without parameters.
miette::Result<> run(std::span<char*> args) {
    RESULT_TRY_ASSIGN(int total, sum(args.size() > 1 ? args[1] : "12 30 4x"));
    std::cout << total << '\n';
    return miette::Ok();
}
```

```cpp
RESULT_MAIN(run)
```

An error is printed to standard error, through the [handler](rendering.md#choosing-the-handler) of the program:

```text
Error: sum::not_a_number

  × only numbers can be added
   ╭─[arguments:1:7]
 1 │ 12 30 4x
   ·       ─┬
   ·        ╰── this
   ╰────
```

The error may also be a diagnostic of your own instead of a `Report`: `result::Result<void, NotANumber>`.

### The exit status

It is 1, unless the diagnostic says otherwise with `exit_code`:

```cpp
static constexpr int exit_code = 2; // without it, 1
```

It can also be a function that returns an `int` or a `std::optional<int>`. A plain data member `int exit_code;` is ignored,
because that is usually the status of some other program. Wrapping a report keeps the status, and `report.exit_code()`
returns it.

## Panics

`unwrap()` on an error is a *panic* in the `result` package. After `miette::set_panic_hook()`, a panic is printed as a
report, with the place and, for a `miette::Result`, the whole error:

```cpp
miette::set_panic_hook();
```

```cpp
// A panic is printed even when the exception it throws is caught.
try {
    std::cout << port_of("smtp").unwrap() << '\n';
} catch (const result::BadResultAccess&) {
    std::cout << "going on" << std::endl;
}
```

```text
Error:   × Main thread panicked.
  ├─▶ at examples/panic.cpp:35:44
  ╰─▶ called `Result::unwrap()` on an `Err` value: ports::unknown

        × there is no port for `smtp`
        help: add it to the table
```

What happens after that doesn't change: `result` throws a `result::BadResultAccess`, or aborts in a program without
exceptions. The hook replaces a handler you set with `result::set_panic_handler`.

Unlike Rust's miette, there is no advice to ask for a backtrace. A program that has [backtraces](reports.md#backtraces) also
prints one for a panic.

## Uncaught exceptions

`set_panic_hook` also prints an exception that nothing catches, and then the program aborts as usual:

```cpp
// Nothing catches this one.
throw std::runtime_error("the disk is full");
```

```text
Error:   × uncaught exception
  ╰─▶ the disk is full
```

The report of a `miette::ReportException` is printed in full, with its labels. A terminate handler that was there before
still runs, after the report. If you set one, do it before `set_panic_hook`.

With Visual Studio, every thread has a terminate handler of its own. Call `set_panic_hook` in each thread whose uncaught
exceptions should be printed; panics are printed in every thread.

Crashes such as a segmentation fault aren't printed: a report can't be made safely in a signal handler.
