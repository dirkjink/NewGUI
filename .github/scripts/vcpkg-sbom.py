#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Write the SBOM of the workspace: its packages and their vcpkg dependencies.

The root package is the workspace (newgui), versioned by the
project() call in the top-level CMakeLists.txt. It CONTAINS every package of
the repository, in build order as the layout discovery finds them
(layout.py), each with the version of its own project() call, and
DEPENDS_ON every vcpkg port.

vcpkg writes an SPDX 2.3 document for every installed port
(<installed>/<triplet>/share/<port>/vcpkg.spdx.json): the port itself (with a
pkg:vcpkg purl), the binary it generates and the upstream sources it was
built from (downloadLocation git+https://github.com/<owner>/<repo>@<ref> ...).
This script folds them into a single SPDX 2.3 document - the SBOM of what
ships.

Only the ports of a vcpkg install WITHOUT test-only features belong in it:
test-only dependencies such as GoogleTest reach no consumer. Build tools are
not shipped either and are left out: vcpkg's helper ports (vcpkg-cmake,
vcpkg-cmake-config ... by their name prefix) and the host tools in
BUILD_TOOL_PORTS. They land in the same installed tree because the host
triplet equals the target triplet.

The output is deterministic: sorted packages, and the creation time is
SOURCE_DATE_EPOCH (the commit time if unset), so the same commit gives the
same SBOM byte for byte.

Every port the manifest requests must be in the installed tree: its
dependencies, those of its default features, and those of each feature
the install named (--feature, as vcpkg install --x-feature=<name>), a
feature that requests another one of the same manifest included.

Usage: python3 .github/scripts/vcpkg-sbom.py <installed>/<triplet> <output.spdx.json>
           [--feature <name>]...
"""

import hashlib
import json
import os
import re
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

from layout import discover

NAME = "newgui"
REPO_URL = "https://github.com/dirkjink/NewGUI"
COPYRIGHT = "Copyright 2026, The NewGUI Authors. All rights reserved."
BUILD_TOOL_PREFIX = "vcpkg-"
# Host-only dependencies of ports, used while building, not linked.
BUILD_TOOL_PORTS = {"pkgconf"}
PROJECT_RE = re.compile(r"^\s*project\(\s*([\w-]+)\s+VERSION\s+([0-9][0-9.]*)", re.MULTILINE)
# What SPDX 2.3 allows in an SPDX identifier after "SPDXRef-".
SPDX_ID_INVALID = re.compile(r"[^A-Za-z0-9.-]")


def spdx_id(name: str) -> str:
    """The SPDX identifier of the package \\a name: a package name may hold
    "_" (ngui_demo), which SPDX does not allow in an ID."""
    return "SPDXRef-package-" + SPDX_ID_INVALID.sub("-", name)


def project_version(cmake_lists: Path) -> tuple[str, str]:
    """The name and version of the project() call in a CMakeLists.txt."""
    m = PROJECT_RE.search(cmake_lists.read_text(encoding="utf-8"))
    if m is None:
        sys.exit(f"error: {cmake_lists} has no project(<name> VERSION <x.y.z> ...)")
    return m.group(1), m.group(2)


def creation_time() -> str:
    epoch = os.environ.get("SOURCE_DATE_EPOCH")
    if epoch is None:
        epoch = subprocess.run(
            ["git", "log", "-1", "--format=%ct"], capture_output=True, text=True, check=True
        ).stdout.strip()
    return datetime.fromtimestamp(int(epoch), tz=timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def project_license(manifest: Path) -> str:
    """The license of our own packages: "license" of the root's vcpkg.json."""
    license_id = json.loads(manifest.read_text(encoding="utf-8")).get("license")
    if not license_id:
        sys.exit(f"error: {manifest} has no \"license\"")
    return license_id


def own_package(name: str, version: str, spdx_id: str) -> dict:
    license_id = project_license(Path("vcpkg.json"))
    return {
        "name": name,
        "SPDXID": spdx_id,
        "versionInfo": version,
        "downloadLocation": f"git+{REPO_URL}.git",
        "licenseConcluded": license_id,
        "licenseDeclared": license_id,
        "copyrightText": COPYRIGHT,
        "filesAnalyzed": False,
    }


def requested_ports(manifest: dict, features: list[str]) -> set[str]:
    """The ports an install of \\a manifest with \\a features must hold: its
    dependencies, those of its default features and of \\a features, and of
    the features these request from the manifest itself. A dependency or
    default feature with a "platform" expression may be left out by vcpkg,
    so it is not required."""
    own = manifest.get("name")
    ports: set[str] = set()
    visited: set[str] = set()

    def add(dependencies: list) -> None:
        for dependency in dependencies:
            if isinstance(dependency, dict) and "platform" in dependency:
                continue
            port = dependency if isinstance(dependency, str) else dependency["name"]
            if port == own:
                for feature in dependency.get("features", []) if isinstance(dependency, dict) else []:
                    visit(feature if isinstance(feature, str) else feature["name"])
            else:
                ports.add(port)

    def visit(feature: str) -> None:
        if feature in visited:
            return
        visited.add(feature)
        if feature not in manifest.get("features", {}):
            sys.exit(f"error: vcpkg.json has no feature {feature}")
        add(manifest["features"][feature].get("dependencies", []))

    add(manifest.get("dependencies", []))
    defaults = [f for f in manifest.get("default-features", []) if not (isinstance(f, dict) and "platform" in f)]
    for feature in [*(f if isinstance(f, str) else f["name"] for f in defaults), *features]:
        visit(feature)
    return ports


def main() -> None:
    arguments = sys.argv[1:]
    features: list[str] = []
    while "--feature" in arguments:
        at = arguments.index("--feature")
        if at + 1 >= len(arguments):
            sys.exit(__doc__)
        features.append(arguments[at + 1])
        del arguments[at:at + 2]
    if len(arguments) != 2:
        sys.exit(__doc__)
    triplet_dir = Path(arguments[0])
    output = Path(arguments[1])
    top = Path("CMakeLists.txt")
    _, version = project_version(top)

    root_id = "SPDXRef-workspace"
    root = own_package(NAME, version, root_id)
    root["externalRefs"] = [
        {
            "referenceCategory": "PACKAGE-MANAGER",
            "referenceType": "purl",
            "referenceLocator": f"pkg:github/dirkjink/NewGUI@v{version}",
        }
    ]
    packages = [root]
    relationships = [
        {"spdxElementId": "SPDXRef-DOCUMENT", "relationshipType": "DESCRIBES", "relatedSpdxElement": root_id}
    ]

    # The repository's own packages, nested workspaces included, in build
    # order.
    for package in discover()["packages"]:
        name, package_version = project_version(Path(package["path"]) / "CMakeLists.txt")
        package_id = spdx_id(name)
        if any(p["SPDXID"] == package_id for p in packages):
            sys.exit(f"error: {package['path']}: the SPDX ID {package_id} is taken by another package")
        packages.append(own_package(name, package_version, package_id))
        relationships.append(
            {"spdxElementId": root_id, "relationshipType": "CONTAINS", "relatedSpdxElement": package_id}
        )

    # The triplet directory exists only once a port is installed; its
    # parent, the install root, always has vcpkg's own vcpkg/ directory. A
    # path that is no install root at all is a mistake, not "no ports".
    if not (triplet_dir.parent / "vcpkg").is_dir():
        sys.exit(f"error: {triplet_dir.parent} is not a vcpkg install root (no vcpkg/ directory),"
                 " give <installed>/<triplet>")
    ports = sorted(triplet_dir.glob("share/*/vcpkg.spdx.json")) if triplet_dir.is_dir() else []
    # Every port the manifest requests, its features' included, must be in
    # the installed tree: a wrong triplet directory or a failed install
    # would otherwise give an SBOM without ports, and the scan would pass
    # with nothing to scan.
    manifest = json.loads(Path("vcpkg.json").read_text(encoding="utf-8")) if Path("vcpkg.json").is_file() else {}
    for port in sorted(requested_ports(manifest, features)):
        if not (triplet_dir / "share" / port / "vcpkg.spdx.json").is_file():
            sys.exit(f"error: {triplet_dir}/share/{port}/vcpkg.spdx.json not found: vcpkg.json requests"
                     f" {port}, so {triplet_dir} is not the tree it installed")
    for spdx in ports:
        port = spdx.parent.name
        if port.startswith(BUILD_TOOL_PREFIX) or port in BUILD_TOOL_PORTS:
            continue
        doc = json.loads(spdx.read_text(encoding="utf-8"))
        # The IDs are unique per document only; prefixed with the port they
        # stay unique in the aggregate.
        rename = {p["SPDXID"]: f"SPDXRef-{port}-{p['SPDXID'].removeprefix('SPDXRef-')}" for p in doc["packages"]}
        for package in doc["packages"]:
            copied = {k: v for k, v in package.items() if k != "hasFiles"}
            copied["SPDXID"] = rename[package["SPDXID"]]
            copied.setdefault("filesAnalyzed", False)
            packages.append(copied)
        for rel in doc.get("relationships", []):
            if rel["spdxElementId"] in rename and rel["relatedSpdxElement"] in rename:
                relationships.append(
                    {
                        "spdxElementId": rename[rel["spdxElementId"]],
                        "relationshipType": rel["relationshipType"],
                        "relatedSpdxElement": rename[rel["relatedSpdxElement"]],
                    }
                )
        port_id = rename.get("SPDXRef-port")
        if port_id is not None:
            relationships.append(
                {"spdxElementId": root_id, "relationshipType": "DEPENDS_ON", "relatedSpdxElement": port_id}
            )

    packages[1:] = sorted(packages[1:], key=lambda p: p["SPDXID"])
    relationships.sort(key=lambda r: (r["spdxElementId"], r["relationshipType"], r["relatedSpdxElement"]))
    content = json.dumps({"packages": packages, "relationships": relationships}, sort_keys=True)
    document = {
        "spdxVersion": "SPDX-2.3",
        "dataLicense": "CC0-1.0",
        "SPDXID": "SPDXRef-DOCUMENT",
        "name": f"{NAME}-{version}",
        # Unique per content, as SPDX requires, and still deterministic.
        "documentNamespace": f"{REPO_URL}/sbom/{version}-{hashlib.sha256(content.encode()).hexdigest()[:16]}",
        "creationInfo": {
            "created": creation_time(),
            "creators": [f"Tool: {NAME} .github/scripts/vcpkg-sbom.py", "Tool: vcpkg"],
        },
        "packages": packages,
        "relationships": relationships,
    }
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(document, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    own = sum(1 for r in relationships if r["relationshipType"] == "CONTAINS")
    shipped = sum(1 for r in relationships if r["relationshipType"] == "DEPENDS_ON")
    print(f"wrote {output}: {own} workspace packages, {shipped} shipped vcpkg ports, {len(packages)} packages")


if __name__ == "__main__":
    main()
