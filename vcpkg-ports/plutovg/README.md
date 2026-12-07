# Overlay port: plutovg

The `plutovg` port of the vcpkg baseline (`builtin-baseline` in
`vcpkg.json`; plutovg 1.3.3), unchanged except for the patches below.
`vcpkg-configuration.json` puts `vcpkg-ports/` before the baseline, so every
preset, the CI and the fuzz workflow build plutovg from this port; lunasvg
(`vcpkg-ports/lunasvg`) draws with it. The port version is 1, so the build can
tell it apart from the baseline's (2 since the second patch).

`portfile.cmake` is the baseline's, plus the `PATCHES` list of
`vcpkg_from_github()`. Drop the overlay once plutovg releases fixes for all
patches and the baseline has that release; then delete this directory.

## Patches

### `far-coordinates.patch`

**Problem:** Coordinates far outside the surface hang the rasterizer where
`long` has 32 bits (Windows) and are undefined behaviour everywhere. An SVG
icon of a few hundred bytes reaches them with a clip path or a mask:

```svg
<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">
  <clipPath id="c"><path d="M0 0L1e30 0L0 1e30z"/></clipPath>
  <rect width="16" height="16" clip-path="url(#c)"/>
</svg>
```

NewGUI refuses icons whose content reaches more than 65 536 pixels out of
the bitmap (`LunaSvgRenderer::Render()`), but it measures lunasvg's bounding
box, which leaves out the content of clip paths and masks.

**Cause:** `source/plutovg-rasterize.c` converts the transformed points to
26.6 fixed point with `FT_COORD(x) = (PVG_FT_Pos)(roundf(x * 64))`, without a
bound; so are the stroke width (`ftWidth`) and the miter limit (16.16).
`PVG_FT_Pos` is `long`.

- A value beyond `long` makes the conversion undefined. On x86-64 it gives
  `LONG_MIN`, and the shape above draws nothing.
- With a 32-bit `long`, the rasterizer's sub-pixel arithmetic (24.8, and
  products of it) overflows from about 8 million pixels on. The fuzz target
  `VectorIcon` found a line to x 23 333 330 that hung it on Windows.

**Fix:** Before the conversion, coordinates and half the stroke width are
clamped to ±2^20 pixels, and NaN is taken as 0. The miter limit is clamped
to 2^14, and NaN becomes 4, SVG's default. The clamp only changes content
beyond 2^20 pixels, which NewGUI refuses anyway outside clip paths and
masks. Clamped clip edges keep the visible part of a far clip close to its
true shape. Values within the bounds are converted as before, to the same
bits.

**Measured** with plutovg built in a copy whose `long` types are `int`
(Windows' LLP64), with UBSan, on fills, strokes, clips and wide mitered
strokes:
- Without the patch, signed overflows begin between 1e6 and 8e6 pixels.
- With the patch, nothing is reported up to 1e30, infinity and NaN. The
  pixels for coordinates up to 1e6 are identical with and without it.

**Found by:** NewGUI's defect analysis of 2026-11-30, finding 18
(`docs/assessment/`).

**Regression tests:**
- `IconUtilsTest.FarClipPathsAndMasksAreDrawnClamped` draws a clip path and
  a mask reaching 1e30. Without the patch nothing is drawn (Linux) or the
  test hangs (Windows).
- The fuzz corpus has both SVGs
  (`libngui/fuzz/corpus/libngui.svg.VectorIcon.fuzz/far-clip-path.bin`,
  `far-mask.bin`); the test `libngui.svg.VectorIcon.fuzz` draws them in every test
  run.

**Upstream:** Not fixed in plutovg 1.3.3 (the latest release), nor in `main`
as of 2026-12-01 (`FT_COORD` unchanged). Reported as
[sammycage/plutovg#99](https://github.com/sammycage/plutovg/issues/99)
(2026-11-24, open): the hang where `long` has 32 bits.

### `font-cache-lock.patch`

**Problem:** On macOS the lock of a font face's glyph cache did nothing.
lunasvg draws an icon's `<text>` with plutovg's fonts, and NewGUI renders
icons on every window's thread (`LunaSvgRenderer::Render()` is thread-safe
by its documentation). Two threads drawing such text at once could corrupt
the cache.

**Cause:** `source/plutovg-font.c` takes a `CRITICAL_SECTION` on Windows and
C11's `mtx_t` where `<threads.h>` exists (`HAVE_THREADS_H` from
`check_include_file()`); otherwise `plutovg_mutex_t` is an `int` and
locking does nothing. Apple's SDK has no `<threads.h>`.

**Fix:** Where neither applies on a POSIX system (`__unix__` or
`__APPLE__`), a recursive `pthread_mutex_t`, as recursive as the `mtx_t`.
Windows and systems with C11 threads (Linux) are unchanged.

**Found by:** NewGUI's defect analysis of 2026-11-30, open question Q5
(`docs/assessment/`). The macOS CI checked that the SDK has no
`<threads.h>`.

**Upstream:** Not fixed in plutovg 1.3.3, nor in `main` as of 2026-12-01; not
reported yet.

## Not patched

### Dashed strokes: [sammycage/plutovg#98](https://github.com/sammycage/plutovg/issues/98)

**Problem:** plutovg makes every dash a sub-path of its own before anything
is clipped to the canvas. A long line with short dashes in a tiny SVG takes
gigabytes of memory and minutes of CPU, even on a canvas of 10 × 10 pixels;
when an allocation fails, the process crashes (SIGSEGV). Found by the fuzz
target `libngui.svg.VectorIcon.fuzz`.

**Not a patch, a workaround:** `LunaSvgRenderer` draws every dashed stroke
solid (`stroke-dasharray:none !important`); icons need no dashes. So the
port needs no patch for it.

**Upstream:** Reported as #98 (2026-11-24, open).
