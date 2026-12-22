# Overlay port: lunasvg

The `lunasvg` port of the vcpkg baseline (`builtin-baseline` in
`vcpkg.json`; lunasvg 3.5.0), unchanged except for the patches below.
`vcpkg-configuration.json` puts `vcpkg-ports/` before the baseline, so every
preset, the CI and the fuzz workflow build lunasvg from this port. The port
version is 2, so the build can tell it apart from the baseline's.

`portfile.cmake` is the baseline's, plus the `PATCHES` list of
`vcpkg_from_github()`. Drop the overlay once lunasvg releases fixes for all
patches and the baseline has that release; then delete this directory.

## Patches

### `unclosed-style-comment.patch`

**Problem:** `Document::loadFromData()` never returns for an SVG with an
unclosed CSS comment at the second character of a style. The comment can be
in a `<style>` element or in a `style` attribute:

```svg
<svg xmlns="http://www.w3.org/2000/svg"><style>x/*</style></svg>
<svg xmlns="http://www.w3.org/2000/svg"><rect style="x/*"/></svg>
```

An icon file of 30 bytes hangs the application's thread that draws it.

**Cause:** `removeStyleComments()` in `source/svgparser.cpp` erases every
`/* ... */` from a style before parsing it. For an unclosed comment,
`value.find("*/", start + 2)` returns `npos`, and
`value.erase(start, end - start + 2)` erases `npos - start + 2` characters:

- For `start == 1` that length wraps around to 0. Nothing is erased, and the
  loop finds the same `/*` again forever.
- For `start == 0` it erases one character; for any later start it erases to
  the end, which is what the patch does explicitly.

**Fix:** An unclosed comment runs to the end of the text, as CSS reads it:
`value.erase(start)` and the loop ends.

**Found by:** NewGUI's fuzz target `libngui.svg.vector_icon.fuzz`
(`libngui/libngui/svg/vector_icon.fuzz.cpp`), seeded with Haiku's icons
(`libngui/data/icons/haiku/svg/`).

**Regression tests:** The two SVGs above are in the fuzz corpus
(`libngui/fuzz/corpus/libngui.svg.vector_icon.fuzz/unclosed-style-comment.bin`,
`unclosed-inline-comment.bin`); the test `libngui.svg.vector_icon.fuzz` draws them
in every test run. Without the patch the test hangs until its timeout.

**Upstream:** Not fixed in lunasvg 3.5.0 (the latest release) nor in
`master` as of 2026-12-07 (470e78e, `removeStyleComments()` unchanged).
Reported as [sammycage/lunasvg#288](https://github.com/sammycage/lunasvg/issues/288)
(2026-12-07, open), with this patch as the suggested fix.

### `bounded-use.patch`

**Problem:** Loading and drawing an SVG of a few hundred bytes takes minutes
and gigabytes if groups of `<use>` elements refer to each other:

```svg
<g id="a"><rect width="1" height="1"/></g>
<g id="b"><use href="#a"/><use href="#a"/><!-- eight more --></g>
<g id="c"><use href="#b"/><use href="#b"/><!-- eight more --></g>
```

**Cause:** `SVGUseElement::build()` copies the element it refers to, and the
`<use>` elements in the copy copy theirs. With ten in a group, every level
multiplies the elements by ten. Only a `<use>` inside the element it refers to
is refused.

**Fix:** All `<use>` elements of a document together copy at most 100,000
elements. A `<use>` beyond that draws nothing.

**Regression test:** `SvgCursorTest.UseElementsThatMultiplyAreLimited`.

**Upstream:** Not fixed in lunasvg 3.5.0 nor in `master` as of 2026-12-22
(470e78e). Reported as
[sammycage/lunasvg#291](https://github.com/sammycage/lunasvg/issues/291)
(2026-12-22, open), with this patch as the suggested fix.
