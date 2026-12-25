# ADR-158: Copyright and license statements follow REUSE

**Status:** Accepted  
**Date:** 2026-12-24  
**Deciders:** Maintainer  
**Related:** ADR-013 (what is kept of foreign notices), ADR-145 (the template's scripts), ADR-147 (the conventions of
the template)

## Context

The template cmake-canonical got rules for licensing (LIC-1 to LIC-6): every file states its holder and license in the
form of the [REUSE specification](https://reuse.software/spec-3.3/), and CI checks it. NewGUI's headers were prose
with one SPDX line. No check read them, and configuration files, JSON, pictures and fonts stated nothing.

About 230 files carry notices of Haiku and its authors, two those of The Open Group and Digital Equipment Corporation.
The MIT license wants these notices kept.

## Decision

**NewGUI takes over the rules LIC-1 to LIC-6.** The forms of the header are in `CONVENTION.md`, section N4.

- **Foreign holders** keep their line as it was written, "All rights reserved." included. Haiku's authors are
  `SPDX-FileContributor` lines, unless the same person is a holder in that file. The origin ("Ported from Haiku: …")
  is a comment of its own below the header.
- **The notices in `region_support.*`** stay verbatim below the header, as SPDX lines do not express their text.
- **NewGUI's holder** is "The NewGUI Authors".
- **`REUSE.toml`** states what has no header: Markdown, JSON, fuzz corpora, snapshots, fonts, icons and cursors.
- **`vcpkg-ports/`** is stated in `REUSE.toml` too, although its files have comments. They are the registry's recipes
  with few changes, a comparison with the registry is to show these only, and a port's files are part of its vcpkg
  hash.
- **Every package holds a copy of `LICENSE`** and installs it to `share/licenses/<package>`, also the programs that
  are not installed themselves.
- **`libngui` also installs the notices of others** beside it, which goes beyond the template: the licenses of the code
  and data in its libraries want them in every copy. `LICENSE-THIRD-PARTY.txt` holds those of Haiku, The Open Group
  and Digital Equipment Corporation; `OFL.txt` and `LICENSE-Liberation.txt` are those of the embedded fonts.

## Consequences

**Positive:**

- The job "Format and spelling" runs `reuse lint`: a file without a statement, or a license without its text in
  `LICENSES/`, fails the pull request.
- An installation of `libngui` carries NewGUI's license and the notices its contents ask for.

**Negative:**

- The conversion touched about 1,100 files. `.git-blame-ignore-revs` names the commit.
- `reuse lint` does not notice a foreign notice that is lost when code is taken over; that stays with the review.
- `LICENSE-THIRD-PARTY.txt` is kept by hand: no check notices a holder that is missing there.
- The licenses of the linked libraries (Skia, SDL, HarfBuzz and others) are not installed. Whoever passes on a finished
  program collects them; vcpkg puts each into `share/<port>/copyright`.
- `reuse annotate` drops text it does not know and must not be used on files with foreign notices.

**Neutral:**

- A script converted the headers and compared every word of the old header with the new one.
