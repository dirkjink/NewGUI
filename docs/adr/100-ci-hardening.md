# ADR-100: CI hardening

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-097 (the required check "Build"), ADR-099 (the dependency scan), ADR-101 (the SLSA generator, the
one action referenced by tag), ADR-095 (Dependabot for vcpkg)

## Context

The workflows run with a token that can read, and in places write, the repository. An action referenced by a
mutable tag runs whatever the tag points to today. Static analysis needs write access to the Security tab, which
the build should not have; a traced C++ analysis that also compiles Skia and SDL would analyse code that is not the
project's. The OpenSSF Scorecard needs to see the branch protection, which the default token cannot read for classic
protection. And jobs on hosted runners hang on stalled package mirrors (two nightly fuzz jobs waited 30 minutes in
`apt-get install`, PR #34). The project was set up after the checklist of a template project (PR #4).

## Decision

**Workflows get minimal rights, pinned actions, a separate static analysis and an outside assessment.**

- **Pinned actions:** every action is referenced by commit SHA with its version as a comment, "not mutable tags: a
  moved tag would otherwise run foreign code with this workflow's token". Dependabot (`github-actions`, including the
  composite actions under `.github/actions/`) keeps the pins current; the `github/codeql-action` steps update as
  one group, because CodeQL refuses a workflow whose steps run different versions.
- **One exception:** the SLSA generator is referenced by tag (`@v2.1.0`), because "the SLSA trusted builder only
  supports semantic-version tag references"; Scorecard's Pinned-Dependencies flag on it "is the accepted price for
  verifiable provenance, not an oversight".
- **Minimal rights:** `permissions: contents: read` at workflow level (`read-all` for Scorecard), more only per job
  where needed; `persist-credentials: false` on every checkout.
- **CodeQL in its own workflow** (`codeql.yml`), because it needs `security-events: write`, "which build.yml
  deliberately does not grant", and takes minutes. It runs on pull requests, on `main` and weekly ("the query packs
  improve over time"), for C++ and for the workflows (`actions`). C++ uses a manual traced build of the libraries
  only (core, text, Skia backend, SDL3 platform); vcpkg installs the dependencies in the configure step *before*
  `Initialize CodeQL`, so "CodeQL traces only the build that follows, so only our code". Overlay databases
  (incremental PR analysis, which needs build-mode none) are switched off, since the manual build is more precise
  and a build-less extraction would miss vcpkg's headers.
- **OpenSSF Scorecard** (`scorecard.yml`, on `main` and weekly, results published for the badge). Branch protection
  is mirrored in the ruleset `protect-main`, which the default token can read; no admin PAT in `repo_token`.
  Required reviews are deliberately absent (single maintainer), so that check "scores partial by design: no secret
  to provision and rotate".
- **apt with limits:** all apt calls go through `.github/scripts/apt-install.sh` with time limits (update 5 min,
  install 15 min, network 30 s) and up to three attempts.

## Consequences

**Positive:**

- A moved or compromised tag of a third-party action cannot run in the workflows.
- Build and test jobs cannot write to the repository or its security results.
- CodeQL findings concern NewGUI's own shipped code, not Skia's or SDL's; the tests stay out.

**Negative:**

- Pins have to be bumped constantly (Dependabot pull requests).
- Scorecard scores lower for branch protection, code review and the one tag-pinned action; the score is "an
  indication of the posture, not a grade" (`SECURITY.md`).
- CodeQL needs Skia from the Skia job's vcpkg cache; a cold cache rebuilds it (120-minute limit).

**Neutral:**

- Repository settings (private vulnerability reporting, Dependabot alerts and security updates, the ruleset,
  Pages) are set with `gh api` by `.github/scripts/configure-repository.sh`, not in the diff.
- Recorded in PR #3, PR #4, PR #34, the comments in `.github/workflows/build.yml`, `codeql.yml`, `scorecard.yml`,
  `release.yml` and `.github/dependabot.yml`, and `SECURITY.md`.
