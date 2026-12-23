# ADR-103: Generated documentation site

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-092 (the test-evidence page and the coverage scope), ADR-093 (the benchmark page), ADR-104 (which
documents the site takes from where), ADR-100 (pinning and minimal rights in the workflows)

## Context

The project checklist the repository was set up from asks for a documentation site with a generated test-evidence
page and a coverage badge, plus API documentation (PR #5). Figures on such a site (test counts, coverage,
benchmarks) lose their value when someone types or edits them by hand, or when they come from a build that failed.
A site that is only built after a merge shows broken links or Doxygen errors too late. The documentation toolchain
itself is third-party Python code that runs in CI. The sources record no alternatives.

## Decision

**The site on GitHub Pages is generated entirely from the commit being deployed** (`.github/workflows/docs.yml`):
"the site never shows numbers a human typed".

- **Content:** the project documents, the test-evidence page (ADR-092), the coverage report with its badge (gcovr,
  library code only), the API reference (Doxygen) and the benchmarks of the CPU path (ADR-093). `CONVENTIONS.md` and
  `SECURITY.md` are copied in by `.github/scripts/generate-doc-pages.py`; the site is built with MkDocs Material (amended 2026-12-23: with Zensical, ADR-156).
- **Strict at every level:** Doxygen warnings are errors, and an undocumented element of a public header fails the
  build (`CONVENTIONS.md` 8.3); `mkdocs build --strict`; a final step asserts that the generated pages exist,
  because `--strict` does not fail when a navigation entry points at an excluded file.
- **Pull requests build the site without deploying it**, "so a change that breaks the docs (a failing --strict
  build, a Doxygen warning) shows up before the merge rather than as a stale site afterwards". Only `main` deploys;
  one deployment at a time, never cancelled.
- **A red test suite blocks the deploy on purpose:** "stale docs beat docs that certify a broken build".
- **Pinned toolchain:** MkDocs Material and gcovr are installed with `pip install --require-hashes` from the fully
  resolved `.github/docs-requirements.txt`, so "a compromised or yanked release cannot silently enter the docs
  build"; Dependabot (`pip`) keeps the pins current. Doxygen comes from the signed Ubuntu archive.
- **Generated pages are never checked in** or edited by hand: `docs/tests/`, `docs/project/` and `docs/benchmarks/`
  are in `.gitignore`.

## Consequences

**Positive:**

- Every number on the site comes from a real run of the deployed commit.
- Broken docs fail the pull request, not the published site.
- A failing suite cannot produce a site that looks green.

**Negative:**

- The docs build is expensive: an instrumented build with Skia and SDL3, the whole test suite and the benchmarks,
  with a 120-minute limit for a cold vcpkg cache.
- After a red run on `main` the site stays at the previous state until the suite is green again.
- The test-evidence and benchmark pages cannot be built locally without a full run; `mkdocs build --strict` then
  warns about them.

**Neutral:**

- GitHub Pages is set to `build_type=workflow` through `gh api`, outside the diff.
- Recorded in PR #5, PR #71, PR #158, PR #224, the comments in `.github/workflows/docs.yml`, `CONVENTIONS.md` 8.3
  and `docs/index.md`.
