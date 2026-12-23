# ADR-104: Project documents in docs/

**Status:** Accepted  
**Date:** 2026-11-30  
**Deciders:** Maintainer  
**Related:** ADR-103 (the documentation site built from `docs/`), ADR-105 (the English reports and ADRs that later
joined `docs/`)

## Context

The project documents (the specification, an effort estimate, the conventions, the security policy, the README)
lay in the repository root. The documentation site could only show them as copies:
`generate-doc-pages.py` copied every root document into `docs/project/` and rewrote links to files outside the site,
because the strict MkDocs build fails on them otherwise. A new feature overview for readers without prior knowledge
was about to be added, and the effort estimate of the first day (`toolkit-gesamtumfang.md`) was outdated: all its
open points were decided and its numbers overtaken. Some root files have to stay where GitHub and the sources
expect them; `CONVENTIONS.md`, for one, is named in 20 source files. The sources record no alternative layout.

## Decision

**Project documents live in `docs/`; the root keeps only `README.md`, `LICENSE`, `CONVENTIONS.md` and `SECURITY.md`**
(`CONVENTIONS.md` 8.1), "where GitHub and the sources expect them".

- The specification moved to `docs/canvas-core-profile-specification.md`, with an "As of" line (German "Stand" at
  the time); its section 23 (effort estimate) is marked as the planning state of 2026-11-22. The new feature
  overview is `docs/feature-overview.md`.
- Concepts, documents that propose or prepare a larger change, are in `docs/concepts/` (**amended (2026-12-23):**
  they were in `docs/` itself).
- `toolkit-gesamtumfang.md` was removed; "the Git history contains it", and the specification says so.
- `generate-doc-pages.py` copies only `CONVENTIONS.md` and `SECURITY.md` into `docs/project/`. Documents in `docs/`
  are ordinary pages that `--strict` checks like all others.
- Pages in `docs/` link the way they read on GitHub (`../CONVENTIONS.md`). The MkDocs hook
  `.github/scripts/mkdocs_links.py` rewrites links to files outside `docs/` at build time, to the copy under
  `project/` or to the GitHub address, using the copy script's list and link expression so both stay in step.
  **Amended (2026-12-23):** such links are GitHub URLs in the documents, and the hook is gone (ADR-156).
- Anchors are generated as on GitHub (`toc.slugify` with `pymdownx.slugs`, umlauts kept), so the overview's table
  of contents works on the site too.

## Consequences

**Positive:**

- The root is tidy, and the files GitHub and the sources refer to stay where they are expected.
- The documents read the same on GitHub and on the site; the files are not changed by the build.
- Fewer generated copies: only two documents are copied into the site.

**Negative:**

- Links between the root and `docs/` depend on a build-time hook that has to be kept in step with the copy script.
- Local checkouts can keep stale generated copies under `docs/project/` (ignored by git), such as
  `toolkit-gesamtumfang.md`, whose links point at a removed file.

**Neutral:**

- `docs/project/` remains generated and is never edited by hand (ADR-103).
- Recorded in PR #224 and `CONVENTIONS.md` 8.1.
