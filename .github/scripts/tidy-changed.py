#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Run clang-tidy on what a pull request changes, not on the whole build.

The preset "tidy" runs clang-tidy on every compiled file, which takes long.
In a pull request this script analyzes only the translation units that the
change can affect:

- every changed source file that compile_commands.json compiles, except
  foreign code in third_party/ and external/, which the build compiles
  without clang-tidy (CMAKE_CXX_CLANG_TIDY "" in its block(), rule 7 of
  the CMake structure guide);
- every source file that includes a changed header, directly or through
  other headers (the project's own #include lines, matched by path suffix,
  so a few more files than needed may be analyzed, never fewer).

A change to the build or to clang-tidy's configuration can change the
findings of every file; then the script builds the whole preset as before
(cmake --build <build dir>, with CMAKE_CXX_CLANG_TIDY set at configure
time). These are .clang-tidy, CMakePresets.json, the vcpkg manifest and
configuration, overlay ports and this script, and the build files of the
root or of a library package (below).

A changed file in .github/layout-fixtures/ is ignored: the layout checker's
fixtures are trees no build compiles, and their CMakePresets.json,
vcpkg.json and build files change neither the flags nor the dependencies
of the real build.

A build file is a CMakeLists.txt, a *.cmake, or a file CMake configures
(two suffixes, the last .in: version.hpp.in, libfoo-config.cmake.in; a
requirements.in of pip-compile is none). A change to one counts by where
it is:

- at the root, or in a library package (its name starts with "lib", as
  the canonical layout names them) outside a tests/ directory: every file,
  because a library's usage requirements reach every consumer;
- anywhere else, so in a program package or in a library's tests: every
  compiled file below the build file's directory, which is all it can
  change.

A change to a CMakeLists.txt or a *.cmake that only touches comments and
blank lines changes nothing that is compiled and is ignored. A line that
opens a bracket comment (#[[) counts as code: changing it can turn the
lines below it into code.

A push to main and the scheduled runs build the whole preset, so a finding
that only a full run sees (a header change that alters the findings in a
file that does not include it) surfaces there.

clang-tidy runs from the build directory, as CMAKE_CXX_CLANG_TIDY runs it:
HeaderFilterRegex in .clang-tidy matches the absolute paths there. Headers
generated at configure time exist after configuring; the translation units
analyzed here are checked-in files and need no build.

Usage: python3 .github/scripts/tidy-changed.py --build-dir build/tidy
           --base <base sha> --head <head sha> [--clang-tidy clang-tidy-20]
           [--jobs N]

Exits 0 when every analyzed file is clean (or nothing needs analyzing), 1
when clang-tidy reports a finding or fails, 2 on a usage error.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import fnmatch
import json
import os
import re
import subprocess
import sys
from pathlib import Path

HEADER_SUFFIXES = {".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp"}
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx"}
# Foreign code keeps its upstream style; the build does not analyze it.
SKIPPED_DIRECTORIES = ("third_party/", "external/")

# Changes after which every file is analyzed: they change the flags, the
# dependencies' headers or clang-tidy's checks. Build files are scoped by
# build_file_scope().
GLOBAL_PATTERNS = [
    ".clang-tidy",
    "*/.clang-tidy",
    "CMakePresets.json",
    "CMakeUserPresets.json",
    "vcpkg.json",
    "vcpkg-configuration.json",
    "vcpkg-ports/*",
    ".github/scripts/tidy-changed.py",
]

# The layout checker's fixtures: trees that no build compiles, ignored
# entirely (ADR-144).
FIXTURES = ".github/layout-fixtures/"

SUPPRESSED = re.compile(r"^\d+ warnings? (and \d+ errors? )?generated\.$")
DOT_SEGMENTS = re.compile(r"^(\.\.?/)+")
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.MULTILINE)


def files(count: int) -> str:
    """\\a count with "file" or "files"."""
    return f"{count} file" if count == 1 else f"{count} files"


def git(*args: str) -> str:
    """The output of git with \\a args, run in the current directory."""
    return subprocess.run(
        ["git", *args], check=True, capture_output=True, text=True
    ).stdout


def changed_files(base: str, head: str) -> list[str]:
    """Every changed path, including deleted paths and both sides of renames.

    Deleting a configuration or an optional header affects surviving sources.
    compiled_files() later excludes sources that no longer exist.
    """
    output = git("diff", "--name-only", "--no-renames", f"{base}...{head}")
    return [line for line in output.splitlines() if line]


def global_change(files: list[str]) -> str | None:
    """The first file whose change affects every file, or None."""
    for file in files:
        for pattern in GLOBAL_PATTERNS:
            if fnmatch.fnmatch(file, pattern):
                return file
    return None


def is_build_file(file: str) -> bool:
    """Whether \\a file is a CMakeLists.txt, a *.cmake or a configured file."""
    path = Path(file)
    if path.name == "CMakeLists.txt" or path.suffix == ".cmake":
        return True
    return len(path.suffixes) >= 2 and path.suffix == ".in"


def in_cmake_syntax(file: str) -> bool:
    """Whether \\a file is written in CMake's language."""
    path = Path(file)
    return path.name == "CMakeLists.txt" or path.name.endswith(
        (".cmake", ".cmake.in")
    )


def only_comments_changed(base: str, head: str, file: str) -> bool:
    """Whether the change to the CMake file \\a file touches only comments
    and blank lines."""
    diff = git("diff", "-U0", "--no-color", f"{base}...{head}", "--", file)
    for line in diff.splitlines():
        if line.startswith(("+++", "---")) or not line.startswith(("+", "-")):
            continue
        text = line[1:].strip()
        if not text:
            continue
        # "#[[" or "#[=[" opens a bracket comment: what follows it changes
        if not text.startswith("#") or text.startswith("#["):
            return False
    return True


def build_file_scope(file: str) -> str | None:
    """The directory whose files the build file \\a file can affect, with a
    trailing slash, or None when it can affect every file."""
    parts = Path(file).parts
    if len(parts) == 1:
        return None
    if parts[0].startswith("lib") and "tests" not in parts[1:-1]:
        return None
    return Path(file).parent.as_posix() + "/"


def includes_by_file(root: Path) -> dict[str, list[str]]:
    """The #include specs of every tracked C or C++ file, by its path."""
    specs: dict[str, list[str]] = {}
    for file in git("ls-files").splitlines():
        suffix = Path(file).suffix
        if suffix not in HEADER_SUFFIXES and suffix not in SOURCE_SUFFIXES:
            continue
        try:
            text = (root / file).read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        specs[file] = INCLUDE.findall(text)
    return specs


def includers_by_name(
    specs: dict[str, list[str]],
) -> dict[str, list[tuple[str, str]]]:
    """(file, spec) of every #include, by the file name the spec names.

    Leading ./ and ../ are dropped from the spec: "../net/socket.hpp" then
    matches every net/socket.hpp, more files than needed but never fewer.
    """
    index: dict[str, list[tuple[str, str]]] = {}
    for file, file_specs in specs.items():
        for spec in file_specs:
            tail = DOT_SEGMENTS.sub("", spec)
            index.setdefault(Path(tail).name, []).append((file, tail))
    return index


def affected_sources(
    headers: set[str], specs: dict[str, list[str]]
) -> tuple[set[str], set[str]]:
    """The source files and headers that include \\a headers, transitively.

    An #include names a header when the header's path from the root ends
    with the spec: libfoo/libfoo/net/socket.hpp for <libfoo/net/socket.hpp>
    and for "net/socket.hpp" alike.
    """
    index = includers_by_name(specs)
    sources: set[str] = set()
    seen = set(headers)
    pending = list(headers)
    while pending:
        header = pending.pop()
        for file, spec in index.get(Path(header).name, []):
            if header != spec and not header.endswith("/" + spec):
                continue
            if Path(file).suffix in SOURCE_SUFFIXES:
                sources.add(file)
            elif file not in seen:
                seen.add(file)
                pending.append(file)
    return sources, seen


def compiled_files(build_dir: Path) -> set[Path]:
    """The files compile_commands.json in \\a build_dir compiles."""
    database = build_dir / "compile_commands.json"
    entries = json.loads(database.read_text(encoding="utf-8"))
    compiled: set[Path] = set()
    for entry in entries:
        file = Path(entry["file"])
        if not file.is_absolute():
            file = Path(entry["directory"]) / file
        compiled.add(file.resolve())
    return compiled


def run_clang_tidy(
    clang_tidy: str, build_dir: Path, file: Path
) -> tuple[Path, int, str]:
    """clang-tidy on \\a file from \\a build_dir: its exit code and output."""
    result = subprocess.run(
        [clang_tidy, "-p", str(build_dir), "--quiet", str(file)],
        cwd=build_dir,
        capture_output=True,
        text=True,
        check=False,
    )
    # clang-tidy counts the warnings it suppressed (third-party headers,
    # checks that are off) even with --quiet; only the findings matter.
    output = "\n".join(
        line
        for line in (result.stdout + result.stderr).splitlines()
        if not SUPPRESSED.match(line)
    )
    return file, result.returncode, output


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", required=True, type=Path)
    parser.add_argument("--base", required=True)
    parser.add_argument("--head", required=True)
    parser.add_argument("--clang-tidy", default="clang-tidy")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    args = parser.parse_args()

    root = Path(git("rev-parse", "--show-toplevel").strip())
    build_dir = args.build_dir.resolve()
    changed = changed_files(args.base, args.head)
    print(f"{files(len(changed))} changed")
    fixtures = [file for file in changed if file.startswith(FIXTURES)]
    if fixtures:
        print(f"{files(len(fixtures))} in {FIXTURES} ignored: layout fixtures, never compiled")
        changed = [file for file in changed if not file.startswith(FIXTURES)]

    reason = global_change(changed)
    scopes: list[str] = []
    for file in changed:
        if reason is not None:
            break
        if not is_build_file(file):
            continue
        if in_cmake_syntax(file) and only_comments_changed(
            args.base, args.head, file
        ):
            print(f"{file}: only comments changed, ignored")
            continue
        scope = build_file_scope(file)
        if scope is None:
            reason = file
        else:
            print(f"{file} changed: every compiled file in {scope}")
            scopes.append(scope)
    if reason is not None:
        print(f"{reason} changed: clang-tidy analyzes every file")
        sys.stdout.flush()
        return subprocess.run(
            ["cmake", "--build", str(build_dir)], check=False
        ).returncode

    headers = {file for file in changed if Path(file).suffix in HEADER_SUFFIXES}
    sources = {file for file in changed if Path(file).suffix in SOURCE_SUFFIXES}
    if headers:
        including, seen = affected_sources(headers, includes_by_file(root))
        sources |= including
        print(f"{len(headers)} changed header(s), included by "
              f"{len(seen) - len(headers)} more header(s) and "
              f"{files(len(including))}")

    compiled = compiled_files(build_dir)
    for path in compiled:
        if path.is_relative_to(root):
            file = path.relative_to(root).as_posix()
            if file.startswith(tuple(scopes)):
                sources.add(file)
    selected = sorted(
        path
        for path in (
            (root / file).resolve()
            for file in sources
            if not file.startswith(SKIPPED_DIRECTORIES)
        )
        if path in compiled
    )
    if not selected:
        print("No compiled file is affected: nothing to analyze")
        return 0
    print(f"clang-tidy analyzes {files(len(selected))}")
    sys.stdout.flush()

    failed = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = [
            pool.submit(run_clang_tidy, args.clang_tidy, build_dir, file)
            for file in selected
        ]
        for future in concurrent.futures.as_completed(futures):
            file, code, output = future.result()
            relative = file.relative_to(root)
            if code != 0:
                failed += 1
                print(f"::group::FAILED {relative}")
            else:
                print(f"::group::{relative}")
            if output.strip():
                print(output.strip())
            print("::endgroup::")
            sys.stdout.flush()

    if failed:
        print(f"clang-tidy failed on {failed} of {files(len(selected))}")
        return 1
    print(f"clang-tidy: {files(len(selected))} clean")
    return 0


if __name__ == "__main__":
    sys.exit(main())
