# ADR Format Guide

This guide describes the format every Architecture Decision Record (ADR) in
`docs/adr/` follows, so new records stay consistent with the established convention. When in doubt, open a
recent, well-structured ADR (e.g. [ADR-003](003-platform-calls-safe-at-any-time.md) or
[ADR-008](008-same-user-peers-are-bounded.md)) and mirror its shape.

---

## File naming

- One file per decision: `NNN-short-kebab-slug.md`.
- `NNN` is a zero-padded, three-digit sequence number that never gets reused
  (e.g. `001`, `017`, `029`).
- The slug is a short, lowercase, hyphen-separated summary of the topic
  (`plutovg-overlay-port`, `locker-waits-serve-main-thread-work`).
- All filenames, content, headings, and comments are in **English** — ADRs are
  part of the open-source artifact.

## Document skeleton

Every ADR has this top-level shape:

```markdown
# ADR-NNN: Short title

**Status:** <status>  
**Date:** YYYY-MM-DD  
**Deciders:** <who>

## Context

## Decision

## Consequences
```

The title line, the metadata block, and the three H2 sections
(`Context`, `Decision`, `Consequences`) are **mandatory**. Everything else is optional and added only when it
earns its place.

## Title

- A single H1: `# ADR-NNN: Title`.
- `NNN` matches the filename number.
- The title is a concise noun phrase naming the decision
  (`Overlay port for plutovg`, `Bounded allocations for same-user peers`), not a full sentence.

## Metadata block

Immediately under the title, one field per line. Each line ends with **two
trailing spaces** so Markdown renders the block as separate lines rather than
one wrapped paragraph. There is no blank line between fields; one blank line
separates the block from the first `## Context` heading.

Required fields, in this order:

| Field            | Notes                                                              |
|------------------|-------------------------------------------------------------------|
| `**Status:**`    | One of the status values below.                                   |
| `**Date:**`      | Original decision date in ISO `YYYY-MM-DD` format.                |
| `**Deciders:**`  | Who made the call — typically `Maintainer`.                       |

Optional fields, added when relevant (placed after `Date:`, before or after
`Deciders:` as appropriate — keep `Related:` last):

| Field             | When to use                                                       |
|-------------------|-------------------------------------------------------------------|
| `**Last updated:**` | Add when the ADR has been revised after its original `Date`.    |
| `**Supersedes:**`   | This ADR replaces one or more earlier ADRs — list them.        |
| `**Related:**`      | Cross-references to other ADRs (see format below).             |

### Status values

- `Accepted` — adopted and authoritative for the codebase.
- `Proposed` — under active design; the direction is committed but details may
  still shift before acceptance.
- `Superseded by ADR-NNN (YYYY-MM-DD)` — retained for historical context; the
  named successor carries the current decision. May reference more than one
  successor (e.g. `Superseded by ADR-020 + ADR-023`).

### `Related:` format

A comma-separated list of `ADR-NNN (short parenthetical description)` entries,
optionally wrapping across lines. The parenthetical states *why* the ADR is
related or what role it plays:

```markdown
**Related:** ADR-002 (the main-thread wait this builds on), ADR-004 (the end of Run() it shares)
```

Supersession relationships are spelled out inline where useful, e.g.
`ADR-011 (superseded by this ADR)`.

## The three mandatory sections

### `## Context`

The forces at play: the problem, constraints, and why a decision is needed.
State the situation neutrally — describe the tension that the decision
resolves, not the solution. Where there are competing approaches, it is common
to enumerate them here as a numbered list before the Decision picks one.

### `## Decision`

What was decided, stated affirmatively ("We adopt…", "We use…"). This is
usually the longest section. Use H3 subsections (`###`) to break a complex
decision into parts, and include concrete artifacts that make the decision
unambiguous:

- fenced code blocks with a language tag (```` ```cpp ````, ```` ```cmake ````)
  for API signatures, configuration, etc.;
- tables for enumerations, mappings, and ordering;
- inline emphasis (`**bold**`) to name the key mechanism.

### `## Consequences`

The outcomes of the decision, grouped under three bolded labels, each followed
by a bullet list:

```markdown
**Positive:**

- …

**Negative:**

- …

**Neutral:**

- …
```

`Positive` and `Negative` are expected on almost every ADR; `Neutral` is
included whenever there are trade-offs that are neither clearly good nor bad
(e.g. "X becomes the only shared dependency — it must stay minimal"). Be honest
about the negatives: the value of an ADR is that it records the cost of the
decision, not just its benefits.

## Optional sections

Add these only when the decision genuinely needs them. They appear after
`Consequences` (or, for framing sections like `Introduction`, before
`Context`). Observed across the existing ADRs:

- `## Implementation status` — for `Proposed` ADRs, tracks what has actually
  been built versus what is still pending.
- `## Considered options` / `## Two options` — when the alternatives deserve
  fuller treatment than a list inside `Context`. Use `**Pros:**` / `**Cons:**`
  or `**Advantage:**` / `**Disadvantage:**` per option.
- `## Implementation notes` — concrete guidance for implementors.
- `## What this ADR does not decide` / `## Scope` — explicitly bound the
  decision to prevent scope creep.
- `## History` — chronology of revisions for long-lived ADRs.
- `## Notes` — miscellaneous follow-ups.

Inline mini-fields (a bolded label followed by a colon and prose, e.g.
`**Failure mode:**`, `**Rule:**`, `**Enforced at:**`, `**Verification:**`) are
used freely within sections to highlight a specific point. Reach for them when a
short labelled note is clearer than a full subsection.

## Style conventions

- **English throughout** — prose, headings, code comments, identifiers.
- **Markdown line breaks** in the metadata block via two trailing spaces.
- **Fenced code blocks always carry a language tag.**
- **Wrap prose** at a consistent column (the existing ADRs wrap around
  ~120 characters); don't reflow an entire file just to change the width.
- **Cross-link** related ADRs with relative links
  (`[ADR-002](002-locker-waits-serve-main-thread-work.md)`),
  and add the new ADR to the topic index in [`README.md`](README.md) under the
  appropriate cluster, with its status and any supersession noted inline.

## Minimal template

```markdown
# ADR-NNN: Title

**Status:** Proposed  
**Date:** YYYY-MM-DD  
**Deciders:** Maintainer

## Context

Describe the problem and the forces that make a decision necessary.

## Decision

State what was decided, affirmatively. Use subsections, code blocks, and
tables as needed.

## Consequences

**Positive:**

- …

**Negative:**

- …

**Neutral:**

- …
```
