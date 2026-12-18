# ADR-133: All project documents in US English

**Status:** Accepted  
**Date:** 2026-12-08  
**Deciders:** Maintainer  
**Related:** ADR-105 (English reports and ADRs, the exception this makes the rule), ADR-104 (project documents in
`docs/`), ADR-103 (the docs site)

## Context

`CONVENTIONS.md` 1 ruled that names and comments are in US English and project documents in German. Since ADR-105
the defect-analysis reports and the ADRs were English, so the repository was in two languages: the README, the
conventions, the specification, the feature overview, the build documents, the security policy, the issue forms,
the pull request template, the menu of the docs site and the pages generated for it (test evidence, benchmarks)
were German; the code, the ADRs, the reports and the API reference English.

On 2026-12-08 the maintainer decided to translate all German documents into US English, in one pull request, with
these choices:

1. **File names:** translated too (`canvas-core-profil-spezifikation.md` → `canvas-core-profile-specification.md`,
   `feature-uebersicht.md` → `feature-overview.md`), with every link updated; the alternative was keeping the German
   names so that no link breaks.
2. **Scope:** everything, not only the Markdown documents: the docs site's navigation and language, the generated
   pages, the issue forms and the pull request template.
3. **Quotes:** German statements quoted in the ADRs are translated; the alternative was keeping them verbatim as
   evidence of what was decided.

## Decision

**Names, comments and all project documents are in US English.**

- `CONVENTIONS.md` 1 states the rule; ADR-105's exception for reports and ADRs is now the rule for every document.
- The translation is faithful: no content is added, dropped or reordered. Section numbers stay, so references like
  "specification 24.12" in code and ADRs keep pointing at the same section.
- **Not translated:** data. The demo's German catalog (`ngui_demo/data/po/de.po`) and its copy for the catalog test,
  and German strings that tests use as input, stay German.
- Quotes of the maintainer's German statements in the ADRs are rendered in English, in quotation marks.

## Consequences

**Positive:**

- One language for code, documents and the docs site; contributors who do not read German can read everything.
- The docs site's menu and its generated pages match the English ADRs and API reference.

**Negative:**

- Links to the old file names and to German heading anchors from outside the repository break.
- The translated quotes in the ADRs are renderings, not the maintainer's original words; the original wording is in
  the Git history and the pull requests.

**Neutral:**

- Commit messages and pull request descriptions were already English or are not affected.
- Recorded in the pull request that translated the documents.
