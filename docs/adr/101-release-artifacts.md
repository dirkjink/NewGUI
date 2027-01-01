# ADR-101: Release artifacts: source archive, SBOM and provenance

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-098 (reproducible builds), ADR-099 (the SBOM), ADR-100 (pinned
actions), ADR-095 (vcpkg, through which consumers build the archive)

## Context

A release needs artifacts that consumers can trust and check. NewGUI is a C++ library: consumers build it
themselves, through a vcpkg port or a package build. Provenance (who built an artifact from which source) should
hold for every copy of an artifact, not only for the one the workflow uploaded. The template project sets an
`outputTimestamp` in the release commit to make its artifacts reproducible; the sources record no other
alternatives.

## Decision

**The published artifact is the reproducible source archive, attached to the GitHub release together with the SBOM
and a signed SLSA provenance** (`.github/workflows/release.yml`, `CONVENTIONS.md` 8.4): "For a C++ library the
source archive is the published artifact - a vcpkg port or a package build downloads it."

- **Trigger:** pushing the tag `vX.Y.Z` on a merged commit of `main`. The workflow creates the release as a draft and
  attaches the assets; a maintainer publishes it. `workflow_dispatch` on the tag repeats a failed run while the release is
  a draft. (Until 2026-12-22 publishing the release triggered the workflow, which uploaded afterwards. With immutable
  releases, on in the repository, GitHub refuses that: the look's v1.0.0 got no assets.)
- **Version check:** `CMakeLists.txt` (`project(... VERSION x.y.z)`) and `vcpkg.json` (`version-semver`) must name the
  tag's version, set in a version commit by pull request; a pre-release tag `vX.Y.Z-rc.N` releases `X.Y.Z`.
- **Source archive** `newgui-<version>.tar.gz`: `git archive --format=tar --prefix=newgui-<version>/ | gzip -9n`
  with `SOURCE_DATE_EPOCH` from the tagged commit, built twice and compared with `cmp`.
- **SBOM** `newgui-<version>.spdx.json`, built like the one of the dependency scan.
- **Provenance** `newgui-<version>.intoto.jsonl` from `actions/attest` (SLSA build level 2), signed keyless with
  Sigstore. A job of its own signs: the job that builds the assets has no token that can. (Until 2027-01-01
  `slsa-github-generator` signed it, at level 3. That project was archived in December 2026 and gets no more fixes;
  the template changed too, its rule REL-7. Releases up to v0.1.0 are still verified with `slsa-verifier`.)
- **No manual timestamp**, unlike the template: "All timestamps come from the tagged commit."

Anyone can rebuild and verify:

```sh
git archive --format=tar --prefix=newgui-X.Y.Z/ vX.Y.Z | gzip -9n | sha256sum
gh release download vX.Y.Z --pattern '*.tar.gz' --output - | sha256sum
gh attestation verify newgui-X.Y.Z.tar.gz --repo dirkjink/NewGUI --source-ref refs/tags/vX.Y.Z
```

## Consequences

**Positive:**

- Because the archive is reproducible, "the provenance verifies every copy, not only this one".
- The provenance is what Scorecard's Signed-Releases check looks for.
- No timestamp has to be maintained by hand.

**Negative:**

- No prebuilt binaries: every consumer compiles NewGUI and its dependencies.
- Level 2 instead of 3: build and signature belong to one workflow. Level 3 would need the build in a reusable
  workflow of its own.
- The workflow can only be tested with a real release; the probe pre-release `v0.1.0-rc.1` (2026-11-22) was made
  for that.

**Neutral:**

- Asset names carry the tag's full version: the pre-release has `newgui-0.1.0-rc.1.tar.gz`; PR #271 (2026-12-02) added
  this to `CONVENTIONS.md` 8.4, which names `newgui-X.Y.Z.tar.gz` for a final release.
- Recorded in PR #7, `CONVENTIONS.md` 8.4, the header and comments of `.github/workflows/release.yml` and
  `SECURITY.md`.
