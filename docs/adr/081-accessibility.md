# ADR-081: Accessibility through AccessKit-C

**Status:** Accepted  
**Date:** 2026-11-26  
**Deciders:** Maintainer  
**Related:** ADR-001 (the earlier overlay port), ADR-006 (text from assistive technology counts as typing),
ADR-067 (password fields), ADR-082 (scripting, which comes first), ADR-095 (vcpkg), ADR-096 (the second D-Bus stack)

## Context

Blind and visually impaired people use screen readers, which need every program to say what it shows: role, name,
value, states and the actions one can trigger. Haiku has no accessibility. The systems expose different interfaces:
AT-SPI on Linux, UI Automation on Windows, NSAccessibility on macOS. Accessibility is mandatory for many products, in
the EU for example through the European Accessibility Act (`toolkit-gesamtumfang.md`, open point 3).

AccessKit provides the three bridges; its C binding is released as prebuilt libraries of a Rust project. The sources
record no alternative library. The order was decided on 2026-11-26: after scripting and remote control, and within
the work the model first, then the bridge.

## Decision

### Model in the toolkit (PR #108)

- `<ngui/Accessibility.h>`: `AccessibleInfo` (role, name, description, text value, numeric value with range and
  step, states, actions). Roles, states and actions follow AccessKit, so the bridge maps them one to one.
- `BWindow::GetAccessibleTree()` builds a flat `AccessibleTree` shaped like AccessKit's tree updates; a node's ID is
  its view's token. Items that are not views (list, tree, tab and menu entries) get `token × 2^32 + index + 1`
  (PR #110). A password field never has a value.
- Actions arrive as `kAccessibleAction` at the window and run on its thread, so the bridge only sends messages.
- Test kit: `EXPECT_ACCESSIBILITY_SNAPSHOT`, `Driver::PerformAccessibleAction()`, and a lint warning `Unnamed`
  (a warning, so that existing `EXPECT_LINT_CLEAN` tests do not break).

### Bridge (PRs #109, #128)

- **AccessKit-C 0.23.2** (MIT OR Apache-2.0) comes as the vcpkg overlay port `ports/accesskit-c`: it downloads the
  release archive, pins it by SHA512 because the release publishes no checksum, and installs the prebuilt static
  library; no Rust toolchain is needed. vcpkg feature `accessibility`, CMake option `NGUI_WITH_ACCESSKIT`, on in the
  presets `skia` and `docs`.
- The SDL platform keeps one adapter per window (not for popups), created on the main thread while the window is
  hidden, as the Windows adapter demands. On macOS the subclassing adapter attaches to SDL's `NSWindow`.
- `BWindow` passes the tree at the end of an update **only while an assistive technology listens** and the tree
  changed; without a screen reader no tree is built.

### Steps

Model, bridge, entries of lists and menus, announcements and live regions, text with caret and selection, tables
(`toolkit-gesamtumfang.md`, open point 3); macOS once CI built macOS (2026-11-27).

## Consequences

**Positive:**

- Screen readers read and operate NewGUI applications on Linux, Windows and macOS; the Linux path was verified
  against a real AT-SPI bus in a container.
- The model is testable headless, and lint warns about unnamed controls.

**Negative:**

- Dependabot does not update overlay ports: a new AccessKit version means changing version and SHA512 by hand. CodeQL
  and the SBOM jobs must enable the feature.
- On Linux, AccessKit's built-in zbus is a second D-Bus stack beside the system's libdbus (ADR-096).
- The AT-SPI end-to-end check is not part of CI; it needs D-Bus, an AT-SPI bus and an X server. Under Wayland a
  program cannot report its window position.

**Neutral:**

- Recorded in PR #108, PR #109, PR #110, PR #128, `toolkit-gesamtumfang.md` open point 3 and overview chapter 17.

## Addendum: one pending update per window (2026-12-23)

Each update of a window queued a task for the main thread that passed the whole tree on to AccessKit, also when an
earlier task had not run yet. Such a task takes 0.2 ms for 100 nodes, 1.9 ms for 1,000 and 10.5 ms for 5,000 (median on
Linux, assistive technology listening). The task passes on the newest tree in any case, so the ones after it did the
same work for nothing. Now one task is pending per window, as for its frames.
