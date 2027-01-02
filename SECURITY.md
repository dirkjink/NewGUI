# Security policy

## Supported versions

NewGUI is in the early design and port phase; there is no release yet. Security fixes go into `main`. From the first release on, only the latest version receives fixes.

## Reporting a vulnerability

Please do **not** report vulnerabilities as a public issue; report them confidentially via
[GitHub Security Advisories](https://github.com/dirkjink/NewGUI/security/advisories/new).

Helpful are:

- a description of the vulnerability and its impact
- the affected version or commit
- steps to reproduce or a proof of concept, if available

An acknowledgment of receipt follows within a few days. Please allow reasonable time for a fix before any disclosure.

## Notes on scope

NewGUI processes data that does not come from the application itself: input from keyboard, mouse and clipboard, images, fonts and serialized DisplayLists. Reports about **memory errors** (overflows, use-after-free, undefined behavior) while processing such data and about **remote control** (specification, section 20.7) are explicitly welcome.

Measures already in place:

- **The code is statically analyzed.** The CodeQL workflow examines the library (C++) and the workflow definitions on every change and weekly. The results are under Security → Code scanning.
- **Dependencies are checked continuously.** The build workflow generates an SBOM (SPDX 2.3) of the shipped vcpkg dependencies and fails if one of them is affected by a vulnerability known in [OSV](https://osv.dev/), on every pull request with code, in the night after a change of `main`, and weekly. The SBOM is attached to every run as an artifact. Dependabot proposes updates of the vcpkg baseline and of the SHA-pinned actions.
- **The build is reproducible.** The same commit and the same compiler yield byte-identical artifacts. The build workflow checks this on every change.
- **The repository's security posture is rated publicly.** The OpenSSF Scorecard badge in the README links to the current rating per check. It is an indication of the posture, not a grade: some checks assume a project with several maintainers and required reviews and necessarily score low with a single maintainer. Deductions accepted on purpose are justified where the decision is made; see the comment on `repo_token` in `.github/workflows/scorecard.yml`.

- **Release assets carry SLSA provenance.** The release workflow builds the source archive and SBOM from the release tag, attaches them to the draft of the GitHub release and adds an SLSA provenance signed with Sigstore (`*.intoto.jsonl`), verifiable with `gh attestation verify`. The source archive is reproducible, so the provenance applies to every rebuilt copy (`docs/RELEASE.md`).

- **Interfaces are fuzzed.** Code that processes data from outside gets a libFuzzer target with its invariants (`CONVENTION.md`, section N6). The Fuzz workflow examines it every night with AddressSanitizer and UndefinedBehaviorSanitizer; every test run replays the checked-in findings. Targets include `Rect` (set operations of rectangles, normalization of rounded rectangles), `Region` (the clip region, checked against a bitmap model), `Gradient` (color computation of linear gradients), `DisplayList` (deserialization of arbitrary bytes, canonical round trip), `Canvas` (arbitrary call sequences; what the canvas records, deserialization must accept) and `Dump` (text and JSON output of arbitrary lists, JSON always well-formed); in addition there are targets for images (PNG, SVG), fonts, translation catalogs, messages, recordings and remote control (all as `*.fuzz.cpp` next to the code, corpora in `libngui/fuzz/corpus/`). The Scorecard check "Fuzzing" looks for libFuzzer targets only if C++ makes up a large share of the repository. Its value therefore follows the language share, not the actual fuzzing. What counts is the history of the Fuzz workflow.

- **Other processes of the same user do not decide how much NewGUI allocates.** Even another program of the same user counts as untrusted where the memory it can make NewGUI allocate is concerned. Remote control reads the first message of a connection that has not yet authenticated with the token only up to 64 KiB; a message announced as larger closes the connection without a reply, before any memory is allocated for it. After the token, the limit of 16 MiB per message applies. Under X11, a drop from another program accepts at most 64 MiB per type, in one piece as well as in parts (INCR); a larger type is missing from the drop, and the transfer is still completed properly.

- **Look plugins are loaded only by those who explicitly want them.** A look plugin is third-party code that runs with the application's privileges. NewGUI loads plugins only when the application calls `LookRegistry::LoadPlugin()` or `LoadPlugins()` or the startup finds the environment variable `NGUI_LOOK_PATH`, never from a default folder. On Windows, `LoadLibraryEx` searches a plugin's dependencies only in its directory and the system directories, not in the current directory or in `PATH`. A plugin built for a different build or a different interface version is rejected.
