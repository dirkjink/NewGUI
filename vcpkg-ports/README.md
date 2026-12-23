# Overlay ports

This directory contains vcpkg **overlay ports**: build recipes for libraries that NewGUI needs differently from how
the vcpkg registry provides them. `vcpkg-configuration.json` puts `vcpkg-ports/` in front of the registry. A port here
therefore replaces the registry port of the same name in every preset, in CI and in the fuzz workflow.

There is **no source code of the libraries** here, only `portfile.cmake`, `vcpkg.json` and patches where needed.
vcpkg downloads the sources from the project when building, pinned by SHA512. This keeps the libraries in the SBOM and
in the vulnerability scan (ADR-099), and the CI's binary cache applies (ADR-102). All dependencies come via vcpkg
(ADR-095); there are no Git submodules or copied sources.

| Port | Version | Reason | Patches | ADR |
|---|---|---|---|---|
| [`plutovg`](plutovg/README.md) | 1.3.3, port version 3 | bug fixes, still open upstream | 3 | ADR-001 |
| [`lunasvg`](lunasvg/README.md) | 3.5.0, port version 2 | bug fixes, still open upstream | 2 | ADR-069 |
| [`accesskit-c`](accesskit-c/portfile.cmake) | 0.23.2, port version 1 | no port in the registry | none | ADR-081 |
| [`libunibreak`](libunibreak/libunibreak-config.cmake.in) | 7.0, port version 1 | CMake configuration fixed, still open upstream | none | ADR-132 |
| [`skia`](skia/portfile.cmake) | 148, port version 2 | built without expat | none of its own | ADR-136 |
| [`dbus`](dbus/no-message-bus.patch) | 1.16.4, port version 1 | built without `dbus-daemon` and expat | 1 | ADR-136 |

## `plutovg`

**Why an overlay:** plutovg is the rasterizer with which lunasvg draws the SVG icons. Icons come from files, MIME
data and application resources and are therefore untrusted. The registry version has three bugs: two were found by
NewGUI's defect analysis of 2026-11-30 (`docs/assessment/`), one by the fuzz target `libngui.svg.vector_icon.fuzz`. The
port is the registry's, extended only by the `PATCHES` list.

**Patches:**

- **`far-coordinates.patch`** (finding 18): coordinates far outside the surface, for example in a clip path or a
  mask, make the rasterizer hang on Windows (32-bit `long`). Everywhere they are undefined behavior. Even an icon of a
  few hundred bytes reaches them.
  - The patch clamps coordinates and stroke width to ±2^20 pixels before the fixed-point conversion and the miter
    limit to 2^14; NaN becomes 0 or 4, respectively.
  - Values within the bounds yield the same bits as before.
- **`font-cache-lock.patch`** (open question Q5): without C11 threads, that is on macOS, the glyph cache's lock
  locked nothing; two window threads could corrupt the cache at the same time. The patch uses a recursive
  `pthread_mutex_t` there. Windows and Linux stay unchanged.
- **`bounded-dashes.patch`** (fuzz target `VectorIcon`): plutovg turns every dash of a dashed line into a path of its
  own before anything is clipped. A tiny SVG thus costs gigabytes and crashes.
  - The patch dashes only what is visible and computes in `double` while doing so. If more than 100,000 dashes
    remain, the line is drawn solid, as in Skia.
  - The pixels are the same as or more accurate than before.
  - Until this patch, `LunaSvgRenderer` drew all dashed lines solid.

**Upstream:** not fixed in plutovg 1.3.3 and in `main` (as of 2026-12-01).

- `far-coordinates.patch`: reported as [sammycage/plutovg#99](https://github.com/sammycage/plutovg/issues/99)
  (2026-11-24, open), the patch proposed there as a fix on 2026-12-07.
- `font-cache-lock.patch`: reported as [sammycage/plutovg#100](https://github.com/sammycage/plutovg/issues/100)
  (2026-12-07, open), with the patch as a proposed fix.
- `bounded-dashes.patch`: reported as [sammycage/plutovg#98](https://github.com/sammycage/plutovg/issues/98)
  (2026-11-24, open), the patch proposed there as a fix on 2026-12-07.

## `lunasvg`

**Why an overlay:** lunasvg parses and draws the SVG icons. The fuzz target `libngui.svg.vector_icon.fuzz` found a
hang with Haiku's icons as the seed corpus. The port is the registry's, extended only by the `PATCHES` list.

**Patch:**

- **`unclosed-style-comment.patch`:** an unclosed CSS comment at the second character of a style made
  `Document::loadFromData()` never return. An icon file of 30 bytes thus blocks the thread that draws it. The patch
  lets an open comment run to the end of the text, as in CSS.

A second patch, `bounded-use.patch`, limits what `<use>` elements copy: groups of them that refer to each other
multiplied the elements with every level.

**Upstream:** not fixed in lunasvg 3.5.0 and in `master` (as of 2026-12-22). Both are reported,
each with the patch as a proposed fix: [sammycage/lunasvg#288](https://github.com/sammycage/lunasvg/issues/288)
(2026-12-07, open) and [sammycage/lunasvg#291](https://github.com/sammycage/lunasvg/issues/291) (2026-12-22, open).

## `accesskit-c`

**Why an overlay:** AccessKit connects NewGUI to screen readers: AT-SPI on Linux, UI Automation on Windows,
NSAccessibility on macOS. The vcpkg registry has no port for it.

- **Prebuilt libraries:** AccessKit is a Rust project. Its release ships the C bindings as prebuilt static libraries
  per platform. The port downloads the release archive, checks it by SHA512 (the release publishes no checksum of its
  own) and installs header and library. This way NewGUI needs no Rust toolchain.
- **CMake target:** `unofficial::accesskit-c::accesskit` (file `usage`), in the vcpkg feature `accessibility`.

**Patches:** none; the library stays as the release ships it.

## Maintenance

- **Version and checksum by hand:** Dependabot does not update overlay ports. A new version means: change `version`
  and `SHA512` by hand.
- **When moving the vcpkg baseline:** an overlay port replaces the registry port entirely, including its newer
  version. For skia and dbus, copy the new baseline's port and apply the changes named in their sections again.
  For plutovg and lunasvg, compare the `portfile.cmake` with the one of the new baseline and check
  whether the patches are still needed and still apply.
- **Exit:** as soon as an upstream release makes all patches of a port unnecessary and the baseline contains this
  release, the directory is deleted. NewGUI then uses the registry port again.
- **New overlay port:**
  - the registry's build recipe plus `PATCHES`;
  - a `port-version` above the registry's, so that the build can tell the two apart;
  - a README in the port directory that names, per patch, the problem, cause, fix, regression test and upstream
    status;
  - an ADR and a section in this file.

## `libunibreak`

**Why an overlay:** libunibreak provides the text subsystem with the Unicode boundaries (line breaks, graphemes,
words). The registry port's configuration file sets `LIBUNIBREAK_LIBRARY`, `LIBUNIBREAK_LIBRARIES` and
`LIBUNIBREAK_INCLUDE_DIR` with `PARENT_SCOPE`. But it runs in the scope of the caller of `find_package()`. At the top
level of a project there is no parent scope, and CMake warns three times: "Cannot set …: current scope has no
parent". This affects the standalone builds of `libngui`, its tests and the tools. In the workspace, `libngui` is a
subdirectory; nothing warns there.

**Change:** in `libunibreak-config.cmake.in`, `PARENT_SCOPE` is dropped from the three `set()` calls. Everything else
(sources, `fix_export.patch`, `CMakeLists.txt`, `portfile.cmake`) is the registry's port. There is no patch of the
sources.

**Upstream:** not fixed in the registry port for libunibreak 7.0 (baseline) and 8.0.1 (vcpkg `master`, as of
2026-12-08). Reported as [microsoft/vcpkg#55564](https://github.com/microsoft/vcpkg/issues/55564) (2026-12-08, open),
with the correction as a proposed fix.

**Introduced in:** [#364](https://github.com/dirkjink/NewGUI/pull/364).

## `skia` and `dbus`

**Why an overlay:** expat came in only as a required dependency of the two registry ports, unused by NewGUI, and
every one of its advisories made the vulnerability scan fail until it was assessed (ADR-099, ADR-136). Without
expat it is out of the SBOM.

**`skia`:** the baseline's port with port version 2 and three changes: `skia_use_expat=false` among the GN options
of `portfile.cmake` (marked `NewGUI`), and expat gone from the dependencies in `vcpkg.json` and from
`required_externals` and its `declare_external_from_pkgconfig()` in `portfile.cmake`. This leaves out Skia's XML parser, `SkDOM`, the SVG writer
(`SkSVGCanvas`), the Android font manager's parser, XMP metadata and the `svg` module; NewGUI uses none of them.

**`dbus`:** the baseline's port, plus `no-message-bus.patch` and the option `-DDBUS_ENABLE_MESSAGE_BUS=OFF`. The
patch adds that option to dbus's `CMakeLists.txt` (default on): off, it skips `bus/` (`dbus-daemon`) and
`find_package(EXPAT)`, as `-Dmessage_bus=false` does in dbus's meson build. libdbus and the tools are built as
before; the port no longer installs `dbus-daemon` or `session.conf` and has no expat dependency. The CI runs the
D-Bus tests with the system's `dbus-run-session`.

**Upstream:** the registry's `skia` port has no feature for building without expat; dbus's CMake build has no
option without the daemon (meson has `message_bus`). Neither is reported yet.

