# ADR-145: The template's scripts, kept in step

**Status:** Accepted  
**Date:** 2026-12-19  
**Deciders:** Maintainer  
**Related:** ADR-092 (test evidence), ADR-099 (vulnerability scan), ADR-144 (the template's layout check)

## Context

NewGUI took several scripts from the cmake-canonical template: the clang-tidy file selection
(`tidy-changed.py`), the test-evidence check (`generate-test-catalog.py`), the SBOM (`vcpkg-sbom.py`) and the
dependency scan (`osv-scan.py`). The template fixed its copies after a review on 2026-12-18. NewGUI's copies stayed
behind, and no test noticed. The template tests its scripts, NewGUI did not.

A comparison on 2026-12-19, after PR #454 failed on the layout fixtures, found the following:

- **`tidy-changed.py`:**
  - It took a changed line starting with `#` for a comment, even inside a quoted or bracket argument.
  - It lost paths with non-ASCII characters, because git quotes them without `-z`.
  - A build file in a program's `cmake/` or in `tests/cmake/` selected no file at all.
  - 6 of the template's 10 tests failed on it.
- **`generate-test-catalog.py`:**
  - It lost test sources with a space or a non-ASCII character in their path, so they escaped the rationale check.
  - It listed the programs that are no tests in the script itself.
- **`vcpkg-sbom.py`:** It lacked the template's check that every requested port is installed. That check covered
  only top-level dependencies, and NewGUI's manifest has only features. So the template extended the check
  (cmake-canonical#68).
- **Not run in NewGUI at all:** the scripts' tests (`test-tidy-changed.py`, `test-reports.py`) and the gitlink check
  (`check-gitlinks.sh`).

## Decision

**NewGUI takes over the template's scripts and their tests, and runs the tests on every change.**

- **The scripts:**
  - **Taken over:** `layout.py` and `discover-layout.cmake` (the layout discovery the scripts share),
    `tidy-changed.py`, `vcpkg-sbom.py` and `check-gitlinks.sh`.
  - **What differs from the template:** the copyright line, a note on the origin, references to NewGUI's rules in
    place of the template's rule IDs, and NewGUI's name and URLs.
- **The test catalog** takes over the template's fixes:
  - file lists with `-z`;
  - the marker `// Not a test: <the test>` for a program that a test only builds (`CONVENTION.md`, section 9);
  - fuzz targets reported under their own name.

  Its table stays grouped by directory. NewGUI has one library with nearly all tests, so a grouping by package, as
  in the template, would show one row.
- **The SBOM** checks the ports of the shipped features. The dependency scan and the release name the features
  once (`SHIPPED_FEATURES`) and pass them to vcpkg and to the script.
- **The tests** run in the job "Test rationale" as the step "Test the scripts": `test-tidy-changed.py` and
  `test-reports.py`. The tidy tests gain the license header that the template's file lacks.
- **clang-tidy in several jobs** (since 2026-12-30, from the template): `tidy-changed.py --shard K/N` analyzes a part
  of the files and `--all` every file on which a build of the preset runs clang-tidy, without building the rest. Six
  jobs each share the files in `build.yml` and in `tidy.yml`.
- **The gitlinks** are checked in the job "Format and spelling".
- **Left out for now:** the template's registry cache for vcpkg. NewGUI's Actions caches are above GitHub's limit
  of 10 GB, and more cache entries would evict binary caches that take far longer to rebuild.
- **Stays NewGUI's own:** `setup-vcpkg` keeps its Windows and macOS steps, since the template supports Linux only.

## Consequences

**Positive:**

- A change to a script that breaks what the tests hold fails at once, not in a later pull request.
- The clang-tidy selection and the rationale check handle every path, and an SBOM without ports fails.

**Negative:**

- Each later fix in the template must be carried over by hand, with its tests: NewGUI's copies of the tests do not
  know of it. Comparing the copies with the template stays a task of its own.
- `tidy-changed.py` and `vcpkg-sbom.py` now run CMake for the layout discovery. Their jobs have it.

**Neutral:**

- The SBOM's bytes do not change. On a local install of the shipped features it is the same as with the old
  script (5 packages, 18 ports).
