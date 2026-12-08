# ADR-105: English reports and ADRs

**Status:** Accepted  
**Date:** 2026-12-01  
**Last updated:** 2026-12-08  
**Deciders:** Maintainer  
**Related:** ADR-104 (project documents in `docs/`), ADR-103 (the site the documents are published on), ADR-133
(all documents in English since 2026-12-08)

## Context

`CONVENTIONS.md` 1 rules that code and comments are in US English and project documents in German. On 2026-11-30
and 2026-12-01 a defect analysis produced two reports, following the prompt `defect-analysis-cpp23`, whose template
prescribes English field names; the prompt's rule is also that reports are not updated afterwards. The decisions
taken while fixing the findings were to be recorded as Architecture Decision Records, with a format guide and an
index taken from another project (sync-bridge) that asks for English throughout. Both the reports and the ADRs had
to fit into the documentation site, whose build is strict about links. The sources record no alternatives.

## Decision

**Defect-analysis reports and ADRs are kept in English, as their templates ask, and are annotated afterwards.**

- **Reports** are checked in under `docs/assessment/` (`DEFECT_ANALYSIS-2026-11-30T22-43-12.md`, the static
  analysis, and `DEFECT_ANALYSIS-2026-12-01T07-05-28.md`, its verification). They are not in the site navigation;
  MkDocs builds them as pages without a menu entry, checked by the `--strict` build.
- **Annotated afterwards:** each finding gets a "Fix: PR #…" line with a ticked box, and section 7 "Fix status" maps
  findings to pull requests and lists follow-ups and the open questions with what each needs. The findings and
  questions themselves stay unchanged, and the reports say that the notes were added later. This "deliberately
  deviates from the prompt's rule not to update reports" (PR #243).
- **ADRs** live in `docs/adr/` with `ADR-FORMAT.md` and the index `README.md`. Of the borrowed template only the
  project-specific parts were adapted (project name, example links to ADRs that do not exist here, Java examples),
  because the old links would be dead links in `mkdocs build --strict`. The ADRs appear in the site navigation in a
  section "Architekturentscheidungen" (since ADR-133 "Architecture decisions") after the project documents.
- The index states the language deviation and that **the code is authoritative**: where an ADR and the code
  disagree, the code wins and the ADR is corrected.

## Consequences

**Positive:**

- Reports and ADRs follow their templates' field names and structure without translation.
- The reports show for every finding whether and where it was fixed.

**Negative:**

- The documents are in two languages; `CONVENTIONS.md` 1 names this exception since PR #271 (2026-12-02). Since
  ADR-133 (2026-12-08) all documents are in English.
- Annotated reports no longer show only the state at analysis time; a reader relies on the note that the fix lines
  were added later.

**Neutral:**

- The site's menu labels for the ADRs were German, their content English, until ADR-133.
- Recorded in PR #243, PR #254, PR #260, PR #266 and `docs/adr/README.md`.
