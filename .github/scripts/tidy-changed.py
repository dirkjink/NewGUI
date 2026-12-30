#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 The NewGUI Authors
#
# SPDX-License-Identifier: MIT

"""Run clang-tidy on what a pull request changes, not on the whole build.

The preset "tidy" runs clang-tidy on every compiled file, which takes long.
In a pull request this script analyzes only the translation units that the
change can affect:

- every changed source file that compile_commands.json compiles, except
  foreign code in third_party/ and external/, which the build compiles
  without clang-tidy (CMAKE_C_CLANG_TIDY and CMAKE_CXX_CLANG_TIDY "" in
  its block(), rule 7 of the CMake structure guide);
- every source file that includes a changed header, directly or through
  other headers (the project's own #include lines, matched by path suffix,
  so a few more files than needed may be analyzed, never fewer);
- every source file that includes, in the same way, a header the build
  generates (below generated/, rule CMK-19) from a changed file: a schema,
  or a source of the generator. Ninja's build graph says which, for the
  files a command names in DEPENDS and those it reports in a DEPFILE.

A changed file in .github/layout-fixtures/ is ignored: the layout checker's
fixtures are trees no build compiles, and their CMakePresets.json,
vcpkg.json and build files change neither the flags nor the dependencies
of the real build.

A change to the build or to clang-tidy's configuration can change the
findings of every file; then the script analyzes every file on which a
build of the preset runs clang-tidy. Ninja's build graph names them if
CMAKE_C_CLANG_TIDY and CMAKE_CXX_CLANG_TIDY are set at configure time; the
rest of the build is left to other jobs. These are .clang-tidy, the
version of clang-tidy (.github/tidy-requirements.txt),
CMakePresets.json, the vcpkg manifest and configuration, overlay ports,
this script and the layout discovery it uses (layout.py), and the build
files of the root or of a library package (below).

A build file is a CMakeLists.txt, a *.cmake, or a file CMake configures
(two suffixes, the last .in: version.hpp.in, libfoo-config.cmake.in; a
requirements.in of pip-compile is none). A change to one counts by where
it is, with workspaces and packages taken from the layout discovery
(layout.py, which runs discover-layout.cmake):

- directly in a workspace (the root or workspaces/<name>/), in a library
  package (its name starts with "lib", as the canonical layout names them)
  outside its tests/ directory, or outside every package: every file,
  because a workspace's settings and a library's usage requirements reach
  every consumer, in a nested workspace and in the root alike;
- in a package's tests/ tree: every compiled file of that tests/ tree;
- elsewhere in a program package (its CMakeLists.txt, a module of its
  cmake/ directory): every compiled file of the package, which is all it
  can change.

A change to a CMakeLists.txt or a *.cmake that only touches comments and
whitespace changes nothing that is compiled and is ignored. Both versions
of the file are split into CMake's tokens (cmake_tokens()) and compared:
a "#" inside a quoted or bracket argument, such as an #include in the code
of check_cxx_source_compiles(), is text, not a comment, and a change to
the delimiters of a bracket comment changes which lines are comments.

A push to main and the scheduled runs analyze every file (--all), so a finding
that only a full run sees (a header change that alters the findings in a
file that does not include it) surfaces there.

clang-tidy runs from the build directory, as CMAKE_CXX_CLANG_TIDY runs it:
HeaderFilterRegex in .clang-tidy matches the absolute paths there. Headers
generated at configure time exist after configuring. The files generated
during the build are built first, with their generators, because the
translation units analyzed here include them; nothing else is built.

With --shard K/N the script analyzes only every N-th file, from the K-th on:
N jobs with K from 1 to N analyze each file once. All of them select the same
files, sort them and take their part, so none has to know of the others.

Usage: python3 .github/scripts/tidy-changed.py --build-dir build/tidy
           (--base <base sha> --head <head sha> | --all) [--shard K/N]
           [--clang-tidy clang-tidy] [--jobs N]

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
import shlex
import subprocess
import sys
from pathlib import Path, PurePosixPath

from layout import discover, package_of, workspace_paths

HEADER_SUFFIXES = {".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp"}
SOURCE_SUFFIXES = {".c", ".cc", ".cpp", ".cxx"}
# Foreign code keeps its upstream style; the build does not analyze it.
SKIPPED_DIRECTORIES = ("third_party/", "external/")
# The layout checker's fixtures: trees that no build compiles, ignored
# entirely (ADR-144).
FIXTURES = ".github/layout-fixtures/"
# Below a package's build directory: what the build generates from an input,
# at the path of that input in the package (rule CMK-19).
GENERATED = "generated"

# Changes after which every file is analyzed: they change the flags, the
# dependencies' headers or clang-tidy's checks. Build files are scoped by
# build_file_scope().
GLOBAL_PATTERNS = [
    ".clang-tidy",
    "*/.clang-tidy",
    # The version of clang-tidy.
    ".github/tidy-requirements.txt",
    "CMakePresets.json",
    "CMakePresets.policy.json",
    "CMakeUserPresets.json",
    "vcpkg.json",
    "vcpkg-configuration.json",
    "vcpkg-ports/*",
    ".github/scripts/tidy-changed.py",
    # The layout discovery decides which package and workspace a file
    # belongs to, and so the selection itself.
    ".github/scripts/layout.py",
]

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


def git_paths(*args: str) -> list[str]:
    """The paths git lists with \\a args and -z: NUL-separated, so a path
    with a non-ASCII character, which git otherwise quotes, stays as it is."""
    return [path for path in git(*args, "-z").split("\0") if path]


def changed_files(base: str, head: str) -> list[str]:
    """Every changed path, including deleted paths and both sides of renames.

    Deleting a configuration or an optional header affects surviving sources.
    compiled_files() later excludes sources that no longer exist.
    """
    return git_paths("diff", "--name-only", "--no-renames", f"{base}...{head}")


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


BRACKET_OPEN = re.compile(r"\[(=*)\[")


def cmake_tokens(text: str) -> list[str] | None:
    """The tokens of the CMake code \\a text, without comments and
    whitespace, or None if \\a text cannot be split (an unterminated
    quoted argument, bracket argument or bracket comment).

    Follows CMake's lexer: "#" starts a comment anywhere outside a quoted or
    bracket argument, "#[[" or "#[=[" a bracket comment up to the matching
    "]]" or "]=]"; a quoted argument runs to the next unescaped '"', a
    bracket argument "[[" or "[=[" to its matching close. Both arguments are
    kept verbatim, "#" included.
    """
    tokens: list[str] = []
    word = ""
    i = 0
    length = len(text)

    def bracket_end(start: int, equals: str) -> int | None:
        end = text.find("]" + equals + "]", start)
        return None if end < 0 else end + len(equals) + 2

    while i < length:
        char = text[i]
        if char == "#":
            if word:
                tokens.append(word)
                word = ""
            opening = BRACKET_OPEN.match(text, i + 1)
            if opening:
                end = bracket_end(opening.end(), opening.group(1))
                if end is None:
                    return None
                i = end
            else:
                newline = text.find("\n", i)
                i = length if newline < 0 else newline
            continue
        if char == '"':
            if word:
                tokens.append(word)
                word = ""
            j = i + 1
            while j < length and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            if j >= length:
                return None
            tokens.append(text[i : j + 1])
            i = j + 1
            continue
        if char == "[" and not word:
            opening = BRACKET_OPEN.match(text, i)
            if opening:
                end = bracket_end(opening.end(), opening.group(1))
                if end is None:
                    return None
                tokens.append(text[i:end])
                i = end
                continue
        if char.isspace() or char in "()":
            if word:
                tokens.append(word)
                word = ""
            if char in "()":
                tokens.append(char)
            i += 1
            continue
        if char == "\\" and i + 1 < length:
            word += text[i : i + 2]
            i += 2
            continue
        word += char
        i += 1
    if word:
        tokens.append(word)
    return tokens


def file_at(commit: str, file: str) -> str | None:
    """The content of \\a file at \\a commit, or None if it has none there."""
    result = subprocess.run(
        ["git", "show", f"{commit}:{file}"],
        capture_output=True, text=True, check=False,
    )
    return result.stdout if result.returncode == 0 else None


def only_comments_changed(base: str, head: str, file: str) -> bool:
    """Whether the change to the CMake file \\a file touches only comments
    and whitespace: the same tokens before and after, compared from the
    merge base, as the diff of the pull request is. A file added or deleted
    counts as code."""
    merge_base = git("merge-base", base, head).strip()
    before = file_at(merge_base, file)
    after = file_at(head, file)
    if before is None or after is None:
        return False
    old_tokens = cmake_tokens(before)
    new_tokens = cmake_tokens(after)
    return old_tokens is not None and old_tokens == new_tokens


def build_file_scope(file: str, layout: dict) -> str | None:
    """The directory whose files the build file \\a file can affect, with a
    trailing slash, or None when it can affect every file."""
    parent = PurePosixPath(file).parent.as_posix()
    if parent in workspace_paths(layout):
        return None
    package = package_of(layout, file)
    if package is None:
        # Outside every package, such as a cmake/ directory of a workspace:
        # it may be included anywhere.
        return None
    inside = PurePosixPath(file).relative_to(package["path"]).parts[:-1]
    if inside and inside[0] == "tests":
        # The package's tests/ tree, with every subdirectory and cmake/
        # module of it: a project of its own that builds only these files.
        return f"{package['path']}/tests/"
    if package["kind"] == "library":
        return None
    # A program package: its CMakeLists.txt, or a module of its cmake/
    # directory that the CMakeLists.txt includes, builds the whole package.
    return f"{package['path']}/"


def includes_by_file(root: Path) -> dict[str, list[str]]:
    """The #include specs of every tracked C or C++ file, by its path."""
    specs: dict[str, list[str]] = {}
    for file in git_paths("ls-files"):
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


def ninja(build_dir: Path, *args: str) -> list[str]:
    """The lines a tool of ninja prints about the build tree \\a build_dir."""
    cache = (build_dir / "CMakeCache.txt").read_text(encoding="utf-8")
    program = re.search(r"^CMAKE_MAKE_PROGRAM:\w+=(.+)$", cache, re.MULTILINE)
    if program is None:
        raise RuntimeError(f"no CMAKE_MAKE_PROGRAM in {build_dir}/CMakeCache.txt")
    return subprocess.run(
        [program.group(1), "-t", *args],
        cwd=build_dir, check=True, capture_output=True, text=True,
    ).stdout.splitlines()


def generated_files(build_dir: Path, layout: dict) -> dict[Path, str]:
    """The files a command of the build writes below generated/ of a package's
    build directory, each with its path in the source tree if it were checked
    in: beside its input, where an #include's path suffix finds it."""
    generated: dict[Path, str] = {}
    for output in ninja(build_dir, "targets", "rule", "CUSTOM_COMMAND"):
        path = build_dir / output
        for package in layout["packages"]:
            base = build_dir / package["path"] / GENERATED
            if path.is_relative_to(base):
                inside = path.relative_to(base).as_posix()
                generated[path] = f"{package['path']}/{inside}"
    return generated


def inputs_of(build_dir: Path, output: Path) -> set[Path]:
    """The files \\a output is generated from, directly or through other
    files of the build: the sources of its generator included, and what the
    generator reported in a DEPFILE when it last ran."""
    name = output.relative_to(build_dir).as_posix()
    inputs = ninja(build_dir, "inputs", name)
    inputs += [
        line.strip()
        for line in ninja(build_dir, "deps", name)
        if line.startswith("    ")
    ]
    return {(build_dir / file).resolve() for file in inputs}


def regenerated_headers(
    build_dir: Path, root: Path, generated: dict[Path, str], touched: set[str]
) -> set[str]:
    """The headers of \\a generated that depend on one of the files \\a touched
    (relative to \\a root), by their path in the source tree."""
    paths = {(root / file).resolve() for file in touched}
    return {
        place
        for path, place in generated.items()
        if path.suffix in HEADER_SUFFIXES
        and not paths.isdisjoint(inputs_of(build_dir, path))
    }


def includes_of_generated(generated: dict[Path, str]) -> dict[str, list[str]]:
    """The #include specs of every generated header, by its path in the
    source tree, as includes_by_file() gives those of the tracked files."""
    return {
        place: INCLUDE.findall(path.read_text(encoding="utf-8", errors="replace"))
        for path, place in generated.items()
        if path.suffix in HEADER_SUFFIXES
    }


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


def analyzed_by_build(build_dir: Path) -> set[Path]:
    """The files on which a build of \a build_dir runs clang-tidy, from the
    commands of Ninja's build graph. Foreign code (rule DEP-9) and generated
    sources (SKIP_LINTING, rule QA-12) have none there."""
    analyzed: set[Path] = set()
    for command in ninja(build_dir, "commands"):
        if "--tidy=" not in command:
            continue
        for argument in shlex.split(command):
            if argument.startswith("--source="):
                source = argument.removeprefix("--source=")
                analyzed.add((build_dir / source).resolve())
    return analyzed


def shard_of(text: str) -> tuple[int, int]:
    """K and N of \a text, "K/N" with 1 <= K <= N."""
    match = re.fullmatch(r"([0-9]+)/([0-9]+)", text)
    if match is None or not 1 <= int(match[1]) <= int(match[2]):
        raise argparse.ArgumentTypeError(f"'{text}' is not K/N with 1 <= K <= N")
    return int(match[1]), int(match[2])


def part_of(selected: list[Path], shard: tuple[int, int]) -> list[Path]:
    """Every N-th file of the sorted \a selected from the K-th on, for the
    \a shard (K, N): neighbors, often alike in length, go to different parts."""
    number, count = shard
    return selected[number - 1 :: count]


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


def affected_files(
    changed: list[str],
    scopes: list[str],
    compiled: set[Path],
    generated: dict[Path, str],
    build_dir: Path,
    root: Path,
) -> set[Path]:
    """The files of \a compiled that the files \a changed can affect, with every
    one in the directories \a scopes."""
    headers = {file for file in changed if Path(file).suffix in HEADER_SUFFIXES}
    sources = {file for file in changed if Path(file).suffix in SOURCE_SUFFIXES}
    specs = includes_by_file(root) | includes_of_generated(generated)
    # A changed header of a generator reaches the generated headers through
    # the generator's sources, so those that include it count as touched.
    touched = set(changed) | affected_sources(headers, specs)[0]
    regenerated = regenerated_headers(build_dir, root, generated, touched)
    if regenerated:
        print(f"{len(regenerated)} header(s) generated from a changed file")
        headers |= regenerated
    if headers:
        including, seen = affected_sources(headers, specs)
        sources |= including
        print(f"{len(headers)} changed header(s), included by "
              f"{len(seen) - len(headers)} more header(s) and "
              f"{files(len(including))}")

    for path in compiled:
        if path.is_relative_to(root):
            file = path.relative_to(root).as_posix()
            if file.startswith(tuple(scopes)):
                sources.add(file)
    return {
        path
        for path in (
            (root / file).resolve()
            for file in sources
            if not file.startswith(SKIPPED_DIRECTORIES)
        )
        if path in compiled
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--build-dir", required=True, type=Path)
    parser.add_argument("--base")
    parser.add_argument("--head")
    parser.add_argument("--all", action="store_true")
    parser.add_argument("--shard", type=shard_of, default=(1, 1), metavar="K/N")
    parser.add_argument("--clang-tidy", default="clang-tidy")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    args = parser.parse_args()
    if args.all == bool(args.base or args.head) or bool(args.base) != bool(args.head):
        parser.error("either --all or both --base and --head")

    root = Path(git("rev-parse", "--show-toplevel").strip())
    layout = discover(root)
    build_dir = args.build_dir.resolve()
    changed = [] if args.all else changed_files(args.base, args.head)
    if not args.all:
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
        scope = build_file_scope(file, layout)
        if scope is None:
            reason = file
        else:
            print(f"{file} changed: every compiled file in {scope}")
            scopes.append(scope)
    if reason is not None:
        print(f"{reason} changed: clang-tidy analyzes every file")
    whole = args.all or reason is not None

    generated = generated_files(build_dir, layout)
    if generated:
        print(f"building {files(len(generated))} that the build generates")
        sys.stdout.flush()
        names = [path.relative_to(build_dir).as_posix() for path in generated]
        code = subprocess.run(
            ["cmake", "--build", str(build_dir), "--target", *names], check=False
        ).returncode
        if code != 0:
            return code

    compiled = compiled_files(build_dir)
    selected = sorted(
        analyzed_by_build(build_dir)
        if whole
        else affected_files(changed, scopes, compiled, generated, build_dir, root)
    )
    if whole and not selected:
        print("the build runs clang-tidy on no file: configure it with "
              "CMAKE_CXX_CLANG_TIDY", file=sys.stderr)
        return 2
    if not selected:
        print("No compiled file is affected: nothing to analyze")
        return 0
    number, count = args.shard
    if count > 1:
        total = len(selected)
        selected = part_of(selected, args.shard)
        print(f"part {number} of {count}: {len(selected)} of {files(total)}")
        if not selected:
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
