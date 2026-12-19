# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""The repository's layout for the Python scripts, from the one discovery.

discover() runs discover-layout.cmake (CMake script mode) and returns its
JSON: {"nested": [{"path", "name"}], "packages": [{"path", "name",
"workspace", "kind", "tests"}]}, packages in build order. There is no second
implementation in Python, so the scripts and the workflows cannot disagree
on what a package is (docs/spec/layout.md, "Terms").

Imported by tidy-changed.py and vcpkg-sbom.py; they run from the repository
root, with cmake and git on the PATH.

Taken over from the cmake-canonical template
(https://github.com/dirkjink/cmake-canonical, .github/scripts/): docs/spec/
below is the template's specification; CONVENTION.md says where NewGUI
deviates (ADR-144). Only the copyright line, the importers and this note
differ from the template's file.
"""

from __future__ import annotations

import json
import subprocess
from pathlib import Path, PurePosixPath

SCRIPT = Path(__file__).resolve().parent / "discover-layout.cmake"


def discover(root: Path | str = ".") -> dict:
    """The layout of the git work tree at \\a root."""
    out = subprocess.run(
        ["cmake", "-P", str(SCRIPT)],
        cwd=root, check=True, capture_output=True, text=True,
    ).stdout
    return json.loads(out)


def package_of(layout: dict, file: str) -> dict | None:
    """The package \\a file (a path relative to the root) belongs to, or None."""
    path = PurePosixPath(file)
    for package in layout["packages"]:
        if PurePosixPath(package["path"]) in path.parents:
            return package
    return None


def workspace_paths(layout: dict) -> list[str]:
    """Every workspace: "." for the root, then the nested ones."""
    return ["."] + [ws["path"] for ws in layout["nested"]]
