# ADR-090: Snapshot API and layout checks

**Status:** Accepted  
**Date:** 2026-11-25  
**Deciders:** Maintainer  
**Related:** ADR-089 (the comparisons the snapshots feed), ADR-087 (the headless test kit), ADR-025 (the
DisplayList that is re-rendered), ADR-041 (BBitmap as the image type), ADR-057 (popups as surfaces of the window)

## Context

Tests of controls and applications need pictures of windows and views, and checks that catch broken layouts
(overlaps, cut-off labels, too-small controls) across scales and translations. Specification 19.1 distinguishes
three levels of screenshot:

1. **Re-render:** draw the window's current DisplayList into an offscreen CPU surface.
2. **Displayed frame:** take the frame last presented, by GPU readback if needed.
3. **Whole screen:** the operating system's means (xdg-desktop-portal, X11, Windows, macOS).

Level 3 needs user consent under Wayland and is outside NewGUI's control. The specification sketched its own image
type (`Image`) as the result.

## Decision

**Re-rendering is the default; the displayed frame is optional; whole-screen captures are out of scope.**

- **`BWindow::Snapshot(options)`** re-renders the window into a `BBitmap` (`B_RGBA32`) and returns
  `std::future<std::expected<BBitmap, Error>>`. It may be called from any thread (also through the window's
  `BMessenger`) and runs on the window thread via `RunOnLooper()`; a closed window yields `NotFound`.
  `BView::Snapshot()` works on the window thread; `BWindow::CaptureFrame()` returns the last shown frame (level 2).
- **Rules S1–S4** (spec 19.1): pending layout and invalidations are processed first (S1); with the window's backend
  and scale the image is bit-identical to what the CPU window shows (S2); open menus and tooltips are laid over only
  on request (`includePopups`, S3); PNG comes from the backend's encoder (`EncodePng()`, Skia's `SkPngEncoder`, S4).
- **`BBitmap` instead of an own image type:** "That fits Haiku and belongs to the core"; `Image` exists only in the
  test kit. The options struct is `BSnapshotOptions`, with a "B" so it does not clash with `test::SnapshotOptions`.
- **Layout snapshot:** `LayoutText(window)` prints the view tree (class without namespace, name, frame);
  `EXPECT_LAYOUT_SNAPSHOT` compares it with a reference (backend "layout").
- **Layout lint:** `Lint(window, options)` reports overlapping visible siblings, truncated text, views below their
  minimum size and views beyond their parent or window as errors, and a tab order against reading order as a
  warning; views can be excluded by name or path. `LintMatrix()` repeats this per configuration on a fresh headless
  application; `DefaultLintMatrix()` is 1x, 1.5x, 2x and pseudo-localisation.
- **Truncation comes from the text system itself**, as the specification asks: `TextSystem::ReportTruncation()` is
  called where text is cut (`BStringView`, `BStatusBar`, `BMenuItem`, `BFont`, the BeOS look's compatibility layer)
  and goes to a per-thread observer, so the virtual `TextSystem` interface stays unchanged.

## Consequences

**Positive:**

- Snapshots work for hidden or minimised windows, at any scale, deterministically and without GPU readback.
- A snapshot shows a consistent state, and the image is what the user sees on the CPU path.
- Cut-off labels in longer translations are found automatically (pseudo-localisation in the default matrix).

**Negative:**

- The host's window frame and the mouse pointer are never in the picture; GPU deviations are visible only through
  `CaptureFrame()` and conformance stage G, not through `Snapshot()`.
- The lint redraws each view separately to attribute truncation reports, then invalidates all views.

**Neutral:**

- A view that truncates text is not reported again as too small; both findings share a cause.
- Spec 19.1 S4 named a small embedded library (e.g. `stb_image_write`) as fallback when no backend encodes PNG, and
  showed `std::future<Image>`. The code has no fallback (`EncodePng()` returns `NotSupported` for a backend without
  an encoder) and returns `BBitmap` as decided in PR #94; PR #271 (2026-12-02) corrected 19.1 to match.
- Recorded in PR #94, PR #95 and specification 19.1, 20.5 and 20.6.
