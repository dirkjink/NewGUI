#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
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


if __name__ == "__main__":
    unittest.main()
