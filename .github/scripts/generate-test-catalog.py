#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Generate the "Test evidence" docs page from the CTest results.

Reads the JUnit report of the test run (<build>/test-results.xml, written by
the test preset "docs") - the authoritative record of what actually ran -
and enriches each test with its rationale block: the "What is tested /
Success criteria / Why it matters" comment run that opens the test
(the template's rule TEST-7). Writes docs/tests/test-evidence.md, which the
Docs workflow feeds into the site.

Where a test's rationale block lives:

- a test executable (a *.test.cpp or *.test.c next to the code, a
  functional test driver): at the top of main() in its source. The source is found through
  the build: CTest names the executable a test runs, compile_commands.json
  the sources compiled into it.
- a fuzz target (a *.fuzz.cpp or *.fuzz.c next to the code): at the top of
  LLVMFuzzerTestOneInput(), or of the body of the package's macro
  <PKG>_FUZZ_TARGET(Name) that defines it, found the same way; its
  regression test replays the corpus.
- a GoogleTest test: at the top of the TEST(Suite, Name) body, matched by
  "Suite.Name"; a name that clang-format moved to the next line counts.
- a test that runs a program with arguments (add_test in CMake, no test
  source of its own): in the comment block directly above
  add_test(NAME <name> ...).

Every test needs a rationale block; the page generation fails on a test
without one, so the page never certifies a test nobody explained.

The page is GENERATED - it must never be checked in or edited by hand,
otherwise it becomes a drifting mirror of the suite. The site's --strict
build fails if this script did not run first, which is the intended guard.

Usage: python3 .github/scripts/generate-test-catalog.py [build_dir] [output_md]
       python3 .github/scripts/generate-test-catalog.py --check

--check reads the sources only - no build needed - and fails on a rationale
block that breaks the shape: a missing label, the labels out of order, a
label of its own, or no bare `//` line between the block and a following
Given/When/Then stage line. It also fails on a test source (*.test.cpp, *.test.c, a
main() below a package's tests/ directory, a TEST() body, a fuzz target's
entry point) without a block, and on an add_test() that runs no test source
of its own and has no block directly above it: a blank line or a command in
between separates the two, and the page would not find the block. A program below tests/ that a test only builds
or runs as its input says so with a comment line "// Not a test: <the test>"
and needs no block of its own (TEST-7).
The Build workflow runs it on every pull request; the page generation
applies the same checks.
"""

import html
import json
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from collections import defaultdict
from pathlib import Path, PurePosixPath

CHECK_ONLY = sys.argv[1:] == ["--check"]
ARGS = [] if CHECK_ONLY else sys.argv[1:]
BUILD_DIR = Path(ARGS[0] if len(ARGS) > 0 else "build/docs")
OUTPUT = Path(ARGS[1] if len(ARGS) > 1 else "docs/tests/test-evidence.md")
JUNIT = BUILD_DIR / "test-results.xml"
COMPILE_COMMANDS = BUILD_DIR / "compile_commands.json"
REPO_URL = "https://github.com/dirkjink/NewGUI"
SITE_URL = "https://dirkjink.github.io/NewGUI"
# Code that is not ours: its tests, if any, are not part of the evidence.
EXCLUDED_DIRS = ("third_party/",)
# The layout checker's fixtures: trees no build compiles, whose sources
# are no tests (ADR-144).
FIXTURES = ".github/layout-fixtures/"

# GoogleTest's test definitions; the body starts after the first "{".
TEST_RE = re.compile(r"^\s*(?:TEST|TEST_F|TEST_P|TYPED_TEST|TYPED_TEST_P)\(\s*(\w+)\s*,\s*(\w+)\s*\)")
TEST_HEAD_RE = re.compile(r"^\s*(?:TEST|TEST_F|TEST_P|TYPED_TEST|TYPED_TEST_P)\(\s*\w+\s*,\s*$")
MAIN_RE = re.compile(r"^\s*int\s+main\s*\(")
# libFuzzer's entry point, with extern "C" in C++, without it in C, or a
# package's macro that defines it, as LIBNGUI_FUZZ_TARGET(Name) { ... }
# through fuzz/libfuzzer_main.cpp (CONVENTION.md, section N6).
FUZZ_RE = re.compile(r'^\s*(?:(?:extern\s+"C"\s+)?int\s+(LLVMFuzzerTestOneInput)|([A-Z][A-Z0-9_]*_FUZZ_TARGET))\s*\(')
# A program below tests/ whose main() is no test but the input of one, which
# the comment names (TEST-7).
NOT_A_TEST_RE = re.compile(r"^\s*//\s*Not a test:\s*\S")
ADD_TEST_RE = re.compile(r"^[ \t]*add_test\((?=\s*NAME\s)", re.M)
ADD_EXECUTABLE_RE = re.compile(r"^[ \t]*add_executable\(", re.M)
CMAKE_TOKEN_RE = re.compile(r'"((?:\\.|[^"\\])*)"|#[^\n]*|([()])|([^\s()"#]+)')
# CTest names a GoogleTest test like GoogleTest does: "Suite.Name", with an
# instance prefix and a parameter suffix for parameterized and typed tests
# ("Prefix/Suite.Name/0", "Suite/0.Name").
GTEST_NAME_RE = re.compile(r"^(?:\w+/)?(\w+)(?:/\w+)?\.(\w+)(?:/\w+)?$")
QUESTIONS = [
    ("What is tested?", re.compile(r"What is tested:")),
    ("How is success measured?", re.compile(r"Success criteria:")),
    ("Why does it matter?", re.compile(r"Why it matters:")),
]
# The rationale run may be followed by Given/When/Then comments; everything
# from the first stage line on is test structure, not rationale. Matched per
# comment line, so a rationale sentence that starts with "When ..." is never
# mistaken for a stage label (it carries more words before any colon).
STAGE_LABEL = r"(?:Given|When|Then|And)"
STAGE_LINE_RE = re.compile(rf"^{STAGE_LABEL}(?:\s*/\s*{STAGE_LABEL})*\s*(?:\([^)]*\))?\s*(?::.*)?$")
# A line that opens like a label of its own ("Why the second shape:") - the
# three labels are the whole contract, a fourth one would vanish from the page.
LABEL_LINE_RE = re.compile(r"^[A-Z][A-Za-z' ]{2,40}:(\s|$)")


def tracked_files(*patterns: str) -> list[Path]:
    """The repository's files as they are on disk: new ones not yet committed
    included, deleted or renamed ones (still in the index) left out.
    NUL-separated: a path with a space or a non-ASCII character (which git
    otherwise quotes) is one path, not skipped."""
    out = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard",
                          "--", *patterns], check=True, capture_output=True, text=True).stdout
    return sorted({Path(p) for p in out.split("\0")
                   if p and not p.startswith((*EXCLUDED_DIRS, FIXTURES)) and Path(p).is_file()})


def parse_block(comment: list[str], raw: list[str], reached_stage: bool,
                where: str, problems: list[str]) -> dict:
    """The labeled answers of one comment run; shape problems are collected."""
    text = " ".join(comment)
    spans = [(q.search(text), label) for label, q in QUESTIONS]
    spans = sorted((m.start(), m.end(), label) for m, label in spans if m)
    parsed = {}
    for idx, (_, end, label) in enumerate(spans):
        stop = spans[idx + 1][0] if idx + 1 < len(spans) else len(text)
        answer = text[end:stop].strip()
        if answer:
            parsed[label] = answer
    if not parsed:
        return {}
    if len(parsed) < len(QUESTIONS):
        missing = [q.pattern for label, q in QUESTIONS if label not in parsed]
        problems.append(f"{where} lacks {', '.join(missing)}")
    elif [label for _, _, label in spans] != [label for label, _ in QUESTIONS]:
        problems.append(f"{where} has its labels out of order")
    extra = [
        part.strip()
        for part in raw
        if not part.startswith("   ")
        and LABEL_LINE_RE.match(part.strip())
        and not any(q.match(part.strip()) for _, q in QUESTIONS)
    ]
    if extra:
        problems.append(f"{where} has a label of its own: {extra[0]!r}")
    if reached_stage and comment and comment[-1] != "":
        problems.append(f"{where} lacks the bare `//` line before its first stage line")
    return parsed


def body_comment(lines: list[str], start: int) -> tuple[list[str], list[str], bool]:
    """The `//` run that opens the body beginning at or after line `start`."""
    while "{" not in lines[start] and start + 1 < len(lines):
        start += 1
    comment, raw, reached_stage = [], [], False
    for follow in lines[start + 1:]:
        stripped = follow.strip()
        if stripped.startswith("//"):
            body = stripped[2:].strip()
            if STAGE_LINE_RE.match(body):
                reached_stage = True
                break
            comment.append(body)
            raw.append(stripped[2:])
        elif stripped == "" and not comment:
            continue
        else:
            break
    return comment, raw, reached_stage


def is_test_source(source: Path, lines: list[str]) -> bool:
    """A source whose main() is a test: *.test.cpp or below a tests/ dir,
    unless it says it is the input of another test ("// Not a test: ...")."""
    if any(NOT_A_TEST_RE.match(line) for line in lines):
        return False
    return source.name.endswith((".test.cpp", ".test.c")) or "tests" in source.parts[:-1]


def is_fuzz_target(source: Path) -> bool:
    """A fuzz target: *.fuzz.cpp or *.fuzz.c next to the code."""
    return source.name.endswith((".fuzz.cpp", ".fuzz.c"))


def is_declaration(lines: list[str], start: int) -> bool:
    """Whether the function head at line `start` ends with ";" before any
    "{": C code declares libFuzzer's entry point before it defines it."""
    for line in lines[start:]:
        end = re.search(r"[;{]", line)
        if end:
            return end.group() == ";"
    return False


def cmake_arguments(text: str, start: int) -> list[str]:
    """The arguments of the CMake call whose "(" ends right before `start`,
    unquoted, without comments; variables stay as they are written."""
    arguments, depth = [], 1
    for token in CMAKE_TOKEN_RE.finditer(text, start):
        quoted, paren, plain = token.groups()
        if paren:
            depth += 1 if paren == "(" else -1
            if depth == 0:
                break
        elif quoted is not None or plain is not None:
            arguments.append(plain if quoted is None else quoted)
    return arguments


def runs_test_source(command: str, executables: dict[str, list[tuple[Path, str]]],
                     test_sources: set[Path]) -> bool:
    """Whether an add_test() command is an executable built from a test
    source, whose main() then holds the block. A source named through a
    variable, as in a package's helper function, counts as one: only the
    build knows it, and the page generation checks it there."""
    target = re.sub(r"^\$<TARGET_FILE:(.+)>$", r"\1", command)
    return any("$" in source or any(directory / source in test_sources for directory in cmake.parents)
               for cmake, source in executables.get(target, []))


def extract_rationales():
    """Collect every rationale block.

    Returns (by_name, by_source, gtest_files): rationales keyed by test name
    (GoogleTest "Suite.Name", CMake add_test NAME) with their file, and the
    main() rationales keyed by source file. A malformed block, or a test
    source without one, fails the run with the exact place, so incomplete
    evidence can never be published as documented.
    """
    by_name, by_source, problems = {}, {}, []
    test_sources = set()  # with a main() or fuzz entry point, block or not
    for source in tracked_files("*.cpp", "*.cc", "*.cxx", "*.mm", "*.c"):
        lines = source.read_text(encoding="utf-8").splitlines()
        test_source = is_test_source(source, lines)
        for i, line in enumerate(lines):
            # clang-format puts a long test name on the next line.
            if TEST_HEAD_RE.match(line) and i + 1 < len(lines):
                line = f"{line} {lines[i + 1].strip()}"
            test = TEST_RE.match(line)
            fuzz = FUZZ_RE.match(line) if is_fuzz_target(source) else None
            if not test and not fuzz and not (MAIN_RE.match(line) and test_source):
                continue
            if not test and is_declaration(lines, i):
                continue
            if test:
                name = f"{test.group(1)}.{test.group(2)}"
            elif fuzz:
                name = f"{fuzz.group(1) or fuzz.group(2)}()"
            else:
                name = "main()"
            if not test:
                test_sources.add(source)
            where = f"{source}:{i + 1}: {name}"
            parsed = parse_block(*body_comment(lines, i), where, problems)
            if not parsed:
                problems.append(f"{where} has no rationale block")
            elif test:
                by_name[name] = (parsed, source)
            else:
                by_source[source] = parsed
    # A pathspec "*" matches across "/", a bare "CMakeLists.txt" only the top.
    cmake_files = [f for f in tracked_files("*CMakeLists.txt", "*.cmake")
                   if f.name == "CMakeLists.txt" or f.suffix == ".cmake"]
    texts = {cmake: cmake.read_text(encoding="utf-8") for cmake in cmake_files}
    executables = defaultdict(list)  # target as written -> (CMake file, source)
    for cmake, text in texts.items():
        for m in ADD_EXECUTABLE_RE.finditer(text):
            target, *sources = cmake_arguments(text, m.end()) or [""]
            executables[target] += [(cmake, source) for source in sources]
    for cmake, text in texts.items():
        lines = text.splitlines()
        for m in ADD_TEST_RE.finditer(text):
            i = text.count("\n", 0, m.start())
            arguments = cmake_arguments(text, m.end())
            name = arguments[1] if len(arguments) > 1 else ""
            command = "COMMAND" in arguments[:-1] and arguments[arguments.index("COMMAND") + 1]
            comment, raw = [], []
            j = i - 1
            while j >= 0 and lines[j].lstrip().startswith("#"):
                part = lines[j].lstrip()[1:]
                comment.insert(0, part.strip())
                raw.insert(0, part)
                j -= 1
            where = f"{cmake}:{i + 1}: add_test {name}"
            parsed = parse_block(comment, raw, False, where, problems)
            if parsed:
                by_name[name] = (parsed, cmake)
            if runs_test_source(command or "", executables, test_sources):
                continue
            if not parsed:
                problems.append(f"{where} has no rationale block directly above it")
            elif "$" in name:
                problems.append(f"{where} has a variable in its name, so the page cannot"
                                " match its block to the test")
    if problems:
        sys.exit(
            "error: tests whose rationale block is missing or breaks the shape of"
            " the template's rule TEST-7 (the three labels, in order, then a bare `//`"
            " line before any stage line):\n  " + "\n  ".join(problems)
        )
    return by_name, by_source


def executable_sources() -> dict[str, list[Path]]:
    """Target name -> the sources compiled into it, from compile_commands.json."""
    repo = Path.cwd().resolve()
    targets = defaultdict(list)
    for entry in json.loads(COMPILE_COMMANDS.read_text(encoding="utf-8")):
        output = entry.get("output", "")
        m = re.search(r"CMakeFiles/([^/]+)\.dir/", output.replace("\\", "/"))
        if not m:
            continue
        source = Path(entry["directory"], entry["file"]).resolve()
        if source.is_relative_to(repo):
            targets[m.group(1)].append(source.relative_to(repo))
    return targets


def test_commands() -> dict[str, str]:
    """Test name -> the name of the executable it runs, from CTest."""
    out = subprocess.run(["ctest", "--test-dir", str(BUILD_DIR), "--show-only=json-v1"],
                         check=True, capture_output=True, text=True).stdout
    commands = {}
    for test in json.loads(out)["tests"]:
        command = test.get("command") or [""]
        commands[test["name"]] = PurePosixPath(command[0].replace("\\", "/")).name.removesuffix(".exe")
    return commands


def load_results(junit: Path):
    """The test cases in run order: [(name, status, seconds)], and the totals."""
    root = ET.parse(junit).getroot()
    cases = []
    totals = {"tests": 0, "failures": 0, "skipped": 0, "time": 0.0}
    for case in root.iter("testcase"):
        if case.find("failure") is not None or case.find("error") is not None:
            status = "failed"
            totals["failures"] += 1
        elif case.find("skipped") is not None or case.get("status") in ("notrun", "disabled"):
            status = "skipped"
            totals["skipped"] += 1
        else:
            status = ""
        seconds = float(case.get("time", 0.0))
        totals["tests"] += 1
        totals["time"] += seconds
        cases.append((case.get("name", ""), status, seconds))
    return cases, totals


def md_escape(text: str) -> str:
    return html.escape(text, quote=False)


def main() -> None:
    by_name, by_source = extract_rationales()
    if CHECK_ONLY:
        print(f"test rationale blocks: ok ({len(by_name) + len(by_source)} tests)")
        return
    for needed in (JUNIT, COMPILE_COMMANDS):
        if not needed.is_file():
            sys.exit(f"error: {needed} not found - run `cmake --workflow --preset docs` first")
    cases, totals = load_results(JUNIT)
    commands = test_commands()
    targets = executable_sources()

    by_package = defaultdict(list)
    missing = []
    for name, status, seconds in cases:
        rationale, source = None, None
        gtest = GTEST_NAME_RE.match(name)
        if name in by_name:
            rationale, source = by_name[name]
        elif gtest and f"{gtest.group(1)}.{gtest.group(2)}" in by_name:
            rationale, source = by_name[f"{gtest.group(1)}.{gtest.group(2)}"]
        else:
            for candidate in targets.get(commands.get(name, ""), []):
                if candidate in by_source:
                    rationale, source = by_source[candidate], candidate
                    break
        if rationale is None:
            missing.append(name)
            continue
        by_package[source.parent.as_posix()].append((name, status, seconds, rationale, source))
    if missing:
        sys.exit(
            "error: tests without a rationale block (the template's rule TEST-7):\n  "
            + "\n  ".join(missing)
        )

    out = []
    out.append("# Test evidence")
    out.append("")
    out.append(
        "> Generated by the Docs workflow from the results of the test run and the rationale"
        " blocks in the test sources. Do not edit by hand."
    )
    out.append("")
    total = f"{totals['tests']} test" if totals["tests"] == 1 else f"{totals['tests']} tests"
    out.append(
        f"The run executed **{total}** ({totals['failures']} failed,"
        f" {totals['skipped']} skipped) in {totals['time']:.2f} s, with GCC on Linux"
        " (preset `docs`). How the rationale blocks are written:"
        " [TEST-7](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-7)."
        f" The coverage of the same run: [coverage report]({SITE_URL}/coverage/)."
    )
    out.append("")
    out.append("| Directory | Tests | Time |")
    out.append("|---|---:|---:|")
    for package in sorted(by_package):
        tests = by_package[package]
        anchor = package.lower().replace("/", "")
        out.append(f"| [`{package}`](#{anchor}) | {len(tests)} | {sum(t[2] for t in tests):.2f} s |")
    out.append("")

    for package in sorted(by_package):
        out.append(f"## {package}")
        out.append("")
        for name, status, _, rationale, source in sorted(by_package[package]):
            suffix = f" – **{status}**" if status else ""
            out.append(f"**`{md_escape(name)}`**{suffix} – [`{source.as_posix()}`]"
                       f"({REPO_URL}/blob/main/{source.as_posix()})")
            out.append("")
            out.append('??? quote "Rationale"')
            for label, answer in rationale.items():
                out.append(f"    **{label}** {md_escape(answer)}")
                out.append("")
            out.append("")
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    OUTPUT.write_text("\n".join(out) + "\n", encoding="utf-8")
    print(f"wrote {OUTPUT}: {totals['tests']} tests in {len(by_package)} packages")


if __name__ == "__main__":
    main()
