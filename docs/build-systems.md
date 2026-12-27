# Using `miette` without cx

`miette` is a compiled library on top of [`result`](https://github.com/AKJ7/result), which is header-only. The repository has the
configuration of these build systems and package managers:

| Build system | Files | What you get | Version from |
| --- | --- | --- | --- |
| [cx](#cx) | `cx.toml` | the package, tests, examples, benchmarks, docs | `cx.toml` |
| [CMake](#cmake) | `CMakeLists.txt`, `cmake/` | `miette::miette`, `find_package(miette)`, tests, examples, benchmarks | `cx.toml` |
| [Conan 2](#conan-2) | `conanfile.py`, `test_package/` | the package `miette/<version>` | `cx.toml` |
| [vcpkg](#vcpkg) | `vcpkg.json`, `ports/miette/` | an overlay port, and the test dependencies of the CMake build | its own manifests |

`vcpkg.json` and `ports/miette/vcpkg.json` repeat the version, and `scripts/release.sh` stops a release when they disagree with
`cx.toml`.

An installed package has the headers in `include/miette/`, the library, and in `share/miette/` the module interface unit
(`modules/miette.cppm`) and the debugger views (`gdb/`, `lldb/`, `natvis/`).

## Static and shared

The library is static unless you ask for a shared one, with `BUILD_SHARED_LIBS=ON` in CMake, `-o "miette/*:shared=True"` in Conan or a
triplet with dynamic libraries in vcpkg.

There is no promise of binary compatibility: compile a program again for every release. The `SOVERSION` of the shared library is its
full version, so that a program doesn't start with another one. On Windows, the program and the DLL must use the same C++ runtime.

## cx

The project's own build: see the [README](../README.md#usage).

## CMake

CMake 3.23 or newer. The target `miette::miette` asks for C++20 and links `result::result`.

From an installed copy:

```cmake
find_package(miette 0.1 CONFIG REQUIRED)
target_link_libraries(app PRIVATE miette::miette)
```

Before 1.0, the version has to be of the same minor release.

From source, without installing:

```cmake
include(FetchContent)
FetchContent_Declare(miette GIT_REPOSITORY https://github.com/AKJ7/miette GIT_TAG <tag>)
FetchContent_MakeAvailable(miette)
target_link_libraries(app PRIVATE miette::miette)
```

`add_subdirectory(<checkout>)` works the same way. As a subproject it defines only the library: no tests, and no install rules unless
`MIETTE_INSTALL` is on.

`result` is the target `result::result` when your project has one already, else an installed 1.6 or newer, else the release 1.6.0 from
GitHub. When `miette` is installed, a `result` it fetched is installed with it.

Building this repository:

```console
$ cmake -B build -DCMAKE_BUILD_TYPE=Release -DMIETTE_BUILD_EXAMPLES=ON
$ cmake --build build
$ ctest --test-dir build
$ cmake --install build --prefix <dir>
```

| Option | Default | Effect |
| --- | --- | --- |
| `BUILD_SHARED_LIBS` | off | a shared library |
| `MIETTE_BUILD_TESTS` | on at the top level | one GoogleTest program for each `tests/*.cpp`, registered with CTest |
| `MIETTE_BUILD_EXAMPLES` | off | one program for each `examples/*.cpp`, `example_<name>` (`testing` only together with the tests) |
| `MIETTE_BUILD_BENCHMARKS` | off | one program for each `benches/*.cpp`, `bench_<name>` |
| `MIETTE_WARNINGS_AS_ERRORS` | off | `-Werror` (`/WX`) for everything above and the library |
| `MIETTE_INSTALL` | on at the top level | the install rules |
| `MIETTE_CMAKE_DIR` | `lib/cmake/miette` | where the CMake package is installed |

The tests use an installed GoogleTest 1.14 or newer with GoogleMock, and otherwise download v1.17.0; the benchmarks do the same with
Google Benchmark (1.8 or newer, else v1.10.0). The tests always use a static library, because some look at what a shared one hides.

`<miette/backtrace.hpp>` needs C++23 and, with GCC, a library of its own: link `stdc++exp` (from GCC 14 on) or
`stdc++_libbacktrace` (GCC 13).

## Conan 2

The recipe needs the package `result`, which isn't on ConanCenter either. Package both into the local cache:

```console
$ git clone --branch v1.6.0 https://github.com/AKJ7/result && conan create result -s compiler.cppstd=20
$ conan create . -s compiler.cppstd=20
```

The second command also builds the program in `consumer/` against the package and compares what it prints. Then, in a consumer:

```python
def requirements(self):
    self.requires("miette/0.1.0")
```

With the `CMakeDeps` generator, `find_package(miette CONFIG REQUIRED)` and `miette::miette` work as with an installed CMake package.

## vcpkg

`ports/miette/` is an overlay port that builds from the checkout it is in. It needs the port of `result`, which is in a checkout of that:

```console
$ vcpkg install miette --overlay-ports=<checkout>/ports --overlay-ports=<checkout of result>/ports
```

In a manifest project, name both directories in `vcpkg-configuration.json` and depend on `miette` in `vcpkg.json`:

```json
{ "overlay-ports": ["<checkout>/ports", "<checkout of result>/ports"] }
```

```json
{ "dependencies": ["miette"] }
```

Then `find_package(miette CONFIG REQUIRED)` and `miette::miette`, as with CMake. The ports aren't in vcpkg's registry.

The root `vcpkg.json` is the manifest of this repository: its features `tests` and `benchmarks` give the CMake build GoogleTest and
Google Benchmark.

## Modules

`import miette;` needs GCC 15 or Clang 20, or newer, and exports `result` too. The CMake package sets `miette_MODULE_INTERFACE` and
`result_MODULE_INTERFACE` to the paths of the module interface units. Add them to a `CXX_MODULES` file set of one of your targets
(CMake 3.28 or newer, with Ninja):

```cmake
find_package(miette 0.1 CONFIG REQUIRED)
cmake_path(GET miette_MODULE_INTERFACE PARENT_PATH miette_module_dir)
cmake_path(GET result_MODULE_INTERFACE PARENT_PATH result_module_dir)
add_library(miette_module)
target_sources(miette_module PUBLIC FILE_SET CXX_MODULES
               BASE_DIRS "${miette_module_dir}" "${result_module_dir}"
               FILES "${miette_MODULE_INTERFACE}" "${result_MODULE_INTERFACE}")
target_link_libraries(miette_module PUBLIC miette::miette)
```

With Conan, the files are in `share/` of the packages. With cx, copy them into your package's `src/`.
