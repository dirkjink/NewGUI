# ADR-013: Provenance and licensing of ported and bundled material

**Status:** Accepted  
**Date:** 2026-11-22  
**Last updated:** 2026-12-24  
**Deciders:** Maintainer  
**Related:** ADR-012 (deviations marked in the same ported files), ADR-044 (the bundled fonts),
ADR-066 (a component rewritten to stay under MIT), ADR-068 (the bundled icons),
ADR-158 (the form of the headers since 2026-12-24)

## Context

NewGUI is MIT-licensed (`CONVENTIONS.md` section 1, `LICENSE`). It contains code ported from Haiku (MIT), code
that Haiku itself took from X11 (`RegionSupport.*`, notices of The Open Group and Digital Equipment Corporation),
bundled fonts and test fonts under the SIL Open Font License, and links third-party libraries under other
licenses. MIT and the font license require that notices and license texts stay with the material ("copyright
notices must be kept", `CONVENTIONS.md` 4.4). The sources record no alternatives to the rules below.

## Decision

**File headers** (`CONVENTIONS.md` 4.4). What is kept stands; since 2026-12-24 the form is SPDX lines (ADR-158):

- A new file carries `Copyright 2026, The NewGUI Authors`, the MIT sentence and `SPDX-License-Identifier: MIT`.
- A file ported from Haiku **keeps Haiku's notice and author list**, adds the NewGUI copyright, the MIT sentence,
  `SPDX-License-Identifier: MIT` and the line `Ported from Haiku: <path> (commit b1d497bb69)`.
  This holds for a file ported in parts too (2026-12-23): 13 files of the core, `window.cpp` and `view.cpp` among
  them, named their source only at the ported part and now carry the notice.
- Code that is not Haiku's own keeps its original notices **verbatim** behind a short NewGUI header that names its
  origin and an SPDX line for those notices. `RegionSupport.*` carries
  `SPDX-License-Identifier: MIT-open-group AND HPND`: The Open Group's notice is `MIT-open-group`, Digital
  Equipment Corporation's is `HPND`. NewGUI's changes to these files fall under the same notices.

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

- `RegionSupport.*` is the only source file not under MIT; whoever changes it works under the X11 notices.
- License review is per file and per asset; until 2026-12-24 no CI step checked the file headers
  (`reuse lint` since then, ADR-158); the SBOM covers only the vcpkg dependencies (ADR-099).

**Neutral:**

- The specification and the size estimate mark the AI-assisted work as not suitable as a contribution to the
  Haiku project (`AGENTS.md` in Haiku's repository).
- The identifiers of `RegionSupport.*` were checked locally with ScanCode Toolkit 33.0.0 (SPDX license list
  3.28): both notices match their license exactly (100 % score and coverage).
- Recorded in `CONVENTIONS.md` 4.4, the specification section 1 ("Herkunft"), PR #11, PR #38, PR #58, PR #84,
  PR #85, PR #88 and PR #156.

## History

- PR #11 (2026-11-22) left the SPDX line of `RegionSupport.*` out "instead of guessing an identifier" (presumably
  `MIT-open-group` plus an HPND variant for the DEC part) and asked for a decision. The maintainer had the
  identifiers checked with ScanCode on 2026-12-03, and both files got `MIT-open-group AND HPND`.
- PR #78 (2026-11-24) bundled four own dialog icons under MIT in `data/icons/`. PR #151 (2026-11-28) replaced
  them with Haiku's icons, converted to SVG, under MIT as in Haiku.
