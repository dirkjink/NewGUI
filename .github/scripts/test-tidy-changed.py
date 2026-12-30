#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

"""Regression tests for the incremental clang-tidy file selection."""

import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location(
    "tidy_changed", Path(__file__).with_name("tidy-changed.py"))
tidy = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(tidy)


class SelectionTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        previous = Path.cwd()
        self.addCleanup(os.chdir, previous)
        os.chdir(self.root)
        subprocess.run(["git", "init", "-q"], check=True)

    def commit(self):
        subprocess.run(["git", "add", "."], check=True)
        subprocess.run(["git", "-c", "user.name=Test", "-c", "user.email=test@example.invalid",
                        "commit", "-qm", "fixture"], check=True)
        return tidy.git("rev-parse", "HEAD").strip()

    def test_deleted_configuration_requires_full_analysis(self):
        Path(".clang-tidy").write_text('Checks: "-*"\n')
        base = self.commit()
        Path(".clang-tidy").unlink()
        changed = tidy.changed_files(base, self.commit())
        self.assertEqual(tidy.global_change(changed), ".clang-tidy")

    def test_deleted_optional_header_selects_surviving_source(self):
        Path("optional.hpp").write_text("// optional declarations\n")
        Path("main.cpp").write_text('#if __has_include("optional.hpp")\n'
                                    '#include "optional.hpp"\n#endif\n')
        base = self.commit()
        Path("optional.hpp").unlink()
        changed = tidy.changed_files(base, self.commit())
        sources, _ = tidy.affected_sources(set(changed), tidy.includes_by_file(self.root))
        self.assertEqual(sources, {"main.cpp"})

    def test_rename_keeps_old_header_dependents(self):
        Path("old.hpp").write_text("// declarations\n")
        Path("main.cpp").write_text('#include "old.hpp"\n')
        base = self.commit()
        Path("old.hpp").rename("new.hpp")
        changed = tidy.changed_files(base, self.commit())
        self.assertEqual(set(changed), {"old.hpp", "new.hpp"})
        sources, _ = tidy.affected_sources(set(changed), tidy.includes_by_file(self.root))
        self.assertEqual(sources, {"main.cpp"})

    def test_non_ascii_path_is_listed_unquoted(self):
        Path("größe.cpp").write_text("int f();\n")
        Path("main.cpp").write_text('#include "größe.hpp"\n')
        Path("größe.hpp").write_text("// declarations\n")
        base = self.commit()
        Path("größe.cpp").write_text("int f() { return 0; }\n")
        Path("größe.hpp").write_text("// changed declarations\n")
        changed = tidy.changed_files(base, self.commit())
        self.assertEqual(set(changed), {"größe.cpp", "größe.hpp"})
        sources, _ = tidy.affected_sources({"größe.hpp"}, tidy.includes_by_file(self.root))
        self.assertEqual(sources, {"main.cpp"})

    def test_layout_discovery_requires_full_analysis(self):
        self.assertEqual(tidy.global_change([".github/scripts/layout.py"]),
                         ".github/scripts/layout.py")

    def test_layout_cmake_scripts_require_full_analysis(self):
        # layout.cmake and discover-layout.cmake decide the layout as much
        # as layout.py does; as build files outside every package they
        # already reach every file, without an entry in GLOBAL_PATTERNS.
        layout = {"nested": [],
                  "packages": [{"path": "libhello", "kind": "library"}]}
        for file in (".github/scripts/layout.cmake", ".github/scripts/discover-layout.cmake"):
            self.assertTrue(tidy.is_build_file(file))
            self.assertIsNone(tidy.build_file_scope(file, layout))

    def only_comments(self, before: str, after: str) -> bool:
        Path("CMakeLists.txt").write_text(before)
        base = self.commit()
        Path("CMakeLists.txt").write_text(after)
        return tidy.only_comments_changed(base, self.commit(), "CMakeLists.txt")

    def test_comment_and_whitespace_change_is_ignored(self):
        self.assertTrue(self.only_comments(
            "# old\nset(x 1)\n#[[ block\n]]\n",
            "# new\n\nset(x  1) # trailing\n#[[ changed\nblock ]]\n"))

    def test_hash_in_quoted_argument_is_code(self):
        self.assertFalse(self.only_comments(
            'check_cxx_source_compiles("\n#include <atomic>\nint main() {}" ok)\n',
            'check_cxx_source_compiles("\n#include <thread>\nint main() {}" ok)\n'))

    def test_hash_in_bracket_argument_is_code(self):
        self.assertFalse(self.only_comments(
            "file(WRITE x.h [=[\n#define LIMIT 1\n]=])\n",
            "file(WRITE x.h [=[\n#define LIMIT 2\n]=])\n"))

    def test_removed_bracket_comment_end_is_code(self):
        self.assertFalse(self.only_comments(
            "#[[ note\n]]\nset(x 1)\n#[[ other ]]\n",
            "#[[ note\nset(x 1)\n#[[ other ]]\n"))

    def test_added_file_is_code(self):
        Path("other.txt").write_text("x\n")
        base = self.commit()
        Path("CMakeLists.txt").write_text("# only a comment\n")
        self.assertFalse(tidy.only_comments_changed(base, self.commit(), "CMakeLists.txt"))

    def generate(self):
        """A build tree that generates the headers a.x.hpp and b.x.hpp of the
        package pkg: each from its input, which translate.cmake copies, a.x.hpp
        also from common.x, known only from the DEPFILE. a.x.hpp includes
        b.x.hpp, and main.cpp includes a.x.hpp only."""
        files = {
            "pkg/pkg/a.x": "#include <pkg/b.x.hpp>\n",
            "pkg/pkg/b.x": "// b\n",
            "pkg/pkg/common.x": "// common\n",
            "pkg/pkg/main.cpp": "#include <pkg/a.x.hpp>\n",
            "pkg/pkg/other.cpp": "int other();\n",
            "pkg/tools/translate.cmake":
                "file(READ ${IN} text)\n"
                "file(WRITE ${OUT} \"${text}\")\n"
                "file(WRITE ${OUT}.d \"${OUT}: ${ALSO}\\n\")\n",
            "pkg/CMakeLists.txt":
                "cmake_minimum_required(VERSION 3.28...4.4)\n"
                "project(pkg LANGUAGES NONE)\n"
                "set(out ${PROJECT_BINARY_DIR}/generated/pkg)\n"
                "set(script ${PROJECT_SOURCE_DIR}/tools/translate.cmake)\n"
                "foreach(name IN ITEMS a b)\n"
                "  set(in ${PROJECT_SOURCE_DIR}/pkg/${name}.x)\n"
                "  set(also ${in})\n"
                "  if(name STREQUAL a)\n"
                "    set(also ${PROJECT_SOURCE_DIR}/pkg/common.x)\n"
                "  endif()\n"
                "  add_custom_command(OUTPUT ${out}/${name}.x.hpp\n"
                "    COMMAND ${CMAKE_COMMAND} -DIN=${in} -DOUT=${out}/${name}.x.hpp\n"
                "      -DALSO=${also} -P ${script}\n"
                "    DEPENDS ${in} ${script} DEPFILE ${out}/${name}.x.hpp.d VERBATIM)\n"
                "endforeach()\n"
                "add_custom_target(all_headers ALL DEPENDS ${out}/a.x.hpp ${out}/b.x.hpp)\n",
            "CMakeLists.txt":
                "cmake_minimum_required(VERSION 3.28...4.4)\n"
                "project(workspace LANGUAGES NONE)\n"
                "add_subdirectory(pkg)\n",
            ".gitignore": "/build/\n",
        }
        for name, text in files.items():
            Path(name).parent.mkdir(parents=True, exist_ok=True)
            Path(name).write_text(text)
        self.commit()
        build = (self.root / "build").resolve()
        for command in (["cmake", "-S", ".", "-B", str(build), "-G", "Ninja"],
                        ["cmake", "--build", str(build)]):
            subprocess.run(command, check=True, capture_output=True)
        layout = {"nested": [], "packages": [{"path": "pkg", "kind": "program"}]}
        return build, tidy.generated_files(build, layout)

    def test_generated_headers_are_found_beside_their_input(self):
        build, generated = self.generate()
        self.assertEqual(generated, {
            build / "pkg/generated/pkg/a.x.hpp": "pkg/pkg/a.x.hpp",
            build / "pkg/generated/pkg/b.x.hpp": "pkg/pkg/b.x.hpp"})

    def test_changed_input_reaches_the_headers_generated_from_it(self):
        build, generated = self.generate()
        for changed, headers in (
                ("pkg/pkg/a.x", {"pkg/pkg/a.x.hpp"}),
                ("pkg/pkg/b.x", {"pkg/pkg/b.x.hpp"}),
                # only in the DEPFILE of a.x.hpp
                ("pkg/pkg/common.x", {"pkg/pkg/a.x.hpp"}),
                # the generator
                ("pkg/tools/translate.cmake", {"pkg/pkg/a.x.hpp", "pkg/pkg/b.x.hpp"}),
                ("pkg/pkg/other.cpp", set())):
            with self.subTest(changed):
                self.assertEqual(
                    tidy.regenerated_headers(build, self.root, generated, {changed}),
                    headers)

    def test_generated_header_selects_sources_through_a_generated_header(self):
        _, generated = self.generate()
        specs = tidy.includes_by_file(self.root) | tidy.includes_of_generated(generated)
        sources, _ = tidy.affected_sources({"pkg/pkg/b.x.hpp"}, specs)
        self.assertEqual(sources, {"pkg/pkg/main.cpp"})

    def test_every_file_is_what_the_build_analyzes(self):
        Path("CMakeLists.txt").write_text(
            "cmake_minimum_required(VERSION 3.28...4.4)\n"
            "project(workspace LANGUAGES CXX)\n"
            "add_library(own STATIC a.cpp \"b c.cpp\" generated.cpp)\n"
            "set_source_files_properties(generated.cpp PROPERTIES SKIP_LINTING ON)\n"
            "add_library(foreign STATIC foreign.cpp)\n"
            "set_target_properties(foreign PROPERTIES CXX_CLANG_TIDY \"\")\n")
        for name in ("a.cpp", "b c.cpp", "generated.cpp", "foreign.cpp"):
            Path(name).write_text("")
        build = (self.root / "build").resolve()
        for options, expected in (([], set()),
                                  (["-DCMAKE_CXX_CLANG_TIDY=clang-tidy;--quiet"],
                                   {"a.cpp", "b c.cpp"})):
            with self.subTest(options):
                subprocess.run(["cmake", "-S", ".", "-B", str(build), "-G", "Ninja",
                                *options], check=True, capture_output=True)
                self.assertEqual(tidy.analyzed_by_build(build),
                                 {(self.root / name).resolve() for name in expected})

    def test_shards_cover_every_file_once(self):
        for length in (0, 1, 3, 4, 10):
            selected = [Path(f"{i:02}.cpp") for i in range(length)]
            for count in (1, 2, 4):
                with self.subTest(length=length, count=count):
                    parts = [tidy.part_of(selected, (number, count))
                             for number in range(1, count + 1)]
                    self.assertEqual(sorted(sum(parts, [])), selected)
                    sizes = [len(part) for part in parts]
                    self.assertLessEqual(max(sizes) - min(sizes), 1)

    def test_shard_is_read_strictly(self):
        self.assertEqual(tidy.shard_of("2/4"), (2, 4))
        for text in ("0/4", "5/4", "1/0", "1", "a/b", "-1/4", "1/4/2"):
            with self.subTest(text), self.assertRaises(tidy.argparse.ArgumentTypeError):
                tidy.shard_of(text)


if __name__ == "__main__":
    unittest.main()
