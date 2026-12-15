# Haiku cursors → SVG

- `svg/` – 29 SVGs converted 1:1 from the Icon-O-Matic files (64-unit canvas, same converter
  and semantics as the icon set). Source material, not meant for NewGUI (drawn at their own
  64 px they would be cursors Haiku never shows); they carry the same `ngui.hotspot` circle as
  `cursor-22px/`, at the same coordinates, since Haiku draws the 64 units at 32 px (2 units a
  pixel).
- `cursor-22px/` – the same artwork cropped the way Haiku's app_server uses it: the 64-unit icon
  is rendered at 32 px and only the top-left 22 × 22 px are kept
  (`CursorManager::_RenderVectorCursor`), i.e. `viewBox="0 0 44 44"`, `width/height="22"`.
  All artwork lies inside that area. Each file names its hotspot in `<desc>`.
  For NewGUI (`BCursor::FromSvg()`) each file also marks its hotspot with a circle of radius 0,
  which draws nothing: `<circle id="ngui.hotspot" cx="3" cy="3" r="0"/>`, in user units at the
  center of the hotspot pixel. `VerticalText` has none. A circle with a radius and `fill="none"` works as
  well and is easier to pick in an editor (see `Cursor::from_svg()`). These are the files meant for
  NewGUI; `tools/set_hotspots.py` sets the circles in both folders from `hotspots.json`.
- `hotspots.json` – Haiku cursor ID and hotspot per file, taken from
  `CursorManager::InitializeCursors` (Haiku master): in pixels at 22 px and in SVG user units
  (× 2). CSS example: `cursor: url(cursor-22px/Pointer.svg) 1 1, auto;`
- `index.html` – overview with hotspot markers and fields to try each cursor.
- `wonderbrush-png/` – `Overlays_Tracker` is not an Icon-O-Matic file but a WonderBrush document
  of 16 × 16 pixel overlays (link, move, copy, help, hand). Exported as the visible composite
  (hand + copy, as Haiku's WonderBrush translator composes it) and as one PNG per layer.
- `tools/` – converter scripts; they need numpy, shapely and Pillow, pinned with hashes in
  `tools/requirements.txt` (`pip install --require-hashes -r tools/requirements.txt`; the
  direct dependencies are in `tools/requirements.in`, Dependabot keeps both current).
  `set_hotspots.py` puts the `ngui.hotspot` circles into
  `cursor-22px/` from `hotspots.json` (`python3 tools/set_hotspots.py`, again after
  `build_cursors.py`; an existing circle is replaced).

## Notes

- `Pointer` is `B_CURSOR_ID_SYSTEM_DEFAULT` and `Cross` is `B_CURSOR_ID_CROSS_HAIR`; verified by
  byte-identical HVIF data in `src/servers/app/CursorData.cpp`.
- `VerticalText` is byte-identical to `IBeamHorizontal` and has no app_server cursor ID.
- In Haiku master, `kCursorResizeWest` in `CursorData.cpp` is byte-identical to
  `kCursorResizeEast`, although the `ResizeWest` artwork points west. Haiku therefore most
  likely shows an east arrow for `B_CURSOR_ID_RESIZE_WEST`. The SVG here follows the artwork.
- Not reproduced: the soft drop shadow app_server adds at runtime (1 px offset, blur radius 1,
  30 % black) and Haiku's linear-light (gamma 2.2) blending.
