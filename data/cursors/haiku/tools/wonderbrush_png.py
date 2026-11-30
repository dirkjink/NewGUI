# Copyright 2026, The NewGUI Authors. All rights reserved.
# Distributed under the terms of the MIT License.
# SPDX-License-Identifier: MIT
"""Flatten WonderBrush documents to PNG from the layers' cached bitmaps.

WonderBrush stores per layer a rendered "current bitmap" (B_RGBA32 = BGRA,
zlib when "compression" == 2) next to the editable objects. The objects here
are imported raster images (BitmapStroke) plus shapes and text, so there is no
vector source to convert; the cached layer renderings are the faithful result.
Compositing follows Haiku's WonderBrush translator
(src/add-ons/translators/wonderbrush): layers are composed from the last to the
first, invisible layers (flag 0x01) are skipped, normal mode is a straight-alpha
"over" (blend_colors in support/blending.h).
With --layers, every layer is additionally written as its own PNG."""
import os, struct, sys, zlib
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bmessage import unflatten


FLAG_INVISIBLE = 0x01  # Layer.h in Haiku's WonderBrush translator


def layer_rgba(layer, w, h, premultiplied):
    raw = layer.get('current bitmap')
    if layer.get('compression') == 2:
        raw = zlib.decompress(raw)
    a = np.frombuffer(raw, np.uint8).reshape(h, w, 4)[..., [2, 1, 0, 3]].astype(float) / 255
    if premultiplied:  # convert to straight alpha
        alpha = a[..., 3:4]
        a[..., :3] = np.where(alpha > 0, a[..., :3] / np.maximum(alpha, 1e-6), 0)
    return np.clip(a, 0, 1)


def flatten(path, premultiplied):
    m = unflatten(open(path, 'rb').read())
    l, t, r, b = struct.unpack('<4f', m.get('bounds'))
    w, h = int(r - l + 1), int(b - t + 1)
    out = np.zeros((h, w, 4))
    for layer in reversed(m.all('layer')):  # bottom to top (Canvas::Compose)
        if layer.get('flags', default=0) & FLAG_INVISIBLE:
            continue
        if layer.get('mode', default=0) != 0:
            print(f'{path}: layer blend mode {layer.get("mode")} treated as normal', file=sys.stderr)
        src = layer_rgba(layer, w, h, premultiplied)
        sa = src[..., 3:4] * layer.get('alpha', default=1.0)
        da = out[..., 3:4]
        oa = sa + da * (1 - sa)
        out[..., :3] = np.where(oa > 0, (src[..., :3] * sa + out[..., :3] * da * (1 - sa)) / np.maximum(oa, 1e-6), 0)
        out[..., 3:4] = oa
    return Image.fromarray((out * 255 + 0.5).astype(np.uint8), 'RGBA')


def export_layers(path, outdir, premultiplied=False):
    m = unflatten(open(path, 'rb').read())
    l, t, r, b = struct.unpack('<4f', m.get('bounds'))
    w, h = int(r - l + 1), int(b - t + 1)
    os.makedirs(outdir, exist_ok=True)
    for i, layer in enumerate(m.all('layer')):
        rgba = layer_rgba(layer, w, h, premultiplied)
        name = layer.get('name', default=f'layer {i}').replace('/', '_')
        Image.fromarray((rgba * 255 + 0.5).astype(np.uint8), 'RGBA').save(os.path.join(outdir, f'{i:02d} {name}.png'))


if __name__ == '__main__':
    args = sys.argv[1:]
    layers = '--layers' in args
    args = [a for a in args if a != '--layers']
    premult = args[0] == 'premultiplied'
    outdir = args[1]
    os.makedirs(outdir, exist_ok=True)
    for p in args[2:]:
        base = os.path.basename(p).replace('.wonderbrush', '')
        flatten(p, premult).save(os.path.join(outdir, base + '.png'))
        if layers:
            export_layers(p, os.path.join(outdir, base + ' layers'), premult)
