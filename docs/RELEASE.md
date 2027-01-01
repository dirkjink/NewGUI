# Releases

A release is the whole workspace at a tag `vX.Y.Z`. The workflow
`.github/workflows/release.yml` drafts the GitHub release with three assets:
the source archive, the SBOM and a signed SLSA provenance. The SBOM lists
the shipped dependencies: the vcpkg manifest with the features `text`,
`svg`, `skia`, `blend2d`, `sdl3` and `accessibility`, without `tests` and
`bench`. For a C++
workspace the source archive is the published artifact: a vcpkg port or a
package build downloads it.

## Making a release

1. **Version commit** (by pull request): set the workspace version in the
   top-level `CMakeLists.txt`, `project(NewGUI VERSION X.Y.Z ...)`,
   and in `vcpkg.json` (`version-semver`). The release workflow stops if
   either does not match the tag; a pre-release
   tag `vX.Y.Z-rc.N` releases the version `X.Y.Z`. The packages keep their
   own versions in their `project()` calls; raise them when their API
   changes. While the major version is 0, the minor version is the
   compatibility level: the installed package configuration declares
   `SameMinorVersion` and the shared libraries have the soname
   `libngui.so.0.<minor>`; from 1.0 `SameMajorVersion` and the major
   version alone (ADR-142).
2. **Tag** the merged commit in `main`:
   `git tag vX.Y.Z <commit> && git push origin vX.Y.Z`. The workflow builds
   from the tag and creates a **draft** of the release with:
   - `newgui-X.Y.Z.tar.gz`, the source archive: `git archive` of the
     workspace (NewGUI has no submodules),
   - `newgui-X.Y.Z.spdx.json`, the SBOM ([VCPKG.md](VCPKG.md#sbom-and-vulnerability-scan)),
   - `newgui-X.Y.Z.intoto.jsonl`, the SLSA provenance of both,
     signed via Sigstore by `actions/attest`.

   The job that builds the assets, vcpkg's ports included, has no write
   access; a job of its own uploads them, after checking that their
   digests are those the provenance names.

   The names carry the full version of the tag without `v`, for a
   pre-release e.g. `newgui-0.1.0-rc.1.tar.gz`; so does the prefix
   inside the archive. A failed run is repeated on the tag
   (`gh workflow run release.yml --ref vX.Y.Z`); it replaces the draft's
   archive and SBOM with identical bytes, and the provenance with a new one
   for them.
3. **Publish the draft** once its files and notes are right:
   `gh release edit vX.Y.Z --draft=false`. Releases are immutable in this
   repository: from then on GitHub accepts no more files, and the tag's name
   is used up, even if the release is deleted.

## Reproducibility

All timestamps come from the tagged commit (`SOURCE_DATE_EPOCH`), and the
workflow builds the archive twice and compares the bytes. Every copy of the
source archive can be rebuilt and checked against the release asset:

```sh
git archive --format=tar --prefix=newgui-X.Y.Z/ vX.Y.Z | gzip -9n | sha256sum
gh release download vX.Y.Z --pattern '*.tar.gz' --output - | sha256sum
```

## Verifying the provenance

With the [GitHub CLI](https://cli.github.com/):

```sh
gh attestation verify newgui-X.Y.Z.tar.gz \
  --repo dirkjink/NewGUI --source-ref refs/tags/vX.Y.Z
```

This asks GitHub for the provenance, which is stored in the repository as
well. With `--bundle newgui-X.Y.Z.intoto.jsonl` it takes the release asset
instead.

[actions/attest](https://github.com/actions/attest), GitHub's own action,
signs it
([REL-7](https://dirkjink.github.io/cmake-canonical/spec/release/#rel-7)).
That gives SLSA build level 2. The jobs are separate, so the build cannot
sign, but they belong to one workflow; level 3 would need the build in a
reusable workflow of its own.

Up to v0.1.0, the SLSA generator signed the provenance, at level 3; the
project was archived in December 2026. Those releases are verified with
[slsa-verifier](https://github.com/slsa-framework/slsa-verifier):

```sh
slsa-verifier verify-artifact newgui-0.1.0.tar.gz \
  --provenance-path newgui-0.1.0.intoto.jsonl \
  --source-uri github.com/dirkjink/NewGUI --source-tag v0.1.0
```
