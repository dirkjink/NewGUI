# ADR-013: Provenance and licensing of ported and bundled material

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-012 (deviations marked in the same ported files), ADR-044 (the bundled fonts),
ADR-066 (a component rewritten to stay under MIT), ADR-068 (the bundled icons)

## Context

NewGUI is MIT-licensed (`CONVENTIONS.md` section 1, `LICENSE`). It contains code ported from Haiku (MIT), code
that Haiku itself took from X11 (`RegionSupport.*`, notices of The Open Group and Digital Equipment Corporation),
bundled fonts and test fonts under the SIL Open Font License, and links third-party libraries under other
licenses. MIT and the font license require that notices and license texts stay with the material ("copyright
notices must be kept", `CONVENTIONS.md` 4.4). The sources record no alternatives to the rules below.

## Decision

**File headers** (`CONVENTIONS.md` 4.4):

- A new file carries `Copyright 2026, The NewGUI Authors`, the MIT sentence and `SPDX-License-Identifier: MIT`.
- A file ported from Haiku **keeps Haiku's notice and author list**, adds the NewGUI copyright, the MIT sentence,
  `SPDX-License-Identifier: MIT` and the line `Ported from Haiku: <path> (commit b1d497bb69)`.
- Code that is not Haiku's own keeps its original notices **verbatim** behind a short NewGUI header that names its
  origin. `RegionSupport.*` carries no SPDX line: PR #11 left it out "instead of guessing an identifier"
  (presumably `MIT-open-group` plus an HPND variant for the DEC part) and asked for a decision.

**Bundled material** carries its license file, source and checksums next to it:

- Fonts in `data/fonts/`: Noto Sans and Noto Sans Mono (unhinted) and, for the BeOS look, Liberation Sans and
  Mono 2.1.5, all under the OFL 1.1 (`OFL.txt`, `LICENSE-Liberation.txt`); the README lists source archives,
  versions and SHA-256 of archives and files (PR #38, PR #156).
- Test font subsets in `tests/data/fonts/` carry their generation script, source with checksum and the OFL
  (PR #85, PR #88).
- Icons and cursors under `data/` carry a README with their origin and license (ADR-068).

**Linked libraries** are chosen and recorded with their license: libunibreak (zlib, static, PR #58), SheenBidi
(Apache-2.0, PR #88). D-Bus is not linked: SDL loads `libdbus-1.so.3` at run time, so its license (AFL-2.1 or
GPL-2.0-or-later) concerns only headers at build time (PR #84).

## Consequences

**Positive:**

- Every ported or bundled file states where it comes from and under which terms; the MIT and OFL notice
  requirements are met in the source tree.
- The Haiku commit in each header tells which upstream state a diff must be taken against.

**Negative:**

- The SPDX identifier of `RegionSupport.h`/`.cpp` is still open: the files have no SPDX line as of this ADR.
- License review is per file and per asset; no CI step checks the file headers (the SBOM covers only the
  vcpkg dependencies, ADR-099).

**Neutral:**

- The specification and the size estimate mark the AI-assisted work as not suitable as a contribution to the
  Haiku project (`AGENTS.md` in Haiku's repository).
- Recorded in `CONVENTIONS.md` 4.4, the specification section 1 ("Herkunft"), PR #11, PR #38, PR #58, PR #84,
  PR #85, PR #88 and PR #156.

## History

- PR #78 (2026-11-24) bundled four own dialog icons under MIT in `data/icons/`. PR #151 (2026-11-28) replaced
  them with Haiku's icons, converted to SVG, under MIT as in Haiku.
