"""Builds the program of consumer/ against the packaged `miette`, and compares what it prints: run by `conan create .`."""

import io
import os

from conan import ConanFile
from conan.errors import ConanException
from conan.tools.build import can_run
from conan.tools.cmake import CMake, cmake_layout
from conan.tools.files import load


class MietteTestConan(ConanFile):
    settings = "os", "arch", "compiler", "build_type"
    generators = "CMakeDeps", "CMakeToolchain", "VirtualRunEnv"

    def requirements(self):
        self.requires(self.tested_reference_str)

    def layout(self):
        cmake_layout(self)

    def _consumer(self):
        return os.path.join(self.recipe_folder, "..", "consumer")

    def build(self):
        cmake = CMake(self)
        cmake.configure(build_script_folder=self._consumer())
        cmake.build()

    def test(self):
        if not can_run(self):
            return
        output = io.StringIO()
        self.run(os.path.join(self.cpp.build.bindir, "miette-consumer"), stdout=output, env="conanrun")
        printed = output.getvalue().replace("\r\n", "\n")
        expected = load(self, os.path.join(self._consumer(), "expected.txt"))
        if printed.strip() != expected.strip():
            raise ConanException(f"the consumer project prints something else:\n{printed}")
        self.output.success("the consumer project prints what it should")
