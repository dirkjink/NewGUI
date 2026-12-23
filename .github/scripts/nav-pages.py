#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Print the path in the site of every page in the nav of mkdocs.yml.

Neither Zensical nor MkDocs fails when a nav entry points at a page that is
left out of the build. The Docs workflow therefore asserts every page by
path; reading them from the nav keeps that list complete.

Reads the nav block line by line, without a YAML parser: a page is a value
ending in .md, an external link is no page.

Usage: python3 .github/scripts/nav-pages.py
"""

import re
import sys
from pathlib import Path

PAGE = re.compile(r'^\s*-\s+(?:(?:"[^"]*"|[^:"]+):\s+)?([^\s"#]+)\.md\s*(?:#.*)?$')


def main() -> None:
    pages, in_nav = [], False
    for line in Path("mkdocs.yml").read_text(encoding="utf-8").splitlines():
        if re.match(r"^\S", line):
            in_nav = line.startswith("nav:")
            continue
        match = PAGE.match(line)
        if in_nav and match:
            page = match.group(1)
            # index.md and README.md are the page of their directory.
            directory, _, name = page.rpartition("/")
            if name in ("index", "README"):
                page = directory
            pages.append(f"{page}/index.html".lstrip("/"))
    if not pages:
        sys.exit("error: no page found in the nav of mkdocs.yml")
    print("\n".join(pages))


if __name__ == "__main__":
    main()
