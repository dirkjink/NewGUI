# ADR-136: Skia and libdbus without expat

**Status:** Accepted  
**Date:** 2026-12-16  
**Deciders:** Maintainer  
**Related:** ADR-096 (expat as the largest ballast, corrected by this ADR), ADR-099 (the scan and its expat
exceptions, which this ADR removes), ADR-028 (Skia as the target backend), ADR-075 (libdbus loaded at run time),
ADR-132 (an overlay port patterned the same way)

## Context

expat came into the dependency tree through two registry ports, as a required dependency of each:

| Port | What needs expat | What NewGUI uses |
|---|---|---|
| `skia` | `SkXMLParser` and `SkDOM`, the SVG writer (`SkSVGCanvas`), the Android font manager's parser, XMP metadata of gain maps, the `svg` module | none of them: NewGUI draws SVG icons with lunasvg (ADR-069) and has no SVG export through Skia |
| `dbus` | `dbus-daemon`, which reads its configuration files with expat | the headers and libdbus of the tests; at run time the system's libdbus (ADR-075) |

No program of NewGUI contained an expat function (`nm`), yet expat was in the SBOM. Every expat advisory without a
fixed release made the vulnerability scan fail until it was assessed: eight exceptions from PR #19 to PR #230, the
ninth on 2026-12-16 (CVE-2026-154165, PR #422), each the same reasoning (ADR-099).

ADR-096 took it that expat "could only go with a Skia without expat, which the vcpkg port does not offer". The port
does not offer it as a feature, but Skia does: its GN option `skia_use_expat` (default on) switches off everything
in the table above. libdbus's CMake build requires expat without an option; its meson build has
`-Dmessage_bus=false`, which builds libdbus and the tools without the daemon and without expat.

## Decision

**Skia and libdbus are built without expat, from two overlay ports**: the baseline's ports with one change each.

- **`vcpkg-ports/skia`** (Skia 148, port version 2): `skia_use_expat=false`; expat is gone from the port's
  dependencies and from its required externals.
- **`vcpkg-ports/dbus`** (dbus 1.16.4, port version 1): the patch `no-message-bus.patch` adds the CMake option
  `DBUS_ENABLE_MESSAGE_BUS` (default on, as meson's `message_bus`), which skips `bus/` and `find_package(EXPAT)`;
  the port sets it off, installs no `dbus-daemon` and no `session.conf`, and has no expat dependency.
- **Everything else unchanged:** sources, patches and the other options are the baseline's.
- **The format check skips `vcpkg-ports/`** (as codespell already does): the Skia port carries the registry's
  example sources, which the port installs.
- **The expat exceptions go:** `osv-scanner.toml` loses its expat entries; expat is not in the SBOM any more.
- **Exit:** a port goes once the registry's port offers building without expat (a feature for Skia, the option for
  dbus) and the baseline has it.

## Consequences

**Positive:**

- expat is out of the dependency tree, the SBOM and the scan: no more triage of its advisories, which came weekly.
- A Skia function that parses XML can no longer creep into a program unnoticed: it does not exist in the build.
- Skia and libdbus build a little faster.

**Negative:**

- Two more ports to carry across baseline updates, and the Skia port is large (14 patches, its own CMake
  helpers). A Skia update in the registry reaches NewGUI only through this directory.
- Skia's SVG writer, XML parser and `svg` module are unavailable. Using one later means turning expat back on.
- The vcpkg tree has no `dbus-daemon`; the CI keeps using the system's `dbus-run-session`.

**Neutral:**

- Applications that use NewGUI's overlay ports (Beezer does) lose expat with the same change.
- Recorded in `vcpkg-ports/README.md`, the feature overview (24.2) and PR #423.
