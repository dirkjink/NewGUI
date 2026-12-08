# ADR-076: Native file dialogs and paths instead of entry_ref

**Status:** Accepted  
**Date:** 2026-11-25  
**Deciders:** Maintainer  
**Related:** ADR-072 (the SDL platform), ADR-075 (libdbus at run time), ADR-078 (drops from other programs),
ADR-023 (drops pass the message filters), ADR-087 (dialog placeholders in the headless platform)

## Context

On Haiku, `BFilePanel` is Haiku's own panel, and files travel as `entry_ref`s of the Storage Kit: in file panel
results, in drops and in `B_REFS_RECEIVED`. NewGUI does not port the Storage Kit, Tracker or Haiku's file panel.
Files reach an application in three ways: from a file dialog, dropped from another program, and handed over by the
system (opening a document in the Finder, dropping it on the Dock icon). The scope estimate of 2026-11-22 planned
"file and message dialogs of SDL3" for the platform.

Alternatives recorded:

1. **An own panel in Haiku's style** — not built; PR #83 records "as decided, no own Haiku-style panel" without a
   reason.
2. **The system's dialog** — chosen.
3. For Linux: **zenity only** (the first version, because SDL was built without D-Bus) — replaced by the
   xdg-desktop-portal in PR #84.

## Decision

### Files are UTF-8 paths

Files travel as UTF-8 path strings, "since the Storage Kit is not ported" (PR #82): drops of files arrive as
`kSimpleData` with `"paths"`, dropped text as `kMimeData` with `"text/plain"`, an open panel's result as
`kRefsReceived` with `"paths"`, a save panel's as `kSaveRequested` with `"directory"` and `"name"`.

### BFilePanel shows the system's dialog (PRs #83, #84)

- Haiku's API stays (mode, target, start folder, node flavours, multiple selection, message, modality,
  `hideWhenDone`); it shows the dialog through the asynchronous `Platform::ShowFileDialog(spec, done)`, in SDL
  `SDL_ShowFileDialogWithProperties()`. Without a platform with dialogs, `Show()` returns `NotSupported`.
- Linux uses the xdg-desktop-portal: SDL's `dbus` feature is on (without systemd), and SDL tries the portal, then
  zenity; without both the panel answers `kCancel` with `"error"`.
- New: `SetTitle()`; `AddFilter("Images", "png;jpg")` and `ClearFilters()` replace `BRefFilter`, because native
  dialogs know no filter function.
- `Show()` refuses a filter whose pattern is not `*` or a list of extensions (`InvalidArgument`). SDL takes only
  those and otherwise shows no dialog, reporting it only to the callback, so the panel answered a silent
  `kCancel` with `"error"`; the headless platform took any pattern. Found in Beezer, whose "New" passed
  `"*.zip"` and opened no dialog.
- Dropped, because native dialogs cannot provide them: `Window()`, `BRefFilter`, `SelectionChanged()`,
  `WasHidden()`, `Rewind()`/`GetNextSelectedRef()`.
- Messages as from Haiku's `TFilePanel`, followed by `kCancel` with `"old_what"` and `"source"`. After `Hide()` the
  result is discarded, since a program cannot close a system dialog.

### Files from the system (PR #205)

`BApplication::RefsReceived()` is the hook for `kRefsReceived`. SDL reports files the system hands over as a drop
without a window; the application collects their `kDropFile` paths and sends itself `kRefsReceived` at
`kDropComplete`, so message filters apply.

## Consequences

**Positive:**

- Users get the dialog they know: the system's own on Windows and macOS, the desktop's (GNOME's under GNOME) on
  Linux.
- One representation of files across dialogs, drops and system hand-overs, filterable like any message.

**Negative:**

- Parts of Haiku's API are gone, and `SetHideWhenDone()` is kept only for the API: system dialogs always close.
- With D-Bus, SDL also uses other portal services (screensaver inhibition, system settings).
- Host dialogs are not tested: the headless platform answers with a placeholder (spec 20.10). The Finder/Dock path
  needs a registered bundle and is not tested automatically.

**Neutral:**

- Listed as deviations in overview 25.1 ("File system API", "Haiku's applications").
- Recorded in PR #82, PR #83, PR #84, PR #205 and overview sections 14.2 and 25.1.
