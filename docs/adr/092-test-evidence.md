# ADR-092: Test rationale and generated test evidence

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-103 (the documentation site that publishes the evidence), ADR-091 (fuzz targets carry the same
block), ADR-097 (the required check the format check belongs to)

## Context

The project checklist the repository was set up from asks for a documentation site with a generated test-evidence
page and a coverage badge (PR #5, "project checklist"). A list of test names says little; the page should state
for every test what it checks and why. Such a page is only trustworthy if it is generated from a real test run and
if malformed explanations cannot reach it. Coverage, too, has to measure the code that ships, including the parts
that need optional features. The sources record no alternatives to the rationale block itself.

## Decision

**Every test explains itself in a fixed block, and the evidence page is generated from these blocks and a real test
run.**

- **Rationale block** (`CONVENTIONS.md` 8.3): a test starts with exactly three comments in this order,
  `What is tested:`, `Success criteria:`, `Why it matters:`. A label may span several lines; there is no fourth
  label. Given/When/Then comments follow after a line containing only `//`.

  ```cpp
  TEST(RectTest, IntersectionIsHalfOpen)
  {
  	// What is tested: ...
  	// Success criteria: ...
  	// Why it matters: ...
  	//
  	// Given
  	...
  }
  ```

- **Generated page:** `.github/scripts/generate-test-catalog.py` builds the page "Test evidence" from the CTest JUnit
  file (`build/docs/test-results.xml`) and the blocks. Fuzz targets carry the same block and appear too (PR #8).
- **Format check on every pull request:** the job "Test rationale" runs the script with `--check` on the sources
  alone ("a malformed one fails here, before it can reach the page") and is part of the required check `Build`.
- **Coverage of what ships:** the preset `docs` builds instrumented with the vcpkg features `text`, `svg`, `skia`
  and `sdl3`, so the Skia backend, the SDL3 platform, the icon renderer and the reference-image tests count. gcovr
  reports `src/` and `include/` only, not the tests.

## Consequences

**Positive:**

- A reader can see for each test why it exists and when it passes, for the last run on `main`.
- A missing or malformed block fails the pull request before the site is built.
- Coverage figures no longer understate the drawing code: with Skia and SDL3 (PR #71) TabView rose from 47 % to
  66 % and Slider from 53 % to 73 %, lines overall from 80.0 % to 82.3 %.

**Negative:**

- Every test, including small ones, costs three comment lines.
- The docs build has to compile Skia and SDL3 (from the vcpkg cache of the Skia job, 120-minute limit for a cold
  cache).

**Neutral:**

- The generated pages (`docs/tests/`, `docs/project/`) are never checked in or edited by hand (`.gitignore`).
- Recorded in PR #5, PR #71, `CONVENTIONS.md` 8.3 and the comment on the job `test-rationale` in
  `.github/workflows/build.yml`.

## History

- PR #5 (2026-11-22) measured coverage without Skia and SDL3. PR #71 (2026-11-24) added them, because without them
  "the Skia backend, the SDL3 platform and all reference-image tests were missing".
