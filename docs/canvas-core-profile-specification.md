# Specification: Replaceable Canvas Layer – Core Profile

| | |
|---|---|
| **Status** | Draft 0.7 (0.2: BeOS look as the first port; 0.3: replaceable looks; 0.4: Skia instead of ImGui as the first backend, Blend2D as the second; 0.5: export, screenshots and test kit; 0.6: no BeAPI compatibility, compatibility layer internal only; 0.7: namespace `ngui`, C++23, MIT, port phase per CONVENTION.md) |
| **Date** | 2026-11-22 |
| **As of** | 2026-12-02, continuously updated. Phases 1 to 4, G and the blocks after them are implemented; all open points in section 24 are decided. Section 23 (size estimate) and appendix A (rejected ImGui backend) are planning state and stay in place for traceability. What the library can do today is described in the [feature overview](feature-overview.md). |
| **Basis** | Analysis of the Haiku source tree (commit `b1d497bb69`): `src/kits/interface/HaikuControlLook.cpp`, `src/add-ons/control_look/FlatControlLook`, `src/add-ons/control_look/BeControlLook`, plus samples from the rest of the Interface Kit |
| **Provenance** | Created with AI assistance. Not suitable as a contribution to the Haiku project (see `AGENTS.md` in the Haiku repository). |

The keywords **MUST**, **MUST NOT**, **SHOULD** and **MAY** are to be read as described in RFC 2119.

---

## Contents

1. Purpose and scope
2. Terms
3. Architecture overview
4. Basic conventions
5. Data types
6. Canvas API (core profile)
7. Clipping model
8. Paint and gradients
9. Images
10. Text interface
11. DisplayList
12. Backend interface and capabilities
13. Skia backend
14. Blend2D backend
15. Dump backend
16. Extended profile
17. Converting Haiku's drawing code
18. ControlLook interface and replaceable looks
19. Export and screenshots
20. Test kit for applications
21. Test strategy and conformance
22. Data basis
23. Size estimate in lines of code
24. Open points

Appendix A: Rejected alternative – ImGui backend

---

## 1. Purpose and scope

This specification describes a drawing layer ("canvas") for a UI toolkit whose architecture follows Haiku's Interface Kit: windows as loopers, views in a retained tree, constraint layout and a replaceable ControlLook. The goal is to make the **renderer replaceable**. The first implementation is a **Skia backend**, first with a CPU raster surface, later with GPU. A second, small backend based on **Blend2D** serves as independent proof of replaceability. A backend based on Dear ImGui was considered and rejected (appendix A). Views and ControlLook stay unchanged whenever the backend changes.

The **core profile** is the set of operations that *every* backend MUST support completely. It is cut so that the three existing Haiku ControlLooks (Haiku, Flat, Be) can be mapped onto it, with a single documented exception (`B_OP_INVERT`, section 16).

**Order of the looks:** The **BeOS look** (`BeControlLook`) is ported first, then the Haiku look (`HaikuControlLook`). The reasons:

- `BeControlLook` derives directly from `BControlLook` and is self-contained. `FlatControlLook`, by contrast, requires `HaikuControlLook`.
- It uses **no gradients** and consists mostly of axis-aligned lines and rectangles. For these primitives section 21 requires pixel identity. This makes it the best fit for proving that the backends are replaceable.
- Its AA geometry is limited to radio buttons and arrow triangles (section 22). Deviations between backends can therefore be narrowed down clearly.

**Order of the renderers:** Skia with CPU raster (phase 1), Blend2D as the second backend (phase 2), Skia with GPU surface (phase G, possible at any time from phase 1 on).

The phases and conformance levels are described in sections 21.4 and 23.3.

**Principle K1: No compatibility with BeAPI or Haiku.** Neither source nor binary compatibility is a goal. The public API is a modern C++ API in **C++23** (without modules) under the **MIT license**: half-open rectangles, the namespace `ngui` (finally without the `B` prefix, see K4), type-safe enumerations, `std::expected` instead of `status_t`, clear ownership through smart pointers, no archiving, no `_Reserved` slots or `Perform` hooks. Across window boundaries, work is done with messages only.

- **Conceptual closeness:** The split into classes, hooks (`attached_to_window`, `draw`, `mouse_down`, `frame_resized` …), well-chosen method names (`frame()`, `bounds()`, `invalidate()`) and algorithms follow Haiku. This lets Haiku code be carried over method by method without any promise of compatibility.
- **Compatibility only internally and selectively:** where it supports the 1:1 ports of Haiku's drawing code, which are converted to the canvas (section 17).
- **Provenance:** Haiku code taken over verbatim (e.g. layout engine, region, ControlLooks) keeps its MIT copyright notices.
- **Stability:** From version 1.0 on, semantic versioning applies to the source API. A stable ABI is not promised (cf. 18.6).
- **K4: Port phase.** Until the first public release, Haiku's coding guidelines apply to names and formatting, including the `B` prefix for ported classes. The code already lives in the namespace `ngui` (e.g. `ngui::BWindow`). Rules on semantics and API shape (half-open rectangles, `std::expected`, ownership rules, messages instead of locking from outside, `enum class`) apply from the start. Before the release, names and conventions are switched over mechanically to the target form: those of the template cmake-canonical ([ADR-134](adr/134-names-of-the-template.md), [`CONVENTION.md`](https://github.com/dirkjink/NewGUI/blob/main/CONVENTION.md)).
- **K5: Same name only for the same meaning.** A Haiku name is used only for an element whose behavior matches the original. If the semantics change, there is a new name, e.g. `ngui::gfx::Rect` instead of `BRect` or `ngui::look::ControlLook` instead of `BControlLook`.
- **Names in the code examples** of this specification are those of the template, as in the code (ADR-134): `Window`, `View`, `Canvas`, `ControlLook`, `DrawContext` …

**Not covered** by this specification:
- the text subsystem (font management, shaping, metrics, line breaking). Only the `GlyphRun` interface is specified here, section 10.
- window management, event handling, layout
- accessibility
- screenshots at the operating-system level (whole screen with window frames, see 19.1)

## 2. Terms

| Term | Meaning |
|---|---|
| **Canvas** | The recording API that views and ControlLook draw against. It executes nothing; it produces a DisplayList. |
| **DisplayList** | An immutable, renderer-independent sequence of drawing operations |
| **Backend** | A component that renders DisplayLists onto a surface (Skia, Blend2D, Dump) |
| **Export backend** | A component that translates a DisplayList into a file format (e.g. SVG) without rasterizing (section 19) |
| **Headless** | Operation without a screen and window system; windows exist only virtually (section 20.2) |
| **Surface** | A render target, typically the GPU buffer of a native window or an offscreen texture |
| **Core profile** | Mandatory scope for all backends |
| **Extended profile** | Optional capabilities that are queried through `Caps` |
| **Logical pixel** | The coordinate unit of the canvas, independent of the screen's pixel density |
| **Device pixel** | A physical pixel of the surface: `device = logical × scale` |
| **Paint** | The style parameters of a single drawing operation |

## 3. Architecture overview

```
 ┌──────────────────────────────────────────────────────────────────┐
 │ View / ControlLook                                               │
 │                                                                  │
 └───────────────┬──────────────────────────────────────────────────┘
                 │ Canvas API (section 6)
 ┌───────────────▼──────────────┐     ┌──────────────────────────────┐
 │ Canvas frontend              │◄────│ Text subsystem → GlyphRun    │
 │  state stack, translation,   │     └──────────────────────────────┘
 │  clip region, recording      │
 └───────────────┬──────────────┘
                 │ DisplayList (immutable, reference-counted)
 ┌───────────────▼──────────────────────────────────────────────────┐
 │ Backend interface (section 12)                                   │
 ├──────────────────────┬──────────────────┬────────────────────────┤
 │ Skia backend         │ Blend2D backend  │ Dump backend           │
 │  CPU raster (ph. 1)  │  (proof C1×)     │  (tests, debugging)    │
 │  GPU (phase G)       │                  │                        │
 ├──────────────────────┴──────────────────┴────────────────────────┤
 │ CPU presenter: pixels → native window (part of M11)              │
 │ Export: SVG backend; offscreen surfaces for screenshots (19)     │
 └──────────────────────────────────────────────────────────────────┘
```

**Binding rules:**

- **R1:** Above the backend interface, types, headers and macros of a rendering library (Skia, Blend2D …) MUST NOT be visible. This also applies to `SkPaint`, `SkRect`, `SkFont`, `BLContext`, `BLPath` etc.
- **R2:** Views draw exclusively through the canvas. Direct access to a backend is not permitted.
- **R3:** Fallbacks for unsupported extended operations belong in the canvas frontend or in the caller, not in the backend. A backend MUST implement the core profile completely and MAY report `false` in `Caps` for extended operations it does not support.

## 4. Basic conventions

### 4.1 Coordinates

- Coordinates are `float` in logical pixels. The origin is at the top left; the y axis points down.
- Rectangles are **half-open**: `Rect{x0, y0, x1, y1}` covers `[x0, x1) × [y0, y1)`. A rectangle with `x1 <= x0` or `y1 <= y0` is empty, and operations on it have no effect.
- The center of pixel `(i, j)` is at `(i + 0.5, j + 0.5)`.
- **Deviation from Haiku:** `BRect` is inclusive (`BRect(0,0,9,9)` denotes 10 × 10 pixels). Code ported from Haiku is converted (section 17). The canvas itself knows no inclusive rectangles.

### 4.2 Pixel density

- Every surface has a scale factor `scale > 0`, e.g. 1.0, 1.5 or 2.0. It is **not** part of the DisplayList's transformation; the backend applies it when rendering.
- DisplayLists are independent of the scale factor. The same list MAY be rendered on surfaces with different `scale`.

### 4.3 Color and blending

- Colors are `Color{r, g, b, a}` as `float` in the range `[0, 1]`, **not premultiplied**, sRGB-encoded.
- Internally and for images, backends work with premultiplied alpha.
- The core profile has exactly one blend mode: **SrcOver** (Porter-Duff). Mixing takes place in the sRGB-encoded space, that is, gamma-naive. This matches the behavior of Haiku and that of Skia without an assigned color space. Linear blending is available on request for all windows (`Application::set_blending(gfx::extension::Blending::linear)`, `NGUI_BLENDING=linear`) on backends with `Caps::linear_blending`; icons always blend linearly (decided in 24.1).

### 4.4 Rasterization and antialiasing

- **A1:** Axis-aligned rectangles, rectangle frames and axis-aligned lines are rasterized **without antialiasing**. Their edges are rounded to whole device pixels after scaling (`floor(v + 0.5)`).
- **A2:** All other geometries (ellipses, arcs, rounded corners, diagonal lines, polygons) are rasterized with antialiasing if `Paint::antialias` (default `true`) is set.
- **A3:** An axis-aligned line of width `w` between `p0` and `p1` covers the rectangle that results from widening the segment perpendicularly by `w/2` on both sides. In the lengthwise direction, the cap determines the extension (`butt`: none, `square`: `w/2`).

Background: The bevel frames of the Haiku looks consist of 1 px wide lines in alternating colors. With antialiasing they would become blurry.

## 5. Data types

```cpp
namespace ngui::gfx {

struct Point { float x, y; };
struct Size  { float w, h; };
struct Rect  { float x0, y0, x1, y1; };             // half-open
struct Color { float r, g, b, a; };                 // sRGB, not premultiplied

struct Radii { float tl, tr, br, bl; };             // radius per corner, >= 0
struct RRect { Rect rect; Radii radii; };           // radii are limited to min(w,h)/2

struct Line  { Point p0, p1; Color color; };        // for draw_lines

using ImageHandle = uint32_t;                       // 0 = invalid
using FontId      = uint32_t;

} // namespace ngui::gfx
```

- `RRect`: If the sum of two adjacent radii is larger than the length of the edge in question, all radii are reduced proportionally (as in CSS or Skia).
- All types are POD and trivially copyable. This is a prerequisite for the DisplayList (section 11).

## 6. Canvas API (core profile)

```cpp
class Canvas {
public:
    explicit Canvas(Rect bounds);                    // bounds of the view to be recorded

    // State
    void save();
    void restore();
    void translate(float dx, float dy);

    // Clipping (section 7)
    void clip_rect(const Rect& r);
    void clip_out_rect(const Rect& r);

    // Filling
    void fill_rect(const Rect& r, const Paint& p);
    void fill_rrect(const RRect& rr, const Paint& p);
    void fill_ring(const RRect& outer, const RRect& inner, const Paint& p);
    void fill_ellipse(const Rect& r, const Paint& p);
    void fill_convex_polygon(std::span<const Point> pts, const Paint& p);

    // Stroking
    void stroke_rect(const Rect& r, const Paint& p);
    void stroke_rrect(const RRect& rr, const Paint& p);
    void stroke_polyline(std::span<const Point> pts, bool closed, const Paint& p);
    void stroke_arc(const Rect& oval, float start_deg, float sweep_deg, const Paint& p);
    void draw_lines(std::span<const Line> lines, float width, Paint::Cap cap);

    // Images and text
    void draw_image(ImageHandle img, const Rect& src, const Rect& dst, float alpha = 1.0f);
    void draw_glyph_run(const GlyphRun& run, Point origin, const Paint& p);

    // Nesting
    void draw_list(const DisplayListRef& child, Point offset);

    DisplayListRef finish();                         // the canvas is unusable afterwards
};
```

### 6.1 Semantics of the operations

| Operation | Semantics |
|---|---|
| `save`/`restore` | Saves or restores: translation, clip region and text turn. A `restore` without a matching `save` is a programming error (assertion). `finish()` closes open `save`s implicitly. |
| `translate` | Shifts all following coordinates. The effect is cumulative. The core profile has **no** scaling and no rotation. |
| `set_text_turn` | Extended profile (section 16): Turns the following glyph runs by a quarter turn (`QuarterTurn`: 0°, 90°, 180°, 270° clockwise) around a pivot; replaces an earlier turn. The run's origin is turned around the pivot, the glyphs around the origin. Other operations and the clip are not turned. |
| `fill_rect` | Fills the half-open rectangle according to rule A1 |
| `fill_rrect` | Fills the rounded rectangle. The corners are quarter ellipses with the semi-axes `radius × radius`. |
| `fill_ring` | Fills the area between `outer` and `inner`. `inner` MUST lie completely within `outer`; otherwise the result is undefined. Typical case: frames 1–2 px wide around rounded controls. |
| `fill_ellipse` | Fills the ellipse inscribed in `r` |
| `fill_convex_polygon` | Fills a convex polygon (≥ 3 points, any order). For non-convex input the result is undefined; a check takes place only in debug builds. |
| `stroke_rect` | Draws the frame **inside** `r` with width `p.stroke_width`, so that the outer edge is flush with `r`. (Deviation from Skia, which strokes centered. The Skia backend corrects this by insetting by `w/2`.) |
| `stroke_rrect` | like `stroke_rect`; the frame lies inside |
| `stroke_polyline` | centered stroke with `stroke_width`, `cap` and `join` from the paint |
| `stroke_arc` | Arc on the ellipse inscribed in `oval`. Angles in degrees, 0° at 3 o'clock, positive **clockwise** (y down). |
| `draw_lines` | Draws independent lines, each in its own color. There are no joins between the lines. Axis-aligned lines follow rule A3. |
| `draw_image` | Draws the section `src` of the image (in image pixels) scaled to `dst`. `src` may begin and end between pixels, which are sampled, not rounded; what of it lies outside the image is not drawn, and `dst` shrinks accordingly. `alpha` is applied multiplicatively. Filtering: at size 1:1 *nearest*, otherwise *linear*. |
| `draw_glyph_run` | see section 10 |
| `draw_list` | Inserts another DisplayList at the position `offset`, under the current clip. Recursion through cycles is not permitted. |

### 6.2 Error behavior

- Invalid input (NaN, negative widths, too few points for a polygon) causes the operation to be **discarded** and counted (`discarded_operations()`). In debug builds there is also a warning. The behavior is deterministic and does not depend on the backend.
- Empty input (an empty rectangle, an empty path, no lines) has no effect and is not counted; neither is a call after `finish()`, which does nothing.
- The canvas throws no exceptions.

## 7. Clipping model

- The clip state is a **region of axis-aligned rectangles in whole logical coordinates**. It is kept as a sorted, disjoint list of rectangles, modeled on Haiku's `BRegion` (banding).
- `clip_rect(r)`: `clip := clip ∩ round(r)`
- `clip_out_rect(r)`: `clip := clip \ round(r)`
- `round()` rounds each edge to the nearest integer (`floor(v + 0.5)`) **after** applying the current translation.
- The initial value is the canvas's `bounds` rectangle.
- The region is **computed in the frontend** and written into the DisplayList together with each drawing operation. This is done efficiently as a reference to a clip table, see 11.2. Backends do not need to master set operations on regions. They only get a finished list of rectangles.
- If the clip region is empty, the frontend discards all following drawing operations up to the matching `restore`.

Clipping by paths is **not** part of the core profile (section 16); rounded rectangles are, since 2026-12-02, in the form of 7.1.

### 7.1 Rounded clip

- `clip_rrect(rr)`: `clip := clip ∩ rr`. The frontend cuts the region to the rounded bounds of the rectangle (`round(rr.rect)`) and remembers the rounded rectangle (normalized, after translation) for all following operations up to the matching `restore`; several of them intersect.
- In the DisplayList, the rounded rectangles belong to the clip table entry (11.2): the region's rectangles and, usually none, rounded rectangles (`DisplayList::clip_shapes()`). A backend draws each operation within its region **and** within all its rounded rectangles.
- **Edges:** A backend clips to the rounded rectangles smoothly (Skia, PDF, SVG export), or it takes the pixels whose center lies in the rounded rectangle (Blend2D, which clips only to rectangles).
- The rounded clip is needed for the content of a window in a frame with round corners (18.16).

## 8. Paint and gradients

```cpp
struct GradientStop { float offset; Color color; };  // offset in [0, 1], ascending

struct LinearGradient {
    Point p0, p1;                                     // in canvas coordinates (before translation)
    std::array<GradientStop, 4> stops;
    uint8_t count;                                    // 2..4
};

struct Paint {
    Color color{0, 0, 0, 1};
    std::optional<LinearGradient> gradient;           // if set, color is ignored
    float stroke_width = 1.0f;
    enum class Cap  : uint8_t { butt, round, square } cap  = Cap::butt;
    enum class Join : uint8_t { miter, round, bevel } join = Join::miter;
    bool antialias = true;                            // see 4.4, A2
};
```

- **Gradients:** The core profile has only **linear** gradients with 2–4 stops. The color at point `q` results from `t = clamp(dot(q − p0, p1 − p0) / |p1 − p0|², 0, 1)` and piecewise linear interpolation between the stops. Interpolation is done **not premultiplied** in the sRGB-encoded space.
- A gradient MAY be combined with every fill and stroke operation, except `draw_lines` (which has colors per line) and `draw_image`.
- `p0 == p1` causes the color of the last stop to be used.
- Conversion of the Haiku offsets: `offset = haikuOffset / 255.0f`. The observed patterns are `{0, 1}` and `{0, 0.518, 0.533, 1}` (Glossy).

## 9. Images

- Images are created through `Backend::create_image(const PixelData&)` and freed with `release_image`. `PixelData` supplies RGBA8, not premultiplied and sRGB-encoded; the backend converts internally.
- `ImageHandle`s are unique **across the frontend**. A registry module maps them to the resources of the respective backend, so that a change of backend requires no changes to views.
- Bitmaps with a color key (Haiku's `B_TRANSPARENT_COLOR` with `B_OP_OVER`) MUST be converted to alpha on import. There are no color-key semantics at runtime.
- A DisplayList holds references to the images it uses. An image is freed only when no list refers to it anymore.

## 10. Text interface

```cpp
struct GlyphRun {
    FontId                     font;       // assigned by the text subsystem
    float                      size_px;    // font size in logical pixels
    std::span<const uint32_t>  glyphs;     // glyph indices of the font file (not code points!)
    std::span<const Point>     positions;  // baseline positions relative to origin

    // optional: source text and cluster mapping (for export, tests, later accessibility)
    std::string_view           text;       // UTF-8, empty = not present
    std::span<const uint32_t>  clusters;   // per glyph the byte offset in text; empty or glyphs.size() entries
};
```

- The glyph run is passed **fully shaped**. Shaping, BiDi, kerning, line breaking and truncation (`TextSystem::truncate()`) are handled by the text subsystem.
- All backends MUST use the same font files that the text subsystem provides through `FontId`. A backend MUST NOT compute its own metrics.
- In the core profile, text is drawn only in a **solid color**. A gradient in the paint is ignored by `draw_glyph_run`.
- When copying into the DisplayList, the spans are copied. The caller therefore does not need to keep them alive any longer.
- **`text` and `clusters` are optional.** Render backends MUST ignore them. Export backends (section 19) and the test kit (section 20) MAY use them, e.g. for selectable text in SVG or for checks on text content.
- The text subsystem SHOULD fill both fields by default. A canvas option (`Canvas::set_record_glyph_text(false)`) allows leaving them out to save memory.
- If `clusters` are present, they MUST be monotonic (for right-to-left text: monotonically decreasing) and point to valid boundaries of UTF-8 characters.

## 11. DisplayList

### 11.1 Properties

- **Immutable** after `Canvas::finish()`.
- **Reference-counted** (`DisplayListRef`, corresponds to `std::shared_ptr<const DisplayList>`).
- **Thread-neutral:** A list is recorded in one thread (the window looper) and MAY be rendered in another (the render thread). It contains no pointers to mutable external data.
- **Self-contained:** Arrays (points, lines, glyphs) lie inline in the list. External resources are addressed only through reference-counted handles (images, sublists, fonts).

### 11.2 Structure

```
DisplayList
 ├─ header      { magic, version, bounds, opCount, clipCount }
 ├─ clipTable   [ ClipRegion { rectCount, rects[] } … ]     // deduplicated
 ├─ opStream    [ OpHeader { uint16 opcode, uint16 flags, uint32 size, uint32 clipIndex }
 │                payload (POD, 4-byte aligned) … ]
 └─ resources   [ ImageHandle…, DisplayListRef…, FontId… ]  // for reference counting
```

- Translations are **applied to the coordinates** in the frontend. The opStream therefore contains only absolute coordinates in the list's space, and `save`, `restore` and `translate` do not appear there.
- Each operation refers to an entry of the clip table. Consecutive operations with the same region share this entry.
- Opcodes in the core profile: `fill_rect`, `fill_rrect`, `fill_ring`, `fill_ellipse`, `fill_convex_polygon`, `stroke_rect`, `stroke_rrect`, `stroke_polyline`, `stroke_arc`, `draw_lines`, `draw_image`, `draw_glyph_run`, `draw_list`.
- Unknown opcodes (e.g. from the extended profile on a backend without support) are skipped via `size`.
- `flags` is reserved for the extended profile. So far it is used only by `draw_glyph_run`: bits 0 and 1 carry the run's `QuarterTurn`, bits 2 to 15 the width of the fake bold in 1/16 pixel (0 to 1023.9375). For all other opcodes it is 0.

### 11.3 Serialization

- The binary form matches the memory layout (little endian, versioned). This makes it suitable for remote rendering and for snapshots in tests. Version 2 (2026-12-02) has, in each clip table entry after the rectangles, the count and the rounded rectangles (7.1); version 1 is no longer read.
- The dump backend (section 15) produces a deterministic text form from it.

### 11.4 Caching

- Each view holds its last DisplayList. An `invalidate()` discards only the list of that view.
- A window's list is created by nesting (`draw_list`) the view lists along the view tree and is reassembled for every frame. This is cheap because only references are copied.

## 12. Backend interface and capabilities

```cpp
struct Caps {
    // Core: always true, for documentation only
    bool core = true;
    // Surface kinds (13.3)
    bool gpu_surfaces      = false;
    // Extended (section 16)
    bool bezier_paths      = false;
    bool concave_polygons  = false;
    bool linear_blending   = false;  // Blending::linear (24.1)
};

enum class Blending : uint8_t { encoded, linear };  // 4.3, 24.1

enum class SurfaceKind : uint8_t { cpu_raster, gpu };

class Backend {
public:
    virtual ~Backend() = default;
    virtual Caps         capabilities() const = 0;

    virtual ImageHandle  create_image(const PixelData&) = 0;        // thread-safe
    virtual void         release_image(ImageHandle) = 0;            // thread-safe
    virtual bool         add_font(FontId, std::span<const std::byte> font_file,
                                 uint32_t face_index = 0);           // thread-safe, default false
    virtual std::expected<std::vector<std::byte>, Error>
                         encode_png(const PixelData&);              // thread-safe, S4 (19.1)
    virtual void         set_blending(Blending);                    // render thread only, 24.1

    virtual SurfaceRef   create_window_surface(const NativeWindow&, SurfaceKind) = 0; // render thread only
    virtual SurfaceRef   create_offscreen_surface(Size device, float scale) = 0;      // CPU, for tests
    virtual void         resize_surface(Surface&, Size device, float scale) = 0;

    virtual void         begin_frame(Surface&, Color clear) = 0;    // render thread only
    virtual void         begin_partial_frame(Surface&, Color clear,
                                           std::span<const Rect> damage); // changed areas only (24.12)
    virtual void         render(const DisplayList&, Point offset) = 0;
    virtual void         end_frame(Surface&) = 0;                   // presents
};
```

- A backend MUST implement all operations of the core profile and pass the conformance tests from section 21.
- A backend MUST skip operations it does not know and MUST NOT crash in doing so.
- `NativeWindow` is a platform abstraction (the native handles that the platform layer supplies via SDL3) and is defined outside this specification.
- CPU surfaces are transferred into the window through the **CPU presenter** of the backend infrastructure (M11). It copies only the changed areas, that is, the union of the invalidated view bounds.
- A backend without GPU support reports `gpu_surfaces = false` and MAY reject `SurfaceKind::gpu`.

## 13. Skia backend

The Skia backend is the **target backend** and is implemented first, initially with a CPU raster surface (13.3).

### 13.1 Mapping of the operations

| Operation | Implementation |
|---|---|
| Clip region | see 13.2 |
| `fill_rect`/`fill_rrect`/`fill_ellipse` | `drawRect`/`drawRRect` (`SkRRect::setRectRadii`)/`drawOval` |
| `fill_ring` | `drawDRRect` |
| `fill_convex_polygon`/`stroke_polyline` | `drawPath`, caps and joins from `SkPaint` |
| `stroke_rect`/`stroke_rrect` | first inset by `w/2` (the frame lies inside, see 6.1), then `drawRect`/`drawRRect` with stroke |
| `stroke_arc` | `drawArc` (the angle convention is identical) |
| `draw_lines` | axis-aligned as `drawRect` (A3), otherwise `drawLine` |
| Gradient | `SkGradientShader::MakeLinear`, interpolation not premultiplied |
| `draw_image` | `drawImageRect` with `SkSamplingOptions` per 6.1 |
| `draw_glyph_run` | see 13.4 |
| Antialiasing | `SkPaint::setAntiAlias` according to rules A1/A2. A1 is additionally secured by rounding to whole device pixels. |

### 13.2 Clipping

- A clip region of one rectangle is set with `clipRect`, one of several with `SkRegion::setRects` and `clipRegion`.
- `clipRegion` expects **device coordinates**. The region's rectangles are therefore first multiplied by `scale` and rounded to whole device pixels like A1 (`floor(v + 0.5)`, 24.2).

### 13.3 Surfaces

- **CPU raster (phase 1):** The surface is a raster surface in N32 format with premultiplied alpha (`SkSurfaces::Raster(SkImageInfo::MakeN32Premul(w, h))`, in older milestones `SkSurface::MakeRaster…`). After `end_frame`, the **CPU presenter** of the backend infrastructure (M11) takes over the pixels and copies the changed areas into the window, e.g. through an SDL texture or a platform blit.
- **Color space:** The surface gets no `SkColorSpace`. Mixing thus takes place in the encoded space, as 4.3 requires.
- **GPU (phase G):** Ganesh (GL, Vulkan, Metal) or Graphite, requested through `SurfaceKind::gpu`. The player and the mapping of the operations stay the same; only creating the surface, the swapchain and the flush differ. **Implemented (2026-11-26):** Ganesh with OpenGL through framebuffer 0 of a GL context that is current on the calling thread (`NativeWindow::gl_proc_address` loads its functions); `end_frame` submits the commands to the GPU, and the platform swaps the buffers. Since SDL3 allows OpenGL only on the main thread, the SDL platform draws GPU windows there: the window hands over its DisplayList (`PlatformWindow::present_list()`), the main thread renders only the newest one and swaps the buffers; `read_shown_frame()` reads what is shown for `Window::capture_frame()` (19.1, level b). For now this is switched on by request (`NGUI_RENDERER=gpu`, `SdlPlatform::set_gpu_rendering()`); without OpenGL, without a backend with GPU surfaces or without a context, the window draws on the CPU. Tested against the CPU reference under Mesa's llvmpipe (EGL pbuffer, `compare_rasterizers()`).
- **Offscreen surfaces** for tests are always CPU raster surfaces and thus deterministic.

### 13.4 Text

- For each `FontId`, an `SkTypeface` is created from **the same font file** that the text subsystem uses (`SkFontMgr::makeFromFile` or `makeFromData`) and cached.
- `SkFont`: size `size_px`, subpixel positioning on, grayscale AA (`Edging::kAntiAlias`).
- Glyph runs are built with `SkTextBlobBuilder::allocRunPos` from glyph IDs and positions.
- **Hinting** is configurable. For the comparison with the Blend2D backend (level C1×), it is aligned in both backends and, when in doubt, switched off (`SkFontHinting::kNone`).

### 13.5 Integration and build

- Skia is obtained as a **prebuilt package**, namely through the vcpkg port `skia` (decided in 24.6); JetBrains `skia-pack`, Aseprite's builds and an own build with `gn`/`ninja` are not used.
- The **milestone** (`m1xx`) is pinned. It is updated only deliberately and only with a complete run of the golden image tests.
- Skia headers appear exclusively in source files of the backend (R1), which gets its own library target (e.g. `ngui-gfx-skia`).
- Compiler settings (C++ standard, RTTI, exceptions, defines such as `SK_GL`/`SK_VULKAN`) MUST match the package's configuration.
- The binary size is several MB. Where the package allows it, unneeded modules are left out (e.g. SVG, Skottie; PDF is needed for export and printing, 19.4 and 24.6).

### 13.6 Capabilities

Skia can provide all capabilities of the extended profile. The backend reports them in `Caps` as soon as they are implemented. `gpu_surfaces` is reported from phase G on.

## 14. Blend2D backend

**Purpose:** a second, independent backend as **proof of replaceability** (level C1×, 21.4) and as a lean CPU reference. It is not a production target. It is kept after phase 2 and secures replaceability in CI (decided in 24.10).

The API names in this section refer to the current Blend2D version and are to be checked when integrating it.

### 14.1 Mapping of the operations

| Operation | Implementation |
|---|---|
| Surface | `BLImage` in format `BL_FORMAT_PRGB32` with a `BLContext`. Handing over to the window is done through the CPU presenter as in 13.3. |
| Clip region | Blend2D only knows clipping to rectangles (`clipToRect`), hence fan-out (14.2) |
| `fill_rect` | `fill_rect` with coordinates rounded to device pixels (A1) |
| `fill_rrect` | with equal radii `fillRoundRect`, otherwise a `BLPath` of lines and elliptical arcs |
| `fill_ring` | a `BLPath` with outer and inner contour, fill rule `BL_FILL_RULE_EVEN_ODD` |
| `fill_ellipse` | `fillEllipse` |
| `fill_convex_polygon` | `fillPolygon` |
| `stroke_rect`/`stroke_rrect` | inset by `w/2`, then `strokeRect`, `strokeRoundRect` or `strokePath` |
| `stroke_polyline` | `strokePolyline` or `strokePath`. Width, caps and joins are set through `setStrokeWidth`, `setStrokeCaps` and `setStrokeJoin`. |
| `stroke_arc` | path with an elliptical arc, then `strokePath`. The angle convention from 6.1 is to be checked. |
| `draw_lines` | axis-aligned as `fill_rect` (A3), otherwise `strokeLine` |
| Gradient | `BLGradient` with `BLLinearGradientValues` and `addStop`. Whether interpolation is premultiplied MUST be checked against section 8. |
| `draw_image` | `blitImage(dstRect, image, srcArea)` with `setGlobalAlpha(alpha)`, filtering per 6.1; for a `src` between pixels `fillRect` with a `BLPattern` of the pixels it touches |
| `draw_glyph_run` | `BLFontFace` from the same font file (`createFromFile`), `BLFont` with `size_px`, `BLGlyphRun` from glyph IDs and positions, then `fillGlyphRun` |
| Antialiasing | Blend2D always rasterizes analytically with AA. A1 is met by rounding to whole device pixels, because integer edges give full coverage. |

### 14.2 Clipping fan-out

- For a clip region of *n* rectangles, the operation is executed *n* times, each with `save()`, `clipToRect()`, drawing and `restore()`.
- For the patterns of the ControlLooks, *n* is usually 1–4. The cost grows linearly with *n*; as measured, Blend2D is slower than Skia from about ten rectangles on. There is no limit (24.7).

### 14.3 Capabilities

Reported are the core profile plus `bezier_paths` and `concave_polygons` (Blend2D draws paths natively). **Not** reported are `linear_blending` and `gpu_surfaces`.

### 14.4 Integration

- Blend2D comes through the vcpkg port `blend2d` (NewGUI's feature `blend2d`, CMake option `LIBNGUI_WITH_BLEND2D`). It brings AsmJit along for the JIT pipelines and is under the zlib license.
- The version is pinned. Before use, how stable the API is has to be checked.

## 15. Dump backend

- Outputs a DisplayList as deterministic text. Coordinates are rounded to 3 decimal places, opcodes appear by name, clip regions are resolved.
- Purpose: snapshot tests without a GPU, and debugging.
- Does not render and does not present.

## 16. Extended profile (not core)

| Capability | Need in the Haiku code | Recommended substitute while it is missing |
|---|---|---|
| Invert (`B_OP_INVERT`, `InvertRect`) | BeControlLook (once, pressed state, `BeControlLook.cpp:2737`), ColumnListView (4), TextView (1) | Highlighting with the highlight color and alpha. In the BeControlLook port, the inverted rectangle is replaced by `fill_rect` with `tint_color(base, B_DARKEN_2_TINT)` at alpha 0.5. This is a deliberate and documented visual deviation. |
| Constant alpha overlay, false bold, glow | HaikuControlLook, glow or outline of labels | Draw the glyph run several times, offset, with reduced alpha. **Implemented (2026-11-29):** false bold for glyph runs (`GlyphRun::false_bold_width`, `Font::set_false_bold_width()`): the width in the `flags` of `draw_glyph_run`, drawn as a fill plus a contour of double the width (like Haiku's contour) in Skia, Blend2D and SVG export, in the dump as `bold=`. |
| Affine transformation | TabView (`RotateBy`, vertical tabs) | Rotation by 90° as a special case through a turned glyph run. **Implemented (2026-11-29):** quarter turns of glyph runs (`Canvas::set_text_turn()`, the `flags` of `draw_glyph_run`) in Skia, Blend2D, dump and SVG export; the labels of side tabs are turned. There is still no general rotation. |
| Clipping by paths or rounded rectangles | none of the ControlLooks | — **Rounded rectangles implemented (2026-12-02):** `Canvas::clip_rrect()` (7.1), for the round corners of a window frame; paths still not. |
| Bézier paths, concave polygons | none of the ControlLooks | — |
| Radial and conic gradients | none of the ControlLooks | — |
| Offscreen targets | `BBitmap` as a drawing target (application code) | — |
| `CopyBits` | ColumnListView (scrolling) | dropped; the view is redrawn |
| `DrawPicture` | 4 places in the kit | dropped; the DisplayList takes over this role |

## 17. Converting Haiku's drawing code

Haiku's drawing code uses other rules than the canvas: rectangles include their last pixel, lines name pixels and not edges, colors have 8 bits per component, and a view remembers pen and color. Code ported from Haiku is **converted** to the canvas, by hand and once. Until 2026-12-22 an internal compatibility layer (`ngui::compat`) offered Haiku's calls instead; it is dissolved (ADR-153), and with it its rules K2 (internal only) and K3 (temporary).

### 17.1 Conversions

| Haiku | Canvas |
|---|---|
| `BRect(l, t, r, b)` | `Rect{l, t, r + 1, b + 1}`; `Width()` is `width() - 1` |
| the pixel `BPoint(x, y)` | its middle `Point{x + 0.5, y + 0.5}` |
| `rgb_color` | `Color`. Tints are computed on 8 bits, rounded after every step (`look::tint_color()`). |
| an offset from 0 to 255 in a gradient | `gfx::haiku_gradient_offset()` |

### 17.2 Mapping of the BView calls

The looks draw lines, rectangles and gradients by their pixels with `look/private/pixel_drawing.hpp`.

| Haiku | Canvas |
|---|---|
| `PushState()`/`PopState()` | `save()`/`restore()` |
| `SetHighColor`, `SetLowColor`, `SetLineMode(cap, join)` | in every `Paint` |
| `ClipToRect`, `ClipToInverseRect` | `clip_rect`, `clip_out_rect` |
| `FillRect(r[, gradient])` | `fill_rect`. A vertical gradient of a rectangle runs from half a pixel above the first row to half a pixel below the last, so that every row has Haiku's color. |
| `FillRegion(&region)` | `fill_rect` per rectangle of the region |
| `StrokeRect(r)` | `stroke_rect` |
| `FillEllipse`, `StrokeEllipse` | `fill_ellipse`, `stroke_arc` over 360 degrees |
| `StrokeArc(r, start, span)` | `stroke_arc(…, −start, −span, …)`. In Haiku, positive angles point counterclockwise. |
| `StrokeRoundRect(r, rx, ry)` | `stroke_rrect` (in the code, `rx == ry`) |
| `FillTriangle`, `StrokeTriangle` | `fill_convex_polygon`, `stroke_polyline(closed = true)` through the middle of the pixels |
| `StrokeLine(a, b)` | `draw_lines` through the middle of the pixels, `Cap::square` |
| `BeginLineArray`/`AddLine(a, b, c)`/`EndLineArray` | one `draw_lines` |
| `StrokeShape`/`FillShape` (lines only) | `stroke_polyline`/`fill_convex_polygon` |
| `SetDrawingMode(B_OP_COPY/OVER/ALPHA)` | dropped (everything SrcOver) |
| `SetDrawingMode(B_OP_INVERT)` | not supported (section 16) |
| `DrawBitmap(bmp, where)` | `draw_image(handle, bmpBounds, {where, size})` |
| `DrawString(s, where)` | the text subsystem shapes `s` into a GlyphRun, then `draw_glyph_run(run, where)` |

## 18. ControlLook interface and replaceable looks

### 18.1 Principle

A **look** is an implementation of the `ControlLook` interface (18.3). It defines how the standard controls are drawn and which metrics they have. As in Haiku (`be_control_look`), the controls delegate drawing entirely to the look and contribute only their semantics: state, label, icon.

Look and renderer are **orthogonal**:

- **L1:** A look MUST draw exclusively through `DrawContext` (18.3) and MUST NOT address a backend directly (cf. R1/R2).
- **L2:** A look that uses only the core profile MUST run on every conforming backend.
- **L3:** Palette (system colors) and font are further independent axes. A look MUST NOT assume fixed colors; it derives all colors from the base color passed to it and from the palette. Exceptions are pure black-and-white constants, as with Haiku's `kWhite`/`kBlack`. A look MAY bring its own system colors, just as it names its fonts (18.10); drawing still uses the palette of the `DrawContext`.

This yields the following matrix, which the phases from 23.3 cover:

|  | Skia (CPU raster) | Blend2D | Skia (GPU) |
|---|---|---|---|
| BeOS look (`be`) | from phase 1 | from phase 2 | from phase G |
| Haiku look (`haiku`) | from phase 3 | from phase 3 | from phase 3 and G |
| Flat look (`flat`) | from phase 4b | from phase 4b | from phase 4b and G |

The Blend2D column applies only as long as the backend is kept (section 24, item 10).

### 18.2 Responsibilities

| A look determines | A look does not determine |
|---|---|
| how frames, backgrounds, buttons, check boxes, radio buttons, sliders, scroll bars, tabs, menus, arrows and labels are drawn | the layout method (constraint engine) |
| **metrics:** spacing, frame and background insets, width of the scroll bars, icon sizes | the measurements and rendering of the font (text subsystem); the look does, however, name the families of the font roles (plain, bold, fixed) in `LookInfo::fonts` (24.9) |
| how the state of a control is mapped to status flags (`flags()`) | the palette, unless it brings its own system colors (18.10) |
| derived colors (e.g. `slider_bar_color`, shadings) | whether NewGUI draws the window frame (`Application::set_window_frames()`, 24.9) |
| the window frame, when NewGUI draws it: title bar, buttons and borders (`create_window_decorator()`, 18.9) | |
| whether groups (box, content of a tab view) have a filled area on which their views lie (`group_background()`, 18.11) | |
| where a tab view arranges its tabs: at the start of the page or centered, above or through the frame of the content (`tab_bar()`, 18.12) | |
| the height of buttons, menu fields, text fields and tabs, the text inset in the text field, whether scroll bars have arrows, the frame of the pages of a tab view (18.13) | |
| what a switch (`Switch`) looks like and how large it is, whether the buttons of a spinner are a stepper, the size of check box, radio button and slider thumb (18.14) | |
| what a color well (`ColorWell`) looks like and how large it is (18.19) | |
| whether scroll bars lie over the content and appear only while scrolling (18.15), as long as the application does not choose a style | |
| rounded corners of an open menu and of the window content, a shadow around the frame and around open menus (18.16) | |
| what selected rows of lists look like, across the whole row and depending on focus, and what the disclosure triangles of outlines look like; how tall the rows are at least, where their text starts, what the column headers of `ColumnListView` look like (18.17) | |
| | views that draw themselves, and the application's views (18.8) |

**Metrics have consequences for the layout.** In the Haiku Interface Kit, 30 source files query the ControlLook (section 22). The Be and Haiku looks have identical spacing formulas (`be_plain_font->Size() / 2` and `* 0.85` respectively), but their own frame insets (`BeControlLook::GetFrameInsets`). A change of look MUST therefore trigger a new layout (18.5).

### 18.3 Interface

```cpp
namespace ngui::look {

struct DrawContext {
    gfx::Canvas&      canvas;     // core profile (section 6)
    const gfx::Caps&  caps;       // capabilities of the active backend
    const Palette&    palette;    // system colors (counterpart of ui_color)
    const text::TextSystem& text; // metrics, shaping → GlyphRun
    float             scale;      // informative only (e.g. for choosing the icon size)
};

struct Insets { float left, top, right, bottom; };

using ControlStateFlags = Flags<ControlState>;  // bit set over enum class (L5)
using BorderFlags       = Flags<Border>;

enum class ConformanceLevel : uint8_t { c1, c2, extended };

struct LookInfo {
    std::string_view  id;           // stable key, e.g. "be", "haiku", "flat"
    std::string_view  display_name;
    uint32_t          version;
    ConformanceLevel  requires;     // required conformance level (21.4)
    gfx::Caps         extended_caps; // Extended only: required capabilities
};

class ControlLook {
public:
    virtual ~ControlLook() = default;

    virtual LookInfo info() const = 0;

    // Metrics: affect the layout
    virtual Alignment default_label_alignment() const = 0;
    virtual float     default_label_spacing(const text::TextSystem&) const = 0;
    virtual float     default_item_spacing(const text::TextSystem&) const = 0;
    virtual Insets    frame_insets(FrameType, ControlStateFlags flags) const = 0;
    virtual Insets    background_insets(BackgroundType, ControlStateFlags flags) const = 0;
    virtual float     scroll_bar_width(const text::TextSystem&, Orientation) const = 0;
    virtual Color     slider_bar_color(const Palette&, Color base) const = 0;
    virtual ControlStateFlags flags(const Control&) const = 0;

    // Drawing: affects only the DisplayList
    void draw_button_frame(DrawContext&, gfx::Rect& rect, Color base,
                           Color background, ControlStateFlags flags,
                           BorderFlags borders) const;  // and with radii
    void draw_button_background(DrawContext&, gfx::Rect& rect, Color base,
                                ControlStateFlags flags, BorderFlags borders,
                                Orientation) const;     // and with radii
    // … the remaining draw methods from Haiku's BControlLook in the same form

protected:
    // One function for all overloads (ADR-050); no radii: the look's own
    virtual void do_draw_button_frame(DrawContext&, gfx::Rect& rect,
                                      const std::optional<Radii>& radii,
                                      Color base, Color background,
                                      ControlStateFlags flags,
                                      BorderFlags borders) const = 0;
    // … likewise for the other overloads with radii
};

} // namespace ngui::look
```

**Binding rules:**

- **L4: Immutability and thread safety.** All methods are `const`. A look object MUST NOT have mutable state after its construction, because several window threads draw with it at the same time. Caches are allowed only if they are synchronized internally and have no side effects on the result.
  *Consequence for the ports:* `HaikuControlLook` and `BeControlLook` have mutable members (`fCachedOutline`, `fCachedWorkspace`, `fBackgroundInfo`). They serve only to render labels on the Tracker desktop. These caches are dropped in the port, because there is no Haiku desktop. Since 2026-11-29 the ports draw the glow itself again when the caller sets `ControlState::label_halo` (24.8).
- **L5: Shared vocabulary modeled on Haiku.** What is adopted is the **meaning** of Haiku's status flags (focused, clicked, activated, hover, disabled, default button, ignore outline, partially activated, flat, invalid, is control, blend frame), border masks, frame and background types, arrow directions and knob types. **Names and values are free** (principle K1). Type-safe enumerations with bit sets are planned, e.g. `enum class ControlState : uint32_t { Focused = 1u << 0, Clicked = 1u << 1, … }` as `ControlStateFlags` and `enum class Border : uint8_t { Left, Right, Top, Bottom }` as `BorderFlags`. This vocabulary is shared by all looks.
- **L6: Rectangle by reference.** As in Haiku, `draw_…_frame()` methods shrink the passed rectangle by the border they used, so that the following `draw_…_background()` call draws in the remainder. Rectangles are half-open according to 4.1.
- **L7: One way of implementing.** Every look, ported or new, implements `ControlLook` directly and draws on `ctx.canvas`. Until 2026-12-22 the 1:1 ports drew through an adapter of the compatibility layer (section 17).
- **L8: New methods** are only added at the end of the class and receive a default implementation in the base class, e.g. as a fallback to a related method. The interface version (18.6) is incremented in the process. Removing a method increments it too, so that a plugin built with the method is refused (L12).

### 18.4 Registry and selection

```cpp
class LookRegistry {
public:
    using Factory = std::function<std::shared_ptr<const ControlLook>()>;

    void add(std::string_view id, Factory);                // built-in looks and plugins
    std::vector<LookInfo> available(const gfx::Caps&) const; // compatible looks only

    std::shared_ptr<const ControlLook> current() const;     // from any thread, under a mutex
    std::expected<void, Error> set_current(std::string_view id); // triggers 18.5
};
```

- At startup the look is chosen from the setting `ngui.controlLook` (default: `be`).
- **L9: Compatibility check.** Before a look is activated, the registry MUST check `LookInfo::requires` and `extended_caps` against the `Caps` of the active backend. If they are incompatible, `set_current` is rejected. At startup the fallback look `be` (level C1, runs on every backend) is chosen instead and a warning is logged.
- Alternatively, a look with level `extended` MAY itself fall back to core operations via `ctx.caps`. It then reports `requires = c2` (or C1) and counts as compatible.

### 18.5 Switching at runtime and look per window

Haiku cannot switch the look at runtime. The reason is given as a comment in `_fini_interface_kit_()`: other threads could still be executing methods of the old object. This toolkit solves that with reference counting:

1. The current look is held as `std::shared_ptr<const ControlLook>` and replaced atomically.
2. **L10:** At the **start of each layout and drawing cycle**, every window looper takes its own reference (snapshot) to the look that applies to it. During the cycle the look MUST NOT be read again.
3. `set_current()` replaces the global reference and sends the message `LOOK_CHANGED` to all windows.
4. **L11:** On `LOOK_CHANGED` a window MUST call `invalidate_layout(true)` (because of the metrics, 18.2) and invalidate all views. The views' DisplayLists are then recorded anew with the new look.
5. The old object is destroyed automatically as soon as the last cycle releases its reference.

**Look per window:** A window MAY set its own look (`Window::set_control_look(id)`), which overrides the global one. `LOOK_CHANGED` then affects only windows without their own look. Use case: a live preview in a settings dialog.

**Permitted side effect:** If the minimum sizes change, a window may adjust its size after the switch. The same rules apply as for any other change of the layout.

### 18.6 Delivery

**Built-in looks** (phases 1–4b): `be`, `haiku` and `flat` are compiled into the toolkit library and registered at startup.

**Looks as plugins** (optional, phase 4c): a shared library with a C factory function, analogous to Haiku's `instantiate_control_look`:

```cpp
extern "C" ngui::look::ControlLook* ngui_create_control_look(uint32_t interfaceVersion);
extern "C" void                     ngui_destroy_control_look(ngui::look::ControlLook*);
extern "C" const char*              ngui_look_plugin_build_key();   // look_plugin_build_key()
```

- The plugins are loaded from configured directories (`dlopen` or `LoadLibrary`).
- **L12:** A plugin MUST return `nullptr` if `interfaceVersion` does not match its version. The loader then discards it with a warning.
- Because the interface consists of C++ vtables, plugin and toolkit MUST be built with the same compiler, the same standard library and the same major version of the toolkit. A stable C ABI for looks is explicitly **not** a goal of this specification. The loader checks this through a build key (toolkit version, compiler and major version, standard library, and with MSVC the runtime library and iterator debug level) that both sides form with `look_plugin_build_key()`; the macro `LIBNGUI_LOOK_PLUGIN()` defines the three functions.
- **Implemented (2026-11-26):** `libngui` is built static and position-independent; a plugin links it statically and thus has its own copy of the code. It therefore draws only through its `DrawContext` (L3), not through global objects of the toolkit. The images are such an object: `gfx::Canvas::images()` gives the registry of the module that made the canvas, which is the application's, and a look asks it for the size of an icon (interface version 27). Loading happens only through the API or from the directories in `NGUI_LOOK_PATH`, not from a default folder.
- The plugin is unloaded only when its last look object has been destroyed. A deleter in the `shared_ptr` that references the library takes care of this.
- A plugin brings its look's window frame along with the look (18.9). The frame's code lives in the plugin, so a window holds on to the look as long as it has the frame (L14).

### 18.7 Tests

- Golden-image tests run as a **matrix of look and backend**; each combination has its own reference set (21.3).
- **Switch test:** After `set_current(b)` in a running window, the rendered image MUST be identical to the image after a restart with look `b`.
- **Concurrency:** A stress test switches the look in quick succession while several window threads draw. No crashes and no ThreadSanitizer errors are expected.
- **Compatibility:** A test backend with deliberately reduced `Caps` checks rule L9.

### 18.8 Limits

- **Views that draw themselves** (`ListView`, `TextView`, the application's views) follow the look only through the palette. So that the backgrounds of selections and list items look uniform, such views SHOULD use the corresponding look methods, e.g. `draw_menu_item_background` or a method `DrawListItemBackground` that is still to be added.
- **Window frames** change along with the look when NewGUI draws the frame: the look's frame (18.9), on request and only in transparent windows (section 24, item 9); a look without a frame and a window without transparency keep the system's frame.
- **Pixel fidelity to Haiku** is not a goal (24.11). The 1:1 ports adopt Haiku's drawing code but, like new looks, have no Haiku reference.

### 18.9 Window frames

When NewGUI draws the window frame (24.9), the look supplies it: `ControlLook::create_window_decorator(text)` returns a new frame, `nullptr` for a look without its own frame (default). The application chooses which look that is: without a choice, the window's look, whose frame then changes along with it on a change of look; with `Application::set_window_frames(WindowFrames::look, id)` or `NGUI_WINDOW_FRAMES=look:id`, the look `id`, independently of the look of the controls, just as Haiku chooses decorator and control look separately. A window keeps this frame across every change of look. If `id` is not registered, does not match the backend (L9) or has no frame, the window gets the frame of its own look. The three built-in looks supply Haiku's decorators (ADR-053). A look outside NewGUI, including a plugin (18.6), supplies its own. The method was added with interface version 3 (L8).

```cpp
namespace ngui {

class WindowDecorator {
public:
    enum class Region : uint8_t { none, title_bar, close_button, zoom_button, minimize_button,
                                  left_border, right_border, top_border, bottom_border,
                                  left_top_corner, left_bottom_corner, right_top_corner,
                                  right_bottom_corner };

    // State of the window: the setters store it and call state_changed()
    void set_window_look(WindowLook);    void set_flags(WindowFlags);
    void set_title(std::string_view);    void set_focus(bool);
    void set_content_size(gfx::Size);     void set_pressed(Region, bool);
    void set_hover(Region);

    // Geometry in content coordinates, half-open (4.1)
    virtual gfx::Rect bounds() const = 0;                  // frame and content
    virtual std::vector<gfx::Rect> footprint() const = 0;  // what the frame covers
    virtual Region region_at(gfx::Point) const = 0;
    virtual gfx::Rect button_rect(Region) const = 0;        // close, zoom, minimize
    virtual gfx::Rect title_bar_rect() const = 0;
    virtual gfx::Rect content_cutout() const;               // default: empty
    virtual gfx::RRect content_shape() const;               // default: empty (18.16)
    virtual gfx::Rect resize_rect() const;                  // default: empty
    struct ResizeArea { gfx::Rect rect; Region region; };
    virtual std::vector<ResizeArea> resize_areas() const;  // default: none
    virtual void draw(DrawContext&) = 0;

protected:
    virtual void state_changed(Change) = 0;                 // lay out again
};

} // namespace ngui
```

- The window sets the state when it creates or replaces the frame, and on every change: title, activation, size, the pressed button and the part of the frame under the mouse. `WindowFlag::not_closable`, `not_zoomable`, `not_minimizable` and `not_resizable` take the buttons or resizing away from the frame.
- As in Haiku, a click counts only on release over the button: close sends `msg_quit_requested`, zoom calls `zoom()`, minimize calls `minimize(true)`. The window reports the buttons to the window system as areas whose clicks it receives itself; the rest of the frame moves the window (under Wayland through the window system).
- When the mouse moves over the frame, the frame receives the part beneath it with `set_hover()` and is redrawn; on leaving the window it receives `Region::none`. This lets a frame show its buttons only under the mouse (macOS). Haiku's frames do not change in the process.
- **Resizing at the edges** (interface version 16): `resize_areas()` names parts of the frame where the primary mouse button resizes the window at an edge or a corner, as on every edge in macOS; the default is none, because Haiku moves a window at its edges and resizes it there with the secondary button. The parts belong to the `footprint()`. The window reports them to the window system as areas that resize (ahead of those that move, after the buttons), and resizes itself where the window system does not (SDL under macOS), as with the secondary button: at a left or top edge it moves the origin in the process. A window that cannot be resized has no such areas. Where such a part lies under a button of the frame, the button gets the mouse. Over these areas and over `resize_rect()` the window shows the matching resize cursor (`StandardCursor::resize_east_west`, `resize_north_south`, `resize_north_west_south_east`, `resize_north_east_south_west`), ahead of the cursor of the view under the mouse; also where the window system does not show its own (SDL under macOS).
- **L13:** Like a look, a frame MUST draw only through the `DrawContext` (L1). It belongs to the thread of its window, which calls it only from there; unlike a look it may therefore have mutable state.
- **L14:** A frame MUST NOT outlive its look, because its code may be that of a plugin. The window holds the look that made the frame until the frame is destroyed, even across a change of look.

### 18.10 System colors of the look

A look can bring its own system colors: `ControlLook::colors(dark, accent)` returns the look's light or dark palette, with the system's accent color if it has one. `std::nullopt` (default) means: Haiku's colors (`Palette::light()`/`dark()`, `Palette::with_accent()`, ADR-054). The three built-in looks have none of their own. The method was added with interface version 4 (L8).

- The colors follow the **current look of the application** (`LookRegistry::get_default().current()`), like the role fonts (`LookInfo::fonts`). With `LookInfo::system_fonts` (interface version 29) a look asks for the interface font of the desktop instead, where the application allows it (`Application::set_system_fonts()`). A separate look of individual windows (`Window::set_control_look()`) does not change the application's colors.
- The application resets the palette when its look changes (`LookRegistry::set_current()`), when the user switches between light and dark in the system or changes the accent color, and on `Application::set_color_scheme()` and `Application::set_accent_color()`. Every change reaches the windows as `msg_colors_updated`.
- **Whose accent color:** With `AccentColor::system` (default) the look gets the system's accent color, with `AccentColor::look` none; a look with its own colors then shows its own accent roles, for example the macOS look shows its measured shades of blue under Linux and Windows too. With `AccentColor::custom` it gets the application's own color, in every color scheme and independently of the system. Set with `Application::set_accent_color(AccentColor)` or `set_accent_color(gfx::Color)` for `Custom`, or with `NGUI_ACCENT_COLOR=system|look|#rrggbb`.
- **Where the dark colors come from:** With `DarkColors::designed` (default) the look is asked for its dark colors. With `DarkColors::inverted` it is asked for its light ones (`dark` is `false`), also in the dark scheme, and the application inverts their brightness (`Palette::with_inverted_brightness()`, ADR-159); the accent's roles stay as the look set them. Set with `Application::set_dark_colors()` or `NGUI_DARK_COLORS=designed|inverted`.
- **L15:** A look with its own colors MUST supply them in light and dark; `Palette::is_dark()` of the dark one MUST be `true`, of the light one `false`. An accent color it receives is factored in according to its own rules. It always receives an application's own accent color (`AccentColor::custom`); otherwise it receives none when the application does not follow the system (`ColorScheme::light`/`Dark`) or keeps the look's accent color (`AccentColor::look`).

### 18.11 Area of groups

A look can fill groups: `ControlLook::group_background(palette)` returns the color with which a box (`GroupBox`) and the content of a tab view (`TabView`) fill their interior, for the window's palette. `std::nullopt` (default) means: a group is only its frame, as in Haiku. The three built-in looks do not fill groups. The method was added with interface version 5 (L8).

- **The look draws the area** in `draw_group_frame()`, as it already draws the frame. Groups with an area are the box with `BorderStyle::fancy` (not as a separator line) and the tab view with `BorderStyle::fancy`; a plain box or tab view and one without a border have none.
- **L16:** The views in a group with an area lie on it: for them the area is the window background (`ColorRole::panel_background`) of their palette, when recording (`DrawContext::palette`) as well as in `view_color()` and `View::record()`. Views with the UI color of the background, such as the controls and the layout views, thus fill themselves in the color of the area; views with a fixed color keep it. The exception is the label view of a box, which lies above the area.
- A box with an area places its label **above** the area instead of on the frame and indents its child from the edge of the area by the look's frame insets for groups (`frame_insets(FrameType::group)`); without an area Haiku's measurements apply (label at half the height of the frame, 3 pixels spacing).
- **Tab views apart (interface version 28):** `tab_background(palette)` is the area of a tab view's content, `group_background()` that of a box. By default the two are the same.
- **Label inside (interface version 28):** With `group_label_insets(text)` a look places the label of a box with an area inside the frame: the value is the room to the left, top and right edge of the box and, below, to the content. The label view then lies on the area as well. `std::nullopt` (default) leaves the label above it.
- **Font of the label (interface version 29):** `group_label_font_role()` is the font role of a box's label, bold by default.
- When a box or tab view changes its border (`SetBorder()`), its descendants redraw.

### 18.12 Tab bar

A look determines where a tab view (`TabView`) arranges its tabs: `ControlLook::tab_bar()` returns a `TabBarLayout`. The default is Haiku's arrangement, which the three built-in looks keep. The method was added with interface version 6 (L8).

```cpp
struct TabBarLayout {
    bool centered = false;     // tabs centered on their side instead of after the window spacing
    bool over_content = false;  // frame of the content from the middle of the tabs, the tabs above it
};
```

- **`centered`:** The tabs lie together in the middle of their side (`tab_frame()`), otherwise, as in Haiku, starting at the window spacing. Width and height of the tabs stay as the tab view computes them.
- **`over_content`:** The frame of the content (`draw_box()`) starts in the middle of the tabs and is closed on all sides; the tab view draws it before the tabs, which thus lie above it. Otherwise, as in Haiku, it starts after the tabs, without the tabs' side, and is drawn after them. The pages of the tabs lie under the tabs in both cases.
- **L17:** The tab view draws the label of the selected tab with `ControlState::activated`, without `ControlState::is_control`, which only controls carry (`ControlLook::flags()`). This lets a look draw it differently from the others, for example white on the accent color; Haiku's looks draw it as before.

### 18.13 Measurements and parts of the controls

A look can determine some measurements and parts that are fixed in the control in Haiku. The methods were added with interface version 7 (L8); their defaults are Haiku's behavior, which the three built-in looks keep.

| Method | Default (Haiku) | Effect |
|---|---|---|
| `control_height(ControlKind, text)` | `std::nullopt`: from the font | preferred height of `Button`, `MenuField` (menu bar with border), `TextField` (text view with border) and the tabs of `TabView`, as a pixel count |
| `text_control_insets(text)` | 2 on each side (`frame_margin`) | spacing of the text view from the border that `TextField` and the field of a spinner (`AbstractSpinner`) draw; the spinner also takes the height of a text field (`control_height(text_control)`) |
| `has_scroll_bar_arrows()` | `true` | without arrows, `ScrollBar` has no arrow buttons; the thumb runs over the whole bar |
| `draw_tab_content_frame(…)` | `draw_group_frame()` | frame of the pages of a tab view with `BorderStyle::fancy` |

- **L18:** A height from the look applies only as long as the control has none of its own: `TabView::set_tab_height()` takes precedence. Controls that fetch their measurements or colors from the look when they are created fetch them again when they are added to a window (`TextField`, the bar color of `Slider`) or the look changes (`TabView`), because a window can have its own look (18.5).
- `TabView::tab_height()` remains Haiku's measurement (the bottom row of the tabs); the look's height is a pixel count, so one more.

### 18.14 Switches, steppers and further measurements

Added with interface version 8 (L8); the defaults leave Haiku's controls as they are:

| Method | Default | Effect |
|---|---|---|
| `switch_size(text)` | as tall as the line of the plain font plus 2, twice as wide | size of a `Switch` without label, pixel count |
| `draw_switch(…)` | bar of a slider (`draw_slider_bar()`, filled when on) with thumb (`draw_slider_thumb()`) at the end | draws a `Switch`; on with `ControlState::activated` |
| `has_stepper()` | `false` | the two buttons of a spinner as a stepper: one button wide, the one for counting up on top, the other below it |
| `draw_stepper_button(…, direction)` | background of a button with arrow | one half of the stepper, `ArrowDirection::up` or `down` |
| `control_height(ControlKind::check_box / radio_button, text)` | `std::nullopt`: from the font | side length of the box or circle |
| `mark_focus_insets(text)` (interface version 23) | no margins: the box at the left edge, 2 from the top (Haiku) | space around the box or circle for the focus ring: it lies this far from the left edge and at least this far from the top; the size according to Haiku's formula mirrors it to the right and bottom |
| `slider_thumb_size(text, orientation)` | `std::nullopt`: Haiku's 18 along and bar plus 8 across | size of the block thumb of a slider, centered on the bar; the bar is indented at the ends by half the width |

- **Buttons inside the field (interface version 28):** With `spinner_button_insets(text)` a look places the two buttons of a spinner inside the frame of its field: the value is how far they lie from its top, right and bottom edge. The frame (`draw_text_control_border()`) then goes around text and buttons, each button is as wide as the field is high, and `draw_spinner_button()` draws its background; sign or arrow come from the spinner. The buttons are transparent and get `ControlState::focused` with the field's focus, because they cover a part of its focus ring. `std::nullopt` (default) leaves them beside the field; a stepper goes first.
- **Mouse over a control (interface version 28):** besides buttons, scroll bars and menu fields, `CheckBox`, `RadioButton`, `Switch`, the block thumb of a `Slider` and the tabs of a `TabView` say with `ControlState::hover` that the mouse is over them. The three built-in looks draw these the same with it, as Haiku does.
- **Background of the text (interface version 29):** `text_control_background(palette, panel, flags)` is the background of the text in a `TextField` and a spinner, which the text view paints itself; `panel` is the color around the field, for a look whose fields let it shine through, and `flags` says whether the field is disabled or invalid. By default (`std::nullopt`) it stays as in Haiku: the background of documents, mixed with the panel while disabled, in the tone of `failure` while invalid.
- **Label of a button (interface version 29):** `button_font_role()` is the font role in which a `Button` measures and draws its label, plain by default.
- **Focus ring around a button (interface version 29):** With `button_focus_insets(text, flags)` a look asks for room at a button's edges, where it draws the ring with `draw_button_focus_ring()`. The button then lies inside the room, is larger by it, and is drawn without `ControlState::focused`. The room depends only on whether it is the default button, not on the focus, so that nothing moves with it. By default there is none, and the ring is a part of the frame.
- **`Switch`** is a NewGUI control that Haiku does not have: on (`control_on`) or off (`control_off`), toggled by click, Enter or space like `CheckBox`, with the label on the right. For accessibility it has the role `AccessibleRole::toggle_switch` (AccessKit: Switch), Checked while on.
- As in L18: spinners and switches measure and lay themselves out again when they are added to a window, because its look may have a stepper or different measurements.

### 18.15 Scroll bars over the content

A look can place scroll bars over the content, like macOS (interface version 9, L8): `ControlLook::scroll_bars_overlay()` (default `false`) and `draw_overlay_scroll_bar(context, bar, thumb, base, flags, orientation, opacity)` (default: the thumb with `draw_scroll_bar_thumb()`).

- **Style:** The application can set it, for all scroll bars created afterward: `ScrollBarInfo::style` is `ScrollBarStyle::from_look` (default: as the look says), `Legacy` (beside the content, always visible, Haiku's) or `Overlay`. `ScrollBar::is_overlay()` says which applies.
- **Visibility:** A scroll bar over the content shows itself when its value changes and as long as the mouse is on it or a part is pressed; after that it stays visible for 1 s and fades out in 250 ms (`opacity` from 1 to 0, redrawn in steps of 40 ms), according to `Clock::get_default()`. It draws only as long as there is something to scroll; with the mouse on it, `ControlState::hover` is added. It has no arrows; the thumb runs over the whole length.
- **Placement:** A `ScrollView` places its target over the whole inner area of its border and the scroll bars over the target's right and bottom edges; the scroll bars come after the target among the children so that they are drawn above it. The preferred size of the `ScrollView` stays the same.
- **Column list:** `ColumnListView` creates its scroll bars itself; if they lie over the content, the rows reach to the edge, the vertical scroll bar lies over their right edge, the horizontal one over their bottom edge, unless a status view shares the bottom row with it. Minimum and preferred size then no longer count a scroll bar beside the rows.
- **L19:** Whether a scroll bar lies over the content is decided by the look of its window; scroll bar, `ScrollView` and `ColumnListView` set themselves up again when they are added to a window (`all_attached()`) and when the look changes.

### 18.16 Rounded corners and shadows

For frames and menus with rounded corners and shadows, as in macOS (interface version 10, menu shadows 11, margins and check marks of the items 15, L8):

- **Content in the frame:** `WindowDecorator::content_shape()` returns a rounded rectangle in content coordinates (default: empty, the content stays as it is). The window draws the content beneath it with `Canvas::clip_rrect()` (7.1), so that the views end at the rounded corners of the frame.
- **Shadow:** With `bounds()` a frame may extend beyond its visible parts and draw a shadow there. `WindowFrameLayout::input` tells the platform where the window takes the mouse: the parts of the frame (`footprint()`) and the content; clicks on the rest go to whatever lies beneath, where the window system can do that (SDL: `SDL_SetWindowShape()` for transparent windows; without this capability the window takes the clicks there). Under macOS, Wayland and X11 this is done natively, not through SDL, whose renderer would also mask the window with this shape and so erase the shadow. Under macOS the `NSWindow` ignores the mouse (`ignoresMouseEvents`) as long as it is outside these parts, but not while a mouse button is pressed: a drag that began in the window (resizing at the corner, which the window follows with a delay) stays with the window. Under Wayland the `wl_surface` gets an input region (`wl_surface_set_input_region`), under X11 the window gets an input shape of the Shape extension (`ShapeInput`); NewGUI loads the libraries with `dlopen()`, as it does SDL. If they are missing, the window takes clicks everywhere but keeps its shadow.
- **Menus:** `ControlLook::menu_corner_radius()` (default 0) rounds an open menu: its popup window is created transparent where the platform can do that (`has_transparent_windows()`, otherwise it stays square), cleared to transparent, and the menu is clipped with the radius. A menu of such a look has no border from Haiku's `B_BORDERED_WINDOW_LOOK` (1 pixel around the menu): it fills its popup, and the look draws its border (`draw_menu_background()`); otherwise Haiku's border would lie around it as a dark line on the outside. This also applies where the popup stays square for lack of transparent windows. Other popups (tooltips, the image while dragging) stay square.
- **Shadows of menus:** `ControlLook::menu_shadow_insets()` (default: none) says how far the shadow of an open menu extends beyond the menu on each side (at most 64; negative and non-finite values count as 0), and `draw_menu_shadow(context, menu)` draws it. Where the platform has transparent windows, the menu's popup window is larger by these margins, transparent, shows first the shadow and then the menu next to it at (left, top), and takes the mouse only on the menu (`WindowFrameLayout::input`); mouse positions arrive at the menu shifted by the margin. The frame of the root view stays that of the menu; snapshots with popups draw the shadow before the menu. Without transparent windows the menu has no shadow.
- **Items of menus:** `ControlLook::menu_item_margins(text)` gives the margins around the label of a menu item (`Menu::set_item_margins()`); the left one holds the check mark. Haiku's default: `default_label_spacing()` times 2.3 on the left, a third of that at the top, ten thirds on the right, rounded up. A menu takes them when it is created; menu bars and the bar of a menu field set their own. `draw_menu_item_mark(context, margin, color, flags)` draws the check mark of a marked item in the item's left margin across its height (`margin`, like `frame()` without the last point), in Haiku's color tinted from the label, with `disabled` and `activated` (selected); default Haiku's check mark. A menu field opens its menu 8 pixels to the left of the label of its bar, plus the amount by which the look's left margin exceeds Haiku's at the same spacing, so that the label stays in its place.
- **Titles of a menu bar (interface version 28):** The open or selected title of a menu bar gets `draw_menu_bar_item_background()` and `menu_bar_item_text_color(palette)`, so that a look can underline it instead of filling it. By default they are the background and the text color of a selected menu item. The bar inside a menu field is drawn as a menu.

### 18.17 Rows of lists

A look can draw the rows of lists itself, as in macOS (interface version 12, the kind of list 13, measurements and column headers 14, divider lines 17, sidebars 19, rows of an outline 20, L8; version 24 removed the methods without the kind of list):

- **Selection:** If `ControlLook::list_rows_by_look()` returns `true` (default `false`), `ListView`, `OutlineListView` and `ColumnListView` draw the background of every visible row across the whole width of the list with `draw_list_row(context, row, base, flags, kind)` before they draw the row itself; `kind` is `ListKind::list`, `outline` or `columns`, because macOS draws the rows of a table differently from those of an outline. The row comes with `ControlState::activated` when it is selected, and `ControlState::focused` as long as the list has the focus in the active window; a selected row whose next row is also selected additionally comes with `ControlState::selected_below` (interface version 23, a NewGUI bit between Haiku's), so that the look can join them like macOS. `StringItem` then does not fill its selected row itself, and `ColumnListView` does not use its own colors for it. The application's own items continue to draw as they like. The default of `draw_list_row()` fills the selected row with `list_selected_background`. `ColumnListView` draws the background of each row through its hook `draw_row_background(view, context, frame, row, shown_index, state)` (a NewGUI addition), with the same flags; its default does what this item describes, so that a subclass can color rows by their data or let them alternate and leave the others, and the selection, to the default.
- **Text:** `list_item_text_color(palette, flags, kind)` gives the text color of a row in the same state; default `list_selected_item_text` for a selected row, otherwise `list_item_text`, regardless of focus. `ListView` passes it to the items (except disabled ones), `ColumnListView` to the fields, when the look draws the rows.
- **Redrawing:** A `ListView` redraws when it gains or loses the focus or its window is activated or deactivated, provided the look draws the rows; `ColumnListView` does that anyway.
- **Disclosure triangles:** `draw_list_latch(context, rect, base, expanded, flags, kind)` draws the disclosure triangle of a row with children in `OutlineListView` (`DrawLatch()`) and `ColumnListView` (`DrawLatch()`), with `ControlState::clicked` while it is pressed. The default is Haiku's arrow (`draw_arrow_shape()`) pointing right or down, darkened by `darken4_tint` on a light background (pressed `darken_max_tint`), lightened by `lighten2_tint` on a dark one (pressed `lighten_max_tint`).
- **Row height:** `list_row_height(height)` gives the height of a row whose content needs `height`; default `height`. `ListItem::update()` and `StringItem::Update()` take it as the height of the item; `StringItem` places its text in the middle of the increase (rounded down). `ColumnListView` takes it for every row (`Row::height()` stays the requested one) and for its preferred size and scroll steps; it measures the rows again when it is added to a window whose look determines them.
- **Text position:** `list_row_text_inset(text, kind)` gives how far from the left edge of its row the text of `StringItem` starts, in a `OutlineListView` with `ListKind::outline`, otherwise `list`; default `default_label_spacing()`.
- **Divider lines:** `column_row_dividers()` says whether `ColumnListView` draws a line under every row (`ColumnListViewColor::row_divider`); default `true`, as in Haiku. The tables of macOS have none.
- **Sidebars:** `ListView::set_sidebar(true)` (NewGUI) marks a list as a sidebar beside the content of a window, like the source list of macOS; default unmarked. `look_kind()` gives the kind as which the look draws it: `ListKind::list` or `outline`, when marked `sidebar_list` or `sidebar_outline`. With this kind the lists ask the look:
  - `list_background(palette, kind)`: a color with which the list fills its whole area before the rows and on which rows and disclosure triangles lie; default `std::nullopt` (the color of the view, as in Haiku).
  - `list_item_text_color()`, `draw_list_latch()`, `draw_list_row()` and `list_row_text_inset()` receive the kind as well. If the marking changes, the list recomputes the rows and redraws.
- **Rows of an outline:** `outline_row(text, row, level, kind)` gives, for a row `row` at level `level` of a `OutlineListView` (`ListKind::outline` or `sidebar_outline`), an `OutlineRowLayout`: the rectangle of the disclosure triangle (`latch`; `DrawLatch()` draws it there, a click there expands and collapses, `latch_rect()` returns it) and the left edge from which the item draws itself (`content_left`), with or without children. Default as in Haiku: the disclosure triangle is a square of font size + 1, indented by `level` times `default_item_spacing()`, in the middle of the row; the item from its right edge (inclusive).
- **Column headers:** `ColumnListView` draws its headers through the look:
  - `column_title_height(height)`: their height, where Haiku's `height` (one line of the font and 6 pixels) suffices; default `height`.
  - `draw_column_title_background(context, rect, base, flags)`: first the background of all headers, then that of a pressed header with `ControlState::clicked`, on `base` (`header_background`); default `draw_button_background()`.
  - `draw_column_title_separator(context, rect, line, light, orientation)`: after each header a line with `Orientation::vertical` in the header's rectangle, finally the one under all of them with `Orientation::horizontal` in the whole rectangle, in the list's colors `separator_line` and `separator_border`; default Haiku's lines (after the header a dark and a light pixel column reaching over the last pixel row, below that a dark pixel row).
  - `sort_indicator_frame(title)` and `draw_sort_indicator(context, rect, base, ascending, primary)`: where in the header of a sort column the indicator sits (empty if it has no room; the text ends to the left of it) and what it looks like, `primary` for the column sorted by first; default Haiku's arrow, 7 pixels, 4 from the right edge, vertically centered, in headers wider than 15 pixels, darkened by `darken4_tint` (otherwise `darken2_tint`).
  - `bold_sorted_column_title()`: whether the header of the first sort column is set in the bold style of the font; default `false`.
- **Titles of columns (interface version 29):** `column_title_font_role()` and `column_title_text_color(palette)` are the font role and the color of the titles of a `ColumnListView`, plain and `panel_text` by default. A sorted column is bold with `bold_sorted_column_title()` as before.

### 18.18 Text selection and labels of menu fields

For selections and menu fields as in macOS (interface version 18, L8):

- **Text selection:** `ControlLook::text_selection_background(palette, flags)` gives the color with which a `TextView` fills its selection; the text above it keeps its colors. `flags` has `focused` as long as the view has the focus in the active window (only then does it show the selection, as in Haiku). Default `std::nullopt`: Haiku's inversion of background and text (`B_OP_INVERT`).
- **Label of a menu field:** `highlights_menu_field_label()` says whether a `MenuField` fills its label with `menu_selected_background` as long as its menu is open, as BeOS R5 and Haiku do; default `true`. macOS does not highlight the label of a popup button.
- **Translucent selection (interface version 29):** A translucent `text_selection_background()` lies over the background of the text view, so that one color fits text fields and documents.

### 18.19 Color well

A color well like macOS' `NSColorWell` (interface version 21, L8):

- **`ColorWell`** is a NewGUI control that Haiku does not have. It shows a color; its value is that color, as with `ColorControl` (red, green, blue in the upper three bytes); `set_color()` and `color()` take and give it opaque. A click, Enter or space opens a picker below it (4 pixels lower, at its left edge): a popup of the window (`Window::open_popup()`) with Haiku's `BColorControl`, in whose fields one can also type. Every color chosen there becomes the well's color and sends its modification message; closing the picker triggers its message once if the user chose another color (ADR-140).
- **Closing:** The picker closes on a click outside it (for this the well listens to all clicks of the window and its popups, `set_event_mask(EventMask::pointer)`), a click on the well (which does not open it again), Escape, Enter or space on the well, when the window becomes inactive, or when the well is disabled or leaves the window.
- **Styles:** `ColorWellStyle::standard` (the color in a frame), `minimal` (only the color), `expanded` (the color and a button beside it); `SetStyle()`.
- **Look:** `color_well_size(text, style)` gives the size; default the height of a button (line of the plain font plus 6), twice as wide, `expanded` one square more. `draw_color_well(context, rect, base, color, style, flags)` draws it, with `ControlState::activated` while the picker is open, `clicked` when pressed, `focused`, `disabled`; default like Haiku's buttons: `standard` a button with the color in its frame, `minimal` the color with a line around it, `expanded` additionally a button with a downward arrow; when pressed or activated the buttons are drawn pressed.
- **Accessibility:** role `color_well`, value `#rrggbb`, `expanded` while the picker is open; `click` opens or closes it, `set_value` with `#rrggbb` sets the color and triggers the message.

### 18.20 Materials behind menus

A material that the window system draws behind the pixels of a window: what lies behind the window shows through blurred and tinted, as with the menus of macOS (interface version 22, L8; ADR-128):

- **Platform:** `Platform::has_materials()` says whether the window system draws materials behind transparent windows (default no). `PlatformWindow::set_materials(areas)` gives the areas (`MaterialArea`: rectangle in window coordinates, corner radius, `Material`, light or dark according to the window's palette, not according to the system). Under macOS these are `NSGlassEffectView`s from macOS 26 (where AppKit does not have them, `NSVisualEffectView`s with `NSVisualEffectMaterialMenu`, blended behind the window) beneath SDL's view, in the appearance of the area, without a window-system shadow (its dark border does not match macOS' menus); `NGUI_MATERIAL` chooses another view for comparison.
- **Look:** `material_tint(material, palette)` gives the color that the look lays over the material, or `std::nullopt` if it does not want one (default). `DrawContext::materials` (and `DrawEnvironment::materials`) tells it while drawing that the material lies behind; it then draws the background in the tint instead of opaque.
- **Menus:** If the look wants one for `Material::menu` and the platform has transparent windows and materials, the popup of a menu is transparent and gets the material over the menu's rectangle with its corner radius; the menu and the look's shadow (`draw_menu_shadow()`) draw with `materials`. The look then keeps the shadow beside the menu: beneath it, the shadow would show through the material. The menu's frame fills nothing opaque; its scroll arrows fill the tint.
- **Otherwise** the look draws as before.

## 19. Export and screenshots

### 19.1 Screenshots

There are three levels:

| Level | Method | Properties |
|---|---|---|
| **a) Render anew** (default) | The current DisplayList of a window or view is rendered into an offscreen CPU surface (`create_offscreen_surface`, section 12). | also for hidden or minimized windows, any scaling, selectable backend, deterministic, without GPU readback. Without the host system's window frames. |
| **b) Displayed image** (`FrameCapture`) | The most recently presented image is taken: with CPU raster directly from memory, with GPU via readback (`SkSurface::readPixels`). | exactly what the user sees, including GPU deviations. Only at the current size; GPU readback is slow. |
| **c) Whole screen** | Means of the operating system (screenshot portal of xdg-desktop-portal, X11, Windows, macOS) | **not covered by this specification.** Under Wayland only with the user's consent. |

```cpp
struct SnapshotOptions {
    std::optional<Rect> area;              // section in window coordinates, empty = whole window
    float               scale = 0.0f;      // 0 = scaling of the window
    std::string         backend;           // empty = active render backend in CPU raster mode
    bool                include_popups = false; // overlay the window's menus and tooltips
};

// Bitmaps in format B_RGBA32
std::future<std::expected<gfx::Bitmap, Error>> Window::snapshot(const SnapshotOptions& = {}); // from any thread
std::expected<gfx::Bitmap, Error>              View::snapshot(const SnapshotOptions& = {});   // only in the window's looper thread
std::future<std::expected<gfx::Bitmap, Error>> Window::capture_frame();                         // level b
std::expected<std::vector<std::byte>, Error> encode_png(const gfx::Bitmap&, std::string_view backend = {});
```

**Rules:**

- **S1:** Before the capture, the window's looper MUST process pending layout and pending invalidations. A snapshot therefore always shows a consistent state.
- **S2:** Level a renders the DisplayList unchanged. The result MUST be bit-identical to what the same backend in CPU raster mode would draw into the window at the same scaling.
- **S3:** With `include_popups`, the DisplayLists of open popup windows (menus, tooltips) are overlaid according to their position on the screen. The mouse pointer is never included.
- **S4:** PNG is produced by the backend's encoder (`SkPngEncoder` or `BLImageCodec`, `Backend::encode_png()`). A backend without an encoder returns `not_supported`; there is no embedded substitute library. The test kit writes its PNG files itself with libpng.

### 19.2 Export backends

```cpp
struct ExportOptions {
    enum class TextMode : uint8_t { paths, text } text = TextMode::paths;
    bool  embed_images = true;     // embed images as data: URI
    bool  pretty      = false;    // indentation and line breaks
    float scale       = 1.0f;     // factor for width/height, viewBox stays logical
};
```

The writers, `gfx::SvgExportBackend` (19.3) and `gfx::PdfExportBackend` (19.4), have the same two members:
`capabilities()` and `write(list, bounds, out, options)`. They share no base class: a program names the format it
wants, and nothing in the library chooses between them.

- Export backends use the same DisplayList as the render backends. Rules R1–R3 apply.
- An export backend MUST fully support the core profile.

### 19.3 SVG export backend

| DisplayList | SVG |
|---|---|
| `fill_rect`, `stroke_rect`, axis-parallel `draw_lines` | `<rect>` with `shape-rendering="crispEdges"` (rule A1) |
| `fill_rrect` (radius per corner), `fill_ring` | `<path>`, the ring with `fill-rule="evenodd"` |
| `fill_ellipse`, `stroke_arc`, `fill_convex_polygon`, `stroke_polyline` | `<ellipse>`, `<path>` with arc, `<polygon>`, `<polyline>` with `stroke-linecap` and `stroke-linejoin` |
| `stroke_rrect` | `<path>`, inset by `w/2` (the frame lies inside, 6.1) |
| linear gradient | `<linearGradient gradientUnits="userSpaceOnUse">` in `<defs>` |
| clip region | `<clipPath>` of rectangles in `<defs>`, deduplicated according to the DisplayList's clip table |
| `draw_image` | `<image>` with `data:image/png;base64,…`; images used several times go once into `<defs>` and then via `<use>`; a `src` between pixels is rounded to whole ones |
| `draw_glyph_run`, mode `paths` | glyph outlines as `<path>`. The text subsystem supplies the outlines (`TextSystem::glyph_outline(FontId, glyph)`). |
| `draw_glyph_run`, mode `text` | `<text>` with `font-family`, `font-size` and x/y lists per character. Only possible if `GlyphRun::text` is present and the clusters map 1:1, otherwise fallback to `paths`. |
| `draw_list` | `<g transform="translate(…)">` |

- **E1: Deterministic output.** The same DisplayList and the same options MUST yield byte-identical SVG: stable IDs (sequential in the order of first occurrence), numbers in a fixed format (at most 3 decimal places, no trailing zeros), fixed order of attributes.
- **E2:** `viewBox` corresponds to `bounds` in logical pixels; `width` and `height` are `bounds × ExportOptions::scale`.
- **E3:** Colors are written as `#rrggbb` with separate `fill-opacity` or `stroke-opacity`. This keeps them in the sRGB-encoded space as in 4.3.

### 19.4 Export via Skia (optional)

The Skia backend can additionally play back a DisplayList into `SkSVGCanvas` or a PDF document (`SkPDF::MakeDocument`). This is the basis for a **print function** modeled on Haiku's `BPrintJob`. E1–E3 do **not** apply to this path. Skia determines how text and clipping appear in the result.

The PDF path is implemented (`ngui_skia`, Skia's vcpkg feature `pdf`); the own SVG backend from 19.3 remains the path for SVG:

- **`gfx::PdfDocument`** writes pages of any size in points (1/72 inch, origin top left). `draw(list, area, at, points_per_pixel)` places a section of a list at a position on the page, with `pdf_points_per_pixel` = 0.75 (96 logical pixels per inch) as the default.
- **`gfx::PdfExportBackend`** writes a page of size `bounds × 0.75 × scale` points; `gfx::export_pdf()` is the shortcut for it.
- **Drawing:** The backend plays back the list as vectors. The edges of rule A1 lie on a grid of `PdfOptions::resolution` (576 dpi: 8 per point, 6 per pixel at 96 dpi, so that edges stay on whole pixels there); clip regions are set as paths, because regions do not know the page matrix. Glyph runs become text in embedded fonts; images are embedded losslessly (Deflate).
- **Determinism:** Without a date, the same lists yield the same bytes. Pages are at most `pdf_max_page_size` = 14400 points (200 inches) in size.
- **Recording for export:** `Window::record()` and `View::record()` record the window or view anew like `snapshot()` (S1), on the panel's background, and return the list; its `bounds()` are the area.

**Printing.** `PrintJob` follows Haiku: `begin_job()`, `draw_view(view, rect, where)` or `draw_list()`, `spool_page()`, `commit_job()`, `cancel_job()`; `paper_rect()` and `printable_rect()` in points, `where` relative to the printable area; a logical pixel is `PrintSettings::scale` percent of 0.75 points. The settings are a `PrintSettings` (printer, paper, orientation, margins, scale, copies, page range, file) instead of a `Message`; errors come back as `std::expected`. On commit, the pages (DisplayLists with placement) go to the program's `PrintService`. The core has none; `SkiaPrintService` from `ngui_skia` offers:

- the **PDF printer** `"PDF"`, which writes to `PrintSettings::file` (everywhere, the default when there are no other printers);
- **CUPS** under Linux, BSD and macOS: `libcups` is loaded via `dlopen` only when needed; printers are the destinations of `cupsGetDests` (instances as `name/instance`), a job is the PDF (`application/pdf`) with the options the user saved for the printer or instance (`cupsGetNamedDest`) and the option `copies`;
- **GDI** under Windows: printers from `EnumPrinters`, pages rasterized by Skia at the printer resolution (at most 300 dpi) (`render_page()`) and printed with `StretchDIBits`; paper size, orientation and copies in the `DEVMODE`, a file in `PrintSettings::file` goes to `DOCINFO::lpszOutput`.

The dialogs are separate windows, modal to the application and asynchronous like `Alert::go()`: `config_page(done)` shows "Page setup" (paper, orientation, scale), `config_job(done)` shows "Print" (the service's printers, file for a printer that writes files, copies, all pages or a range). Both return at once with the window's messenger; OK applies the settings to the job and calls `done(true)` on the window's thread, Cancel or closing calls `done(false)`. `settings()` therefore returns a copy.

### 19.5 Scope: SVG import

Displaying SVG *icons* in the user interface, that is, reading SVG and rendering it into the image, is not covered by this section. Suitable options would be Skia's SVG module (`SkSVGDOM`) or small libraries such as lunasvg or ThorVG. Haiku's HVIF icons would be a separate module.

## 20. Test kit for applications

The test kit makes applications built with the toolkit testable in an automated way. The toolkit uses the same building blocks for its own tests (section 21).

### 20.1 Goals

- Tests run **without a screen, window system or GPU** (CI).
- Tests are **deterministic**. Repeated runs yield the same results.
- Input travels **along the same path as real input**.
- There are **no waiting times**. Synchronization happens through the toolkit's idle state.

### 20.2 Headless platform

- An implementation of `NativeWindow` without a window system. Windows render into offscreen CPU surfaces. A virtual screen has configurable size and scaling.
- A **virtual clipboard** and a virtual drag & drop within the process
- Selection through the API (`Application::use_platform("headless")`) or the environment variable `NGUI_PLATFORM=headless`

### 20.3 Determinism

`TestEnvironment` fixes: backend `skia` with CPU raster, bundled test fonts, hinting off, fixed scaling, fixed look, fixed palette, fixed language.

- **T1: Time source.** Everything in the toolkit that depends on time (cursor blinking, tooltip delay, key repeat rate, double-click detection, animations, looper timers) MUST use the `Clock` interface and MUST NOT query the system clock directly. In test mode the test controls the clock (`driver.advance(500ms)`).

### 20.4 Test driver

```cpp
ngui::test::Driver d(app);
auto& w = d.window("Settings");
d.click(w.find<Button>("ok"));
d.type(w.find<TextField>("name"), "Example");
d.key(Key::Tab);
d.wait_for_idle();
EXPECT_EQ(w.find<CheckBox>("autosave").value(), BControlValue::On);
LIBNGUI_EXPECT_IMAGE_SNAPSHOT(w, "settings_after_input");
```

- **T2: Real input path.** Synthetic input (mouse, keyboard, mouse wheel, drag & drop) is injected **below** the distribution of events, that is, the same way the platform layer injects real events. Target determination, focus, event masks and mouse tracking are thereby tested as well.
- **T3: Idle state.** `wait_for_idle()` returns as soon as *all* of the following conditions are met:
  1. No looper has a message in its queue or in progress.
  2. The platform has no pending work.
  3. No timer is due at the current time of the `Clock`.

  Layout and drawing run as messages and are thus covered by condition 1. On a timeout the test fails and a diagnostic report is printed: which loopers are busy, which messages are pending, whether the platform has work and when a timer is due.
- **Queries:** `find<T>(name)`, `find_by_label`, `find_by_path("Window/Group/ok")`, `find_all<T>()`. The results offer `frame()`, `is_visible()`, `is_enabled()`, `has_focus()` and type-dependent values (`value()`, `text()`, `with()` for the others).

### 20.5 Snapshots

| Kind | Content | Macro |
|---|---|---|
| **Layout** | tree of the views with name, type, frame, visibility, as text | `LIBNGUI_EXPECT_LAYOUT_SNAPSHOT` |
| **DisplayList** | output of the dump backend (section 15) | `LIBNGUI_EXPECT_LIST_SNAPSHOT` |
| **SVG** | output of the SVG export backend (19.3) | `LIBNGUI_EXPECT_SVG_SNAPSHOT` |
| **Image** | PNG via `Window::snapshot` (19.1) with the tolerances from 21.2 | `LIBNGUI_EXPECT_IMAGE_SNAPSHOT` |

- Reference files are stored following the pattern `<look>/<scheme>/<testname>.<look>.<scheme>.<backend>.<scale>.<ext>`: one directory per look and in it one per color scheme (`light`, `dark`); snapshots without a look are `none/<testname>.none.<backend>.<scale>.<ext>`. A snapshot of a look names its scheme, or the check fails. Look and scheme stay in the file name, so a file keeps saying what it is outside its directory (reports, artifacts).
- `--update-snapshots` (or `NGUI_UPDATE_SNAPSHOTS=1`) adopts the current results as new references.
- If a comparison fails, an HTML report is produced with reference, result and difference image or text diff.

### 20.6 Layout lint

An application is rendered for a configurable matrix (looks, scalings 1.0/1.5/2.0, large font, long translations via pseudo-localization) and checked automatically for:

- overlapping sibling views
- truncated labels (report from the text subsystem about truncation)
- controls below their minimum size
- content outside the window or its parent view
- focus order that does not follow reading order (warning)

Findings are reported as a warning or an error. Individual views can be exempted.

### 20.7 Scripting and remote control

Modeled on Haiku's scripting protocol (`B_GET_PROPERTY`, `B_SET_PROPERTY`, `resolve_specifier`, `PropertyInfo`, the tool `hey`):

- **Messages:** `GET`, `SET`, `EXECUTE`, `COUNT`, `CREATE`, `DELETE` on properties
- **Specifiers:** direct, index, reverse index, name, range, chained (e.g. "`Value` of View `volume` of Window `Settings`")
- **Property tables per class:** The toolkit supplies standard properties. Window: `Title`, `Frame`, `Active`, `Hidden`. View: `Name`, `Frame`, `Hidden`, `Enabled`. Control: `Value`, `Label`. TextControl: `Text`. ListView: `Items`, `Selection`. Applications can add their own.
- **Remote control:** Through an optional transport over a local socket (Unix domain socket with `AF_UNIX` on all systems, including Windows) with serialized messages, the app can be controlled from another process. For this there is a command-line tool analogous to `hey`.
- **T4: Security.** The transport is **off** by default. It is in a library of its own, `ngui::remote`, which the application links and installs (ADR-154), and becomes active only when explicitly enabled (function call or startup parameter), listens only locally and MUST NOT ever be reachable over the network. The socket is accessible only to the user under whom the app runs. In addition, every connection identifies itself with a token (24.14): the app generates it at every start of the transport from the system's random source (32 bytes, as 64 hexadecimal digits) and puts it in a file next to the socket that only the user can read (mode 0600, under Windows a non-inherited access list with only the user). The first request of a connection MUST be `remote_hello` with this token and MUST NOT be larger than 64 KiB; otherwise the app closes the connection without a reply (for a request announced as larger, before it allocates memory for it).

### 20.8 Record & Replay

- **Recording:** input events at the platform level with timestamps from the `Clock`, plus the initial state (window sizes, look, scaling, settings).
- **Replay:** in headless mode with a virtual clock. A bug from the field thus becomes a regression test.
- **T5: Privacy.** Recordings can contain typed text. Recording happens only after explicit consent. Password fields are never recorded in plain text.
  - **Consent:** The application calls `Application::start_recording(file)` only after the user has consented. Whoever starts the application with `NGUI_RECORD=<file>` thereby consents. The recorder is in the library `ngui::remote` (ADR-154); without it neither works.
  - **The file** is readable only by the user. `ngui-replay --dump <file>` shows what it contains.
- Replays are only as deterministic as the application itself. The application must abstract network, file system and randomness itself where needed.

### 20.9 Integration into test frameworks

- Adapter for GoogleTest (macros from 20.5 in `<libngui/test/gtest.hpp>`, fixtures with `TestEnvironment`); there is no adapter for Catch2
- Labels for CTest, reports and difference images as CI artifacts
- For the tests of looks, including those outside NewGUI: `<libngui/test/look_calls.hpp>` with every drawing method of `ControlLook` (`every_look_call()`: Haiku's methods, `every_added_look_call()`: NewGUI's additions) and the states that change the drawing (`look_states()`). A `static_assert` on the interface version requires that a new version adds its methods there (L8).

### 20.10 Limits

- Dialogs of the host system (e.g. its file chooser) are replaced by placeholders in headless mode and are not tested.
- Deviations on a real GPU are covered only by conformance level G (21.4), not by the test kit.
- Screenshots at level c (19.1) are not included.

## 21. Test strategy and conformance

### 21.1 Test levels

1. **Unit tests** for types, region algebra and path construction in the backends (e.g. outlines of rings and of rounded rectangles with different radii).
2. **Snapshot tests of the DisplayList:** A control in a defined state is recorded, output with the dump backend and compared with a checked-in reference. These tests are deterministic and run without a GPU.
3. **Golden-image tests per backend:** rendering into an offscreen surface and comparison with reference images.
4. **Comparison between backends:** Skia against Blend2D on the same test corpus, later also Skia CPU against Skia GPU.
5. **Tests at the level of controls and applications** with the test kit from section 20: headless mode, test driver, snapshots, layout lint.

### 21.2 Conformance criteria (starting values, to be calibrated)

| Primitive class | Criterion |
|---|---|
| axis-parallel primitives without AA (A1/A3) | **pixel-identical** |
| AA geometry (ellipses, rounded corners, arcs, diagonals) | ≤ 1 % deviating pixels, maximum channel difference ≤ 32/255 |
| gradients | maximum channel difference ≤ 3/255 |
| text | ≤ 3 % deviating pixels in the bounding-box area, baseline positions identical; a pixel deviates only if a component differs by more than 3/255 (noise floor: the gradients of the controls around the text differ by 1–2/255 between platforms, measured on macOS arm64) |
| AA geometry of two rasterizers (backend against backend, CPU against GPU), including many elements in one image | mean channel difference ≤ 3/255, at most 0.5 % of the pixels more than 64/255 apart (`compare_rasterizers()`; calibrated with Skia against Blend2D and Skia on Mesa's llvmpipe against Skia's CPU raster) |

### 21.3 Test corpus

- All public `draw_…()` methods of the respective ControlLook in the states normal, hover, focused, activated, disabled and default button, each at `scale` 1.0 and 2.0.
- ~~Reference images for a 1:1 port: screenshots from a real Haiku with **the same active ControlLook** (for phase 1 thus BeControlLook, to be selected in the Appearance preferences) and the same font configuration. For AA geometry the tolerances from 21.2 apply because of the different rasterization of ellipses.~~ **Dropped (24.11):** There are no reference images from Haiku; NewGUI produces the references itself, for 1:1 ports too.
- **Matrix of look and backend:** Every combination of registered look and backend has its own reference set (section 18.7).
- ~~Exception: the pressed state in BeControlLook (substitute for invert, section 16) gets its own, newly produced reference.~~ **Dropped (24.11):** NewGUI produces all references itself; an exception is no longer needed.

### 21.4 Conformance levels

The core profile is fulfilled step by step. A backend reaches a level when it passes all tests of that level.

| Level | Scope | Reached in | Acceptance criterion |
|---|---|---|---|
| **C1** | all core operations **without** gradients | phase 1 (Skia, CPU raster) | BeControlLook corpus. Axis-parallel primitives pixel-identical to the own reference (21.3, 24.11), radio buttons (ellipses, arcs) and arrow triangles within the AA tolerance |
| **C1×** | C1 in the comparison of backends | phase 2 | Skia and Blend2D backends pixel-identical to each other for **all** axis-parallel primitives of the BeOS corpus |
| **C2** | full core profile including linear gradients with 2–4 stops | phase 3 | HaikuControlLook corpus on all available backends, tolerances from 21.2 |
| **G** | the level reached by then, on a GPU surface | phase G | deviation from the CPU raster reference of the same backend within the tolerances from 21.2 |

## 22. Data basis

Direct `view->…` calls were counted:

| Call | Haiku (3,950 lines) | Flat (2,167 lines) | Be (3,142 lines) |
|---|---|---|---|
| `PushState`/`PopState` | 27/28 | 15/16 | 21/21 |
| `ClipToRect` | 23 | 15 | 13 |
| `ClipToInverseRect` | 15 | 15 | 0 |
| `FillRegion` | 2 | 2 | 2 |
| `SetHighColor`/`SetLowColor` | 69/1 | 36/1 | 75/5 |
| `FillRect` | 30 | 20 | 21 |
| `StrokeRect` | 1 | 1 | 8 |
| `BeginLineArray` + `AddLine` | 11 + 55 | 6 + 32 | 33 + 270 |
| `StrokeLine` | 21 | 9 | 19 |
| `FillEllipse` | 31 | 6 | 4 |
| `StrokeRoundRect` | 2 | 1 | 0 |
| `FillTriangle`/`StrokeTriangle` | 1/0 | 1/0 | 7/4 |
| `StrokeArc`/`StrokeEllipse` | 0/0 | 0/0 | 4/1 |
| `FillShape`/`StrokeShape` | 1/3 | 0/0 | 0/0 |
| `SetPenSize`/`SetLineMode` | 3/1 | 0/0 | 3/0 |
| `MovePenTo` | 3 | 0 | 1 |
| `DrawString` | 5 | 0 | 5 |
| `DrawBitmap` | 2 | 0 | 2 |
| `SetDrawingMode` | 25 | 13 | 17 |

Further findings:
- **Gradients:** exclusively `BGradientLinear`, stops at 0/255 or 0/132/136/255. Per look: Haiku 27, Flat 8, **Be 0** (lines with `BGradientLinear`).
- **Inheritance:** `BeControlLook` derives directly from `BControlLook` and is self-contained. `FlatControlLook` derives from `HaikuControlLook`.
- **AA geometry in BeControlLook:** `FillEllipse` and `StrokeArc` only for radio buttons (`BeControlLook.cpp:358–395`), `FillTriangle` for arrows and markers (e.g. lines 760–794, 1212, 1235). Everything else is axis-parallel.
- **Drawing modes:** `B_OP_COPY` 12 times, `B_OP_OVER` 15 times, `B_OP_ALPHA` 15 times, `B_OP_INVERT` once. `SetBlendingMode(B_CONSTANT_ALPHA, B_ALPHA_OVERLAY)` twice.
- **Transformations:** none in the ControlLooks.
- **Shapes:** only line segments, no Bézier curves. Round cap and round join once.
- **Rounded corners:** are emulated in `HaikuControlLook.cpp` (lines 3283–3626, about 345 lines) by clipping to the corner rectangle plus layered `FillEllipse`. Another roughly 200 lines (3627–3825) go to `_DrawRoundBarCorner` and related helpers.
- **Rest of the Interface Kit** (without ControlLooks, View, Picture*): `DrawString` 28, `ConstrainClippingRegion` 15, `DrawBitmap(Async)` 16, `InvertRect` 5, `CopyBits` 5, `DrawPicture` 4, `RotateBy` 1 (TabView).
- **ControlLook calls outside the looks:** 30 source files of the Interface Kit use `be_control_look`. Calls that do not draw: `DefaultLabelSpacing` 30, `Flags` 10, `DefaultItemSpacing` 10, `GetScrollBarWidth` 4, `ComposeIconSize` 3, `SliderBarColor` 2, `get_insets` 2, `ComposeSpacing` 1.
- **Mutable state in looks:** `HaikuControlLook` and `BeControlLook` have the members `fCachedOutline`, `fCachedWorkspace` and `fBackgroundInfo`. They are used only for labels on the Tracker desktop (`HaikuControlLook.cpp` from line 2250).
- **Scripting in Haiku:** 29 files of the Interface Kit implement `resolve_specifier`. `src/kits/app/PropertyInfo.cpp` comprises 564 lines; the command-line tool is `src/bin/hey.cpp`. Among others, `Window.cpp` (22 places), `Control.cpp` (10) and `View.cpp` (6) work with `B_GET_PROPERTY`/`B_SET_PROPERTY`.
- **Screenshots in Haiku** are produced on the server side (`BScreen::GetBitmap` → `AS_READ_BITMAP`, `PrivateScreen.cpp`).

## 23. Size estimate in lines of code

> **Planning status of 2026-11-22.** The estimate served planning before the implementation; the numbers are not kept up to date.

### 23.1 Preliminary remarks

- What is counted is **net lines of code** including headers, without blank and comment lines.
- Uncertainty **±50 %**. The values are orders of magnitude for planning, not commitments.
- External libraries (Skia, Blend2D, FreeType, HarfBuzz) are **not** counted.
- Where Haiku code can be reused, the size of the original is given as the reference. Haiku is under the MIT license; copyright notices must be preserved.
- All estimates assume the modernized API according to principle K1.
- The skeleton, controls, text subsystem and platform layer were estimated in a separate document (`toolkit-gesamtumfang.md`). It is outdated and has not been in the repository since 2026-11-30; the Git history contains it.

### 23.2 Modules

| # | Module | Content | Reference size | Estimate (lines) |
|---|---|---|---|---|
| M1 | **gfx basic types** | `Point`, `Size`, `Rect`, `RRect`, `Radii`, `Color`, `Line`, helper functions | Haiku `Rect.cpp`/`Point.cpp` + headers ≈ 830 | 500 – 800 |
| M2 | **Region** | rectangle region with ∩, ∪, \ and banding | Haiku `RegionSupport.cpp` 1,641 + `Region.cpp` 557 + headers ≈ 450 → port | 1,800 – 2,400 |
| M3 | **Canvas front end** | API from section 6, state stack, translation, clip computation, validation | — | 600 – 900 |
| M4 | **DisplayList** | op stream, clip table, resource references, iterator, serialization, bounds | — | 900 – 1,400 |
| M5 | **Paint and gradient** | `Paint`, `LinearGradient`, color computation, conversion of the Haiku offsets | Haiku `Gradient*.cpp` ≈ 720 (only partly relevant) | 250 – 400 |
| M9 | **Skia backend (CPU raster)** | player, region → `SkRegion`, paint conversion, images, text blobs, raster surface | — | 900 – 1,500 |
| M9b | **Skia GPU surface** | Ganesh or Graphite, context and swapchain management, flush | — | 200 – 400 |
| M18 | **Blend2D backend** | player, clip fan-out, path construction for rounded rectangles and rings, gradients, glyph runs | — | 700 – 1,100 |
| M10 | **Dump backend** | text output | — | 300 – 500 |
| M11 | **Backend infrastructure** | `Backend`, `Caps`, `Surface`, CPU presenter, registry for handles, backend selection, pixel density | — | 400 – 700 |
| M12 | **Compatibility layer (internal)** | gone since 2026-12-22 (ADR-153, section 17) | — | — |
| M13-Be | **BeControlLook, 1:1 port** | transfer BeControlLook onto M12, substitute for invert | original 3,142 | 2,900 – 3,200 |
| M13-Haiku | **HaikuControlLook, 1:1 port** | transfer HaikuControlLook onto M12 | original 3,950 | 3,600 – 4,000 |
| M13-Haiku-V | **HaikuControlLook, simplified** | rewrite with `fill_rrect`/`fill_ring`/`draw_lines`, without corner emulation, replaces M13-Haiku | original 3,950, of which ≈ 545 corner helpers | 1,800 – 2,500 |
| M13-Flat | **FlatControlLook, port** (optional) | overrides parts of the Haiku look | original 2,167 | 2,000 – 2,200 |
| M16 | **ControlLook interface** | `ControlLook`, `DrawContext`, `LookInfo`, `Insets`, flags and enums, default implementations for L8 | Haiku `ControlLook.h` + `ControlLook.cpp` (about 60 virtual methods) | 400 – 600 |
| M17a | **Look registry, selection at startup** | registry, setting, check according to L9, fallback | — | 150 – 250 |
| M17b | **Switching at runtime, look per window** | atomic exchange, snapshot per cycle, `LOOK_CHANGED`, relayout, override per window | — | 200 – 350 |
| M17c | **Plugin loader** (optional) | `dlopen`/`LoadLibrary`, version check, deleter bound to the library | — | 150 – 300 |
| M19 | **Screenshot API** | `Window::snapshot`, `View::snapshot`, `capture_frame`, overlaying popups, PNG encoding | Haiku: server-side (`AS_READ_BITMAP`) | 200 – 400 |
| M20 | **SVG export backend** | mapping according to 19.3, deterministic output, text as paths or as text | — | 600 – 1,000 |
| M21 | **Extension of GlyphRun** | `text`, `clusters`, recording in the DisplayList, `glyph_outline` in the text subsystem | — | 50 – 100 |
| M22 | **Headless platform** | virtual windows and screen, virtual clipboard, `Clock` controlled by the test | — | 300 – 600 |
| M23 | **Test driver** | input injection, `wait_for_idle` with diagnostics, queries, snapshot macros, adapters for test frameworks | uses M14 | 800 – 1,500 |
| M24 | **Layout snapshot and layout lint** | text output of the view tree, checks according to 20.6, matrix runs | — | 300 – 600 |
| M25 | **Scripting protocol** | messages, specifiers, property tables, standard properties of the toolkit classes | Haiku `PropertyInfo.cpp` 564 + `resolve_specifier` in 29 files | 1,000 – 2,000 |
| M26 | **Remote control** | local transport, enabling according to T4, command-line tool | Haiku `hey.cpp` | 300 – 600 |
| M27 | **Record & Replay** | recording and replay, initial state, protection of password fields | — | 400 – 800 |
| M28 | **Export via Skia** (optional) | `SkSVGCanvas`, `SkPDF` according to 19.4 | — | 100 – 200 |
| M14 | **Test infrastructure** | offscreen rendering, image comparison with tolerance, reports, snapshot mechanics | — | 800 – 1,200 |
| M15 | **Tests** | unit, snapshot and golden tests (corpus according to 21.3) | — | 2,500 – 4,000 |

Not part of this specification, but for context:

| # | Module | Content | Estimate (lines) |
|---|---|---|---|
| T1 | Text subsystem | font management (FreeType), shaping (HarfBuzz), BiDi, line breaking according to UAX #14, metrics, truncation (port of Haiku's `truncate_string`), paragraph layout. Worked out in `toolkit-gesamtumfang.md`. | 2,800 – 5,400 |
| B1 | Build integration of Skia and Blend2D | package sourcing, pinning, CMake targets (build scripts, no production code) | 100 – 300 |

### 23.3 Totals by project phase

| Phase | Goal | Modules | Lines (production code) | Tests (M14 + M15) | Conformance |
|---|---|---|---|---|---|
| **1** | core profile with **Skia (CPU raster)**, **BeOS look**, basic equipment of the test kit | M1–M5, M9, M10–M12, M13-Be, M16, M17a, M19, M21–M24 | **11,550 – 17,050** | 2,800 – 4,600 | C1 |
| **2** | Blend2D as second backend (proof), SVG export | + M18, M20 | **+ 1,300 – 2,100** | + 700 – 1,200 | C1× |
| **3** | **Haiku look**, switch look at runtime | + M13-Haiku, M17b | **+ 3,800 – 4,350** | + 1,200 – 1,900 | C2 |
| **G** | Skia with GPU surface (any time from phase 1 on) | + M9b | **+ 200 – 400** | + 200 – 400 | G |
| 4a (optional) | simplify the Haiku look | M13-Haiku-V replaces M13-Haiku | **net − 1,100 to − 2,200** | regenerate references | C2 |
| 4b (optional) | Flat look | + M13-Flat (requires phase 3) | **+ 2,000 – 2,200** | + 500 – 800 | C2 |
| 4c (optional) | looks as plugins | + M17c | **+ 150 – 300** | + 100 – 200 | — |
| 4d (optional) | scripting and remote control | + M25, M26 | **+ 1,300 – 2,600** | + 300 – 600 | — |
| 4e (optional) | Record & Replay (requires M22, M23) | + M27 | **+ 400 – 800** | + 200 – 400 | — |
| 4f (optional) | export via Skia (SVG/PDF, printing) | + M28 | **+ 100 – 200** | + 100 – 200 | — |

**Total of phases 1–3:** about **16,650 – 23,500 lines** of production code and 4,700 – 7,700 lines of tests, with phase G about 16,850 – 23,900 lines.

**Compared with draft 0.4**, phase 1 adds the screenshot API, the GlyphRun extension, the headless platform, the test driver, and layout snapshot and layout lint (M19, M21–M24, together 1,650 – 3,200 lines), and phase 2 adds the SVG export (M20, 600 – 1,000). Scripting, remote control, Record & Replay and the export via Skia are optional (4d–4f, together 1,800 – 3,600).

**Compared with draft 0.3** (ImGui first), M6a, M6b, M7 and M8 are dropped, together 2,700 – 4,200 lines (appendix A).

Switching at runtime (M17b) is in phase 3, because only from there on is there a second look. The interface (M16) and rule L4 (immutable look objects) apply **from phase 1 on**, however. Otherwise the BeOS port would have to be touched again later.

The compatibility layer M12 was kept as long as the looks were 1:1 ports. Since 2026-12-22 it is gone (ADR-153).

Roughly speaking, the replaceable canvas layer without ControlLook, text and backends (M1–M5, M10–M12) comprises about **5,550 – 8,300 lines**, with the Skia backend (M9) about 6,450 – 9,800. Around 1,800 – 2,400 of these (M2) are a largely mechanical port from Haiku.

### 23.4 Assessment

- There is **no throwaway code** anymore. Every backend module is kept or is explicitly marked as a touchstone (M18).
- Replaceability itself (M3, M4, M10, M11 and the discipline of R1–R3) costs about **2,200 – 3,500 lines**, around 19–21 % of phase 1 (including the basic equipment of the test kit). Replaceability of the looks (M16, M17a–c) adds 900 – 1,500 lines, of which 550 – 850 are in phase 1.
- **Phase 2 is the actual proof of the architecture.** If the BeOS look is pixel-identical on Skia and Blend2D for all axis-parallel primitives (C1×), replaceability works. Without Blend2D this proof is missing. Then only rules R1–R3 and the snapshot tests with the dump backend remain.
- **The test kit deliberately belongs in phase 1.** The toolkit itself already needs headless mode, `wait_for_idle`, screenshots and layout snapshots for its own tests. Every later phase benefits from it.
- The largest one-time effort, which appears in no line count, is the **integration of Skia** (package, milestone, compiler settings, binary size, see 13.5). With a prebuilt package this is, by estimate, a matter of days.
- Lines of code say only so much about the effort. The port of the region code (M2) is simple per line. The path construction in the Blend2D backend and the pixel semantics (A1/A3), which must be exactly right in all backends, take more effort.

## 24. Open points

All points are decided (as of 2026-11-30); the decisions are given with the points.

1. **Linear blending:** ~~gamma-naive like Haiku (default) or linear like modern Skia?~~ **Decided (2026-11-28): both, as in Haiku.** The drawing surface blends gamma-naively like Haiku's app_server (default, 4.3); `Application::set_blending(gfx::extension::Blending::linear)` or `NGUI_BLENDING=linear` switches all windows to linear light (Skia with `kSRGBA_8888`, on the CPU as on the GPU). A backend without `Caps::linear_blending` stays gamma-naive. Icons always blend linearly like Haiku's IconRenderer (gamma table 2.2).
2. **Fractional scaling:** ~~rounding rule for clips and A1 primitives at `scale = 1.25/1.5`. Possible rules: round to device pixels, or round logically and then scale.~~ **Implemented (2026-11-23): scale first, then round to device pixels.** Skia and Blend2D map every edge of A1 primitives and clip rectangles with `floor((v + offset) · scale + 0.5)` (A1 in 4.4, clips in 13.2); at scaling 1.5, `[1, 3)` becomes `[2, 5)` (`SkiaBackendTest`, `CrossBackendTest`).
3. **Subpixel positioning of glyphs:** ~~Are three variants enough? How to deal with subpixel AA (LCD)? Proposal: only grayscale AA in the core profile.~~ **Decided (2026-11-28): grayscale AA, subpixel positions of the backend.** The three variants come from the rejected glyph atlas (appendix A.4). Skia draws with subpixel positioning, without hinting and with grayscale AA (13.4); its glyph cache distinguishes four positions per axis (quarter pixels). Blend2D fills the outlines of the glyphs at the exact position. Subpixel AA (LCD) is not planned: it requires an opaque background and the subpixel arrangement of the screen, and snapshots would differ per screen.
4. **Substitute for invert** ~~in TextView and ColumnListView: the color for selection highlighting must be defined in the ControlLook.~~ **Implemented, without an entry in the ControlLook:** As in Haiku, only `TextView` inverts (there `B_OP_INVERT`). NewGUI fills the selection with the inverted background color and draws its text in the inverted text color as long as the view is active (2026-11-24). Like Haiku's, `ColumnListView` highlights with the system colors `list_selected_background` and `list_selected_item_text`, lightened without focus; every color can be changed with `SetColor()` (2026-11-26).
5. **GPU variant of Skia (phase G):** ~~Ganesh or Graphite, GL, Vulkan or Metal depending on the platform.~~ **Implemented (2026-11-26): Ganesh with OpenGL** on all platforms, drawn on the main thread of the SDL platform (13.3); Graphite, Vulkan, Metal and Direct3D are not built in. The GPU is switched on only on request (item 12).
6. **Sourcing Skia:** ~~vcpkg, JetBrains `skia-pack` or Aseprite builds? Which milestone? Which modules can be dropped (e.g. PDF, SVG, Skottie) to reduce the binary size?~~ **Implemented: the vcpkg port `skia`**, milestone 148 (via the `builtin-baseline` in `vcpkg.json`), only with the features `png`, `freetype`, `gl` and `pdf` (NewGUI's feature `skia`). Dropped are Skia's SVG and Skottie, Vulkan, Metal and Direct3D, fontconfig (the text subsystem finds the fonts, X1), and HarfBuzz and ICU (the text subsystem does the shaping too).
7. **Limit for the clip fan-out** ~~in the Blend2D backend (14.2) must be measured.~~ **Measured and decided (2026-11-28): no limit.** The benchmark `Clip/<Backend>/<n>` (page "CPU path performance") rasterizes 448 operations, as in a window full of controls, on 512 × 512 pixels under *n* bands. Locally, Blend2D needs 0.58 ms for one rectangle (Skia 1.8 ms) and about 0.19 ms more for each further rectangle: 3.3 ms at 16, 48 ms at 256 rectangles, while Skia stays at around 2 ms. From about ten rectangles on, Blend2D is therefore slower. In real windows this hardly occurs: in the benchmarks' window, 1848 of 1849 operations have one clip rectangle, one has three. Skia is the default backend; Blend2D safeguards replaceability (item 10); the fan-out therefore stays without a limit.
8. **Glow and outline of labels:** ~~Does the multiple-draw emulation belong in the ControlLook, or is `blur_filter` taken into the extended profile early?~~ **Decided (2026-11-28): in the ControlLook as in Haiku, no `blur_filter`; dropped in NewGUI.** Haiku's `HaikuControlLook::DrawLabel()` draws glow and outline only for labels on the Tracker desktop (windows with desktop feel and the background option to outline text), by drawing several times with false bold and alpha. NewGUI has no desktop; the port therefore leaves it out. **Addendum (2026-11-29):** Glow and outline are back, without Haiku's cache of the desktop settings: the looks draw them for labels with `ControlState::label_halo` (labels on a busy background; the base color is that of the background); the controls do not set the flag themselves.
9. **Overall impression beyond the ControlLook:** These points lie outside the specification, but they shape whether the user interface feels "like BeOS":
   - **Window frames:** Without a module of its own, the host system supplies them. A title tab in Be style requires client-side decorations. As a rough estimate that is 1,500 – 2,500 lines; the reference is the decorators in `src/add-ons/decorators/BeDecorator` and `src/servers/app/decorator`. **Implemented (2026-11-27):** Haiku's decorators per look (Be, Haiku, Flat) draw the frame on request (`Application::set_window_frames()`, `NGUI_WINDOW_FRAMES=look`) into transparent windows; without transparency the system's frame stays. **Extended (2026-12-02):** The look supplies its frame through the public interface `WindowDecorator` (`ControlLook::create_window_decorator()`, 18.9), including a look outside NewGUI; a button to minimize and the part of the frame under the mouse were added.
   - **System colors:** ~~adopt Haiku's default values from `headers/private/interface/DefaultColors.h` or read colors from the host (e.g. dark mode)?~~ **Decided (2026-11-27): both.** NewGUI shows Haiku's light or dark default colors, depending on the system's choice (live, `ColorScheme`, `NGUI_COLOR_SCHEME`); the system's accent color is factored in as in Haiku's Appearance preferences. **Extended (2026-12-02):** A look can bring its own system colors, which then apply instead of Haiku's (18.10).
   - **Font:** Haiku uses Noto Sans by default. A look after BeOS R5 requires a different font choice in the text subsystem. **Decided (2026-11-28):** A look names its role fonts (`LookInfo::fonts`); the BeOS look draws in Liberation Sans and Mono (SIL OFL, built in), Haiku and Flat stay with Noto. What Liberation lacks comes first from Noto, then from the system's fonts; the sizes stay the same. The text subsystem follows the application's current look; a switch also measures controls with a fixed frame anew, so that 18.7 applies.
   - **Icons:** HVIF vector icons need a renderer of their own. The reference is `src/libs/icon`; the module is not planned so far. **Decided (2026-11-28): no HVIF.** Haiku's icons exist as SVG (`data/icons/haiku/svg/`) and are drawn with lunasvg, with Haiku's levels of detail and, as there, in linear light; file types and their icons come from Haiku's MIME database (`MimeType`).
   - **Views without ControlLook** (e.g. `ListView`) follow the look only through the system colors.
10. **Blend2D after phase 2:** ~~keep or remove?~~ **Decided (2026-11-25): keep.** The backend stays in CI (presets `skia` and `docs`) and continuously safeguards replaceability (`CrossBackendTest`). Blend2D 0.12 from vcpkg is used, license zlib.
11. **Reference backend from Haiku's `Painter`:** ~~The AGG-based `Painter` of the app_server (`src/servers/app/drawing/Painter`) implements exactly the pixel semantics of BView. Extracted, it would be a test oracle that is pixel-identical to Haiku for 1:1 ports. It depends heavily on app_server classes, however; effort and benefit have to be weighed.~~ **Decided (2026-11-28): rejected.** NewGUI does not compare with Haiku automatically: a pixel-faithful reproduction of Haiku is not a goal. The 1:1 ports adopt Haiku's drawing code; NewGUI produces their reference images itself (21.3).
12. **Performance of the CPU raster path:** ~~From which window size or which share of redrawn area phase G becomes necessary must be measured.~~ **Measured and decided (2026-11-28): the CPU stays the default, the GPU on request.** The benchmarks in the package `ngui_bench/` run in the docs workflow (page "CPU path performance"). Since #159 a window rasterizes only the changed areas (`Backend::begin_partial_frame()`): a small change costs under 0.6 ms at 1920 × 1080 on the CI machine and a good 2 ms at 3840 × 2160. A full redraw, for example when resizing, costs 5 ms or 13–18 ms respectively, with linear blending about eight times as much. That suffices for usual windows up to 4K; the GPU path (phase G) stays opt-in (`NGUI_RENDERER=gpu`, `SdlPlatform::set_gpu_rendering()`), because it depends on the drivers.

13. **Default text mode in the SVG export:** ~~`paths` (faithful to the original) or `text` (selectable, smaller, but dependent on the viewer's fonts)?~~ **Implemented (2026-11-25): `paths`.** The default of `ExportOptions::text` is the outlines of the glyphs, each once in `<defs>`; `TextMode::text` writes `<text>` with the font family on request and falls back to outlines where glyphs do not correspond 1:1 to characters.
14. **Remote control:** ~~Is enabling according to T4 enough, or should every connection additionally be authenticated with a token?~~ **Decided (2026-11-28): additionally a token** (T4). Under Linux and macOS the app checks the user of the peer, under Windows it does not; a custom directory from `enable_remote_control(dir)` is checked on no system. The token closes both gaps: its file protects itself wherever it lies (created exclusively, without following links). Processes of the same user may still control the app, just as any process can under Haiku. The comparison takes the same time regardless of how much of the token matches.
15. **Record & Replay:** ~~Which fields besides password fields are masked by default?~~ **Decided (2026-11-25):** no others. Masked are password fields (`TextView::hide_typing()`) and every view that the application marks as private with `View::set_input_private()`, together with the views inside it. Everything else is recorded in plain text, so that a replay types real text. Masked means: every typed character becomes "•", the key code becomes 0. Keys that type no character and key-downs with Command are preserved, with their key code; a key that types a character is masked also with Control or Option held (since 2026-12-19, ADR-084).
16. **Storage of the reference files:** ~~The matrix of look, backend and scaling produces many images. Git LFS, a separate reference repository, or only SVG and layout snapshots in the main repository?~~ **Implemented: everything in the main repository, without LFS** (`tests/snapshots/`, as of 2026-11-28 about 0.8 MB): PNG references only for Skia, at scaling 1 and 2. `CrossBackendTest` compares Blend2D against Skia instead of against its own images; alongside are SVG and text snapshots (accessibility). If the directory grows significantly, the question is to be raised again.

---

## Appendix A: Rejected alternative – ImGui backend

In drafts 0.1 to 0.3, a backend based on the drawing layer of Dear ImGui (`ImDrawList`) was planned as the first backend. It was rejected with draft 0.4.

**Rationale:**

- Because of the requirements of this specification, the backend would have had to build almost everything itself: glyph runs by glyph ID, clip regions, rounded rectangles with a radius per corner, rings, gradients with up to 4 stops, caps and joins. ImGui would only have contributed the tessellation with AA and the GPU binding.
- The modules needed for this (A.6) comprise 2,700 – 4,200 lines, which would have been dropped after the switch to Skia. The Skia backend itself has 900 – 1,500 lines.
- The advantages of ImGui (simple build, small binary size, GPU from day one) outweigh this extra effort only if a target system explicitly has to do without Skia.

**When to reassess:** for an embedded target system, a required very small binary size, or a pure GPU environment without Skia. The architecture (section 3, rules R1–R3) allows such a backend to be added at any time.

The following design is kept for documentation and is **not normative**.


### A.1 Mapping of the operations

| Operation | Implementation |
|---|---|
| `fill_rect` (without gradient) | `ImDrawList::AddRectFilled`, edges rounded to pixels, without AA |
| `fill_rect` (with gradient) | split the rectangle into bands at the stops along the gradient axis, colors per vertex. For axis-parallel gradients this is exact. |
| `fill_rrect` | **own tessellation**, since ImGui knows only a uniform radius: per corner a quarter arc with adaptive segment count, fan, AA fringe |
| `fill_ring` | own tessellation: triangle strip between outer and inner contour with the same segmentation |
| `fill_ellipse` | `AddEllipseFilled`, or own tessellation if a gradient is set |
| `fill_convex_polygon` | `AddConvexPolyFilled` |
| `stroke_rect`/`stroke_rrect` | as `fill_ring` with an inset inner contour |
| `stroke_polyline` | `AddPolyline`. For `Cap::round` and `Join::round`, discs (`AddCircleFilled`, radius `w/2`) are added at ends and corners. `Cap::square` extends the end segments by `w/2`. |
| `stroke_arc` | `PathArcTo` + `PathStroke` |
| `draw_lines` | axis-parallel as `AddRectFilled` (exact according to A3), otherwise as `AddLine` |
| `draw_image` | `AddImage` with the texture from the registry, `alpha` in the vertex color |
| `draw_glyph_run` | quads from the **own glyph atlas** (A.4) via `PrimReserve`/`PrimRectUV` |
| `draw_list` | recursive playback with offset |

### A.2 Clipping

- For each operation with a clip region of *n* rectangles, the geometry is produced once and emitted *n* times with different `PushClipRect`. The vertex data is reused by duplicating only the index ranges.
- Above a configurable threshold (proposal: *n* > 8), clipping against the region SHOULD instead be done on the CPU.

### A.3 Gradients on arbitrary geometry

- The vertex color results from the projection onto the gradient axis, analogous to `ImGui::ShadeVertsLinearColorGradientKeepAlpha`.
- With more than 2 stops, the geometry MUST be split at the isolines of the stops, so that no triangle spans a stop. Otherwise the kink of the glossy gradient blurs.
- Alternatively, a fragment shader MAY be used via `ImDrawCallback`. That then counts as an extension of the GPU backend.

### A.4 Glyph atlas

- It rasterizes glyphs by `(FontId, glyphIndex, size_px × scale, subpixelX ∈ {0, ⅓, ⅔})` with FreeType.
- Packing via `stb_rect_pack`, several atlas pages, LRU eviction.
- ImGui's font engine is **not** used.

### A.5 What the backend uses from ImGui

`ImDrawList`, `ImDrawData` and the renderer backends (`imgui_impl_opengl3`, `imgui_impl_vulkan`, `imgui_impl_metal`). Not used are the widget part, the ID system, `ImGuiIO` input and `ImFontAtlas`. An `ImGuiContext` is needed only insofar as `ImDrawListSharedData` requires it.

### A.6 Formerly planned modules

| Former no. | Module | Estimate (lines) |
|---|---|---|
| M6a | tessellation: geometry | 600 – 900 |
| M6b | tessellation: gradients | 200 – 400 |
| M7 | ImGui backend | 1,200 – 1,800 |
| M8 | glyph atlas | 700 – 1,100 |
| G1 | adaptations to ImGui's GPU backends (extended only) | 300 – 600 |
