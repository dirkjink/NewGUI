# ADR-086: PDF export and printing

**Status:** Accepted  
**Date:** 2026-11-26  
**Deciders:** Maintainer  
**Related:** ADR-028 (Skia), ADR-025 (the DisplayList printed), ADR-085 (the own SVG backend), ADR-059 (Go() never
blocks), ADR-075 (libcups at run time)

## Context

Haiku prints with `BPrintJob`: configure the page and the job in dialogs that block and return a status, draw views
into pages, spool and commit. NewGUI's drawings are DisplayLists that can be replayed into any target. The
specification (19.4, 2026-11-22) names Skia's PDF document as the optional basis for such a print function; the
system print paths differ per OS (CUPS on Linux, BSD and macOS, GDI on Windows).

Alternatives recorded:

1. For the dialogs, **native print dialogs** — not chosen; PR #124 builds own windows "as decided", and the sources
   give no further reason. Haiku's **blocking calls returning a status** — not followed.
2. For PDF, the sources record no alternative to Skia; for this path E1–E3 of the SVG backend do not apply, Skia
   decides how text and clipping appear.

## Decision

### PDF through Skia (PR #121)

- Skia gets its feature `pdf`, without new dependencies. `gfx::PdfDocument` (`ngui_skia`) writes pages of any size
  in points; `Draw(list, area, position, pointsPerPixel)` places a list, by default `kPdfPointsPerPixel` = 0.75
  (96 logical pixels per inch). `gfx::PdfExportBackend`/`gfx::ExportPdf()` export one page.
- Drawn as vectors; the edges of rule A1 lie on a 576 dpi grid (8 per point, 6 per pixel at 96 dpi), so page sizes
  in whole points stay exact and pixel edges stay sharp. Clip regions are set as paths, because regions ignore the
  page matrix. Text in embedded, searchable fonts; images lossless (Deflate), without libjpeg.
- No creation date, so equal content gives equal bytes; pages are at most 14400 pt.
- `BWindow::Record()` and `BView::Record()` re-record a window or view like `Snapshot()` for export and printing.

### BPrintJob over a print service (PR #122)

- The core has `BPrintJob` after Haiku (`BeginJob()`, `DrawView()`, new `DrawList()`, `SpoolPage()`, `CommitJob()`,
  `CancelJob()`, paper and printable rectangles in points) and the interface `BPrintService` with
  `Default()`/`SetDefault()`, but no service of its own.
- Deviations: errors as `std::expected`, `BPrintSettings` instead of a `BMessage`, no `PrinterType()`, pages outside
  First/LastPage are not discarded.
- `SkiaPrintService` (`ngui_skia`) offers the printer `"PDF"` writing to `BPrintSettings::file` (everywhere, the
  default without other printers); CUPS with libcups loaded on demand, a job being the PDF as `application/pdf`; and
  Windows GDI, where Skia rasterises pages at the printer resolution, at most 300 dpi, for `StretchDIBits`.

### Dialogs as own asynchronous windows (PR #124)

`ConfigPage(done)` and `ConfigJob(done)` open own NewGUI windows, modal to the application, and return at once with
the window's messenger. OK applies the settings and calls `done(true)` on the window's thread; cancel or close calls
`done(false)`, exactly once. Since the window sets the settings on its thread, they live locked in shared state and
`Settings()` returns a copy.

## Consequences

**Positive:**

- Screen, PDF and printer draw the same DisplayList; PDF output is deterministic and searchable.
- Printing needs no build dependency on CUPS, and the print path is testable through a fake libcups and the PDF
  printer.

**Negative:**

- PDF and printing need `ngui_skia`, even for applications whose windows draw with Blend2D.
- Windows prints raster pages, not vectors.
- Skia is built without RTTI, so `SkWStream` cannot be subclassed: the document is built in memory and copied to the
  `std::ostream`; the fuzz build of `ngui_skia` runs without UBSan's `vptr` check.
- The dialogs deviate from Haiku's blocking calls; their labels are English.

**Neutral:**

- Overview 25.1 lists that the print dialogs are own windows while the file dialog comes from the system.
- Recorded in spec 19.4, overview chapter 19, PR #121, PR #122 and PR #124.
