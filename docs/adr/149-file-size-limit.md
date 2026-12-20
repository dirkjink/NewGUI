# ADR-149: A limit of 1,000 lines of code per C++ file

**Status:** Accepted  
**Date:** 2026-12-20  
**Deciders:** Maintainer  
**Related:** ADR-013 (the provenance a split ported file keeps), ADR-012 (the `NewGUI:` marks that stay where they
are), ADR-144 (the layout check, the other check that reads the sources only)

## Context

On 2026-12-20, 33 C++ files of NewGUI had more than 1,000 lines of code, counted with tokei
([docs/largest-code-files.md](../largest-code-files.md)): `window.cpp` 4,544, `text_view.cpp` 3,700, the three
ported looks 7,150 together. The architecture review of the same day (`docs/assessment/`) names the largest of them
as collection points (`Window`, `TextView`) and as copies of each other (the looks, finding 18). The files grow: the
review of 2026-12-19 counted 5,443 total lines for `window.cpp`, the one of 2026-12-20 5,698.

Splitting them is a series of pull requests, one per theme. Without a check, a split file grows back, and new files
cross the limit unnoticed. The options were:

1. A limit in the conventions only, kept by review.
2. A check over all files, failing at once for the 33 files above the limit.
3. A check with a list of the files above the limit, which only shrinks.

## Decision

We adopt option 3.

- **The limit** is 1,000 lines of code per file in the languages C++, C++ Header and Objective-C++. "Code" is
  tokei's code column: comment and blank lines are not counted, a line with code and a trailing comment is. The aim
  for a split file is 800.
- **The check** is `.github/scripts/check-file-sizes.py`, run by the job "File size" of the build workflow on every
  change; it is part of the required check "Build". It runs tokei, the version of
  [docs/TOOLSET.md](../TOOLSET.md), which CI builds with `cargo install --locked`, since tokei publishes no
  binaries. `vcpkg-ports/` is left out: it holds the registry's recipes as they are.
- **The list** `.github/file-size-allowlist.txt` names the files allowed above the limit. A file that is split
  below the limit leaves the list in the same commit; the check fails for a listed file that is at or below the
  limit or gone, so the list cannot keep stale entries. Three files stay on it for good:
  - `mime_table.cpp` (1,074): generated;
  - `layout/layout_builder.hpp` (1,040): a public header ported from Haiku's `LayoutBuilder.h`, whose class
    templates refer to each other; a split would add installed headers for 40 lines;
  - `tests/api/text_view_keys_test.cpp` (1,014): at the limit, split when it grows.
- **How a file gets below the limit.** Member definitions move into further translation units of the same class,
  named `<class>_<topic>.cpp` next to `<class>.cpp` (as `column_list_view_views.cpp`); a class that leaves the
  file gets a file of its name and, if internal, a declaration in `private/` of the same directory, in namespace
  `details`. A helper of the anonymous namespace that several of the new files use goes into such a private header.
  A commit that moves code changes no statement and no comment except the file header and the include block, so
  that `git blame -C -C` follows the lines; reductions of duplicated code come in commits of their own. A file
  split off a ported file keeps its Haiku notice, author list and `Ported from Haiku:` line (ADR-013).

## Consequences

**Positive:**

- No new file and no split file can cross the limit unnoticed.
- The list shows at any time which files are not split yet; it shrinks with every split and cannot grow without a
  visible change to it.

**Negative:**

- The job builds tokei from source on every run, about one minute.
- tokei is pinned in the workflow, not in a manifest: Dependabot does not update it. A new version is a change of
  docs/TOOLSET.md and the workflow together, and may count some files differently.
- A file that grows past the limit by a few lines fails the build; the change that makes it grow pays for the
  split, or adds the file to the list, which a review sees.

**Neutral:**

- The split files repeat their include blocks: the total line count grows by about 1 %, the size of the largest
  file falls.
- CMake files and Python scripts are not checked; `libngui/CMakeLists.txt` (1,087 CMake lines) names every source
  by rule of the template.
