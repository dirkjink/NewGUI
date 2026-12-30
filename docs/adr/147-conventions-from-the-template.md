# ADR-147: The conventions page of the template

**Status:** Accepted  
**Date:** 2026-12-19  
**Deciders:** Maintainer  
**Related:** ADR-134 (names, files and format of the template), ADR-144 (the template's layout check), ADR-145 (the
template's scripts, kept in step)

## Context

NewGUI's `CONVENTION.md` had two parts:

- the section "NewGUI" (N1 to N6);
- a copy of the template's former conventions, sections 1 to 10 with four appendices, taken at commit `b802292`.

Since 2026-12-18 the template has no such sections. Their rules have IDs in its specification (`docs/spec/`, CODE-*,
QA-*, TEST-* and others). Its `CONVENTION.md` became a single page that sums up the rules and links to them. NewGUI's
copy of sections 1 to 10 no longer matched the rules it claimed to repeat. Two rows of N1 were no deviations any
more, because the template had since adopted them:

- the versions in 0.x (CMK-8);
- the Doxygen check of `\param` and `\return` (CODE-36).

## Decision

**NewGUI's `CONVENTION.md` takes over the template's page and keeps its section "NewGUI".**

- **The upper part** is the template's summary:
  - Its examples are NewGUI's (`libngui`, `ngui::widgets`, `LIBNGUI_*`).
  - Its links go to the template's published specification at `https://dirkjink.github.io/cmake-canonical/spec/`,
    because NewGUI has no copy of `docs/spec/`.
  - Where NewGUI deviates, a line says so and points to N1: C++23, platforms other than Linux, NewGUI's presets.
- **The section "NewGUI"** stays, with its numbers N1 to N6.
  - Its references to sections 1 to 10 now cite rule IDs.
  - The two rows of N1 that the template has adopted are removed.
- **Sections 1 to 10 and the appendices are dropped.**
  - The appendices repeated files that exist on their own: `.clang-format`, `.clang-tidy`, the presets and
    `.codespellrc`.
- **References elsewhere:**
  - Code, scripts, configuration files and current documents cite the template's rule IDs.
  - ADRs and the defect analyses are records and keep their section numbers. The "Former IDs" section of each spec
    file translates them.
  - The evidence page and the rationale check name TEST-7.

## Consequences

**Positive:**

- One rule has one text: the template's. NewGUI's page cannot fall behind a rule it repeats, because it repeats none.
- A rule is cited by an ID that stays when sections move.

**Negative:**

- The rules are read on the template's site, not in the repository. The links point to its current version, which may
  be ahead of what NewGUI follows. The comparison with the template (ADR-145) is what keeps the two in step.
- Older records cite section numbers that need the "Former IDs" tables to be found.

**Neutral:**

- The CMake structure guide in `docs/`, a copy of the template's former guide, was removed on 2026-12-30: the
  template keeps its guide on its site only (its decision 0006), and NewGUI's documents link there.
