// A panic with set_panic_hook, for scripts/check-headers.sh: it prints a report and ends the program, also without
// exceptions.

#include <miette/miette.hpp>

int main() {
    miette::set_panic_hook();
    static_cast<void>(miette::Result<int>(miette::Err(miette::report("the disk is full"))).unwrap());
}
