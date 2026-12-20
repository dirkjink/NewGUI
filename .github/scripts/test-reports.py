#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Regression tests for the scripts that report on the repository: the
test-evidence check (generate-test-catalog.py), the SBOM
(vcpkg-sbom.py) and the dependency scan (osv-scan.py). Standard library
only, no network: the OSV API is replaced by a stub."""

import importlib.util
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))


def load(name: str, file: str):
    """The script \\a file as a module, without running its main()."""
    argv = sys.argv
    sys.argv = [file]
    try:
        spec = importlib.util.spec_from_file_location(name, HERE / file)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
    finally:
        sys.argv = argv
    return module


catalog = load("generate_test_catalog", "generate-test-catalog.py")
sbom = load("vcpkg_sbom", "vcpkg-sbom.py")
osv = load("osv_scan", "osv-scan.py")
sizes = load("check_file_sizes", "check-file-sizes.py")


class CatalogTests(unittest.TestCase):
    def test_paths_with_space_and_non_ascii_are_listed(self):
        with tempfile.TemporaryDirectory() as temp:
            previous = Path.cwd()
            self.addCleanup(os.chdir, previous)
            os.chdir(temp)
            subprocess.run(["git", "init", "-q"], check=True)
            names = ["plain.test.cpp", "no rationale.test.cpp", "größe.test.cpp"]
            for name in names:
                Path(name).write_text("int main() { return 0; }\n")
            listed = {path.as_posix() for path in catalog.tracked_files("*.test.cpp")}
            self.assertEqual(listed, set(names))

    BLOCK = ("  // What is tested: x.\n  // Success criteria: y.\n"
             "  // Why it matters: z.\n")

    def in_repo(self, files: dict[str, str]):
        """A temporary git work tree holding \\a files, as the current
        directory until the test ends."""
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        previous = Path.cwd()
        self.addCleanup(os.chdir, previous)
        os.chdir(temp.name)
        subprocess.run(["git", "init", "-q"], check=True)
        for name, text in files.items():
            Path(name).parent.mkdir(parents=True, exist_ok=True)
            Path(name).write_text(text)

    def test_a_test_name_on_the_next_line_is_found(self):
        self.in_repo({"a.test.cpp": "TEST(Suite,\n     AVeryLongName) {\n" + self.BLOCK + "}\n"})
        by_name, _ = catalog.extract_rationales()
        self.assertIn("Suite.AVeryLongName", by_name)

    def test_a_test_name_on_the_next_line_needs_a_block(self):
        self.in_repo({"a.test.cpp": "TEST(Suite,\n     AVeryLongName) {\n}\n"})
        with self.assertRaises(SystemExit) as raised:
            catalog.extract_rationales()
        self.assertIn("Suite.AVeryLongName has no rationale block", str(raised.exception))

    def test_a_packages_fuzz_macro_is_a_fuzz_target(self):
        self.in_repo({"lib/x.fuzz.cpp": "LIBX_FUZZ_TARGET(Parse) {\n" + self.BLOCK + "}\n"})
        _, by_source = catalog.extract_rationales()
        self.assertIn(Path("lib/x.fuzz.cpp"), by_source)

    def test_a_packages_fuzz_macro_needs_a_block(self):
        self.in_repo({"lib/x.fuzz.cpp": "LIBX_FUZZ_TARGET(Parse) {\n  return;\n}\n"})
        with self.assertRaises(SystemExit) as raised:
            catalog.extract_rationales()
        self.assertIn("LIBX_FUZZ_TARGET() has no rationale block", str(raised.exception))

    def test_the_input_of_a_test_needs_no_block(self):
        self.in_repo({"lib/tests/probe/probe.cpp":
                      "// Not a test: the input of libx-tests.probe, which builds it.\n"
                      "int main() { return 0; }\n"})
        self.assertEqual(catalog.extract_rationales(), ({}, {}))

    def test_a_program_below_tests_needs_a_block(self):
        self.in_repo({"lib/tests/probe/probe.cpp": "int main() { return 0; }\n"})
        with self.assertRaises(SystemExit) as raised:
            catalog.extract_rationales()
        self.assertIn("probe.cpp:1: main() has no rationale block", str(raised.exception))


class SbomTests(unittest.TestCase):
    def test_spdx_id_holds_only_allowed_characters(self):
        self.assertEqual(sbom.spdx_id("libmy_tool"), "SPDXRef-package-libmy-tool")
        self.assertEqual(sbom.spdx_id("libhello"), "SPDXRef-package-libhello")

    MANIFEST = {
        "name": "app",
        "dependencies": ["fmt", {"name": "winreg", "platform": "windows"}],
        "default-features": ["text"],
        "features": {
            "text": {"dependencies": ["harfbuzz"]},
            "gui": {"dependencies": [{"name": "sdl3"}, {"name": "app", "features": ["svg"]}]},
            "svg": {"dependencies": ["lunasvg"]},
            "tests": {"dependencies": ["gtest"]},
        },
    }

    def test_dependencies_and_default_features_are_requested(self):
        # The platform-bound winreg may be left out; tests is not installed.
        self.assertEqual(sbom.requested_ports(self.MANIFEST, []), {"fmt", "harfbuzz"})

    def test_a_named_feature_brings_the_features_it_requests(self):
        self.assertEqual(sbom.requested_ports(self.MANIFEST, ["gui"]),
                         {"fmt", "harfbuzz", "sdl3", "lunasvg"})

    def test_a_manifest_built_on_features_is_checked(self):
        # Without top-level dependencies, as a library with optional parts.
        manifest = {"name": "lib", "features": {"skia": {"dependencies": ["skia"]}}}
        self.assertEqual(sbom.requested_ports(manifest, []), set())
        self.assertEqual(sbom.requested_ports(manifest, ["skia"]), {"skia"})

    def test_an_unknown_feature_fails(self):
        with self.assertRaises(SystemExit) as raised:
            sbom.requested_ports(self.MANIFEST, ["gpu"])
        self.assertIn("no feature gpu", str(raised.exception))


class OsvTests(unittest.TestCase):
    def test_every_page_is_read(self):
        calls = []

        def stub(queries):
            calls.append([dict(query) for query in queries])
            results = []
            for query in queries:
                if query.get("commit") == "a" and "page_token" not in query:
                    results.append({"vulns": [{"id": "X-1"}], "next_page_token": "t1"})
                elif query.get("commit") == "a":
                    results.append({"vulns": [{"id": "X-2"}]})
                else:
                    results.append({})
            return results

        original = osv.query_batch
        osv.query_batch = stub
        self.addCleanup(setattr, osv, "query_batch", original)
        found = osv.advisories([{"commit": "a"}, {"commit": "b"}])
        self.assertEqual(found, [{"X-1", "X-2"}, set()])
        self.assertEqual(calls[1], [{"commit": "a", "page_token": "t1"}])


class FileSizeTests(unittest.TestCase):
    REPORT = {
        "C++": {"reports": [
            {"name": "./a/big.cpp", "stats": {"code": 1001}},
            {"name": "./a/edge.cpp", "stats": {"code": 1000}},
        ]},
        "C++ Header": {"reports": [{"name": ".\\b\\long.hpp", "stats": {"code": 2000}}]},
        "Python": {"reports": [{"name": "./c/huge.py", "stats": {"code": 5000}}]},
        "Total": {"reports": []},
    }

    def test_only_the_counted_languages_with_relative_paths(self):
        self.assertEqual(sizes.code_lines(self.REPORT),
                         {"a/big.cpp": 1001, "a/edge.cpp": 1000, "b/long.hpp": 2000})

    def test_a_file_above_the_limit_must_be_listed(self):
        counts = sizes.code_lines(self.REPORT)
        errors = sizes.check(counts, {"b/long.hpp": 3})
        self.assertEqual([(path, line) for path, line, _ in errors], [("a/big.cpp", None)])

    def test_a_listed_file_at_the_limit_or_gone_must_leave_the_list(self):
        counts = sizes.code_lines(self.REPORT)
        listed = {"a/big.cpp": 1, "b/long.hpp": 2, "a/edge.cpp": 3, "a/gone.cpp": 4}
        errors = sizes.check(counts, listed)
        self.assertEqual([(path, line) for path, line, _ in errors],
                         [("a/edge.cpp", 3), ("a/gone.cpp", 4)])

    def test_the_list_takes_comments_and_refuses_duplicates(self):
        listed, errors = sizes.read_allowlist(
            "# heading\n\na/big.cpp   # 1,001\nb/long.hpp\na/big.cpp\n")
        self.assertEqual(listed, {"a/big.cpp": 3, "b/long.hpp": 4})
        self.assertEqual([line for line, _ in errors], [5])


if __name__ == "__main__":
    unittest.main()
