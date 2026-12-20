#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Check that the public headers mark their results [[nodiscard]] (ADR-137).

clang-tidy's modernize-use-nodiscard leaves out every member of a class with
a mutable member, and Window and HeadlessPlatform have one: 85 getters
without the attribute passed it (code style analysis 2026-12-20T01-18-36,
finding 48). This check reads the declarations of the public headers,
libngui/libngui/**/*.hpp outside private/ and details/, and asks for the
attribute on

1. every function whose result is std::expected, std::unique_ptr or
   std::optional, the first two bullets of ADR-137;
2. every const member function with another result than void that takes no
   pointer and no non-const reference, the getters and lookups of the third
   bullet (the conditions modernize-use-nodiscard uses, without its class
   exclusions).

Operators, deleted functions, destructors and the declarations inside
macros are not looked at. The scan is textual: it joins a
declaration's lines and strips comments, but does not parse C++, so a
declaration it cannot split is skipped, not reported. A false report is
fixed by the attribute or, where the result may be ignored, by naming the
function in ALLOWED below with its reason.

Reads the tracked sources only (git ls-files), no build needed. The Build
workflow runs it on every pull request that changes code.

Usage: python3 .github/scripts/check-nodiscard.py
"""

import re
import subprocess
import sys

HEADER_ROOT = "libngui/libngui/"
SKIPPED_DIRS = ("/private/", "/details/")

# "<header>:<function>" whose result may be ignored, with the reason.
ALLOWED = {}

OWNING_RESULT = re.compile(r"\bstd::(?:expected|unique_ptr|optional)\s*<")
SPECIFIERS = re.compile(
    r"^(?:(?:virtual|static|inline|constexpr|consteval|explicit|friend|"
    r"LIBNGUI_EXPORT|LIBNGUI_NGUI_[A-Z_]+)\s+)*")
DECLARATION = re.compile(
    r"^(?P<result>[A-Za-z_][\w:<>,\s*&]*?[\s*&>])(?P<name>~?[A-Za-z_]\w*)\s*"
    r"\((?P<params>.*)\)\s*(?P<quals>[^()]*)$", re.DOTALL)


def tracked_headers():
    out = subprocess.run(["git", "ls-files", "-z", HEADER_ROOT], check=True,
                         capture_output=True).stdout.decode()
    return [path for path in out.split("\0")
            if path.endswith(".hpp") and not any(d in "/" + path for d in SKIPPED_DIRS)]


def strip_comments_and_strings(text):
    """The text without comments and literals, line breaks kept."""
    pattern = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])\'',
                         re.DOTALL)
    return pattern.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)


def statements(text):
    """(line, text) of each declaration-like statement outside function bodies.

    Splits at ;, { and } and at access labels; skips the bodies of functions,
    the initializers in braces and the preprocessor lines, so that what is
    left are declarations and the heads of definitions.
    """
    lines = text.split("\n")
    code = "\n".join("" if line.lstrip().startswith("#") else line for line in lines)
    start = 0
    depth = 0
    body_depth = None
    paren = 0
    for pos, char in enumerate(code):
        if char == "(":
            paren += 1
        elif char == ")":
            paren -= 1
        if paren:
            continue
        if char == "{":
            if body_depth is None:
                head = code[start:pos]
                yield code.count("\n", 0, start) + 1, head, True
                # A class, struct, enum, union, namespace or extern block
                # opens a scope with declarations; anything else is a body.
                if not re.search(r"\b(?:class|struct|union|enum|namespace|extern)\b[^()]*$", head):
                    body_depth = depth
            depth += 1
            start = pos + 1
        elif char == "}":
            depth -= 1
            if body_depth is not None and depth == body_depth:
                body_depth = None
            start = pos + 1
        elif char == ";":
            if body_depth is None:
                yield code.count("\n", 0, start) + 1, code[start:pos], False
            start = pos + 1
        elif char == ":" and body_depth is None:
            label = code[start:pos].strip()
            if label in ("public", "protected", "private"):
                start = pos + 1


def check_statement(path, line, text, errors):
    attributes = re.findall(r"\[\[([^\]]*)\]\]", text)
    text = re.sub(r"\[\[[^\]]*\]\]", " ", text)
    text = re.sub(r"\btemplate\s*<[^;{}]*?>\s*(?=[A-Za-z_])", "", text.strip())
    text = " ".join(text.split())
    if not text or "operator" in text or re.search(r"=\s*delete\b", text):
        return
    text = SPECIFIERS.sub("", text)
    if text.startswith(("using ", "typedef ", "return ", "friend ")):
        return
    match = DECLARATION.match(text)
    if not match:
        return
    result = match.group("result").strip()
    name = match.group("name")
    params = match.group("params")
    quals = match.group("quals")
    if name.startswith("~") or result in ("", "void") or result.endswith("::"):
        return
    if re.search(r"\b(?:return|new|delete|throw|if|while|for|switch)\b", result):
        return
    # The macros of the library (LIBNGUI_*) and the parameters of a call
    # look like declarations; a result needs a type name.
    if not re.search(r"[a-z_]", result) or re.match(r"^[A-Z_]+$", result):
        return
    if any("nodiscard" in attribute for attribute in attributes):
        return
    if f"{path}:{name}" in ALLOWED:
        return
    if OWNING_RESULT.search(result):
        errors.append(f"{path}:{line}: {name}() returns {result} without [[nodiscard]] (ADR-137)")
        return
    if not re.search(r"\bconst\b", quals):
        return
    if "*" in params or re.search(r"(?<!const)[^,]*&", ",".join(
            parameter for parameter in params.split(",") if "const" not in parameter)):
        return
    errors.append(f"{path}:{line}: const {name}() returns {result} without [[nodiscard]] (ADR-137)")


def main():
    errors = []
    headers = tracked_headers()
    for path in headers:
        with open(path, encoding="utf-8") as file:
            text = strip_comments_and_strings(file.read())
        for line, statement, _ in statements(text):
            check_statement(path, line, statement, errors)
    for error in errors:
        print(f"::error::{error}")
    print(f"{len(headers)} public headers, {len(errors)} results without [[nodiscard]]")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
