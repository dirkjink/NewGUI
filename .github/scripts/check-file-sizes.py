#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Check that no C++ source has more than 1,000 lines of code (ADR-149).

Counts with tokei, as docs/largest-code-files.md does: "code" is tokei's
code column, so comments and blank lines are not counted, and a line with
code and a trailing comment is. The languages are C++, C++ Header and
Objective-C++; vcpkg-ports/ holds the registry's recipes as they are and
is left out, as for the formatting check.

The files above the limit that are not split yet, and the few that stay
above it for good, are named in .github/file-size-allowlist.txt. The check
fails for

1. a file above the limit that the list does not name, and
2. a listed file that is at or below the limit, or gone: its line is to be
   removed, so that the list only shrinks.

Usage: python3 .github/scripts/check-file-sizes.py [--tokei-json FILE]

Without --tokei-json it runs tokei (14.0.0, docs/TOOLSET.md) in the
repository root; with it, it reads tokei's JSON output from FILE.
"""

import argparse
import json
import os
import subprocess
import sys

LIMIT = 1000
LANGUAGES = ("C++", "C++ Header", "Objective-C++")
EXCLUDED = "vcpkg-ports"
ALLOWLIST = ".github/file-size-allowlist.txt"


def run_tokei():
    """tokei's JSON report for the counted languages, from the current directory."""
    result = subprocess.run(
        ["tokei", "--output", "json", "--types", ",".join(LANGUAGES),
         "--exclude", EXCLUDED, "."],
        check=True, capture_output=True, text=True)
    return json.loads(result.stdout)


def code_lines(report):
    """The code lines per file of a tokei JSON report, paths relative to its root."""
    counts = {}
    for language, entry in report.items():
        if language == "Total" or language not in LANGUAGES:
            continue
        for file in entry.get("reports", []):
            name = file["name"].replace("\\", "/")
            if name.startswith("./"):
                name = name[2:]
            counts[name] = file["stats"]["code"]
    return counts


def read_allowlist(text):
    """The listed paths with their line numbers; '#' starts a comment."""
    listed = {}
    errors = []
    for number, line in enumerate(text.splitlines(), start=1):
        path = line.split("#", 1)[0].strip()
        if not path:
            continue
        if path in listed:
            errors.append((number, f"{path} is listed twice (line {listed[path]})"))
            continue
        listed[path] = number
    return listed, errors


def check(counts, listed):
    """The violations as (path, line in the allowlist or None, message)."""
    errors = []
    for path, code in sorted(counts.items()):
        if code > LIMIT and path not in listed:
            errors.append((path, None,
                           f"{path} has {code:,} lines of code, more than {LIMIT:,}: "
                           "split it (ADR-149)"))
    for path, number in sorted(listed.items(), key=lambda item: item[1]):
        if path not in counts:
            errors.append((path, number,
                           f"{path} is listed in {ALLOWLIST} but not counted (gone or "
                           "renamed): remove its line"))
        elif counts[path] <= LIMIT:
            errors.append((path, number,
                           f"{path} has {counts[path]:,} lines of code, at or below "
                           f"{LIMIT:,}: remove its line from {ALLOWLIST}"))
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--tokei-json", help="read tokei's JSON output from this file")
    args = parser.parse_args()

    if args.tokei_json:
        with open(args.tokei_json, encoding="utf-8") as file:
            report = json.load(file)
    else:
        report = run_tokei()
    counts = code_lines(report)
    with open(ALLOWLIST, encoding="utf-8") as file:
        listed, list_errors = read_allowlist(file.read())

    in_actions = "GITHUB_ACTIONS" in os.environ
    messages = []
    for number, message in list_errors:
        messages.append(f"::error file={ALLOWLIST},line={number}::{message}"
                        if in_actions else f"{ALLOWLIST}:{number}: {message}")
    for path, number, message in check(counts, listed):
        if not in_actions:
            messages.append(message)
        elif number is None:
            messages.append(f"::error file={path}::{message}")
        else:
            messages.append(f"::error file={ALLOWLIST},line={number}::{message}")
    for message in messages:
        print(message)
    if messages:
        print(f"{len(messages)} file size violation(s); see ADR-149.", file=sys.stderr)
        return 1

    above = sorted(((code, path) for path, code in counts.items() if path in listed),
                   reverse=True)
    print(f"No C++ file above {LIMIT:,} lines of code outside {ALLOWLIST}; "
          f"{len(above)} listed:")
    for code, path in above:
        print(f"{code:>7,}  {path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
