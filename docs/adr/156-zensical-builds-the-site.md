# ADR-156: Zensical builds the documentation site

**Status:** Accepted  
**Date:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-103 (the generated site; its tool changes), ADR-104 (project documents in `docs/`; how they link out
of it changes), ADR-134 (the template)

## Context

MkDocs Material reaches its end of life on 2027-05-05. Its successor by the same team, Zensical, reads the same
`mkdocs.yml`; the template cmake-canonical publishes its site with it. NewGUI stayed with MkDocs because of the hook
`mkdocs_links.py`: the documents linked files outside `docs/` as they read on GitHub (`../CONVENTION.md`), and the hook
rewrote those links while the site was built. Zensical ignores MkDocs hooks, without an error.

There were 47 such links in seven documents. Zensical's `--strict` build reports the ones to Markdown files, but not
the ones to sources (`../CMakeLists.txt`); MkDocs reports both.

## Decision

**Zensical builds and publishes the site; MkDocs Material builds it once more as a check until its end of life.**

- **Links that leave `docs/` are GitHub URLs** in the documents (`https://github.com/dirkjink/NewGUI/blob/main/...`).
  They work on GitHub and on the site without a rewrite; the hook is gone. Links within `docs/` stay relative.
- **The check is a step of the job "Build site"**, in a Python environment of its own. The template has a second job
  for it; here the job that is a required check already covers it.
- **Every page of the navigation is asserted by its path** (`.github/scripts/nav-pages.py`), instead of a list by hand.

## Consequences

**Positive:**

- The site no longer depends on a tool without security updates.
- What the documents say is what the site shows; no step rewrites them.

**Negative:**

- A link to a file outside `docs/` leads to `main` on GitHub, also when read in an older checkout, and to the
  conventions on GitHub instead of their copy on the site.
- After the end of MkDocs Material, nothing reports a relative link to a source unless Zensical learns it. The step
  and `.github/mkdocs-requirements.txt` go then, and this gap needs an answer.

**Neutral:**

- Both tools gave the same 197 pages with the same 1630 heading anchors on 2026-12-23.
