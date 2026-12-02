# ADR-017: Scope of the Haiku API: what is dropped and what is kept for porting

**Status:** Accepted  
**Date:** 2026-11-22  
**Deciders:** Maintainer  
**Related:** ADR-009 (no compatibility promise), ADR-041 (BBitmap without an app_server), ADR-076 (paths instead
of the Storage Kit), ADR-082 (scripting, which returns as a module of its own)

## Context

Without a compatibility promise (ADR-009), each part of Haiku's API needs a decision: port it, drop it, or keep a
cheap stand-in so that Haiku code still compiles. The size estimate of 2026-11-22 (`toolkit-gesamtumfang.md`
section 2) measured that archiving, scripting and ABI functions make up about 3,400 of 47,122 lines (about 7 %)
of Haiku's view, window, controls, containers, lists, menus and TextView; with the archive constructors and the
detours through `BString`, `BList` and `status_t`, roughly 8–10 %.

The sources record no alternatives for the individual cuts and no reason for leaving out the 48/64-bit and YUV
colour spaces.

## Decision

**Dropped completely** (`CONVENTIONS.md` section 3, rule 7): archiving (`Archive`, `Instantiate`, constructors
from archive messages), replicants, `_Reserved*` slots, `Perform()` hooks and the other means of binary
compatibility with BeOS (overview 25.1, "Speichern von Objekten"). Scripting is not dropped with them; it comes
back bundled as module M25 (ADR-082).

**`BBitmap` colour spaces** (PR #77, overview 13.1): RGB32, RGBA32, RGB24, RGB16, RGB15, RGBA15, Gray8, Gray1
and the big-endian variants, with conversion between them. **Not supported:** CMAP8 ("needs the system
palette"), the 48- and 64-bit spaces and YUV.

**Kept only for porting** (overview 25.2), "so that Haiku source compiles unchanged"; each is small:

- **Placeholders without effect**, e.g. `BWindow::Flush()`/`Sync()` (there is no app_server),
  `BWindow::IsOffscreenWindow()` always `false`, `BMessenger::IsTargetLocal()` always `true` (only targets in the
  process), `BLocker::Lock()` always returning `true`, `BViewFlag::FullUpdateOnResize`,
  `BSlider::SetSnoozeAmount()`, `BFilePanel::SetHideWhenDone()`.
- **Legacy formats**: BeOS R5 cursor data (68 bytes, 16 × 16 at 1 bit), the 15- and 16-bit and big-endian pixel
  formats with Haiku's conversions (`ColorConversion.cpp`), `BUnicodeBlock` with Haiku's 71 constants,
  `BFontSpacing::Bitmap` and `Fixed`, the Haiku system palette grid in `BColorControl`.
- **Haiku's breadth beside better ways**: `BFont`'s per-character measuring functions (no kerning) and
  `BWindowType` with `SetType()` work, but new code should use `StringWidth()`/`TextLayout` and
  `SetLook()`/`SetFeel()`.

## Consequences

**Positive:**

- The API carries no binary-compatibility devices and no object serialization of views.
- Haiku code that uses the placeholders or legacy formats compiles and runs.

**Negative:**

- No replicants: parts of one program cannot be embedded in another.
- Image data in CMAP8, 48/64-bit or YUV cannot be loaded into a `BBitmap`.
- Placeholders silently do nothing, which a ported program may not expect.

**Neutral:**

- A system palette now exists as `BSystemPalette` (PR #172), but CMAP8 is still not a `BBitmap` colour space.
- Recorded in `CONVENTIONS.md` section 3 rule 7, `toolkit-gesamtumfang.md` section 2, the overview 13.1, 25.1 and
  25.2, and PR #77.

## History

- The size estimate of 2026-11-22 (section 3) listed Picture, PrintJob, DecorInfo and Icon among the parts "not
  ported". Later decisions brought NewGUI's own forms of them: BPicture as a DisplayList (ADR-040), printing
  (ADR-086), window frames from Haiku's decorators (ADR-053) and icons as SVG (ADR-068).
