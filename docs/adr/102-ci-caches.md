# ADR-102: vcpkg caches in CI

**Status:** Accepted  
**Date:** 2026-11-27  
**Deciders:** Maintainer  
**Related:** ADR-095 (vcpkg at the pinned baseline), ADR-097 (the jobs whose duration this sets)

## Context

Every CI job with vcpkg builds the dependencies from source unless they come from a cache; for the Skia jobs that is
10 to 15 minutes or more. The first setup used `actions/cache` with an exact key per job. It failed in two ways
(PR #133):

- vcpkg built the ports with the runner's CMake and hashed its version into every package (`vcpkg_abi_info.txt`).
  GitHub rolled out two macOS images with different CMake versions; every run on the other image found no package
  and rebuilt all 26, taking about 20 of the 25 to 30 minutes of the macOS jobs.
- An exact key hit meant `actions/cache` saved nothing, so newly built packages never reached the cache.

Later, jobs that share a `cache-key` blocked each other's saves (PR #134), and vcpkg's own download of its tools
(CMake, Ninja) from GitHub's releases failed with code 618, which vcpkg does not retry ("Not a transient network
error"), aborting jobs at configure time (PR #231).

## Decision

**The binary cache is keyed independently of the runner image, restored by prefix and saved per job; vcpkg and its
tools come from a cache of their own per system.**

- **Image-independent hashes:** `setup-vcpkg` sets `VCPKG_FORCE_DOWNLOADED_BINARIES=1`, so vcpkg builds the ports
  with its own CMake, pinned by the baseline.
- **Restore only, by prefix:** `setup-vcpkg` uses `actions/cache/restore` with prefix keys
  `vcpkg2-<os>-<cache-key>-<hash of vcpkg.json>-…`, so it always gets the newest state. The prefix `vcpkg2-` retires
  the caches with the old hashes.
- **Save per job, only when something was built:** the composite action `save-vcpkg` follows the install step with
  `if: always()` in every job with vcpkg (build, CodeQL, docs, release, fuzz), so a red build or test keeps its new
  packages. The save key adds the run and `github.job`; restoring stays on the shared prefix, and since every saved
  state holds everything restored plus the new packages, the cache only grows.
- **Tools per system:** the vcpkg program and `downloads/tools` are restored from a cache keyed
  `vcpkg-programs-<os>-<arch>-<baseline>`, saved only after a successful job. Without a hit, the bootstrap runs only
  if the program is missing, and it and `vcpkg fetch cmake`/`ninja` are tried up to three times; on Windows the
  bootstrap runs in PowerShell.

One cache per job for the tools was rejected: all jobs of a system need the same tools, and the repository's caches
already took 9969 MB of 10 GB (5.4 GB of them CodeQL).

## Consequences

**Positive:**

- Runs find their packages on every runner image; Skia is built once and then restored.
- A single failed download of a tool no longer aborts a job.

**Negative:**

- Changing the scheme invalidates all caches: the first run after #133 and after #231 rebuilt everything.
- The binary cache only grows, inside a repository limit of 10 GB shared with CodeQL.
- Concurrent jobs of one system log "Unable to reserve cache" info lines when saving the tools.

**Neutral:**

- Jobs that need the same packages share a `cache-key` on purpose (the dependency scan, CodeQL and the docs build
  use the Skia job's `skia-gcc-13` with the same compiler).
- Recorded in PR #133, PR #134, PR #231 and the comments in `.github/actions/setup-vcpkg/action.yml` and
  `.github/actions/save-vcpkg/action.yml`.

## History

- PR #3 and PR #4 (2026-11-22) cached vcpkg's binary packages with `actions/cache` under an exact key; PR #133
  (2026-11-27) replaced that, PR #134 (the same day) added the job to the save key, PR #231 (2026-11-30) added the
  tools cache.
