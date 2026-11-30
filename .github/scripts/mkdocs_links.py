# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""MkDocs hook: links from the pages in docs/ to files outside of it.

The documents in docs/ link as they read on GitHub, relative to their place
in the repository: ../CONVENTIONS.md, ../src/Window.cpp. MkDocs' --strict
build fails on links that leave docs_dir. This hook rewrites them while the
site is built, the files themselves stay as they are:

- a document generate-doc-pages.py copies into the site (the conventions,
  the security policy) links to its copy under project/;
- any other file links to its GitHub URL.

Links within docs/, absolute URLs and anchors stay untouched.
"""

import importlib.util
import posixpath
import re
from pathlib import Path

_SCRIPT = Path(__file__).with_name("generate-doc-pages.py")
_spec = importlib.util.spec_from_file_location("generate_doc_pages", _SCRIPT)
_pages = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_pages)

LINK_RE = _pages.LINK_RE
COPIED = set(_pages.DOCUMENTS)
REPO_URL = _pages.REPO_URL


def on_page_markdown(markdown, page, config, files):
    # the page's directory within the repository ("docs" or "docs/...")
    page_dir = posixpath.join("docs", posixpath.dirname(page.file.src_uri))

    def rewrite(match):
        target = match.group(2)
        if re.match(r"^[a-z][a-z0-9+.-]*:", target) or target.startswith("#"):
            return match.group(0)
        path, _, anchor = target.partition("#")
        in_repo = posixpath.normpath(posixpath.join(page_dir, path))
        if in_repo == "docs" or in_repo.startswith("docs/"):
            return match.group(0)
        suffix = f"#{anchor}" if anchor else ""
        if in_repo in COPIED:
            copy = posixpath.relpath(posixpath.join("docs/project", in_repo), page_dir)
            return f"{match.group(1)}{copy}{suffix}{match.group(3)}"
        return f"{match.group(1)}{REPO_URL}/blob/main/{in_repo}{suffix}{match.group(3)}"

    return LINK_RE.sub(rewrite, markdown)
