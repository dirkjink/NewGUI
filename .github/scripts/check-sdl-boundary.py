#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Check that SDL stays inside the platform layer (ADR-072).

SDL owns the main thread, the event queue and the windows of the SDL
platform; code outside the platform layer that calls SDL itself bypasses
BApplication and BWindow. This check keeps SDL where it belongs:

1. Only sources under libngui/libngui/platform/sdl3/ (the platform and its
   unit tests), its internal headers in libngui/libngui/private/platform/sdl3/
   and libngui/tests/sdl3/ include an SDL header (#include or
   #import of SDL3/..., SDL.h or SDL_*.h). A public header never does.
2. In CMake, SDL3 targets are linked only by libngui_sdl3_exposed in
   libngui/CMakeLists.txt, and there only PRIVATE, so that no consumer gets
   SDL's include paths; the tests (libngui/tests/CMakeLists.txt) may use
   them freely.
   find_package(SDL3) appears in these two files only.

Reads the tracked sources only (git ls-files), no build needed. The Build
workflow runs it on every pull request.

Usage: python3 .github/scripts/check-sdl-boundary.py
"""

import os
import re
import subprocess
import sys

SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".m", ".mm", ".in")
ALLOWED_SOURCE_DIRS = ("libngui/libngui/platform/sdl3/", "libngui/libngui/private/platform/sdl3/",
                       "libngui/tests/sdl3/")
SDL_INCLUDE = re.compile(
    r'^\s*#\s*(?:include|import)\s*[<"](?:SDL3/|SDL\.h|SDL_\w+\.h)', re.MULTILINE)

PLATFORM_CMAKE = "libngui/CMakeLists.txt"
TESTS_CMAKE = "libngui/tests/CMakeLists.txt"
LINK_CALL = re.compile(r"\btarget_link_libraries\s*\(", re.IGNORECASE)
FIND_SDL = re.compile(r"\bfind_package\s*\(\s*SDL3\b", re.IGNORECASE)
SCOPES = {"PUBLIC", "PRIVATE", "INTERFACE", "LINK_PUBLIC", "LINK_PRIVATE",
          "LINK_INTERFACE_LIBRARIES"}


def tracked_files():
    out = subprocess.run(["git", "ls-files", "-z"], check=True,
                         capture_output=True).stdout.decode()
    return [path for path in out.split("\0") if path]


def line_of(text, offset):
    return text.count("\n", 0, offset) + 1


def strip_cmake_comments(text):
    # Line comments only; keeps the offsets, so that line numbers stay right.
    return re.sub(r"#[^\n]*", lambda m: " " * len(m.group(0)), text)


def call_arguments(text, start):
    """The arguments of the call whose '(' ends at start, and its end."""
    depth = 1
    pos = start
    while pos < len(text) and depth:
        if text[pos] == "(":
            depth += 1
        elif text[pos] == ")":
            depth -= 1
        pos += 1
    return text[start:pos - 1], pos


def check_sources(path, text, errors):
    if path.startswith(ALLOWED_SOURCE_DIRS):
        return
    for match in SDL_INCLUDE.finditer(text):
        errors.append(f"{path}:{line_of(text, match.start())}: SDL header outside "
                      "the platform layer (libngui/libngui/platform/sdl3/, its private headers, libngui/tests/sdl3/)")


def check_cmake(path, text, errors):
    text = strip_cmake_comments(text)
    if path not in (PLATFORM_CMAKE, TESTS_CMAKE):
        for match in FIND_SDL.finditer(text):
            errors.append(f"{path}:{line_of(text, match.start())}: find_package(SDL3) "
                          f"outside {PLATFORM_CMAKE} and {TESTS_CMAKE}")
    if path == TESTS_CMAKE:
        return
    for match in LINK_CALL.finditer(text):
        args, _ = call_arguments(text, match.end())
        if "SDL3" not in args:
            continue
        words = args.split()
        target, scope = words[0], None
        for word in words[1:]:
            if word in SCOPES:
                scope = word
            elif "SDL3" in word and not (path == PLATFORM_CMAKE and target == "libngui_sdl3_exposed"
                                         and scope == "PRIVATE"):
                errors.append(f"{path}:{line_of(text, match.start())}: {target} links "
                              f"{word} {scope or 'without scope'}; only libngui_sdl3_exposed "
                              "may link SDL, and only PRIVATE")


def main():
    errors = []
    for path in tracked_files():
        is_cmake = path.endswith(("CMakeLists.txt", ".cmake"))
        if not is_cmake and not path.endswith(SOURCE_SUFFIXES):
            continue
        try:
            with open(path, encoding="utf-8", errors="replace") as file:
                text = file.read()
        except OSError:
            continue
        if is_cmake:
            check_cmake(path, text, errors)
        else:
            check_sources(path, text, errors)
    for error in errors:
        print(f"::error::{error}" if "GITHUB_ACTIONS" in os.environ else error)
    if errors:
        print(f"{len(errors)} SDL boundary violation(s); see ADR-072.", file=sys.stderr)
        return 1
    print("SDL stays inside the platform layer.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
