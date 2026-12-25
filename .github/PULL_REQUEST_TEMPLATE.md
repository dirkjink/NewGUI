## What

<!-- What does this PR change? -->

## Why

<!-- Why is the change needed? Link the issue, if there is one: Fixes #... -->

## Checklist

- [ ] `cmake --workflow --preset ci` passes locally (building and tests, warnings as errors)
- [ ] Behavior changes are covered by tests
- [ ] Documentation (README, specification, `CONVENTION.md`) is updated where needed
- [ ] New files carry the license header (`reuse lint`); foreign code keeps its own notices
- [ ] Ported code: file header with provenance and source commit (`CONVENTION.md`, section N4),
      computations with inclusive bounds checked against half-open `Rect` (section 3, rule 1)
- [ ] Comments: for every rule this PR establishes or moves: **Where is it already
      stated?** (one authoritative place, otherwise a sentence with a reference); for every
      reference to the specification or conventions: **Did I open the cited section?**
