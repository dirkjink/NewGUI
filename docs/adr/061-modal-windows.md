# ADR-061: Modal windows without platform parents

**Status:** Accepted  
**Date:** 2026-11-24  
**Deciders:** Maintainer  
**Related:** ADR-059 (BAlert::Go(), the first modal window), ADR-053 (window looks and feels), ADR-074 (windows
without an app_server), ADR-076 (the modal native file dialog)

## Context

In Haiku the app_server enforces modality: while a window with a modal feel is shown, the other windows of the
application (or of a subset, or of all applications) take no input. NewGUI has no app_server; its windows are
platform windows created through SDL3. Platforms offer parent/child windows for dialogs, but SDL destroys child
windows together with their parent, and a window's lifetime in NewGUI is that of its looper.

Alternatives:

1. Platform parent/child windows.
2. Modality implemented by `BWindow` itself.

## Decision

`BWindow` implements modality itself (option 2). "Kein Elternfenster bei der Plattform: SDL zerstört Kindfenster mit
ihrem Elternfenster, und das passt nicht zu den Lebenszeiten der Looper." (PR #70)

- `BWindowFeel::ModalApp` (`B_MODAL_APP_WINDOW_FEEL`), with a constructor taking the feel and
  `SetFeel()`/`Feel()`.
- While a modal window is shown, the application's other windows refuse mouse and keyboard input.
- With several modal windows, the most recently shown one takes the input, as a stack.
- A click on a blocked window, or its activation, raises the modal one: `BWindow::Activate()` and
  `PlatformWindow::Activate()`, under SDL `SDL_RaiseWindow()`.
- `B_MODAL_WINDOW` maps to a bordered window without a title bar and `ModalApp`.

Later extensions (PR #209) keep the mechanism: `ModalSubset` blocks only the windows of its subset (the shown
modal windows are checked from the most recent; the first that applies takes the input), and `ModalAll` acts as
`ModalApp` and additionally stays above all windows.

## Consequences

**Positive:**

- Window lifetimes stay those of their loopers; closing one window never destroys another.
- Modality works the same on every platform and in the headless test platform.

**Negative:**

- To the platform, a modal window is an independent top-level window; blocking input is entirely NewGUI's work.
- `ModalAll` cannot block other programs, as Haiku's does (PR #209).

**Neutral:**

- A modal `BFilePanel` is modal to the window whose thread calls `Show()` (PR #83); because it shows the
  system's native dialog, it passes that window to the platform as the dialog's parent (`FilePanel.cpp`).
- Recorded in PR #70, PR #83 and PR #209, and in overview section 4.2.
