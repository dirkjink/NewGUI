#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Check that SDL stays inside the platform layer (ADR-072).

SDL owns the main thread, the event queue and the windows of the SDL
platform; code outside the platform layer that calls SDL itself bypasses
BApplication and BWindow. This check keeps SDL where it belongs:

1. Only sources under libngui/libngui/platform/sdl3/ (the platform, its
   unit tests and its internal headers in private/) and libngui/tests/sdl3/
   include an SDL header (#include or
   #import of SDL3/..., SDL.h or SDL_*.h). A public header never does.
2. Only the CMake files in ALLOWED_CMAKE name SDL's targets (SDL3::...) or
   search for the package. A search for the name, not for the calls that
   link: a variable or a property that carries the target is found too.

Reads the tracked sources only (git ls-files), no build needed. The Build
workflow runs it on every pull request.

Usage: python3 .github/scripts/check-sdl-boundary.py
"""

import os
import re
import subprocess
import sys

SOURCE_SUFFIXES = (".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".m", ".mm", ".in")
ALLOWED_SOURCE_DIRS = ("libngui/libngui/platform/sdl3/", "libngui/tests/sdl3/")
SDL_INCLUDE = re.compile(
    r'^\s*#\s*(?:include|import)\s*[<"](?:SDL3/|SDL\.h|SDL_\w+\.h)', re.MULTILINE)

ALLOWED_CMAKE = (
    # libngui_sdl3_exposed links SDL, PRIVATE, and ngui::sdl3 hides it (ADR-120)
    "libngui/cmake/libngui-sdl3.cmake",
    # tests of the platform's internals and of SDL's behavior
    "libngui/cmake/libngui-unit-tests.cmake",
    "libngui/tests/CMakeLists.txt",
)
SDL_IN_CMAKE = re.compile(r"\bSDL3(?:::|_DIR\b)|\bfind_package\s*\(\s*SDL3\b", re.IGNORECASE)


def tracked_files():
    out = subprocess.run(["git", "ls-files", "-z"], check=True,
                         capture_output=True).stdout.decode()
    return [path for path in out.split("\0") if path]


def line_of(text, offset):
    return text.count("\n", 0, offset) + 1


def strip_cmake_comments(text):
    # Line comments only; keeps the offsets, so that line numbers stay right.
    return re.sub(r"#[^\n]*", lambda m: " " * len(m.group(0)), text)


def check_sources(path, text, errors):
    if path.startswith(ALLOWED_SOURCE_DIRS):
        return
    for match in SDL_INCLUDE.finditer(text):
        errors.append(f"{path}:{line_of(text, match.start())}: SDL header outside "
                      "the platform layer (libngui/libngui/platform/sdl3/, its private headers, libngui/tests/sdl3/)")


def check_cmake(path, text, errors):
    if path in ALLOWED_CMAKE:
        return
    text = strip_cmake_comments(text)
    for match in SDL_IN_CMAKE.finditer(text):
        errors.append(f"{path}:{line_of(text, match.start())}: {match.group(0)} outside "
                      f"{', '.join(ALLOWED_CMAKE)}")


def main():
    errors = []
    for path in tracked_files():
        is_cmake = path.endswith(("CMakeLists.txt", ".cmake", ".cmake.in"))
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
