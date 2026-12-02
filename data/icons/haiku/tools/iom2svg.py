#!/usr/bin/env python3
# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Convert Haiku's vector icons - Icon-O-Matic native files (IOM) and HVIF - to SVG.

The semantics follow Haiku's own icon library (src/libs/icon) rather than
Icon-O-Matic's SVG exporter, which only covers a subset:

* Icon space is 64x64; shapes are painted in file order (IconRenderer).
* Fill rule is non-zero (agg::rasterizer_compound_aa default, never changed).
* A path segment i-1 -> i is always the cubic (out[i-1], in[i], point[i]);
  closed paths add the segment last -> first (get_path_storage in VectorPath.cpp).
* Shape transformers form a vertex pipeline in archive order
  (Shape::VertexSource): stroke ('strk'), contour ('cntr'), perspective
  ('prsp'), affine ('affn'). The shape matrix is applied afterwards, so stroke
  widths scale with it - exactly like an SVG `transform` attribute.
* Gradients live in a gradient space mapped by: gradient matrix, then every
  perspective transformer (the only StyleTransformer), then the shape matrix
  (IconRenderer::StyleHandler::_MergeTransformers). Linear gradients run from
  x=-64 to x=64, all others from 0 to 64 (IconRenderer.cpp).
* Gradient colour tables are interpolated in sRGB with an optional
  "smooth" ease (Gradient::MakeGradient, GAMMA_BLEND is not defined).
* Level of detail: a shape is visible at render scale s (= size / 64) when
  min <= s and (s <= max or max >= 4) (PathSourceShape::Visible).
"""

from __future__ import annotations

import argparse
import math
import os
import struct
import sys
from dataclasses import dataclass, field
from xml.sax.saxutils import escape

import numpy as np
from shapely.geometry import LinearRing, LineString, Polygon
from shapely.geometry.polygon import orient
from shapely.ops import unary_union
from shapely.validation import make_valid

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bmessage import unflatten  # noqa: E402

NATIVE_MAGIC = b"IMSG"
HVIF_MAGIC = b"ncif"  # FLAT_ICON_MAGIC 'ficn', little endian

GRADIENT_LINEAR, GRADIENT_CIRCULAR, GRADIENT_DIAMOND, GRADIENT_CONIC, GRADIENT_XY, GRADIENT_SQRT_XY = range(6)
INTERPOLATION_LINEAR, INTERPOLATION_SMOOTH = 0, 1

AGG_JOIN_SVG = {0: "miter", 1: "miter", 2: "round", 3: "bevel", 4: "round"}
AGG_JOIN_SHAPELY = {0: "mitre", 1: "mitre", 2: "round", 3: "bevel", 4: "round"}
AGG_CAP_SVG = {0: "butt", 1: "square", 2: "round"}
AGG_CAP_SHAPELY = {0: "flat", 1: "square", 2: "round"}

FLATTEN_TOLERANCE = 0.005  # icon units (1/64 of the icon edge)
SMOOTH_SAMPLES = 8          # intermediate stops per segment for smooth interpolation
CONIC_WEDGES_PER_HALF = 96  # angular resolution of conic gradient approximation


# --------------------------------------------------------------------------- model

@dataclass
class Path:
    points: list   # [(point, point_in, point_out)]
    closed: bool


@dataclass
class Gradient:
    type: int
    matrix: tuple
    stops: list    # [(offset, (r, g, b, a))] sorted by offset
    interpolation: int
    inherit: bool


@dataclass
class Style:
    color: tuple
    gradient: Gradient | None


@dataclass
class Transformer:
    kind: str
    params: dict


@dataclass
class Shape:
    style: int
    paths: list
    matrix: tuple
    transformers: list
    min_scale: float
    max_scale: float
    hinting: bool
    name: str


@dataclass
class Icon:
    paths: list
    styles: list
    shapes: list
    warnings: list = field(default_factory=list)


def _rgba(value: int) -> tuple:
    # rgb_color is {red, green, blue, alpha} in memory, archived as int32 (little endian)
    raw = (value & 0xFFFFFFFF).to_bytes(4, "little")
    return raw[0], raw[1], raw[2], raw[3]


def _matrix(value, size: int, default):
    if isinstance(value, list) and len(value) == size:
        return tuple(value)
    return default


IDENTITY = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)


def load_icon(data: bytes) -> Icon:
    if data[:4] == HVIF_MAGIC:
        return load_hvif(data)
    if data[:4] == NATIVE_MAGIC:
        data = data[4:]
    archive = unflatten(data)
    icon = Icon(paths=[], styles=[], shapes=[])

    for p in archive.get("paths").all("path"):
        pts = p.all("point")
        pins = p.all("point in")
        pouts = p.all("point out")
        n = min(len(pts), len(pins), len(pouts))
        icon.paths.append(Path(points=[(pts[i], pins[i], pouts[i]) for i in range(n)],
                               closed=bool(p.get("path closed", default=False))))

    for s in archive.get("styles").all("style"):
        color = _rgba(s.get("color", default=-1))
        gradient = None
        g = s.get("gradient")
        if g is not None:
            offsets = g.all("offset")
            colors = g.all("color")
            stops = sorted(((offsets[i], _rgba(colors[i])) for i in range(min(len(offsets), len(colors)))),
                           key=lambda st: st[0])
            gradient = Gradient(type=g.get("type", default=GRADIENT_LINEAR),
                                matrix=_matrix(g.get("transformation"), 6, IDENTITY),
                                stops=stops,
                                interpolation=g.get("interpolation", default=INTERPOLATION_SMOOTH),
                                inherit=g.get("inherit transformation", default=True))
        icon.styles.append(Style(color=color, gradient=gradient))

    path_source_code = int.from_bytes(b"shps", "big")
    for s in archive.get("shapes").all("shape"):
        stype = s.get("type")
        if stype is not None and stype != path_source_code:
            icon.warnings.append(f"skipped non-path shape type {stype:#x}")
            continue
        transformers = []
        for t in s.all("transformer"):
            kind = t.what_str()
            params = {k: v[1][0] if len(v[1]) == 1 else v[1] for k, v in t.fields.items()}
            if kind == "prsp":
                params["matrix"] = t.all("matrix")
            transformers.append(Transformer(kind=kind, params=params))
        mn = s.get("min visibility scale", default=0.0)
        mx = s.get("max visibility scale", default=4.0)
        icon.shapes.append(Shape(style=s.get("style ref", default=-1),
                                 paths=s.all("path ref"),
                                 matrix=_matrix(s.get("transformation"), 6, IDENTITY),
                                 transformers=transformers,
                                 min_scale=min(max(mn, 0.0), 4.0),
                                 max_scale=min(max(mx, 0.0), 4.0),
                                 hinting=bool(s.get("hinting", default=False)),
                                 name=s.get("name", default="")))
    return icon


# --------------------------------------------------------------------------- HVIF

# The flat icon format of Haiku's resources and attributes (BEOS:ICON,
# rdef "vector_icon"), as Haiku's FlatIconImporter reads it
# (src/libs/icon/flat_icon): what an application carries as its icon. It
# holds the same styles, paths and shapes as an Icon-O-Matic file, with
# coordinates and matrices in fewer bits and without names; gradients are
# always "smooth" and inherit the shape's transformation (Gradient(true)).

HVIF_STYLE_SOLID_COLOR, HVIF_STYLE_GRADIENT = 1, 2
HVIF_STYLE_SOLID_COLOR_NO_ALPHA, HVIF_STYLE_SOLID_GRAY, HVIF_STYLE_SOLID_GRAY_NO_ALPHA = 3, 4, 5
HVIF_SHAPE_PATH_SOURCE = 10
HVIF_TRANSFORMER_KINDS = {20: "affn", 21: "cntr", 22: "prsp", 23: "strk"}

HVIF_GRADIENT_TRANSFORM, HVIF_GRADIENT_NO_ALPHA, HVIF_GRADIENT_GRAYS = 1 << 1, 1 << 2, 1 << 4
HVIF_PATH_CLOSED, HVIF_PATH_USES_COMMANDS, HVIF_PATH_NO_CURVES = 1 << 1, 1 << 2, 1 << 3
HVIF_SHAPE_TRANSFORM, HVIF_SHAPE_HINTING, HVIF_SHAPE_LOD_SCALE = 1 << 1, 1 << 2, 1 << 3
HVIF_SHAPE_HAS_TRANSFORMERS, HVIF_SHAPE_TRANSLATION = 1 << 4, 1 << 5
HVIF_COMMAND_H_LINE, HVIF_COMMAND_V_LINE, HVIF_COMMAND_LINE, HVIF_COMMAND_CURVE = range(4)


def _float32(value: float) -> float:
    # Haiku keeps coordinates in float
    return struct.unpack("<f", struct.pack("<f", value))[0]


class _HvifReader:
    def __init__(self, data: bytes):
        self.data = data
        self.pos = 0

    def bytes(self, count: int) -> bytes:
        if self.pos + count > len(self.data):
            raise ValueError(f"HVIF data ends at byte {len(self.data)}, {count} more needed at {self.pos}")
        raw = self.data[self.pos:self.pos + count]
        self.pos += count
        return raw

    def u8(self) -> int:
        return self.bytes(1)[0]

    def u16(self) -> int:
        return struct.unpack("<H", self.bytes(2))[0]

    def f32(self) -> float:
        return struct.unpack("<f", self.bytes(4))[0]

    def coord(self) -> float:
        # read_coord (FlatIconFormat.cpp): 7 bits for whole numbers from -32
        # to 95, otherwise 15 bits in 1/102 from -128
        value = self.u8()
        if value & 0x80:
            return _float32(((value & 0x7F) << 8 | self.u8()) / 102.0 - 128.0)
        return float(value - 32)

    def point(self) -> tuple:
        x = self.coord()
        return (x, self.coord())

    def float24(self) -> float:
        # read_float_24: sign, 6-bit exponent (bias 32), 17-bit mantissa
        raw = self.bytes(3)
        value = raw[0] << 16 | raw[1] << 8 | raw[2]
        if value == 0:
            return 0.0
        sign = (value & 0x800000) >> 23
        exponent = ((value & 0x7E0000) >> 17) - 32
        mantissa = (value & 0x01FFFF) << 6
        bits = (sign << 31) | (((exponent + 127) & 0xFF) << 23) | mantissa
        return struct.unpack("<f", struct.pack("<I", bits))[0]

    def matrix(self, size: int) -> tuple:
        return tuple(self.float24() for _ in range(size))

    def color(self, alpha: bool, gray: bool) -> tuple:
        # rgb_color is {red, green, blue, alpha} in memory
        if gray:
            g = self.u8()
            return (g, g, g, self.u8() if alpha else 255)
        r, g, b = self.u8(), self.u8(), self.u8()
        return (r, g, b, self.u8() if alpha else 255)

    def skip_tag(self) -> None:
        # an unknown style, shape or transformer: its length, then its data
        self.bytes(self.u16())


def _hvif_style(reader: _HvifReader, style_type: int) -> Style | None:
    solid = {HVIF_STYLE_SOLID_COLOR: (True, False), HVIF_STYLE_SOLID_COLOR_NO_ALPHA: (False, False),
             HVIF_STYLE_SOLID_GRAY: (True, True), HVIF_STYLE_SOLID_GRAY_NO_ALPHA: (False, True)}
    if style_type in solid:
        return Style(color=reader.color(*solid[style_type]), gradient=None)
    if style_type != HVIF_STYLE_GRADIENT:
        reader.skip_tag()
        return None
    gradient_type, flags, stop_count = reader.u8(), reader.u8(), reader.u8()
    matrix = reader.matrix(6) if flags & HVIF_GRADIENT_TRANSFORM else IDENTITY
    alpha, gray = not flags & HVIF_GRADIENT_NO_ALPHA, bool(flags & HVIF_GRADIENT_GRAYS)
    stops = []
    for _ in range(stop_count):
        offset = reader.u8() / 255.0
        stops.append((offset, reader.color(alpha, gray)))
    gradient = Gradient(type=gradient_type, matrix=matrix, stops=sorted(stops, key=lambda st: st[0]),
                        interpolation=INTERPOLATION_SMOOTH, inherit=True)
    # the color of a gradient style is not drawn
    return Style(color=(0, 0, 0, 255), gradient=gradient)


def _hvif_path(reader: _HvifReader) -> Path:
    flags, count = reader.u8(), reader.u8()
    points = []
    if flags & HVIF_PATH_NO_CURVES:
        for _ in range(count):
            p = reader.point()
            points.append((p, p, p))
    elif flags & HVIF_PATH_USES_COMMANDS:
        # PathCommandQueue::Read: two bits per point, four to a byte
        commands = reader.bytes((count + 3) // 4)
        last = (0.0, 0.0)
        for i in range(count):
            command = (commands[i // 4] >> (2 * (i % 4))) & 0x03
            if command == HVIF_COMMAND_H_LINE:
                p = (reader.coord(), last[1])
            elif command == HVIF_COMMAND_V_LINE:
                p = (last[0], reader.coord())
            elif command == HVIF_COMMAND_LINE:
                p = reader.point()
            else:
                p = reader.point()
                points.append((p, reader.point(), reader.point()))
                last = p
                continue
            points.append((p, p, p))
            last = p
    else:
        for _ in range(count):
            p = reader.point()
            points.append((p, reader.point(), reader.point()))
    # VectorPath::CleanUp, before the importer closes the path: a point
    # without curve handles on top of the previous one replaces it
    i = 1
    while i < len(points):
        (prev, prev_in, prev_out), (cur, cur_in, cur_out) = points[i - 1], points[i]
        if prev == cur and prev == prev_out and cur == cur_in:
            points[i - 1:i + 1] = [(cur, prev_in, cur_out)]
            continue
        i += 1
    return Path(points=points, closed=bool(flags & HVIF_PATH_CLOSED))


def _hvif_transformer(reader: _HvifReader) -> Transformer | None:
    kind = HVIF_TRANSFORMER_KINDS.get(reader.u8())
    if kind == "affn":
        return Transformer(kind=kind, params={"matrix": [reader.f32() for _ in range(6)]})
    if kind == "prsp":
        return Transformer(kind=kind, params={"matrix": list(reader.matrix(9))})
    if kind == "cntr":
        width, join, miter = reader.u8(), reader.u8(), reader.u8()
        return Transformer(kind=kind, params={"width": width - 128.0, "line join": join,
                                              "miter limit": float(miter)})
    if kind == "strk":
        width, options, miter = reader.u8(), reader.u8(), reader.u8()
        return Transformer(kind=kind, params={"width": width - 128.0, "line join": options & 15,
                                              "line cap": options >> 4, "miter limit": float(miter)})
    reader.skip_tag()
    return None


def load_hvif(data: bytes) -> Icon:
    reader = _HvifReader(data)
    if reader.bytes(4) != HVIF_MAGIC:
        raise ValueError("not an HVIF icon")
    icon = Icon(paths=[], styles=[], shapes=[])

    # styles, paths and shapes in that order, each led by its count; what
    # Haiku does not know is skipped and leaves no entry (the indices of the
    # shapes count the ones read)
    for _ in range(reader.u8()):
        style_type = reader.u8()
        style = _hvif_style(reader, style_type)
        if style is None:
            icon.warnings.append(f"skipped unknown style type {style_type}")
        else:
            icon.styles.append(style)

    for _ in range(reader.u8()):
        icon.paths.append(_hvif_path(reader))

    for _ in range(reader.u8()):
        shape_type = reader.u8()
        if shape_type != HVIF_SHAPE_PATH_SOURCE:
            reader.skip_tag()
            icon.warnings.append(f"skipped non-path shape type {shape_type}")
            continue
        style = reader.u8()
        if style >= len(icon.styles):
            raise ValueError(f"shape refers to style {style}, the icon has {len(icon.styles)}")
        paths = []
        for _ in range(reader.u8()):
            path = reader.u8()
            if path < len(icon.paths):
                paths.append(path)
            else:
                icon.warnings.append(f"shape refers to missing path {path}")
        flags = reader.u8()
        matrix = IDENTITY
        if flags & HVIF_SHAPE_TRANSFORM:
            matrix = reader.matrix(6)
        elif flags & HVIF_SHAPE_TRANSLATION:
            x, y = reader.point()
            matrix = (1.0, 0.0, 0.0, 1.0, x, y)
        min_scale, max_scale = 0.0, 4.0
        if flags & HVIF_SHAPE_LOD_SCALE:
            min_scale, max_scale = reader.u8() / 63.75, reader.u8() / 63.75
        transformers = []
        if flags & HVIF_SHAPE_HAS_TRANSFORMERS:
            for _ in range(reader.u8()):
                transformer = _hvif_transformer(reader)
                if transformer is None:
                    icon.warnings.append("skipped unknown transformer")
                else:
                    transformers.append(transformer)
        icon.shapes.append(Shape(style=style, paths=paths, matrix=matrix, transformers=transformers,
                                 min_scale=min(max(min_scale, 0.0), 4.0),
                                 max_scale=min(max(max_scale, 0.0), 4.0),
                                 hinting=bool(flags & HVIF_SHAPE_HINTING), name=""))
    if reader.pos != len(data):
        icon.warnings.append(f"{len(data) - reader.pos} bytes after the shapes ignored")
    return icon


# --------------------------------------------------------------------------- matrices

def affine3(m) -> np.ndarray:
    sx, shy, shx, sy, tx, ty = m
    return np.array([[sx, shx, tx], [shy, sy, ty], [0.0, 0.0, 1.0]])


def perspective3(m) -> np.ndarray:
    # agg::trans_perspective::load_from order: sx shy w0 shx sy w1 tx ty w2
    sx, shy, w0, shx, sy, w1, tx, ty, w2 = m
    return np.array([[sx, shx, tx], [shy, sy, ty], [w0, w1, w2]])


def to_affine6(a: np.ndarray) -> tuple:
    return (a[0, 0], a[1, 0], a[0, 1], a[1, 1], a[0, 2], a[1, 2])


def apply3(m: np.ndarray, pts: np.ndarray) -> np.ndarray:
    h = np.c_[pts, np.ones(len(pts))] @ m.T
    return h[:, :2] / h[:, 2:3]


def is_identity(m) -> bool:
    return all(abs(a - b) < 1e-9 for a, b in zip(m, IDENTITY))


# --------------------------------------------------------------------------- geometry

class Curves:
    """Exact geometry: subpaths of line and cubic segments."""

    def __init__(self, subpaths):
        self.subpaths = subpaths  # [(start, [("L", p) | ("C", c1, c2, p)], closed)]

    @staticmethod
    def from_paths(paths: list) -> "Curves":
        subpaths = []
        for path in paths:
            pts = path.points
            if len(pts) < 2:
                continue
            segs = []
            pairs = [(i - 1, i) for i in range(1, len(pts))]
            if path.closed:
                pairs.append((len(pts) - 1, 0))
            for a, b in pairs:
                pa, _, aout = pts[a]
                pb, bin_, _ = pts[b]
                if aout == pa and bin_ == pb:
                    segs.append(("L", pb))
                else:
                    segs.append(("C", aout, bin_, pb))
            subpaths.append((pts[0][0], segs, path.closed))
        return Curves(subpaths)

    def flatten(self) -> "Polys":
        out = []
        for start, segs, closed in self.subpaths:
            coords = [start]
            cur = start
            for seg in segs:
                if seg[0] == "L":
                    coords.append(seg[1])
                else:
                    coords.extend(_flatten_cubic(cur, seg[1], seg[2], seg[3]))
                cur = seg[-1]
            if closed and len(coords) > 1 and _close(coords[0], coords[-1]):
                coords.pop()
            out.append((coords, closed))
        return Polys(out)

    def bounds(self):
        pts = [p for start, segs, _ in self.subpaths for p in [start] + [q for s in segs for q in s[1:]]]
        return _bounds(pts)

    def to_d(self) -> str:
        parts = []
        for start, segs, closed in self.subpaths:
            d = [f"M{_n(start[0])} {_n(start[1])}"]
            for k, seg in enumerate(segs):
                if seg[0] == "L":
                    if closed and k == len(segs) - 1 and _close(seg[1], start):
                        continue  # "Z" draws the closing line
                    d.append(f"L{_n(seg[1][0])} {_n(seg[1][1])}")
                else:
                    d.append("C" + " ".join(f"{_n(p[0])} {_n(p[1])}" for p in seg[1:]))
            if closed:
                d.append("Z")
            parts.append("".join(d))
        return "".join(parts)


class Polys:
    """Flattened geometry: polylines / polygons."""

    def __init__(self, rings):
        self.rings = rings  # [(coords, closed)]

    def flatten(self) -> "Polys":
        return self

    def bounds(self):
        return _bounds([p for coords, _ in self.rings for p in coords])

    def to_d(self) -> str:
        parts = []
        for coords, closed in self.rings:
            if len(coords) < 2:
                continue
            d = f"M{_n(coords[0][0])} {_n(coords[0][1])}"
            d += "L" + " ".join(f"{_n(x)} {_n(y)}" for x, y in coords[1:])
            parts.append(d + ("Z" if closed else ""))
        return "".join(parts)


def _close(a, b) -> bool:
    return abs(a[0] - b[0]) < 1e-9 and abs(a[1] - b[1]) < 1e-9


def _bounds(pts):
    if not pts:
        return None
    xs = [p[0] for p in pts]
    ys = [p[1] for p in pts]
    return min(xs), min(ys), max(xs), max(ys)


def _flatten_cubic(p0, p1, p2, p3):
    # Chord error of n uniform segments <= 0.75 * M / n^2 with
    # M = max(|p0 - 2 p1 + p2|, |p1 - 2 p2 + p3|).
    m = max(math.hypot(p0[0] - 2 * p1[0] + p2[0], p0[1] - 2 * p1[1] + p2[1]),
            math.hypot(p1[0] - 2 * p2[0] + p3[0], p1[1] - 2 * p2[1] + p3[1]))
    n = max(1, min(256, math.ceil(math.sqrt(0.75 * m / FLATTEN_TOLERANCE))))
    out = []
    for i in range(1, n + 1):
        t = i / n
        u = 1 - t
        out.append((u * u * u * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t * t * t * p3[0],
                    u * u * u * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t * t * t * p3[1]))
    return out


def _signed_area(coords) -> float:
    a = 0.0
    for (x0, y0), (x1, y1) in zip(coords, coords[1:] + coords[:1]):
        a += x0 * y1 - x1 * y0
    return a / 2


def _rings_of(geom, sign: float):
    """Polygon rings with exterior orientation `sign`, holes opposite (non-zero fill)."""
    rings = []
    if hasattr(geom, "geoms"):  # Multi* and GeometryCollection, possibly nested
        for part in geom.geoms:
            rings.extend(_rings_of(part, sign))
        return rings
    for poly in [geom]:
        if poly.is_empty or poly.geom_type != "Polygon":
            continue
        poly = orient(poly, 1.0 if sign >= 0 else -1.0)
        rings.append((list(poly.exterior.coords)[:-1], True))
        for interior in poly.interiors:
            rings.append((list(interior.coords)[:-1], True))
    return rings


def contour(geom, width: float, join: int, miter_limit: float) -> Polys:
    """agg::conv_contour with auto_detect_orientation: every subpath is closed and
    offset relative to its own enclosed area, keeping its orientation.
    The offset distance is width / 2: vcgen_contour::width() forwards to
    math_stroke::width(), which stores m_width = w * 0.5."""
    out = []
    for coords, _closed in geom.flatten().rings:
        if len(coords) < 3:
            continue
        sign = _signed_area(coords)
        poly = Polygon(coords)
        style = dict(join_style=AGG_JOIN_SHAPELY.get(join, "mitre"), mitre_limit=max(miter_limit, 1.0), quad_segs=16)
        if poly.is_valid:
            result = poly.buffer(width / 2, **style)
        else:
            # Self-intersecting or spiky rings: AGG offsets every edge, so
            # zero-area spikes become strips. Model the offset as the filled
            # region grown/shrunk by a buffer of its boundary line.
            region = make_valid(poly)
            band = LineString(coords + coords[:1]).buffer(abs(width) / 2, cap_style="flat", **style)
            result = unary_union([region, band]) if width > 0 else region.difference(band)
        out.extend(_rings_of(result, sign))
    return Polys(out)


def stroke_outline(geom, params: dict) -> Polys:
    """agg::conv_stroke as filled outline geometry (used when a stroke is not the
    last transformer in the pipeline)."""
    width = params.get("width", 1.0)
    join = AGG_JOIN_SHAPELY.get(params.get("line join", 0), "mitre")
    cap = AGG_CAP_SHAPELY.get(params.get("line cap", 0), "flat")
    ml = max(params.get("miter limit", 4.0), 1.0)
    parts = []
    for coords, closed in geom.flatten().rings:
        if len(coords) < 2:
            continue
        line = LinearRing(coords) if closed and len(coords) >= 3 else LineString(coords)
        parts.append(line.buffer(width / 2, join_style=join, cap_style=cap, mitre_limit=ml, quad_segs=16))
    if not parts:
        return Polys([])
    return Polys(_rings_of(unary_union(parts), 1.0))


def transform_geom(geom, m3: np.ndarray, projective: bool):
    if not projective and isinstance(geom, Curves):
        def t(p):
            q = apply3(m3, np.array([p]))[0]
            return (float(q[0]), float(q[1]))
        return Curves([(t(s), [(seg[0],) + tuple(t(p) for p in seg[1:]) for seg in segs], c)
                       for s, segs, c in geom.subpaths])
    flat = geom.flatten()
    return Polys([([tuple(map(float, q)) for q in apply3(m3, np.array(coords))] if coords else [], closed)
                  for coords, closed in flat.rings])


def fit_affine(proj: np.ndarray, bounds) -> np.ndarray:
    """Least-squares affine approximation of a projective map over a box."""
    x0, y0, x1, y1 = bounds
    xs, ys = np.meshgrid(np.linspace(x0, x1, 7), np.linspace(y0, y1, 7))
    src = np.c_[xs.ravel(), ys.ravel()]
    dst = apply3(proj, src)
    a = np.c_[src, np.ones(len(src))]
    coef, *_ = np.linalg.lstsq(a, dst, rcond=None)
    return np.array([[coef[0, 0], coef[1, 0], coef[2, 0]],
                     [coef[0, 1], coef[1, 1], coef[2, 1]],
                     [0.0, 0.0, 1.0]])


# --------------------------------------------------------------------------- colours

def _gauss(f: float) -> float:
    # GradientTransformable.cpp: "this aint' a real gauss function"
    if f > 0.0:
        if f < 0.5:
            return 1.0 - 2.0 * f * f
        f = 1.0 - f
        return 2.0 * f * f
    return 1.0


def _mix(c0, c1, t: float):
    return tuple(c0[i] * (1 - t) + c1[i] * t for i in range(4))


def svg_stops(gradient: Gradient):
    """Stops for an SVG gradient reproducing Gradient::MakeGradient."""
    stops = gradient.stops
    if not stops:
        return [(0.0, (255, 255, 255, 255))]
    out = [stops[0]]
    for (o0, c0), (o1, c1) in zip(stops, stops[1:]):
        if gradient.interpolation == INTERPOLATION_SMOOTH and o1 > o0:
            for k in range(1, SMOOTH_SAMPLES):
                t = k / SMOOTH_SAMPLES
                out.append((o0 + (o1 - o0) * t, _mix(c0, c1, 1.0 - _gauss(t))))
        out.append((o1, c1))
    return out


def color_table(gradient: Gradient, count: int = 256):
    """Exact port of Gradient::MakeGradient (non GAMMA_BLEND branch)."""
    stops = gradient.stops
    table = [(255, 255, 255, 255)] * count
    if not stops:
        return table
    frm = min(stops, key=lambda s: s[0])
    index = max(0, min(count, int(math.floor(count * frm[0] + 0.5))))
    for i in range(index):
        table[i] = frm[1]
    rest = [s for s in stops if s is not frm]
    while rest:
        candidates = [s for s in rest if 0 <= s[0] - frm[0] < 2.0]
        if not candidates:
            break
        to = min(candidates, key=lambda s: s[0] - frm[0])
        rest.remove(to)
        offset = min(count - 1, int(math.floor((count - 1) * to[0] + 0.5)))
        dist = offset - index
        if dist >= 0:
            for i in range(index, offset + 1):
                f = (offset - i) / (dist + 1)
                if gradient.interpolation == INTERPOLATION_SMOOTH:
                    f = _gauss(1.0 - f)
                t = 1.0 - f
                table[i] = tuple(int(math.floor(frm[1][c] * f + to[1][c] * t + 0.5)) for c in range(4))
        index = offset + 1
        frm = to
    for i in range(index, count):
        table[i] = frm[1]
    return table


def hex_color(c) -> str:
    return "#%02x%02x%02x" % tuple(int(round(min(max(v, 0), 255))) for v in c[:3])


# --------------------------------------------------------------------------- SVG output

def _n(v: float, digits: int = 3) -> str:
    s = f"{v:.{digits}f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def _matrix_attr(m) -> str:
    return "matrix(" + " ".join(_n(v, 6) for v in m) + ")"


class SvgWriter:
    def __init__(self, title: str):
        self.title = title
        self.defs: list[str] = []
        self.body: list[str] = []
        self.ids = 0
        self.lod_rules: dict[tuple, str] = {}
        self.gradient_cache: dict[tuple, str] = {}

    def new_id(self, prefix: str) -> str:
        self.ids += 1
        return f"{prefix}{self.ids}"

    # -- level of detail -------------------------------------------------
    def lod_class(self, shape: Shape):
        key = (round(shape.min_scale, 6), round(shape.max_scale, 6))
        if key == (0.0, 4.0) or (key[0] == 0.0 and key[1] >= 4.0):
            return None
        if key not in self.lod_rules:
            self.lod_rules[key] = f"lod{len(self.lod_rules) + 1}"
        return self.lod_rules[key]

    def lod_css(self) -> str:
        rules = []
        for (mn, mx), cls in self.lod_rules.items():
            lo, hi = 64.0 * mn, 64.0 * mx
            unbounded = mx >= 4.0
            if visible_at(mn, mx, 1.0):
                if mn > 0:
                    rules.append(f"@media (max-width:{_n(lo - 0.01, 2)}px){{.{cls}{{display:none}}}}")
                if not unbounded:
                    rules.append(f"@media (min-width:{_n(hi + 0.01, 2)}px){{.{cls}{{display:none}}}}")
            else:
                cond = f"(min-width:{_n(lo, 2)}px)" if mn > 0 else ""
                if not unbounded:
                    cond += (" and " if cond else "") + f"(max-width:{_n(hi, 2)}px)"
                rules.append(f"@media {cond}{{.{cls}{{display:inline}}}}")
        return "\n".join(rules)

    # -- paints ------------------------------------------------------------
    def gradient_paint(self, gradient: Gradient, transform: tuple) -> str:
        key = (id(gradient), tuple(round(v, 9) for v in transform))
        if key in self.gradient_cache:
            return self.gradient_cache[key]
        gid = self.new_id("g")
        stops = "".join(
            f'<stop offset="{_n(o, 4)}" stop-color="{hex_color(c)}"'
            + (f' stop-opacity="{_n(c[3] / 255, 4)}"' if c[3] < 255 else "") + "/>"
            for o, c in svg_stops(gradient))
        tr = "" if is_identity(transform) else f' gradientTransform="{_matrix_attr(transform)}"'
        if gradient.type == GRADIENT_LINEAR:
            self.defs.append(f'<linearGradient id="{gid}" gradientUnits="userSpaceOnUse" '
                             f'x1="-64" y1="0" x2="64" y2="0"{tr} color-interpolation="sRGB">{stops}</linearGradient>')
        else:
            self.defs.append(f'<radialGradient id="{gid}" gradientUnits="userSpaceOnUse" '
                             f'cx="0" cy="0" r="64"{tr} color-interpolation="sRGB">{stops}</radialGradient>')
        self.gradient_cache[key] = f"url(#{gid})"
        return self.gradient_cache[key]


def visible_at(mn: float, mx: float, scale: float) -> bool:
    return scale >= mn and (scale <= mx or mx >= 4.0)


def _wedge_fills(gradient: Gradient, radius: float) -> list[str]:
    """Conic / diamond gradients drawn as geometry in gradient space."""
    table = color_table(gradient)
    out = []

    def fill_attrs(c):
        return f'fill="{hex_color(c)}"' + (f' fill-opacity="{_n(c[3] / 255, 4)}"' if c[3] < 255 else "")

    if gradient.type == GRADIENT_CONIC:
        # agg::gradient_conic: value = |atan2(y, x)| * d / pi, d1 = 0, d2 = 64.
        # Thin wedges meeting at the centre leave anti-aliasing gaps
        # (conflation), so they are stacked over an opaque underlay: a disc in
        # the mean colour, then coarse wedges, then fine wedges. Wedge k is
        # painted over [k, k + 2] steps; the next wedge covers the second
        # half, so the visible part is exactly [k, k + 1] with no seam. The
        # colour is symmetric around 0 and pi, so overlapping across them is
        # harmless (the first wedge also reaches one step back over 0).
        mean = tuple(sum(c[i] for c in table) / len(table) for i in range(4))
        out.append(f'<circle r="{_n(radius)}" {fill_attrs(mean)}/>')
        for n in (16, CONIC_WEDGES_PER_HALF):
            step = math.pi / n
            r = radius / math.cos(step)  # outer chord must still cover the radius
            for half in (1, -1):
                for k in range(n):
                    a0 = half * (k - (1 if k == 0 else 0)) * step
                    a1 = half * (k + 2) * step
                    c = table[min(255, int((k + 0.5) / n * 256))]  # span_gradient: d * 256 / (d2 - d1)
                    p1 = (r * math.cos(a0), r * math.sin(a0))
                    p2 = (r * math.cos(a1), r * math.sin(a1))
                    out.append(f'<path d="M0 0L{_n(p1[0])} {_n(p1[1])}L{_n(p2[0])} {_n(p2[1])}Z" '
                               f'{fill_attrs(c)}/>')
    else:
        # agg::gradient_diamond: value = max(|x|, |y|), d1 = 0, d2 = 64
        # Exact: four triangles with an axis-aligned linear ramp each.
        stops = svg_stops(gradient)
        stop_xml = "".join(
            f'<stop offset="{_n(o, 4)}" stop-color="{hex_color(c)}"'
            + (f' stop-opacity="{_n(c[3] / 255, 4)}"' if c[3] < 255 else "") + "/>"
            for o, c in stops)
        r = radius
        # Two passes: generously overlapping triangles as an opaque underlay,
        # then nearly exact ones, so diagonal anti-aliasing seams show the
        # underlay (almost the same colour) instead of the background.
        for e in (r * 0.05, r * 0.002):
            tris = {
                (1, 0): [(0, 0), (r, -r - e), (r, r + e)],
                (-1, 0): [(0, 0), (-r, -r - e), (-r, r + e)],
                (0, 1): [(0, 0), (-r - e, r), (r + e, r)],
                (0, -1): [(0, 0), (-r - e, -r), (r + e, -r)],
            }
            for (dx, dy), pts in tris.items():
                out.append(("ramp", dx, dy, stop_xml, pts))
    return out


def shape_to_svg(icon: Icon, shape: Shape, writer: SvgWriter):
    if not (0 <= shape.style < len(icon.styles)):
        icon.warnings.append(f"shape '{shape.name}' references missing style {shape.style}")
        return
    style = icon.styles[shape.style]
    paths = [icon.paths[i] for i in shape.paths if 0 <= i < len(icon.paths)]
    geom = Curves.from_paths(paths)
    if not geom.subpaths:
        return

    # vertex pipeline (Shape::VertexSource)
    final_stroke = None
    style_perspective = np.eye(3)
    perspective_domain = None
    for i, t in enumerate(shape.transformers):
        last = i == len(shape.transformers) - 1
        if t.kind == "affn":
            m = t.params.get("matrix")
            geom = transform_geom(geom, affine3(_matrix(m, 6, IDENTITY)), projective=False)
        elif t.kind == "prsp":
            m = t.params.get("matrix") or []
            if len(m) != 9:
                icon.warnings.append("perspective transformer without 3x3 matrix ignored")
                continue
            p3 = perspective3(m)
            if perspective_domain is None:
                perspective_domain = geom.bounds()
            geom = transform_geom(geom, p3, projective=True)
            style_perspective = p3 @ style_perspective
        elif t.kind == "cntr":
            geom = contour(geom, t.params.get("width", 1.0), t.params.get("line join", 0),
                           t.params.get("miter limit", 4.0))
        elif t.kind == "strk":
            if last:
                final_stroke = t.params
            else:
                geom = stroke_outline(geom, t.params)
        else:
            icon.warnings.append(f"unknown transformer '{t.kind}' ignored")

    d = geom.to_d()
    if not d:
        return

    attrs = []
    if not is_identity(shape.matrix):
        attrs.append(f'transform="{_matrix_attr(shape.matrix)}"')
    lod = writer.lod_class(shape)
    if lod:
        attrs.append(f'class="{lod}"')
        if not visible_at(shape.min_scale, shape.max_scale, 1.0):
            attrs.append('display="none"')

    # paint
    paint_kind = "fill" if final_stroke is None else "stroke"
    stroke_attrs = ""
    if final_stroke is not None:
        stroke_attrs = f' fill="none" stroke-width="{_n(final_stroke.get("width", 1.0), 4)}"'
        cap = AGG_CAP_SVG.get(final_stroke.get("line cap", 0), "butt")
        join = AGG_JOIN_SVG.get(final_stroke.get("line join", 0), "miter")
        ml = final_stroke.get("miter limit", 4.0)
        if cap != "butt":
            stroke_attrs += f' stroke-linecap="{cap}"'
        if join != "miter":
            stroke_attrs += f' stroke-linejoin="{join}"'
        if abs(ml - 4.0) > 1e-9 and join == "miter":
            stroke_attrs += f' stroke-miterlimit="{_n(max(ml, 1.0), 4)}"'

    gradient = style.gradient
    if gradient is not None and len(gradient.stops) == 1:
        style = Style(color=gradient.stops[0][1], gradient=None)
        gradient = None

    if gradient is None:
        c = style.color
        paint = f'{paint_kind}="{hex_color(c)}"'
        if c[3] < 255:
            paint += f' {paint_kind}-opacity="{_n(c[3] / 255, 4)}"'
        writer.body.append(f'<path d="{d}" {" ".join(attrs + [paint])}{stroke_attrs}/>')
        return

    # gradient space -> shape space (without the shape matrix, which is on the element)
    g3 = affine3(gradient.matrix)
    if not gradient.inherit:
        # gradient fixed to icon space: undo the shape matrix that SVG applies
        g3 = np.linalg.inv(affine3(shape.matrix)) @ g3
    elif not np.allclose(style_perspective, np.eye(3)):
        # perspective transformers also warp the gradient; SVG paint servers are
        # affine, so use the best affine fit over the perspective's source box
        g3 = fit_affine(style_perspective, perspective_domain) @ g3
        icon.warnings.append("gradient under perspective approximated by affine fit")
    gtrans = to_affine6(g3)

    if gradient.type in (GRADIENT_LINEAR, GRADIENT_CIRCULAR, GRADIENT_XY, GRADIENT_SQRT_XY):
        if gradient.type in (GRADIENT_XY, GRADIENT_SQRT_XY):
            icon.warnings.append("xy/sqrt-xy gradient approximated as radial")
        paint = f'{paint_kind}="{writer.gradient_paint(gradient, gtrans)}"'
        writer.body.append(f'<path d="{d}" {" ".join(attrs + [paint])}{stroke_attrs}/>')
        return

    # conic / diamond: paint geometry in gradient space, masked by the shape
    b = geom.bounds()
    if final_stroke is not None:
        w = final_stroke.get("width", 1.0) * 2
        b = (b[0] - w, b[1] - w, b[2] + w, b[3] + w)
    inv = np.linalg.inv(g3)
    corners = apply3(inv, np.array([(b[0], b[1]), (b[2], b[1]), (b[0], b[3]), (b[2], b[3])]))
    radius = float(np.max(np.hypot(corners[:, 0], corners[:, 1]))) * 1.05 + 1.0
    mid = writer.new_id("m")
    pad = 2.0
    if final_stroke is not None:
        mask_stroke = stroke_attrs.replace(' fill="none"', "")
        mask_shape = f'<path d="{d}" fill="none" stroke="#fff"{mask_stroke}/>'
    else:
        mask_shape = f'<path d="{d}" fill="#fff"/>'
    writer.defs.append(f'<mask id="{mid}" maskUnits="userSpaceOnUse" x="{_n(b[0] - pad)}" y="{_n(b[1] - pad)}" '
                       f'width="{_n(b[2] - b[0] + 2 * pad)}" height="{_n(b[3] - b[1] + 2 * pad)}">{mask_shape}</mask>')
    pieces = []
    ramps = {}
    for item in _wedge_fills(gradient, radius):
        if isinstance(item, tuple):
            _, dx, dy, stop_xml, pts = item
            rid = ramps.get((dx, dy))
            if rid is None:
                rid = ramps[(dx, dy)] = writer.new_id("g")
                writer.defs.append(f'<linearGradient id="{rid}" gradientUnits="userSpaceOnUse" x1="0" y1="0" '
                                   f'x2="{64 * dx}" y2="{64 * dy}" color-interpolation="sRGB">{stop_xml}</linearGradient>')
            pieces.append(f'<path d="M{_n(pts[0][0])} {_n(pts[0][1])}L{_n(pts[1][0])} {_n(pts[1][1])}'
                          f'L{_n(pts[2][0])} {_n(pts[2][1])}Z" fill="url(#{rid})"/>')
        else:
            pieces.append(item)
    attrs.append(f'mask="url(#{mid})"')
    writer.body.append(f'<g {" ".join(attrs)}><g transform="{_matrix_attr(gtrans)}">{"".join(pieces)}</g></g>')


def icon_to_svg(icon: Icon, title: str) -> str:
    writer = SvgWriter(title)
    for shape in icon.shapes:
        shape_to_svg(icon, shape, writer)
    out = ['<?xml version="1.0" encoding="UTF-8"?>',
           '<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64" '
           'color-interpolation="linearRGB">',
           f"<title>{escape(title)}</title>"]
    css = writer.lod_css()
    if css:
        out.append(f"<style>\n{css}\n</style>")
    if writer.defs:
        out.append("<defs>")
        out.extend(writer.defs)
        out.append("</defs>")
    out.extend(writer.body)
    out.append("</svg>")
    return "\n".join(out) + "\n"


def convert_file(src: str, dst: str) -> list[str]:
    with open(src, "rb") as fh:
        data = fh.read()
    icon = load_icon(data)
    svg = icon_to_svg(icon, os.path.basename(src))
    with open(dst, "w", encoding="utf-8") as fh:
        fh.write(svg)
    return icon.warnings


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("input", help="IOM or HVIF file, or a directory of them")
    parser.add_argument("output", help="output SVG file or directory")
    args = parser.parse_args(argv)

    jobs = []
    if os.path.isdir(args.input):
        for root, _dirs, files in os.walk(args.input):
            for f in sorted(files):
                src = os.path.join(root, f)
                rel = os.path.relpath(src, args.input)
                jobs.append((src, os.path.join(args.output, rel + ".svg")))
    else:
        jobs.append((args.input, args.output))

    failures = 0
    for src, dst in jobs:
        with open(src, "rb") as fh:
            magic = fh.read(4)
        if magic not in (NATIVE_MAGIC, HVIF_MAGIC):
            print(f"SKIP {src}: neither an Icon-O-Matic file nor HVIF (magic {magic!r})", file=sys.stderr)
            continue
        os.makedirs(os.path.dirname(dst) or ".", exist_ok=True)
        try:
            warnings = convert_file(src, dst)
        except Exception as exc:  # report and continue with the batch
            failures += 1
            print(f"FAIL {src}: {exc!r}", file=sys.stderr)
            continue
        for w in sorted(set(warnings)):
            print(f"WARN {src}: {w}", file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
