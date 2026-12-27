"""Conan 2 recipe for `miette`.

    conan create .                             package it, and build and run consumer/ against it
    conan install --requires=miette/<version>  use it from another project

It needs the package `result`, from `conan create .` in a checkout of https://github.com/AKJ7/result.

The version comes from cx.toml, which stays the only place it is written.
"""

import os
import re

from conan import ConanFile
from conan.tools.build import check_min_cppstd
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.tools.files import copy, load, rmdir


class MietteConan(ConanFile):
    name = "miette"
    description = (
        "Rust's miette for C++20: diagnostics with source snippets, labels, help and codes, "
        "rendered like a compiler"
    )
    license = "MIT AND Apache-2.0"
    author = "AKJ7"
    url = "https://github.com/AKJ7/miette"
    homepage = "https://github.com/AKJ7/miette"
    topics = ("diagnostics", "error-handling", "terminal", "compiler-errors", "rust")
    package_type = "library"
    settings = "os", "arch", "compiler", "build_type"
    options = {"shared": [True, False], "fPIC": [True, False]}
    default_options = {"shared": False, "fPIC": True}
    implements = ["auto_shared_fpic"]
    exports = "cx.toml"
    exports_sources = (
        "CMakeLists.txt", "cx.toml", "cmake/*", "include/*", "src/*", "modules/*",
        "tools/gdb/*", "tools/lldb/*", "tools/natvis/*", "LICENSE*",
    )

    def set_version(self):
        manifest = load(self, os.path.join(self.recipe_folder, "cx.toml"))
        match = re.search(r'^version = "([^"]+)"', manifest, re.MULTILINE)
        if not match:
            raise ValueError("no version in cx.toml")
        self.version = match.group(1)

    def requirements(self):
        self.requires("result/[>=1.6 <2]", transitive_headers=True)

    def layout(self):
        cmake_layout(self)

    def validate(self):
        check_min_cppstd(self, 20)

    def generate(self):
        toolchain = CMakeToolchain(self)
        for option in ("TESTS", "EXAMPLES", "BENCHMARKS"):
            toolchain.cache_variables[f"MIETTE_BUILD_{option}"] = False
        toolchain.generate()
        CMakeDeps(self).generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        CMake(self).install()
        copy(self, "LICENSE*", self.source_folder, os.path.join(self.package_folder, "licenses"))
        # CMakeDeps writes the CMake package.
        rmdir(self, os.path.join(self.package_folder, "lib", "cmake"))
        rmdir(self, os.path.join(self.package_folder, "share", "doc"))

    def package_info(self):
        self.cpp_info.libs = ["miette"]
        if not self.options.shared:
            self.cpp_info.defines = ["MIETTE_STATIC_DEFINE"]
        self.cpp_info.set_property("cmake_file_name", "miette")
        self.cpp_info.set_property("cmake_target_name", "miette::miette")
        self.cpp_info.set_property("pkg_config_name", "miette")
