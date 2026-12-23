# ADR-075: System libraries loaded at runtime

**Status:** Accepted  
**Date:** 2026-11-25  
**Last updated:** 2026-12-23  
**Deciders:** Maintainer  
**Related:** ADR-095 (dependencies through vcpkg), ADR-096 (accepted overlaps), ADR-044 (system fonts),
ADR-076 (the file dialogs that need D-Bus), ADR-078 (XDND), ADR-079 (notifications), ADR-086 (CUPS)

## Context

Several features need libraries that belong to the user's system rather than to the application: D-Bus for the
xdg-desktop-portal and for notifications, fontconfig for system fonts, CUPS for printing, Xlib and libXcursor for
XDND, restacking and drag cursors. Taken as vcpkg packages, they would become build dependencies, would be linked,
and would bring their own configuration: a fontconfig from vcpkg would look for its configuration in the vcpkg
directory instead of `/etc/fonts`. D-Bus is licensed AFL-2.1 or GPL-2.0-or-later.

Alternatives recorded:

1. **fontconfig as a vcpkg package** — rejected for the configuration reason above (PR #86).
2. **Load the system's library at run time** — chosen.

The sources record no alternatives for the other libraries.

## Decision

These libraries are **loaded with `dlopen` at run time** and are not needed to build:

| Library | Loaded by | For | At build time |
|---|---|---|---|
| `libdbus-1.so.3` | SDL; NewGUI's `Dbus.cpp` | portal (file dialogs, colour scheme), notifications, accent colour | headers only, from vcpkg's `dbus` without `systemd` |
| `libfontconfig.so.1` | `FontconfigSource.cpp` | fallback fonts and the list of system fonts | nothing: about twenty functions declared by hand from the stable ABI |
| libcups | `CupsPrinters.cpp`, on first use | printers and print jobs | nothing |
| `libX11.so.6`, `libXcursor.so.1` | `X11DragDrop.cpp` | XDND, restacking, drag cursors | headers only |
| `libwayland-client.so.0`; `libXext.so.6` with `libX11.so.6` | `linux_input_shape.cpp` | the part of a window that takes the mouse, on Wayland and on X11 | headers only |

On Windows, DirectWrite, OLE, GDI and `Shell_NotifyIcon` come from the system. When a library is missing, its
feature is missing: without a session bus notifications report `NotSupported`, without CUPS only the PDF printer
exists.

## Consequences

**Positive:**

- No build dependency and no link dependency: the demo does not link libdbus (`ldd`), so the D-Bus licence only
  concerns headers at compile time (PR #84).
- The user's own configuration applies, for example fontconfig's aliases and preferences in `/etc/fonts`.

**Negative:**

- vcpkg still builds libdbus for its headers. Until ADR-136 it built the whole libdbus with expat, so expat
  appeared in the SBOM and its vulnerabilities had to be assessed (overview 24.2).
- Hand-declared ABIs must match the system library; for CUPS the emulated libcups 2 ABI was checked against a real
  `cupsd` (PR #122).
- fontconfig is never unloaded, because only `FcFini()` frees its global state and a library must not call it;
  `tests/lsan.supp` suppresses the state under AddressSanitizer.
- With accessibility, a second D-Bus stack (zbus inside AccessKit) is unavoidable (ADR-096).

**Neutral:**

- Overview 24.2 listed the runtime-loaded libraries without libX11 and said libdbus is loaded by SDL "for the
  portal and the notifications"; PR #271 (2026-12-02) corrected it: SDL loads libdbus for the portal, NewGUI itself for
  notifications and the accent colour.
- Recorded in overview 24.2 ("Loaded at run time, not through vcpkg", "Deliberately avoided"), PR #84, PR #86,
  PR #122, PR #136, PR #139 and PR #175.
