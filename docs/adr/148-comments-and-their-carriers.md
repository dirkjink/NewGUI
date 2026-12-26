# ADR-148: Comments, their terms, references and carriers

**Status:** Accepted  
**Date:** 2026-12-19  
**Last updated:** 2026-12-26  
**Deciders:** Maintainer  
**Related:** ADR-138 (the failure contract the ownership terms rest on), ADR-134 (the migration that renamed
identifiers and left prose behind), ADR-137 (`[[nodiscard]]` as a carrier), ADR-019 (loopers are detached),
ADR-147 (the conventions page this extends)

## Context

The comment audit, the code style analysis and the architecture review of 2026-12-19 (`docs/assessment/`) found
the comments of NewGUI to carry knowledge, and nearly all of it open to drift: Doxygen checks that `\param` and
`\return` exist in the public headers, and nothing checks any other sentence. The patterns behind most findings:

- **Terms without a definition.** "Thread-safe", "from any thread", "on the window's thread" and "owned by" were
  used in several phrasings and defined nowhere; classes stated the thread of some members and were silent on the
  rest.
- **References that cannot be followed or checked.** 251 comment lines cited module codes of a planning document
  deleted on 2026-11-30 ("module G9", "W3b"); 54 named files by their names before the migration to snake_case;
  19 cited "open question Q14 of the defect analysis" although four analyses exist and their numbers collide; no
  cross-reference was a Doxygen command, so none was checked.
- **History in the public documentation.** About 92 lines described shapes the API had before its first release
  ("NewGUI: false before ...; API consistency finding 80").
- **Placement that produces drift.** Member comments below the member (Haiku's style) were detached by inserted
  members, 13 of them verified to describe another member; section banners (`// #pragma mark`) and commented-out
  code were inherited with the ports.
- **Rules of the template that the tool chain cannot keep.** CODE-29 asks for `std::jthread`; QA-4 asks for
  clang-tidy over the whole workspace.

## Decision

### Terms

The API reference has two pages, `threads` and `ownership` (`libngui/docs/libngui.dox`). They define the terms
**thread-safe**, **from any thread**, **on the looper's thread** (**on the window's thread**), **on the main
thread**, **taken over** and **owned by**, and what holds where a class says nothing. Documentation uses these
terms and no others. A class that belongs to a looper states the rule once in its class block and names the
members that are exceptions; an extension interface states per member which thread calls it.

### References

- A reference whose target matters (the canonical statement of a rule, the two pages above) is a Doxygen
  reference, `\ref`, which fails the documentation build when its target goes. Other mentions stay plain names,
  written qualified (`ControlState::disabled`), which Doxygen links.
- A comment names a symbol, not a file, where a symbol exists.
- A comment cites what stays: an ADR, a rule of the specification or of the template by its ID. Where no ADR
  records the decision and a named test pins the case, the comment names the test
  (`ViewHookTest.ALayoutHookMayChangeTheSiblingsThatFollow`). Only failing both it cites an analysis in
  `docs/assessment/`, by the full stamp of its file ("defect analysis 2026-12-19T12-40-14, finding 3"; for the
  only analysis of a kind, "API consistency analysis 2026-12-16T15-02-14, finding 61"). A date alone does not
  suffice: three defect analyses carry the date 2026-12-19, and their numbers collide (comment audit
  2026-12-20T01-16-07, finding 72).
- The module codes of the deleted planning document are removed; the sentences around them stand without them.
- Public documentation describes the API as it is. A difference from Haiku is stated as such (`CONVENTION.md`,
  section N2.8); what NewGUI's own API looked like before a release is carried by the analysis documents and the
  history, not by the reference. The sentences of that kind that exist are treated by kind (decided 2026-12-20,
  comment audit 2026-12-20T01-16-07, finding 138): where the old shape was Haiku's, the sentence becomes the
  difference from Haiku (`NewGUI:`); where Haiku has no counterpart, the chronicle goes from the public block; a
  why-not with a failure mode stays, and its citation follows the rule above.

### Prefixes

The prefixes in use stay: `NewGUI:` for a difference from Haiku, `Haiku:` for what the original does, and the
three labels of a test's rationale block. Two more mark reasoning that has no other carrier:

- `Workaround (<tool or library, version>): ...` for code that exists because of a defect or a gap elsewhere. It
  says what breaks without it and when it can go, so that a change of the tool chain finds it with one search.
- `Invariant: ...` for a rule that spans functions and that no type states: a lock order, what a lock guards, a
  pairing of two operations.

### Placement and dead text

- A member comment stands **above** the member it describes.
- No section banners; the function names carry the structure. A banner is a `// #pragma mark` or a rule line
  (`// ----`, `// ====`); a one-line label above a group of members (`// Accessibility`) is not one and may stay
  (decided 2026-12-20, comment audit 2026-12-20T01-16-07, finding 142). It has to stay above the members it
  names.
- No commented-out code; version control carries it.
- A `TODO` follows CODE-37 and names an issue: `TODO(#123): next action`. A note inherited from Haiku that
  NewGUI does not plan to act on is removed, or restated as the difference it describes.
- A carrier the compiler or a test checks comes before a comment: a `static_assert`, an assertion of ADR-138,
  an enumerator instead of a number, `const`, `[[nodiscard]]`, a named test.

### Boundaries of two template rules

- **Threads (CODE-29):** NewGUI uses `std::thread`. Before LLVM 20, libc++ offers `std::jthread` only with
  `-fexperimental-library`, and Xcode 16 brings such a libc++; looper threads are detached by design (ADR-019),
  and the joined workers join in their owner's destructor: the system clock's timer, the remote-control server,
  the accent and notification listeners of D-Bus and Windows, and the test driver's runner. Revisit with the
  lower bound of Xcode.
- **clang-tidy (QA-4):** the job "Preset tidy" runs on Linux and lints what a Linux build compiles. Sources that
  only Windows or macOS compile (nine Windows files, thirteen Objective-C++ files) and the native branches of
  shared sources are outside it. They are covered by the warnings-as-errors builds of their platforms and by
  clang-format. A lint job per platform was not added because the Linux one took over an hour. Since clang-tidy 23
  (2026-12-26) that one takes 30 to 40 minutes, so this reason is gone; whether to add such jobs is open.

## Consequences

**Positive:**

- A reader meets one vocabulary for threads and ownership, and a class says what holds for the members it does
  not mention.
- A reference that matters fails the documentation build when its target is renamed.
- Workarounds are found by one search when a compiler or library version leaves the matrix.

**Negative:**

- The rules on prose, placement, citations and prefixes are checked by review only. Scripts of the kind that
  checks the rationale blocks (parameter names after `\a`, the form of a `TODO`, file names in comments) are
  possible and not written yet.
- Native Windows and macOS code gets no clang-tidy feedback.
- About 90 places in the public documentation still say what NewGUI's own API looked like before the first
  release ("NewGUI: false before, API consistency finding 56"). The rule above holds for new comments; the
  existing ones are treated by kind as section "References" says (decided 2026-12-20).

**Neutral:**

- Records keep their wording: ADRs and the analyses still name the old codes and file names where they describe
  the past.
- The audit's proposals that change code structure (decomposing `Window`, moving remote control out of the core,
  one loader for runtime libraries) are not part of this decision; the reports record their state.
